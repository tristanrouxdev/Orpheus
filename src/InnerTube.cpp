#include "InnerTube.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QVector>
#include <memory>

namespace {

constexpr char kBaseUrl[] = "https://www.youtube.com/youtubei/v1/";
constexpr char kWebUa[] =
    "Mozilla/5.0 (iPhone; CPU iPhone OS 18_3 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.3 Mobile/15E148 Safari/604.1";
constexpr char kIosProducerUa[] =
    "com.google.ios.youtubeproducer/0.147.945 (iPhone16,2; U; CPU iOS 18_3_2 like Mac OS X;)";
constexpr char kVisionOsUa[] =
    "Mozilla/5.0 (Macintosh; Intel Mac OS X 15_7_3) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/26.0 Safari/605.1.15";
constexpr int kMaxPlaylistPages = 15;
constexpr qint64 kVisitorTtlSecs = 30 * 60;

QString textOf(const QJsonValue &v)
{
    if (v.isString())
        return v.toString().trimmed();
    const QJsonObject o = v.toObject();
    if (o.contains(QLatin1String("simpleText")))
        return o.value(QLatin1String("simpleText")).toString().trimmed();
    QString out;
    for (const QJsonValue &run : o.value(QLatin1String("runs")).toArray())
        out += run.toObject().value(QLatin1String("text")).toString();
    return out.trimmed();
}

bool isIgnoredVideoTitle(const QString &rawTitle)
{
    return rawTitle.isEmpty() || rawTitle == QLatin1String("[Deleted video]")
           || rawTitle == QLatin1String("[Private video]")
           || rawTitle == QLatin1String("Deleted video")
           || rawTitle == QLatin1String("Private video");
}

void collectObjectsByKey(const QJsonValue &val, QLatin1String key, QList<QJsonObject> *out)
{
    if (val.isObject()) {
        const QJsonObject o = val.toObject();
        if (o.contains(key) && o.value(key).isObject())
            out->append(o.value(key).toObject());
        for (auto it = o.constBegin(); it != o.constEnd(); ++it)
            collectObjectsByKey(it.value(), key, out);
    } else if (val.isArray()) {
        for (const QJsonValue &elem : val.toArray())
            collectObjectsByKey(elem, key, out);
    }
}

QJsonObject webContext()
{
    return QJsonObject{
        {QStringLiteral("client"), QJsonObject{
            {QStringLiteral("clientName"), QStringLiteral("WEB")},
            {QStringLiteral("clientVersion"), QStringLiteral("2.20250101.00.00")},
            {QStringLiteral("hl"), QStringLiteral("fr")},
            {QStringLiteral("gl"), QStringLiteral("FR")},
        }},
    };
}

QString bestContinuation(const QJsonDocument &doc)
{
    QList<QJsonObject> contItems;
    collectObjectsByKey(doc.object(), QLatin1String("continuationItemRenderer"), &contItems);
    for (const QJsonObject &c : std::as_const(contItems)) {
        const QString token = c.value(QLatin1String("continuationEndpoint"))
                                  .toObject()
                                  .value(QLatin1String("continuationCommand"))
                                  .toObject()
                                  .value(QLatin1String("token"))
                                  .toString()
                                  .trimmed();
        if (!token.isEmpty())
            return token;
    }
    return {};
}

QString codecFromMime(const QString &mime)
{
    if (mime.contains(QLatin1String("mp4a.40.5")))
        return QStringLiteral("aac-he");
    if (mime.contains(QLatin1String("mp4a")))
        return QStringLiteral("aac");
    if (mime.contains(QLatin1String("opus")))
        return QStringLiteral("opus");
    return QStringLiteral("audio");
}

}  // namespace

InnerTube::InnerTube(QObject *parent) : QObject(parent) {}

QJsonObject InnerTube::ClientProfile::clientContext(const QString &visitorData) const
{
    QJsonObject c{
        {QStringLiteral("clientName"), name},
        {QStringLiteral("clientVersion"), QString::fromLatin1(clientVersion)},
        {QStringLiteral("deviceMake"), QString::fromLatin1(deviceMake)},
        {QStringLiteral("deviceModel"), QString::fromLatin1(deviceModel)},
        {QStringLiteral("osName"), QString::fromLatin1(osName)},
        {QStringLiteral("osVersion"), QString::fromLatin1(osVersion)},
        {QStringLiteral("hl"), QStringLiteral("en")},
        {QStringLiteral("gl"), QStringLiteral("US")},
    };
    if (androidSdkVersion > 0)
        c.insert(QStringLiteral("androidSdkVersion"), androidSdkVersion);
    if (!visitorData.isEmpty())
        c.insert(QStringLiteral("visitorData"), visitorData);
    return QJsonObject{{QStringLiteral("client"), c}};
}

