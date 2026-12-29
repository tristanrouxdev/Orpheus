#pragma once

#include <QDateTime>
#include <QFile>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>

class QNetworkReply;

// Vérifie s'il existe une version plus récente d'Orpheus parmi les releases GitHub
// (release glissante « latest-master » ou releases stables « v* ») et gère le
// téléchargement + l'ouverture de l'installeur système sous Android.
class UpdateChecker : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString currentVersion READ currentVersion CONSTANT)
    Q_PROPERTY(QString currentCommit READ currentCommit CONSTANT)
    Q_PROPERTY(QString latestVersion READ latestVersion NOTIFY changed)
    Q_PROPERTY(QString latestCommit READ latestCommit NOTIFY changed)
    // "" (jamais vérifié) | checking | uptodate | available | error
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(bool updateAvailable READ updateAvailable NOTIFY changed)
    Q_PROPERTY(QString releaseUrl READ releaseUrl NOTIFY changed)
    Q_PROPERTY(QString releaseNotes READ releaseNotes NOTIFY changed)
    Q_PROPERTY(QString publishedText READ publishedText NOTIFY changed)
    Q_PROPERTY(QString lastCheckText READ lastCheckText NOTIFY changed)
    Q_PROPERTY(QString updateCommand READ updateCommand CONSTANT)
    // "master" (builds continus) | "stable" (releases taguées v*)
    Q_PROPERTY(QString channel READ channel WRITE setChannel NOTIFY changed)
    Q_PROPERTY(bool canSelfUpdate READ canSelfUpdate CONSTANT)
    Q_PROPERTY(bool downloading READ downloading NOTIFY changed)
    Q_PROPERTY(double downloadProgress READ downloadProgress NOTIFY changed)
    Q_PROPERTY(QString downloadStatus READ downloadStatus NOTIFY changed)
    Q_PROPERTY(bool bannerDismissed READ bannerDismissed NOTIFY changed)

public:
    struct ManifestInfo {
        QString version;
        QString commit;
        qint64 buildTime = 0;
        QString apkUrl;
        QString releaseUrl;
        QString notes;
        QDateTime publishedAt;
        bool valid = false;
    };

    explicit UpdateChecker(QObject *parent = nullptr);

    static QString currentVersion();
    static QString currentCommit();
    static qint64 currentBuildTime();
    // < 0 si a est plus ancienne que b, 0 si égales, > 0 si plus récente
    // (« v1.2.0 », « 1.10 », « 1.0.0-beta » acceptés ; le suffixe est ignoré).
    static int compareVersions(const QString &a, const QString &b);
    static bool isRemoteNewer(const QString &remoteVersion, const QString &remoteCommit, qint64 remoteBuildTime,
                              const QString &curVersion, const QString &curCommit, qint64 curBuildTime);
    static ManifestInfo parseManifestJson(const QByteArray &data);

    QString latestVersion() const { return m_latest; }
    QString latestCommit() const { return m_latestCommit; }
    QString status() const { return m_status; }
    QString error() const { return m_error; }
    bool updateAvailable() const { return m_status == QLatin1String("available"); }
    QString releaseUrl() const { return m_url; }
    QString releaseNotes() const { return m_notes; }
    QString publishedText() const;
    QString lastCheckText() const;
    // Commande à lancer pour mettre à jour (dossier des sources s'il existe encore).
    QString updateCommand() const;
    QString channel() const { return m_channel; }
    void setChannel(const QString &channel);
    bool canSelfUpdate() const;
    bool downloading() const { return m_downloading; }
    double downloadProgress() const { return m_downloadProgress; }
    QString downloadStatus() const { return m_downloadStatus; }
    bool bannerDismissed() const { return m_bannerDismissed; }

    Q_INVOKABLE void check();
    Q_INVOKABLE void downloadAndInstall();
    Q_INVOKABLE void cancelDownload();
    Q_INVOKABLE void dismissBanner();
    void retryPendingInstall();

signals:
    void changed();
    void channelChanged(const QString &channel);
    void updateFound(const QString &version);
    void aboutToInstall();

private:
    void checkStableRelease();
    void checkMasterManifest();
    void launchInstall(const QString &apkPath);

    QNetworkAccessManager m_net;
    QString m_latest, m_latestCommit, m_status, m_error, m_url, m_notes, m_apkUrl;
    QString m_channel;
    QDateTime m_published, m_lastCheck;
    bool m_downloading = false;
    bool m_cancelRequested = false;
    bool m_bannerDismissed = false;
    double m_downloadProgress = 0.0;
    QString m_downloadStatus;
    QString m_pendingApkPath;
    QPointer<QNetworkReply> m_dlReply;
};
