// iOS : implémentation native de l'interface YtDlp via YouTube InnerTube (aucun sous-processus sur iPhone).

#include "YtDlp.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>
#include <memory>

#include "InnerTube.h"
#include "Matcher.h"

QString ytdlpError(const QString &stderrText)
{
    const QString s = stderrText.trimmed();
    return s.isEmpty() ? QStringLiteral("erreur YouTube") : s.left(300);
}

QString netscapeCookie(const QString &text, const QString &domain, const QString &name)
{
    QString best;
    qint64 bestExpiry = -1;
    for (QString line : text.split('\n')) {
        line.remove('\r');
        if (line.startsWith(QLatin1String("#HttpOnly_")))
            line = line.mid(10);
        else if (line.isEmpty() || line.startsWith('#'))
            continue;
        const QStringList f = line.split('\t');
        if (f.size() < 7 || f[5] != name || f[6].trimmed().isEmpty())
            continue;
        QString host = f[0].toLower();
        if (host.startsWith('.'))
            host = host.mid(1);
        if (host != domain && !host.endsWith('.' + domain))
            continue;
        const qint64 expiry = f[4].toLongLong();
        if (expiry >= bestExpiry) {
            best = f[6].trimmed();
            bestExpiry = expiry;
        }
    }
    return best;
}

YtDlp::YtDlp(const QString &managedDir, QObject *parent)
    : QObject(parent), m_managedDir(managedDir), m_innerTube(new InnerTube(this)),
      m_dlNet(new QNetworkAccessManager(this))
{
    redetect();
}

void YtDlp::redetect()
{
    m_candidates = {QStringLiteral("innertube")};
    m_bin = QStringLiteral("innertube");
    m_jsRuntime = QStringLiteral("native:ios");
}

void YtDlp::selectNewest(std::function<void(QString)> cb)
{
    redetect();
    QTimer::singleShot(0, this, [cb] { cb(QStringLiteral("InnerTube (iOS)")); });
}

void YtDlp::version(std::function<void(QString)> cb)
{
    QTimer::singleShot(0, this, [cb] { cb(QStringLiteral("InnerTube (iOS)")); });
}

bool YtDlp::isManaged() const
{
    return true;
}

QStringList YtDlp::baseArgs() const
{
    return {};
}

bool YtDlp::dropBrokenCookies(const QString &)
{
    return false;
}

void YtDlp::runJson(const QStringList &, int, std::function<void(QJsonDocument, QString)> cb, bool)
{
    if (cb)
        cb({}, QStringLiteral("non disponible sous iOS"));
}

void YtDlp::searchRaw(const QString &query, int limit,
                      std::function<void(QList<Track>, QList<Matcher::Candidate>, QString)> cb)
{
    m_innerTube->search(query, limit, std::move(cb));
}

void YtDlp::search(const QString &query, int limit, TracksCb cb)
{
    searchRaw(query, limit, [cb](QList<Track> tracks, QList<Matcher::Candidate>, QString err) {
        cb(tracks, err);
    });
}

void YtDlp::findMatch(const QString &artist, const QString &title, double duration,
                      std::function<void(std::optional<Track>, QString)> cb)
{
    QStringList queries{artist + QStringLiteral(" - ") + title};
    if (!artist.isEmpty())
        queries << artist + QStringLiteral(" ") + title + QStringLiteral(" audio");

    auto attempt = std::make_shared<std::function<void(int)>>();
    std::weak_ptr<std::function<void(int)>> weak = attempt;
    *attempt = [this, queries, artist, title, duration, cb, weak](int i) {
        if (i >= queries.size()) {
            cb(std::nullopt, {});
            return;
        }
        searchRaw(queries[i], 8, [=, attempt = weak.lock()](QList<Track> tracks, QList<Matcher::Candidate> cands, QString err) {
            if (!err.isEmpty()) {
                cb(std::nullopt, err);
                return;
            }
            const int idx = Matcher::best(artist, title, duration, cands);
            if (idx >= 0)
                cb(tracks[idx], {});
            else if (attempt)
                (*attempt)(i + 1);
        });
    };
    (*attempt)(0);
}

void YtDlp::playlist(const QString &url, std::function<void(QString, QList<Track>, QString)> cb)
{
    m_innerTube->playlist(url, std::move(cb));
}

void YtDlp::accountPlaylists(std::function<void(QList<RemotePlaylist>, QString)> cb)
{
    QTimer::singleShot(0, this, [cb] {
        cb({}, QStringLiteral("Sur iPhone, utilisez un lien de playlist YouTube publique ou connectez votre compte Spotify."));
    });
}

void YtDlp::resolveStream(const QString &ytId, std::function<void(QString, QString, QString)> cb)
{
    m_innerTube->resolveAudio(ytId, [cb](InnerTube::AudioStream s) {
        cb(s.url, s.userAgent, s.url.isEmpty() ? s.error : QString());
    });
}