QNetworkReply *InnerTube::postJson(const QString &endpoint, const QJsonObject &body,
                                   const QString &userAgent, int timeoutMs,
                                   const QHash<QByteArray, QByteArray> &extraHeaders)
{
    QNetworkRequest req(QUrl(QString::fromLatin1(kBaseUrl) + endpoint + QStringLiteral("?prettyPrint=false")));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setHeader(QNetworkRequest::UserAgentHeader, userAgent);
    req.setRawHeader("Accept-Language", "fr-FR,fr;q=0.9,en;q=0.8");
    for (auto it = extraHeaders.constBegin(); it != extraHeaders.constEnd(); ++it)
        req.setRawHeader(it.key(), it.value());
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(timeoutMs);
    return m_net.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
}

double InnerTube::parseDurationText(const QString &text)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty())
        return 0;
    const QStringList parts = trimmed.split(':');
    if (parts.size() < 2 || parts.size() > 3)
        return 0;
    double total = 0;
    for (const QString &part : parts) {
        bool ok = false;
        const int n = part.toInt(&ok);
        if (!ok || n < 0)
            return 0;
        total = total * 60.0 + n;
    }
    return total;
}

QString InnerTube::extractPlaylistId(const QString &urlOrId)
{
    const QString s = urlOrId.trimmed();
    if (s.isEmpty())
        return {};
    if (s.contains(QLatin1String("://")) || s.contains(QLatin1String("list="))) {
        const QUrl url = s.contains(QLatin1String("://")) ? QUrl(s) : QUrl(QStringLiteral("https://www.youtube.com/playlist?") + s);
        const QString list = QUrlQuery(url).queryItemValue(QStringLiteral("list")).trimmed();
        if (!list.isEmpty())
            return list.startsWith(QLatin1String("VL")) ? list.mid(2) : list;
    }
    if (s.startsWith(QLatin1String("VL")) && s.size() > 4)
        return s.mid(2);
    return s;
}

void InnerTube::parseSearchJson(const QByteArray &data, int limit, QList<Track> *tracks,
                                QList<Matcher::Candidate> *raws)
{
    if (!tracks)
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(data);
    if (!doc.isObject())
        return;
    QList<QJsonObject> renderers;
    collectObjectsByKey(doc.object(), QLatin1String("videoRenderer"), &renderers);
    QSet<QString> seen;
    for (const QJsonObject &r : std::as_const(renderers)) {
        if (limit > 0 && tracks->size() >= limit)
            break;
        const QString id = r.value(QLatin1String("videoId")).toString().trimmed();
        if (id.size() != 11 || seen.contains(id))
            continue;
        const QString rawTitle = textOf(r.value(QLatin1String("title")));
        if (isIgnoredVideoTitle(rawTitle))
            continue;
        QString channel = textOf(r.value(QLatin1String("ownerText")));
        if (channel.isEmpty())
            channel = textOf(r.value(QLatin1String("longBylineText")));
        if (channel.isEmpty())
            channel = textOf(r.value(QLatin1String("shortBylineText")));
        double duration = parseDurationText(textOf(r.value(QLatin1String("lengthText"))));
        const auto split = Matcher::splitYoutubeTitle(rawTitle, channel);
        Track t;
        t.ytId = id;
        t.artist = split.first;
        t.title = split.second.isEmpty() ? rawTitle : split.second;
        t.duration = duration;
        t.thumbnail = thumbUrl(id);
        seen.insert(id);
        tracks->append(t);
        if (raws)
            raws->append({rawTitle, channel, duration});
    }
}

