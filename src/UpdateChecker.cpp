#include "UpdateChecker.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkReply>
#include <QRegularExpression>
#include <memory>

#ifdef Q_OS_ANDROID
#include "AndroidBridge.h"
#endif

#ifndef ORPHEUS_VERSION
#define ORPHEUS_VERSION "0.0.0"
#endif
#ifndef ORPHEUS_REPO
#define ORPHEUS_REPO "killex8569/Orpheus"
#endif
#ifndef ORPHEUS_GIT_SHA
#define ORPHEUS_GIT_SHA ""
#endif
#ifndef ORPHEUS_BUILD_TIME
#define ORPHEUS_BUILD_TIME 0LL
#endif
#ifndef ORPHEUS_SOURCE_DIR
#define ORPHEUS_SOURCE_DIR ""
#endif

namespace {

bool isSafeGitHubUrl(const QString &url)
{
    return url.startsWith(QLatin1String("https://github.com/"));
}

QNetworkRequest makeGitHubRequest(const QUrl &url, int timeoutMs = 15000)
{
    QNetworkRequest req(url);
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setHeader(QNetworkRequest::UserAgentHeader, QByteArray("Orpheus/") + ORPHEUS_VERSION);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(timeoutMs);
    return req;
}

#ifdef Q_OS_ANDROID
bool isValidApkFile(const QString &path)
{
    QFile f(path);
    if (!f.exists() || f.size() < 1000000 || !f.open(QIODevice::ReadOnly))
        return false;
    const QByteArray magic = f.read(4);
    return magic == QByteArray("\x50\x4b\x03\x04", 4);
}

QString formatMo(qint64 bytes)
{
    return QString::number(double(bytes) / (1024.0 * 1024.0), 'f', 1) + QStringLiteral(" Mo");
}
#endif

}  // namespace

UpdateChecker::UpdateChecker(QObject *parent) : QObject(parent)
{
#if defined(Q_OS_ANDROID) || defined(Q_OS_IOS)
    m_channel = QStringLiteral("master");
#else
    m_channel = QStringLiteral("stable");
#endif
}

QString UpdateChecker::currentVersion()
{
    return QStringLiteral(ORPHEUS_VERSION);
}

QString UpdateChecker::currentCommit()
{
    return QStringLiteral(ORPHEUS_GIT_SHA);
}

qint64 UpdateChecker::currentBuildTime()
{
    return static_cast<qint64>(ORPHEUS_BUILD_TIME);
}

int UpdateChecker::compareVersions(const QString &a, const QString &b)
{
    // « v1.2.3-beta » → [1, 2, 3] ; les parties absentes valent 0.
    auto parts = [](const QString &v) {
        static const QRegularExpression re(QStringLiteral("^[vV]?(\\d+(?:\\.\\d+)*)"));
        QList<int> out;
        const auto m = re.match(v.trimmed());
        if (m.hasMatch())
            for (const QString &p : m.captured(1).split('.'))
                out << p.toInt();
        return out;
    };
    const QList<int> pa = parts(a), pb = parts(b);
    for (qsizetype i = 0; i < qMax(pa.size(), pb.size()); ++i) {
        const int x = pa.value(i, 0), y = pb.value(i, 0);
        if (x != y)
            return x < y ? -1 : 1;
    }
    return 0;
}

bool UpdateChecker::isRemoteNewer(const QString &remoteVersion, const QString &remoteCommit, qint64 remoteBuildTime,
                                  const QString &curVersion, const QString &curCommit, qint64 curBuildTime)
{
    const int cmp = compareVersions(remoteVersion, curVersion);
    if (cmp != 0)
        return cmp > 0;
    if (!remoteCommit.isEmpty() && !curCommit.isEmpty() && remoteCommit.compare(curCommit, Qt::CaseInsensitive) == 0)
        return false;
    if (!remoteCommit.isEmpty() && remoteBuildTime > 0 && curBuildTime > 0)
        return remoteBuildTime > curBuildTime;
    if (!remoteCommit.isEmpty() && curCommit.isEmpty())
        return true;
    return false;
}