YtDlp::CancelFn YtDlp::download(const QString &ytId, const QString &libraryDir, const QString &coversDir,
                                  std::function<void(double)> progress, std::function<void(DownloadResult, QString)> done)
{
    struct DlState {
        bool cancelled = false;
        bool finished = false;
        QPointer<QNetworkReply> reply;
        QString partPath;
    };
    auto st = std::make_shared<DlState>();
    st->partPath = libraryDir + QStringLiteral("/") + ytId + QStringLiteral(".m4a.part");

    auto cancelFn = [st] {
        if (st->finished || st->cancelled)
            return;
        st->cancelled = true;
        if (st->reply)
            st->reply->abort();
        if (!st->partPath.isEmpty())
            QFile::remove(st->partPath);
    };

    m_innerTube->resolveAudio(ytId, [this, st, ytId, libraryDir, coversDir, progress, done](InnerTube::AudioStream stream) {
        if (st->cancelled) {
            if (!st->finished) {
                st->finished = true;
                done({}, QStringLiteral("téléchargement interrompu"));
            }
            return;
        }
        if (stream.url.isEmpty()) {
            st->finished = true;
            done({}, stream.error.isEmpty() ? QStringLiteral("flux audio introuvable") : stream.error);
            return;
        }
        if (stream.isHls) {
            // Laisse Player basculer en streaming HLS natif via AVPlayer.
            st->finished = true;
            done({}, QStringLiteral("flux HLS uniquement (lecture en streaming)"));
            return;
        }

        QDir().mkpath(libraryDir);
        QDir().mkpath(coversDir);

        const QString ext = stream.ext.isEmpty() ? QStringLiteral("m4a") : stream.ext;
        const QString finalPath = libraryDir + QStringLiteral("/") + ytId + QStringLiteral(".") + ext;
        st->partPath = finalPath + QStringLiteral(".part");
        QFile::remove(st->partPath);

        auto file = std::make_shared<QFile>(st->partPath);
        if (!file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            st->finished = true;
            done({}, QStringLiteral("impossible d'écrire le fichier audio"));
            return;
        }

        // Télécharge la pochette en parallèle (best-effort).
        const QString coverPath = coversDir + QStringLiteral("/") + ytId + QStringLiteral(".jpg");
        if (!QFileInfo::exists(coverPath)) {
            QNetworkRequest cReq(QUrl(thumbUrl(ytId)));
            cReq.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
            cReq.setTransferTimeout(15000);
            QNetworkReply *cReply = m_dlNet->get(cReq);
            connect(cReply, &QNetworkReply::finished, this, [cReply, coverPath] {
                cReply->deleteLater();
                if (cReply->error() != QNetworkReply::NoError)
                    return;
                const QByteArray bytes = cReply->readAll();
                if (bytes.size() < 512)
                    return;
                QImage img;
                if (img.loadFromData(bytes)) {
                    if (img.width() > 512 || img.height() > 512)
                        img = img.scaled(512, 512, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    img.save(coverPath, "JPEG", 82);
                    return;
                }
                QFile cf(coverPath);
                if (cf.open(QIODevice::WriteOnly | QIODevice::Truncate))
                    cf.write(bytes);
            });
        }

        QNetworkRequest req(QUrl(stream.url));
        req.setHeader(QNetworkRequest::UserAgentHeader, stream.userAgent);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setTransferTimeout(180000);

        QNetworkReply *reply = m_dlNet->get(req);
        st->reply = reply;

        connect(reply, &QNetworkReply::readyRead, this, [reply, file] {
            if (file->isOpen())
                file->write(reply->readAll());
        });
        connect(reply, &QNetworkReply::downloadProgress, this, [st, progress](qint64 received, qint64 total) {
            if (st->cancelled || st->finished)
                return;
            if (total > 0)
                progress(qBound(0.0, double(received) * 100.0 / double(total), 100.0));
        });
        connect(reply, &QNetworkReply::finished, this, [st, reply, file, finalPath, stream, done] {
            if (file->isOpen()) {
                file->write(reply->readAll());
                file->flush();
                file->close();
            }
            const auto err = reply->error();
            const QString errStr = reply->errorString();
            reply->deleteLater();
            st->reply = nullptr;
            if (st->finished)
                return;
            st->finished = true;

            if (st->cancelled) {
                QFile::remove(st->partPath);
                done({}, QStringLiteral("téléchargement interrompu"));
                return;
            }
            if (err != QNetworkReply::NoError || QFileInfo(st->partPath).size() < 4096) {
                QFile::remove(st->partPath);
                done({}, err != QNetworkReply::NoError ? errStr : QStringLiteral("fichier téléchargé incomplet"));
                return;
            }
            QFile::remove(finalPath);
            if (!QFile::rename(st->partPath, finalPath)) {
                QFile::remove(st->partPath);
                done({}, QStringLiteral("impossible de finaliser le fichier audio"));
                return;
            }

            DownloadResult r;
            r.path = finalPath;
            r.codec = stream.codec.isEmpty() ? QStringLiteral("aac") : stream.codec;
            r.bitrate = stream.bitrateKbps;
            r.duration = stream.duration;
            r.rawTitle = stream.title;
            r.channel = stream.channel;
            done(r, {});
        });
    });

    return cancelFn;
}

void YtDlp::updateManaged(std::function<void(QString, bool)> cb)
{
    QTimer::singleShot(0, this, [cb] {
        cb(QStringLiteral("Moteur YouTube natif iOS intégré"), true);
    });
}

void YtDlp::browserCookie(const QString &, const QString &, const QString &,
                          std::function<void(QString, QString)> cb)
{
    QTimer::singleShot(0, this, [cb] {
        cb({}, QStringLiteral("Utilisez la connexion Spotify intégrée ou collez la valeur du cookie sp_dc."));
    });
}