InnerTube::PlaylistPage InnerTube::parsePlaylistJson(const QByteArray &data)
{
    PlaylistPage page;
    const QJsonDocument doc = QJsonDocument::fromJson(data);
    if (!doc.isObject()) {
        page.error = QStringLiteral("réponse YouTube illisible");
        return page;
    }
    const QJsonObject root = doc.object();
    page.title = root.value(QLatin1String("metadata"))
                     .toObject()
                     .value(QLatin1String("playlistMetadataRenderer"))
                     .toObject()
                     .value(QLatin1String("title"))
                     .toString()
                     .trimmed();

    QList<QJsonObject> items;
    collectObjectsByKey(root, QLatin1String("playlistVideoRenderer"), &items);
    QSet<QString> seen;
    for (const QJsonObject &r : std::as_const(items)) {
        const QString id = r.value(QLatin1String("videoId")).toString().trimmed();
        if (id.size() != 11 || seen.contains(id))
            continue;
        const QString rawTitle = textOf(r.value(QLatin1String("title")));
        if (isIgnoredVideoTitle(rawTitle))
            continue;
        const QString channel = textOf(r.value(QLatin1String("shortBylineText")));
        double duration = r.value(QLatin1String("lengthSeconds")).toString().toDouble();
        if (duration <= 0)
            duration = parseDurationText(textOf(r.value(QLatin1String("lengthText"))));
        const auto split = Matcher::splitYoutubeTitle(rawTitle, channel);
        Track t;
        t.ytId = id;
        t.artist = split.first;
        t.title = split.second.isEmpty() ? rawTitle : split.second;
        t.duration = duration;
        t.thumbnail = thumbUrl(id);
        seen.insert(id);
        page.tracks.append(t);
    }
    page.continuation = bestContinuation(doc);
    return page;
}

InnerTube::AudioStream InnerTube::parsePlayerJson(const QByteArray &data, const QString &userAgent)
{
    AudioStream out;
    out.userAgent = userAgent;
    const QJsonDocument doc = QJsonDocument::fromJson(data);
    if (!doc.isObject()) {
        out.error = QStringLiteral("réponse YouTube illisible");
        return out;
    }
    const QJsonObject root = doc.object();
    const QJsonObject playability = root.value(QLatin1String("playabilityStatus")).toObject();
    const QString status = playability.value(QLatin1String("status")).toString();
    if (status != QLatin1String("OK")) {
        const QString reason = playability.value(QLatin1String("reason")).toString().trimmed();
        out.error = reason.isEmpty() ? QStringLiteral("vidéo indisponible (%1)").arg(status) : reason;
        return out;
    }

    const QJsonObject details = root.value(QLatin1String("videoDetails")).toObject();
    out.title = details.value(QLatin1String("title")).toString().trimmed();
    out.channel = details.value(QLatin1String("author")).toString().trimmed();
    out.duration = details.value(QLatin1String("lengthSeconds")).toString().toDouble();

    const QJsonObject streaming = root.value(QLatin1String("streamingData")).toObject();
    const QJsonArray adaptive = streaming.value(QLatin1String("adaptiveFormats")).toArray();
    auto isSafeHttps = [](const QString &u) {
        const QUrl parsed(u);
        return parsed.isValid() && parsed.scheme().compare(QLatin1String("https"), Qt::CaseInsensitive) == 0
               && !parsed.host().isEmpty();
    };
    double bestScore = -1;
    for (const QJsonValue &fv : adaptive) {
        const QJsonObject f = fv.toObject();
        const QString url = f.value(QLatin1String("url")).toString().trimmed();
        const QString mime = f.value(QLatin1String("mimeType")).toString().toLower();
        if (url.isEmpty() || !isSafeHttps(url) || !mime.startsWith(QLatin1String("audio/mp4")))
            continue;
        double br = f.value(QLatin1String("averageBitrate")).toDouble();
        if (br <= 0)
            br = f.value(QLatin1String("bitrate")).toDouble();
        // Privilégie AAC-LC (mp4a.40.2) sur HE-AAC (mp4a.40.5) à débit comparable.
        const double score = br + (mime.contains(QLatin1String("mp4a.40.2")) ? 20000.0 : 0.0);
        if (score > bestScore) {
            bestScore = score;
            out.url = url;
            out.codec = codecFromMime(mime);
            out.ext = QStringLiteral("m4a");
            out.bitrateKbps = br > 0 ? br / 1000.0 : 128.0;
            out.contentLength = f.value(QLatin1String("contentLength")).toString().toLongLong();
            out.isHls = false;
            if (out.duration <= 0) {
                const double ms = f.value(QLatin1String("approxDurationMs")).toString().toDouble();
                if (ms > 0)
                    out.duration = ms / 1000.0;
            }
        }
    }
    if (!out.url.isEmpty())
        return out;

    // Repli 1 : format muxé video/mp4 (lisible nativement par AVFoundation).
    const QJsonArray muxed = streaming.value(QLatin1String("formats")).toArray();
    for (const QJsonValue &fv : muxed) {
        const QString url = fv.toObject().value(QLatin1String("url")).toString().trimmed();
        const QString mime = fv.toObject().value(QLatin1String("mimeType")).toString().toLower();
        if (url.isEmpty() || !isSafeHttps(url) || !mime.startsWith(QLatin1String("video/mp4")))
            continue;
        double br = fv.toObject().value(QLatin1String("bitrate")).toDouble();
        if (br > bestScore) {
            bestScore = br;
            out.url = url;
            out.codec = QStringLiteral("aac");
            out.ext = QStringLiteral("mp4");
            out.bitrateKbps = br > 0 ? br / 1000.0 : 128.0;
            out.contentLength = fv.toObject().value(QLatin1String("contentLength")).toString().toLongLong();
            out.isHls = false;
        }
    }
    if (!out.url.isEmpty())
        return out;

    // Repli 2 : manifeste HLS (streaming uniquement sur iOS).
    const QString hls = streaming.value(QLatin1String("hlsManifestUrl")).toString().trimmed();
    if (!hls.isEmpty() && isSafeHttps(hls)) {
        out.url = hls;
        out.codec = QStringLiteral("aac");
        out.ext = QStringLiteral("m3u8");
        out.bitrateKbps = 128.0;
        out.isHls = true;
        return out;
    }

    out.error = QStringLiteral("aucun flux audio MP4 compatible iOS");
    return out;
}