UpdateChecker::ManifestInfo UpdateChecker::parseManifestJson(const QByteArray &data)
{
    ManifestInfo info;
    const QJsonDocument doc = QJsonDocument::fromJson(data);
    if (!doc.isObject())
        return info;
    const QJsonObject o = doc.object();
    const QString ver = o.value(QLatin1String("version")).toString().trimmed().left(40);
    QString apkUrl = o.value(QLatin1String("apkUrl")).toString().trimmed();
    if (apkUrl.isEmpty())
        apkUrl = o.value(QLatin1String("ipaUrl")).toString().trimmed();
    if (ver.isEmpty() || !isSafeGitHubUrl(apkUrl))
        return info;

    info.version = ver;
    info.commit = o.value(QLatin1String("commit")).toString().trimmed().left(16);
    info.buildTime = static_cast<qint64>(o.value(QLatin1String("buildTime")).toDouble());
    info.apkUrl = apkUrl;
    const QString relUrl = o.value(QLatin1String("releaseUrl")).toString().trimmed();
    info.releaseUrl = isSafeGitHubUrl(relUrl)
                          ? relUrl
                          : QStringLiteral("https://github.com/%1/releases").arg(ORPHEUS_REPO);
    info.notes = o.value(QLatin1String("notes")).toString().left(20000);
    info.publishedAt = QDateTime::fromString(o.value(QLatin1String("publishedAt")).toString(), Qt::ISODate);
    info.valid = true;
    return info;
}

QString UpdateChecker::publishedText() const
{
    return m_published.isValid() ? QLocale().toString(m_published.toLocalTime().date(), QLocale::LongFormat) : QString();
}

QString UpdateChecker::lastCheckText() const
{
    return m_lastCheck.isValid() ? m_lastCheck.toLocalTime().toString(QStringLiteral("HH:mm")) : QString();
}

QString UpdateChecker::updateCommand() const
{
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS) || defined(Q_OS_ANDROID) || defined(Q_OS_IOS) || defined(ORPHEUS_PACKAGE)
    // Installé par un installeur ou un paquet : la mise à jour passe par celui de la release.
    return {};
#endif
    const QString src = QStringLiteral(ORPHEUS_SOURCE_DIR);
    if (!src.isEmpty() && QDir(src + "/.git").exists())
        return QStringLiteral("cd \"%1\" && git pull && ./install.sh").arg(src);
    return QStringLiteral("git clone https://github.com/%1.git && cd %2 && ./install.sh")
        .arg(QStringLiteral(ORPHEUS_REPO), QStringLiteral(ORPHEUS_REPO).section('/', 1));
}

void UpdateChecker::setChannel(const QString &channel)
{
    const QString normalized = (channel == QLatin1String("master") || channel == QLatin1String("stable"))
                                   ? channel
                                   : QStringLiteral("stable");
    if (m_channel == normalized)
        return;
    m_channel = normalized;
    emit channelChanged(m_channel);
    emit changed();
}

bool UpdateChecker::canSelfUpdate() const
{
#ifdef Q_OS_ANDROID
    return true;
#else
    return false;
#endif
}

void UpdateChecker::dismissBanner()
{
    if (!m_bannerDismissed) {
        m_bannerDismissed = true;
        emit changed();
    }
}

void UpdateChecker::check()
{
    if (m_status == QLatin1String("checking"))
        return;
    m_status = QStringLiteral("checking");
    m_error.clear();
    emit changed();

    if (m_channel == QLatin1String("master"))
        checkMasterManifest();
    else
        checkStableRelease();
}

