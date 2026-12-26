#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>

#include "Database.h"

// Client des playlists collaboratives Orpheus (relais Cloudflare Workers + KV).
// Synchronise les ajouts, suppressions, réordonnancements et renommages avec file
// hors-ligne idempotente (opId).
class CollabService : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString relayUrl READ relayUrl WRITE setRelayUrl NOTIFY settingsChanged)
    Q_PROPERTY(QString displayName READ displayName WRITE setDisplayName NOTIFY settingsChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY stateChanged)
    Q_PROPERTY(QString relayStatus READ relayStatus NOTIFY stateChanged)

public:
    struct ParsedInvite {
        bool valid = false;
        QString collabId;
        QString editToken;
        QString relayUrl;
    };

    explicit CollabService(Database *db, QObject *parent = nullptr);

    QString relayUrl() const;
    void setRelayUrl(const QString &url);
    QString displayName() const;
    void setDisplayName(const QString &name);
    bool busy() const { return m_busy > 0; }
    QString lastError() const { return m_lastError; }
    QString relayStatus() const { return m_relayStatus; }

    // Helpers purs (testés unitairement).
    static ParsedInvite parseInvite(const QString &raw, const QString &defaultRelay = {});
    static QString buildInviteUrl(const QString &relayUrl, const QString &collabId, const QString &editToken);
    static QString buildInviteDeepLink(const QString &relayUrl, const QString &collabId, const QString &editToken);
    static bool isValidRelayUrl(const QString &url);
    static QString normalizeRelayUrl(const QString &url);
    static QString makeOpId();

    Q_INVOKABLE void createCollaborative(const QString &name);
    Q_INVOKABLE void convertPlaylist(qint64 playlistId);
    Q_INVOKABLE void joinByInvite(const QString &inviteText);
    Q_INVOKABLE void syncPlaylist(qint64 playlistId, bool userInitiated = false);
    Q_INVOKABLE void syncAll();
    Q_INVOKABLE void testRelay();
    Q_INVOKABLE QString inviteUrl(qint64 playlistId) const;
    Q_INVOKABLE QString inviteDeepLink(qint64 playlistId) const;
    Q_INVOKABLE void copyInvite(qint64 playlistId);
    Q_INVOKABLE void shareInvite(qint64 playlistId);
    Q_INVOKABLE void setActivePlaylist(qint64 playlistId);

    // Hooks appelés par Backend lors d'une modification locale d'une playlist collaborative.
    void recordLocalAdd(qint64 playlistId, const Track &t);
    void recordLocalRemove(qint64 playlistId, const QString &ytId);
    void recordLocalMove(qint64 playlistId, const QString &ytId, int toIndex);
    void recordLocalRename(qint64 playlistId, const QString &name);
    bool handleDeepLink(const QString &uri);

signals:
    void settingsChanged();
    void stateChanged();
    void playlistReady(qint64 playlistId);
    void playlistSynced(qint64 playlistId, bool changed);
    void toast(const QString &message, bool error);

private:
    void beginBusy();
    void endBusy();
    void setError(const QString &err);
    void enqueueAndFlush(qint64 playlistId, const QJsonObject &opObj);
    void applyRemotePlaylist(qint64 playlistId, const CollabMeta &meta, const QJsonObject &plJson, bool emitChanged);
    QString effectiveRelay() const;
    bool ensureRelayConfigured(bool notifyUser);

    Database *m_db;
    QNetworkAccessManager m_net;
    QTimer m_pollTimer;
    qint64 m_activePlaylistId = 0;
    int m_busy = 0;
    QString m_lastError;
    QString m_relayStatus;
    QSet<qint64> m_syncingIds;
};