void InnerTube::search(const QString &query, int limit, SearchCb cb)
{
    const QJsonObject body{
        {QStringLiteral("context"), webContext()},
        {QStringLiteral("query"), query},
    };
    QNetworkReply *reply = postJson(QStringLiteral("search"), body, QString::fromLatin1(kWebUa));
    connect(reply, &QNetworkReply::finished, this, [reply, limit, cb] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            cb({}, {}, QStringLiteral("recherche YouTube impossible : %1").arg(reply->errorString()));
            return;
        }
        QList<Track> tracks;
        QList<Matcher::Candidate> raws;
        parseSearchJson(reply->readAll(), limit, &tracks, &raws);
        cb(tracks, raws, {});
    });
}

void InnerTube::playlist(const QString &urlOrId, PlaylistCb cb)
{
    const QString listId = extractPlaylistId(urlOrId);
    if (listId.isEmpty()) {
        cb({}, {}, QStringLiteral("identifiant de playlist YouTube invalide"));
        return;
    }
    auto acc = std::make_shared<PlaylistPage>();
    fetchPlaylistPage(listId, {}, 0, acc, std::move(cb));
}

void InnerTube::fetchPlaylistPage(const QString &listId, const QString &continuation, int pageNum,
                                  std::shared_ptr<PlaylistPage> acc, PlaylistCb cb)
{
    QJsonObject body{{QStringLiteral("context"), webContext()}};
    if (continuation.isEmpty())
        body.insert(QStringLiteral("browseId"), QStringLiteral("VL") + listId);
    else
        body.insert(QStringLiteral("continuation"), continuation);

    QNetworkReply *reply = postJson(QStringLiteral("browse"), body, QString::fromLatin1(kWebUa), 30000);
    connect(reply, &QNetworkReply::finished, this, [this, reply, listId, pageNum, acc, cb] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            if (!acc->tracks.isEmpty()) {
                cb(acc->title.isEmpty() ? QStringLiteral("Playlist YouTube") : acc->title, acc->tracks, {});
            } else {
                cb({}, {}, QStringLiteral("import de playlist YouTube impossible : %1").arg(reply->errorString()));
            }
            return;
        }
        const PlaylistPage p = parsePlaylistJson(reply->readAll());
        if (acc->title.isEmpty() && !p.title.isEmpty())
            acc->title = p.title;
        QSet<QString> existing;
        for (const Track &t : std::as_const(acc->tracks))
            existing.insert(t.ytId);
        for (const Track &t : p.tracks) {
            if (!existing.contains(t.ytId)) {
                existing.insert(t.ytId);
                acc->tracks.append(t);
            }
        }
        if (!p.continuation.isEmpty() && !p.tracks.isEmpty() && pageNum + 1 < kMaxPlaylistPages) {
            fetchPlaylistPage(listId, p.continuation, pageNum + 1, acc, cb);
            return;
        }
        cb(acc->title.isEmpty() ? QStringLiteral("Playlist YouTube") : acc->title, acc->tracks,
           acc->tracks.isEmpty() ? p.error : QString());
    });
}