void UpdateChecker::checkMasterManifest()
{
#ifdef Q_OS_IOS
    const QUrl url(QStringLiteral("https://github.com/%1/releases/download/latest-master/update-ios.json").arg(ORPHEUS_REPO));
#else
    const QUrl url(QStringLiteral("https://github.com/%1/releases/download/latest-master/update-android.json").arg(ORPHEUS_REPO));
#endif
    QNetworkReply *reply = m_net.get(makeGitHubRequest(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (http == 404) {
            checkStableRelease();
            return;
        }
        m_lastCheck = QDateTime::currentDateTimeUtc();
        const ManifestInfo info = parseManifestJson(reply->readAll());
        if (reply->error() != QNetworkReply::NoError || !info.valid) {
            m_status = QStringLiteral("error");
            m_error = QStringLiteral("Impossible de vérifier la mise à jour (connexion Internet ?).");
        } else {
            m_latest = info.version;
            m_latestCommit = info.commit;
            m_apkUrl = info.apkUrl;
#ifdef Q_OS_IOS
            m_url = info.apkUrl.isEmpty() ? info.releaseUrl : info.apkUrl;
#else
            m_url = info.releaseUrl;
#endif
            m_notes = info.notes;
            m_published = info.publishedAt;
            const bool newer = isRemoteNewer(info.version, info.commit, info.buildTime,
                                             currentVersion(), currentCommit(), currentBuildTime());
            m_status = newer ? QStringLiteral("available") : QStringLiteral("uptodate");
            if (newer) {
                m_bannerDismissed = false;
                emit updateFound(m_latest);
            }
        }
        emit changed();
    });
}

void UpdateChecker::checkStableRelease()
{
    const QUrl url(QStringLiteral("https://api.github.com/repos/%1/releases/latest").arg(ORPHEUS_REPO));
    QNetworkReply *reply = m_net.get(makeGitHubRequest(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        m_lastCheck = QDateTime::currentDateTimeUtc();
        const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QJsonObject o = QJsonDocument::fromJson(reply->readAll()).object();
        if (http == 404) {
            m_status = QStringLiteral("error");
            m_error = QStringLiteral("Aucune release publiée sur GitHub pour le moment.");
        } else if (http == 403 || http == 429) {
            m_status = QStringLiteral("error");
            m_error = QStringLiteral("GitHub limite le nombre de vérifications : réessayez dans une heure.");
        } else if (reply->error() != QNetworkReply::NoError || o.value("tag_name").toString().isEmpty()) {
            m_status = QStringLiteral("error");
            m_error = QStringLiteral("Impossible de joindre GitHub (connexion Internet ?).");
        } else {
            m_latest = o.value("tag_name").toString().left(40);
            m_latestCommit.clear();
            m_url = o.value("html_url").toString();
            if (!isSafeGitHubUrl(m_url))
                m_url = QStringLiteral("https://github.com/%1/releases").arg(ORPHEUS_REPO);
            m_apkUrl.clear();
            for (const QJsonValue &av : o.value(QLatin1String("assets")).toArray()) {
                const QJsonObject asset = av.toObject();
                const QString name = asset.value(QLatin1String("name")).toString();
                const QString dl = asset.value(QLatin1String("browser_download_url")).toString();
                if (name.endsWith(QLatin1String(".apk"), Qt::CaseInsensitive) && isSafeGitHubUrl(dl)) {
                    m_apkUrl = dl;
                    break;
                }
            }
            m_notes = o.value("body").toString().left(20000);
            m_published = QDateTime::fromString(o.value("published_at").toString(), Qt::ISODate);
            const bool newer = compareVersions(m_latest, currentVersion()) > 0;
            m_status = newer ? QStringLiteral("available") : QStringLiteral("uptodate");
            if (newer) {
                m_bannerDismissed = false;
                emit updateFound(m_latest);
            }
        }
        emit changed();
    });
}