void InnerTube::resolveAudio(const QString &ytId, StreamCb cb, bool verify, int startClientIdx)
{
    if (ytId.isEmpty()) {
        AudioStream err;
        err.error = QStringLiteral("identifiant YouTube manquant");
        cb(err);
        return;
    }
    tryPlayerClient(ytId, startClientIdx, {}, verify, std::move(cb));
}

InnerTube::CancelFn InnerTube::downloadRangeFile(const QUrl &url, const QString &userAgent, qint64 contentLength,
                                                 const QString &partPath, std::function<void(double)> progress,
                                                 std::function<void(bool ok, int httpStatus, const QString &error)> done)
{
    constexpr qint64 kChunkBytes = 1024 * 1024;
    constexpr qint64 kChunkThresholdBytes = 512 * 1024;
    constexpr int kMaxChunkWorkers = 4;
    constexpr int kChunkTimeoutMs = 30000;
    constexpr int kSingleTimeoutMs = 180000;

    QFile::remove(partPath);
    auto file = std::make_shared<QFile>(partPath);
    if (!file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QTimer::singleShot(0, this, [done] {
            done(false, 0, QStringLiteral("impossible d'écrire le fichier audio"));
        });
        return {};
    }

    struct RangeState {
        bool cancelled = false;
        bool finished = false;
        std::shared_ptr<QFile> file;
        QString partPath;
        qint64 totalBytes = 0;
        QList<QPair<qint64, qint64>> chunks;
        QVector<qint64> received;
        int nextIdx = 0;
        int remaining = 0;
        int inFlight = 0;
        QList<QPointer<QNetworkReply>> activeReplies;
        std::function<void(int, int)> startChunk;
    };

    auto st = std::make_shared<RangeState>();
    st->file = file;
    st->partPath = partPath;
    st->totalBytes = contentLength;

    auto abortAll = [st] {
        const auto replies = st->activeReplies;
        st->activeReplies.clear();
        for (const QPointer<QNetworkReply> &r : replies) {
            if (r)
                r->abort();
        }
    };

    auto finishOnce = [st, abortAll, done](bool ok, int httpStatus, const QString &err) {
        if (st->finished)
            return;
        st->finished = true;
        st->startChunk = nullptr;
        if (!ok)
            abortAll();
        if (st->file && st->file->isOpen()) {
            st->file->flush();
            st->file->close();
        }
        if (!ok)
            QFile::remove(st->partPath);
        done(ok, httpStatus, err);
    };

    auto cancelFn = [st, abortAll, finishOnce] {
        if (st->finished || st->cancelled)
            return;
        st->cancelled = true;
        abortAll();
        if (st->inFlight == 0)
            finishOnce(false, 0, QStringLiteral("téléchargement interrompu"));
    };

    // Cas A : taille inconnue ou petit fichier (<= 512 Ko) -> GET unique (borné si taille connue).
    if (contentLength <= kChunkThresholdBytes) {
        QNetworkRequest req(url);
        if (!userAgent.isEmpty())
            req.setHeader(QNetworkRequest::UserAgentHeader, userAgent);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setTransferTimeout(kSingleTimeoutMs);
        if (contentLength > 0)
            req.setRawHeader("Range", QByteArray("bytes=0-") + QByteArray::number(contentLength - 1));

        QNetworkReply *reply = m_net.get(req);
        st->activeReplies.append(reply);
        st->inFlight = 1;

        connect(reply, &QNetworkReply::readyRead, this, [reply, st] {
            if (!st->cancelled && !st->finished && st->file && st->file->isOpen())
                st->file->write(reply->readAll());
        });
        connect(reply, &QNetworkReply::downloadProgress, this, [st, progress](qint64 received, qint64 total) {
            if (st->cancelled || st->finished || !progress)
                return;
            const qint64 denom = total > 0 ? total : st->totalBytes;
            if (denom > 0)
                progress(qBound(0.0, double(received) * 100.0 / double(denom), 100.0));
        });
        connect(reply, &QNetworkReply::finished, this, [st, reply, finishOnce] {
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const auto netErr = reply->error();
            const QString errStr = reply->errorString();
            const QByteArray tail = (netErr == QNetworkReply::NoError && reply->isOpen()) ? reply->readAll() : QByteArray();
            reply->deleteLater();
            st->activeReplies.removeAll(reply);
            st->inFlight = qMax(0, st->inFlight - 1);
            if (st->finished)
                return;
            if (st->cancelled) {
                finishOnce(false, 0, QStringLiteral("téléchargement interrompu"));
                return;
            }
            if (st->file && st->file->isOpen()) {
                if (!tail.isEmpty())
                    st->file->write(tail);
                st->file->flush();
                st->file->close();
            }
            const qint64 fileSize = QFileInfo(st->partPath).size();
            const bool statusOk = (status == 200 || status == 206);
            const bool sizeOk = fileSize >= 4096 && (st->totalBytes <= 0 || fileSize == st->totalBytes);
            if (netErr != QNetworkReply::NoError || !statusOk || !sizeOk) {
                const QString msg = netErr != QNetworkReply::NoError
                                        ? (status >= 400 ? QStringLiteral("HTTP %1").arg(status) : errStr)
                                        : (statusOk ? QStringLiteral("fichier téléchargé incomplet")
                                                    : QStringLiteral("HTTP %1").arg(status));
                finishOnce(false, status, msg);
                return;
            }
            finishOnce(true, status, {});
        });
        return cancelFn;
    }

    // Cas B : fichier > 512 Ko -> téléchargement parallèle par blocs Range <= 1 Mo.
    if (!file->resize(contentLength)) {
        file->close();
        QFile::remove(partPath);
        QTimer::singleShot(0, this, [done] {
            done(false, 0, QStringLiteral("espace disque insuffisant"));
        });
        return {};
    }

    for (qint64 start = 0; start < contentLength; start += kChunkBytes) {
        const qint64 end = qMin(start + kChunkBytes - 1, contentLength - 1);
        st->chunks.append(qMakePair(start, end));
    }
    st->received.fill(0, st->chunks.size());
    st->remaining = st->chunks.size();

    auto emitProgress = [st, progress] {
        if (st->cancelled || st->finished || !progress || st->totalBytes <= 0)
            return;
        qint64 sum = 0;
        for (qint64 r : std::as_const(st->received))
            sum += r;
        progress(qBound(0.0, double(sum) * 100.0 / double(st->totalBytes), 100.0));
    };

    st->startChunk = [this, st, url, userAgent, abortAll, finishOnce, emitProgress, progress, done](int idx, int attempt) {
        if (st->cancelled || st->finished)
            return;
        const auto [start, end] = st->chunks[idx];
        const qint64 expectedLen = end - start + 1;

        QNetworkRequest req(url);
        if (!userAgent.isEmpty())
            req.setHeader(QNetworkRequest::UserAgentHeader, userAgent);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setTransferTimeout(kChunkTimeoutMs);
        req.setRawHeader("Range", QByteArray("bytes=") + QByteArray::number(start) + "-" + QByteArray::number(end));

        QNetworkReply *reply = m_net.get(req);
        st->activeReplies.append(reply);
        ++st->inFlight;

        connect(reply, &QNetworkReply::downloadProgress, this, [st, idx, expectedLen, emitProgress](qint64 rec, qint64) {
            if (st->cancelled || st->finished)
                return;
            st->received[idx] = qBound(qint64(0), rec, expectedLen);
            emitProgress();
        });
        connect(reply, &QNetworkReply::finished, this,
                [st, idx, attempt, start, expectedLen, reply, abortAll, finishOnce, emitProgress, progress, done] {
                    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                    const auto netErr = reply->error();
                    const QString errStr = reply->errorString();
                    const QByteArray payload = (netErr == QNetworkReply::NoError && reply->isOpen()) ? reply->readAll() : QByteArray();
                    reply->deleteLater();
                    st->activeReplies.removeAll(reply);
                    st->inFlight = qMax(0, st->inFlight - 1);

                    if (st->finished)
                        return;
                    if (st->cancelled) {
                        finishOnce(false, 0, QStringLiteral("téléchargement interrompu"));
                        return;
                    }

                    // Serveur ayant ignoré Range et renvoyé tout le fichier en 200.
                    if (netErr == QNetworkReply::NoError && status == 200 && payload.size() == st->totalBytes) {
                        if (!st->file || !st->file->isOpen() || !st->file->seek(0)
                            || st->file->write(payload) != st->totalBytes) {
                            finishOnce(false, status, QStringLiteral("erreur d'écriture disque"));
                            return;
                        }
                        st->finished = true;
                        st->startChunk = nullptr;
                        abortAll();
                        st->file->flush();
                        st->file->close();
                        const qint64 finalSize = QFileInfo(st->partPath).size();
                        const bool ok = (finalSize == st->totalBytes && st->totalBytes >= 4096);
                        if (ok && progress)
                            progress(100.0);
                        if (!ok)
                            QFile::remove(st->partPath);
                        done(ok, status, ok ? QString() : QStringLiteral("fichier téléchargé incomplet"));
                        return;
                    }

                    if (netErr == QNetworkReply::NoError && (status == 206 || status == 200)
                        && payload.size() == expectedLen) {
                        st->received[idx] = expectedLen;
                        emitProgress();
                        if (!st->file || !st->file->isOpen() || !st->file->seek(start)
                            || st->file->write(payload) != expectedLen) {
                            finishOnce(false, status, QStringLiteral("erreur d'écriture disque"));
                            return;
                        }
                        --st->remaining;
                        if (st->remaining == 0) {
                            st->file->flush();
                            st->file->close();
                            const qint64 finalSize = QFileInfo(st->partPath).size();
                            const bool ok = (finalSize == st->totalBytes && st->totalBytes >= 4096);
                            finishOnce(ok, status, ok ? QString() : QStringLiteral("fichier téléchargé incomplet"));
                            return;
                        }
                        if (st->nextIdx < st->chunks.size() && st->startChunk) {
                            st->startChunk(st->nextIdx++, 0);
                        }
                        return;
                    }

                    if (status == 403 || status == 404 || status == 410) {
                        finishOnce(false, status, QStringLiteral("HTTP %1").arg(status));
                        return;
                    }
                    if (attempt < 1 && st->startChunk) {
                        st->received[idx] = 0;
                        emitProgress();
                        st->startChunk(idx, attempt + 1);
                        return;
                    }
                    finishOnce(false, status, errStr.isEmpty() ? QStringLiteral("bloc incomplet") : errStr);
                });
    };

    const int initialWorkers = qMin(kMaxChunkWorkers, int(st->chunks.size()));
    for (int i = 0; i < initialWorkers; ++i)
        st->startChunk(st->nextIdx++, 0);

    return cancelFn;
}

void InnerTube::ensureVisitorData(const ClientProfile &profile, std::function<void(QString)> cb)
{
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    const auto it = m_visitorCache.constFind(profile.name);
    if (it != m_visitorCache.cend() && !it->first.isEmpty() && now - it->second < kVisitorTtlSecs) {
        cb(it->first);
        return;
    }
    if (m_visitorWaiters.contains(profile.name)) {
        m_visitorWaiters[profile.name].append(std::move(cb));
        return;
    }
    m_visitorWaiters.insert(profile.name, {std::move(cb)});
    const QJsonObject body{
        {QStringLiteral("context"), QJsonObject{
            {QStringLiteral("client"), QJsonObject{
                {QStringLiteral("clientName"), profile.name},
                {QStringLiteral("clientVersion"), QString::fromLatin1(profile.clientVersion)},
            }},
        }},
    };
    QNetworkReply *reply = postJson(QStringLiteral("visitor_id"), body, profile.userAgent, 6000);
    connect(reply, &QNetworkReply::finished, this, [this, reply, clientName = profile.name] {
        reply->deleteLater();
        QString vd;
        if (reply->error() == QNetworkReply::NoError) {
            const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            vd = doc.object()
                     .value(QLatin1String("responseContext"))
                     .toObject()
                     .value(QLatin1String("visitorData"))
                     .toString()
                     .trimmed();
            if (!vd.isEmpty())
                m_visitorCache.insert(clientName, qMakePair(vd, QDateTime::currentSecsSinceEpoch()));
        }
        const auto waiters = m_visitorWaiters.take(clientName);
        for (const auto &w : waiters)
            w(vd);
    });
}