void UpdateChecker::downloadAndInstall()
{
#ifndef Q_OS_ANDROID
    m_downloadStatus = QStringLiteral("Téléchargement direct disponible uniquement sous Android.");
    emit changed();
    return;
#else
    if (m_downloading)
        return;
    if (!isSafeGitHubUrl(m_apkUrl)) {
        m_downloadStatus = QStringLiteral("Lien APK invalide ou manquant.");
        emit changed();
        return;
    }

    const QString cacheDir = AndroidBridge::updatesCacheDir();
    if (cacheDir.isEmpty()) {
        m_downloadStatus = QStringLiteral("Dossier cache indisponible.");
        emit changed();
        return;
    }
    const QString partPath = cacheDir + QStringLiteral("/orpheus-update.apk.part");
    const QString finalPath = cacheDir + QStringLiteral("/orpheus-update.apk");
    QFile::remove(partPath);
    auto out = std::make_shared<QFile>(partPath);
    if (!out->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        m_downloadStatus = QStringLiteral("Impossible d'écrire le fichier de mise à jour.");
        emit changed();
        return;
    }

    m_downloading = true;
    m_cancelRequested = false;
    m_downloadProgress = 0.0;
    m_downloadStatus = QStringLiteral("Téléchargement…");
    emit changed();

    QNetworkReply *reply = m_net.get(makeGitHubRequest(QUrl(m_apkUrl), 120000));
    m_dlReply = reply;

    connect(reply, &QNetworkReply::readyRead, this, [reply, out] {
        if (out->isOpen())
            out->write(reply->readAll());
    });
    connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64 total) {
        if (!m_downloading)
            return;
        if (total > 0) {
            m_downloadProgress = qBound(0.0, double(received) / double(total), 1.0);
            m_downloadStatus = QStringLiteral("Téléchargement… %1 / %2").arg(formatMo(received), formatMo(total));
        } else {
            m_downloadStatus = QStringLiteral("Téléchargement… %1").arg(formatMo(received));
        }
        emit changed();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, out, partPath, finalPath] {
        if (out->isOpen()) {
            out->write(reply->readAll());
            out->flush();
            out->close();
        }
        reply->deleteLater();
        m_dlReply = nullptr;
        m_downloading = false;

        if (m_cancelRequested) {
            m_cancelRequested = false;
            QFile::remove(partPath);
            m_downloadProgress = 0.0;
            m_downloadStatus.clear();
            emit changed();
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            QFile::remove(partPath);
            m_downloadProgress = 0.0;
            m_downloadStatus = QStringLiteral("Échec du téléchargement : %1").arg(reply->errorString());
            emit changed();
            return;
        }
        if (!isValidApkFile(partPath)) {
            QFile::remove(partPath);
            m_downloadProgress = 0.0;
            m_downloadStatus = QStringLiteral("APK téléchargé invalide ou incomplet.");
            emit changed();
            return;
        }
        QFile::remove(finalPath);
        if (!QFile::rename(partPath, finalPath)) {
            QFile::remove(partPath);
            m_downloadProgress = 0.0;
            m_downloadStatus = QStringLiteral("Impossible de préparer le fichier APK.");
            emit changed();
            return;
        }
        m_downloadProgress = 1.0;
        launchInstall(finalPath);
    });
#endif
}

void UpdateChecker::cancelDownload()
{
    if (!m_downloading)
        return;
    m_cancelRequested = true;
    if (m_dlReply)
        m_dlReply->abort();
}

void UpdateChecker::launchInstall(const QString &apkPath)
{
#ifdef Q_OS_ANDROID
    emit aboutToInstall();
    const QString res = AndroidBridge::installApk(apkPath);
    if (res == QLatin1String("ok")) {
        m_pendingApkPath.clear();
        m_downloadStatus = QStringLiteral("Ouverture de l'installeur…");
    } else if (res.startsWith(QLatin1String("permission:"))) {
        m_pendingApkPath = apkPath;
        m_downloadStatus = res.mid(11);
    } else {
        m_pendingApkPath.clear();
        m_downloadStatus = res.startsWith(QLatin1String("error:")) ? res.mid(6) : res;
    }
    emit changed();
#else
    Q_UNUSED(apkPath);
#endif
}

void UpdateChecker::retryPendingInstall()
{
#ifdef Q_OS_ANDROID
    if (!m_pendingApkPath.isEmpty() && QFileInfo::exists(m_pendingApkPath) && AndroidBridge::canInstallPackages()) {
        const QString path = m_pendingApkPath;
        m_pendingApkPath.clear();
        launchInstall(path);
    }
#endif
}