void InnerTube::verifyStream(const AudioStream &stream, std::function<void(bool ok)> cb)
{
    QNetworkRequest req(QUrl(stream.url));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(6000);
    if (!stream.userAgent.isEmpty())
        req.setHeader(QNetworkRequest::UserAgentHeader, stream.userAgent);
    // Vérifie la fin du flux si la taille est connue : détecte le blocage GVS 403 après 1 Mo.
    const QByteArray range = stream.contentLength > 4096
                                 ? QByteArray("bytes=") + QByteArray::number(stream.contentLength - 1024) + "-"
                                       + QByteArray::number(stream.contentLength - 1)
                                 : QByteArray("bytes=0-1023");
    req.setRawHeader("Range", range);

    QNetworkReply *reply = m_net.get(req);
    auto done = std::make_shared<bool>(false);
    auto finish = [reply, done, cb](bool ok) {
        if (*done)
            return;
        *done = true;
        reply->abort();
        reply->deleteLater();
        cb(ok);
    };
    auto checkCode = [reply, finish] {
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (code == 0 || (code >= 300 && code < 400))
            return;
        finish(code == 200 || code == 206);
    };
    connect(reply, &QNetworkReply::metaDataChanged, this, checkCode);
    connect(reply, &QNetworkReply::readyRead, this, checkCode);
    connect(reply, &QNetworkReply::finished, this, [reply, finish] {
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        finish(code == 200 || code == 206);
    });
}

void InnerTube::tryPlayerClient(const QString &ytId, int clientIdx, const QString &lastError, bool verify, StreamCb cb)
{
    static const QList<ClientProfile> kClients = {
        {QStringLiteral("IOS_PRODUCER"), QString::fromLatin1(kIosProducerUa),
         "Apple", "iPhone16,2", "iPhone", "18.3.2.22D82", "0.147.945", "92", 0},
        {QStringLiteral("VISIONOS"), QString::fromLatin1(kVisionOsUa),
         "Apple", "RealityDevice17,1", "visionOS", "26.5.23O471", "1.02", "101", 0},
    };
    if (clientIdx >= kClients.size()) {
        AudioStream err;
        err.error = lastError.isEmpty() ? QStringLiteral("aucun flux audio disponible") : lastError;
        cb(err);
        return;
    }
    const ClientProfile &profile = kClients[clientIdx];
    ensureVisitorData(profile, [this, ytId, clientIdx, profile, verify, cb](QString visitorData) {
        const QJsonObject body{
            {QStringLiteral("context"), profile.clientContext(visitorData)},
            {QStringLiteral("videoId"), ytId},
            {QStringLiteral("contentCheckOk"), true},
            {QStringLiteral("racyCheckOk"), true},
        };
        QHash<QByteArray, QByteArray> extraHeaders;
        if (profile.clientIdHeader)
            extraHeaders.insert("X-YouTube-Client-Name", profile.clientIdHeader);
        if (profile.clientVersion)
            extraHeaders.insert("X-YouTube-Client-Version", profile.clientVersion);
        if (!visitorData.isEmpty())
            extraHeaders.insert("X-Goog-Visitor-Id", visitorData.toUtf8());

        QNetworkReply *reply = postJson(QStringLiteral("player"), body, profile.userAgent, 20000, extraHeaders);
        connect(reply, &QNetworkReply::finished, this, [this, reply, ytId, clientIdx, profile, verify, cb] {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                tryPlayerClient(ytId, clientIdx + 1, reply->errorString(), verify, cb);
                return;
            }
            const AudioStream parsed = parsePlayerJson(reply->readAll(), profile.userAgent);
            if (parsed.url.isEmpty()) {
                tryPlayerClient(ytId, clientIdx + 1, parsed.error, verify, cb);
                return;
            }
            if (!verify || parsed.isHls) {
                cb(parsed);
                return;
            }
            verifyStream(parsed, [this, ytId, clientIdx, parsed, verify, cb](bool ok) {
                if (ok)
                    cb(parsed);
                else
                    tryPlayerClient(ytId, clientIdx + 1, QStringLiteral("flux audio refusé (403)"), verify, cb);
            });
        });
    });
}
