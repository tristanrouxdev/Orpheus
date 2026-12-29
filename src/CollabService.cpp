#include "CollabService.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>

#ifdef Q_OS_ANDROID
#include "AndroidBridge.h"
#elif defined(Q_OS_IOS)
#include "IosBridge.h"
#endif

#ifndef ORPHEUS_COLLAB_RELAY
#define ORPHEUS_COLLAB_RELAY ""
#endif

namespace {

constexpr int kPollIntervalMs = 20000;
constexpr int kRequestTimeoutMs = 15000;

bool isValidYtId(const QString &ytId)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9_-]{11}$"));
    return re.match(ytId).hasMatch();
}

bool isValidCollabId(const QString &id)
{
    static const QRegularExpression re(QStringLiteral("^[a-z0-9]{8,24}$"));
    return re.match(id).hasMatch();
}

bool isValidToken(const QString &token)
{
    static const QRegularExpression re(QStringLiteral("^[A-Fa-f0-9]{16,128}$"));
    return re.match(token).hasMatch();
}

QJsonObject trackToJson(const Track &t, const QString &addedBy)
{
    QJsonObject o{
        {"ytId", t.ytId},
        {"title", t.title},
        {"artist", t.artist},
        {"album", t.album},
        {"duration", t.duration},
        {"thumbnail", t.thumbnail.startsWith(QLatin1String("https://")) ? t.thumbnail : QString()},
        {"addedBy", addedBy},
    };
    return o;
}

QStringList jsonStringList(const QJsonArray &arr)
{
    QStringList out;
    for (const QJsonValue &v : arr) {
        const QString s = v.toString().trimmed();
        if (!s.isEmpty())
            out.append(s);
    }
    return out;
}

}  // namespace

CollabService::CollabService(Database *db, QObject *parent) : QObject(parent), m_db(db)
{
    m_net.setTransferTimeout(kRequestTimeoutMs);
    m_pollTimer.setInterval(kPollIntervalMs);
    connect(&m_pollTimer, &QTimer::timeout, this, [this] {
        if (m_activePlaylistId > 0)
            syncPlaylist(m_activePlaylistId, false);
    });
}

QString CollabService::normalizeRelayUrl(const QString &url)
{
    QString clean = url.trimmed();
    while (clean.endsWith('/'))
        clean.chop(1);
    return clean;
}

bool CollabService::isValidRelayUrl(const QString &url)
{
    const QString clean = normalizeRelayUrl(url);
    if (clean.isEmpty())
        return false;
    const QUrl u(clean);
    if (!u.isValid() || u.host().isEmpty() || !u.userInfo().isEmpty())
        return false;
    const QString scheme = u.scheme().toLower();
    if (scheme == QLatin1String("https"))
        return true;
    if (scheme == QLatin1String("http")) {
        const QString host = u.host().toLower();
        return host == QLatin1String("localhost") || host == QLatin1String("127.0.0.1")
               || host.startsWith(QLatin1String("192.168.")) || host.startsWith(QLatin1String("10."));
    }
    return false;
}

QString CollabService::relayUrl() const
{
    const QString configured = normalizeRelayUrl(m_db->setting(QStringLiteral("collab_relay_url")));
    if (!configured.isEmpty())
        return configured;
    return normalizeRelayUrl(QStringLiteral(ORPHEUS_COLLAB_RELAY));
}

void CollabService::setRelayUrl(const QString &url)
{
    const QString clean = normalizeRelayUrl(url);
    if (clean == m_db->setting(QStringLiteral("collab_relay_url")))
        return;
    m_db->setSetting(QStringLiteral("collab_relay_url"), clean);
    m_relayStatus.clear();
    emit settingsChanged();
    emit stateChanged();
}

QString CollabService::displayName() const
{
    const QString saved = m_db->setting(QStringLiteral("jam_name")).trimmed();
    if (!saved.isEmpty())
        return saved;
    const QString env = qEnvironmentVariable("USER", qEnvironmentVariable("USERNAME")).trimmed();
    return env.isEmpty() ? QStringLiteral("Moi") : env.left(40);
}

void CollabService::setDisplayName(const QString &name)
{
    const QString clean = name.simplified().left(40);
    if (clean == m_db->setting(QStringLiteral("jam_name")))
        return;
    m_db->setSetting(QStringLiteral("jam_name"), clean);
    emit settingsChanged();
}

QString CollabService::makeOpId()
{
    return QString::number(QRandomGenerator::system()->generate64(), 16).rightJustified(16, '0');
}

CollabService::ParsedInvite CollabService::parseInvite(const QString &raw, const QString &defaultRelay)
{
    ParsedInvite out;
    const QString text = raw.trimmed();
    if (text.isEmpty())
        return out;

    // 1. Lien profond : orpheus://collab?id=<id>&token=<token>&relay=<url>
    if (text.startsWith(QLatin1String("orpheus://"), Qt::CaseInsensitive)) {
        const QUrl u(text);
        if (u.host().compare(QLatin1String("collab"), Qt::CaseInsensitive) != 0)
            return out;
        const QUrlQuery q(u);
        const QString id = q.queryItemValue(QStringLiteral("id")).trimmed();
        const QString token = q.queryItemValue(QStringLiteral("token")).trimmed();
        const QString relay = normalizeRelayUrl(
            q.queryItemValue(QStringLiteral("relay"), QUrl::FullyDecoded).trimmed().isEmpty()
                ? defaultRelay
                : q.queryItemValue(QStringLiteral("relay"), QUrl::FullyDecoded));
        if (isValidCollabId(id) && isValidToken(token) && isValidRelayUrl(relay)) {
            out.valid = true;
            out.collabId = id;
            out.editToken = token;
            out.relayUrl = relay;
        }
        return out;
    }

    // 2. Lien web d'invitation : https://<host>/join/<id>#<token>
    if (text.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)
        || text.startsWith(QLatin1String("http://"), Qt::CaseInsensitive)) {
        const QUrl u(text);
        static const QRegularExpression pathRe(QStringLiteral("^/join/([a-z0-9]{8,24})/?$"));
        const auto m = pathRe.match(u.path());
        const QString token = u.fragment().trimmed();
        const QString origin = normalizeRelayUrl(u.toString(QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment));
        if (m.hasMatch() && isValidToken(token) && isValidRelayUrl(origin)) {
            out.valid = true;
            out.collabId = m.captured(1);
            out.editToken = token;
            out.relayUrl = origin;
        }
        return out;
    }

    // 3. Code compact : orpheus-collab:<id>:<token>
    if (text.startsWith(QLatin1String("orpheus-collab:"), Qt::CaseInsensitive)) {
        const QStringList parts = text.split(':');
        if (parts.size() >= 3) {
            const QString id = parts[1].trimmed();
            const QString token = parts[2].trimmed();
            const QString relay = normalizeRelayUrl(defaultRelay);
            if (isValidCollabId(id) && isValidToken(token) && isValidRelayUrl(relay)) {
                out.valid = true;
                out.collabId = id;
                out.editToken = token;
                out.relayUrl = relay;
            }
        }
        return out;
    }

    return out;
}

QString CollabService::buildInviteUrl(const QString &relayUrl, const QString &collabId, const QString &editToken)
{
    const QString clean = normalizeRelayUrl(relayUrl);
    if (!isValidRelayUrl(clean) || !isValidCollabId(collabId) || !isValidToken(editToken))
        return {};
    return QStringLiteral("%1/join/%2#%3").arg(clean, collabId, editToken);
}

QString CollabService::buildInviteDeepLink(const QString &relayUrl, const QString &collabId, const QString &editToken)
{
    const QString clean = normalizeRelayUrl(relayUrl);
    if (!isValidRelayUrl(clean) || !isValidCollabId(collabId) || !isValidToken(editToken))
        return {};
    QUrl u(QStringLiteral("orpheus://collab"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("id"), collabId);
    q.addQueryItem(QStringLiteral("token"), editToken);
    q.addQueryItem(QStringLiteral("relay"), clean);
    u.setQuery(q);
    return u.toString();
}

void CollabService::beginBusy()
{
    if (++m_busy == 1)
        emit stateChanged();
}

void CollabService::endBusy()
{
    if (m_busy > 0 && --m_busy == 0)
        emit stateChanged();
}

void CollabService::setError(const QString &err)
{
    m_lastError = err;
    emit stateChanged();
}

QString CollabService::effectiveRelay() const
{
    return relayUrl();
}

bool CollabService::ensureRelayConfigured(bool notifyUser)
{
    const QString r = effectiveRelay();
    if (isValidRelayUrl(r))
        return true;
    const QString msg = QStringLiteral("Configurez l'URL du relais collaboratif dans Paramètres → Playlists collaboratives");
    setError(msg);
    if (notifyUser)
        emit toast(msg, true);
    return false;
}

void CollabService::testRelay()
{
    if (!ensureRelayConfigured(true))
        return;
    const QString url = effectiveRelay() + QStringLiteral("/health");
    QNetworkRequest req{QUrl(url)};
    beginBusy();
    m_relayStatus = QStringLiteral("Test en cours…");
    emit stateChanged();

    QNetworkReply *reply = m_net.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        endBusy();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() == QNetworkReply::NoError && code == 200 && obj.value("ok").toBool()) {
            m_relayStatus = QStringLiteral("Relais connecté ✓");
            m_lastError.clear();
            emit toast(QStringLiteral("Relais collaboratif opérationnel"), false);
        } else {
            const QString err = reply->errorString().isEmpty()
                                    ? QStringLiteral("HTTP %1").arg(code)
                                    : reply->errorString();
            m_relayStatus = QStringLiteral("Échec : %1").arg(err);
            m_lastError = m_relayStatus;
            emit toast(QStringLiteral("Relais injoignable (%1)").arg(err), true);
        }
        emit stateChanged();
    });
}

void CollabService::createCollaborative(const QString &name)
{
    const QString cleanName = name.simplified().left(120);
    if (cleanName.isEmpty()) {
        emit toast(QStringLiteral("Entrez un nom pour la playlist collaborative"), true);
        return;
    }
    if (!ensureRelayConfigured(true))
        return;

    const QString relay = effectiveRelay();
    const QString me = displayName();
    const QJsonObject body{
        {"name", cleanName},
        {"member", me},
        {"tracks", QJsonArray{}},
    };

    QNetworkRequest req{QUrl(relay + QStringLiteral("/api/playlists"))};
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    beginBusy();
    setError({});

    QNetworkReply *reply = m_net.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, relay, cleanName, me] {
        reply->deleteLater();
        endBusy();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QJsonObject resp = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() != QNetworkReply::NoError || (code != 200 && code != 201)) {
            const QString msg = resp.value("error").toString(reply->errorString());
            setError(msg);
            emit toast(QStringLiteral("Création impossible : %1").arg(msg), true);
            return;
        }
        const QString collabId = resp.value("id").toString();
        const QString editToken = resp.value("token").toString();
        const QJsonObject plJson = resp.value("playlist").toObject();
        if (!isValidCollabId(collabId) || !isValidToken(editToken)) {
            setError(QStringLiteral("Réponse invalide du relais"));
            emit toast(m_lastError, true);
            return;
        }
        const qint64 pid = m_db->createPlaylist(plJson.value("name").toString(cleanName),
                                                QStringLiteral("collab"),
                                                QStringLiteral("collab:") + collabId);
        CollabMeta meta;
        meta.playlistId = pid;
        meta.relayUrl = relay;
        meta.collabId = collabId;
        meta.editToken = editToken;
        meta.version = plJson.value("version").toInteger(1);
        meta.members = jsonStringList(plJson.value("members").toArray());
        if (meta.members.isEmpty())
            meta.members << me;
        meta.lastSynced = nowSecs();
        m_db->upsertCollabMeta(meta);
        emit toast(QStringLiteral("Playlist collaborative « %1 » créée").arg(cleanName), false);
        emit playlistReady(pid);
    });
}

void CollabService::convertPlaylist(qint64 playlistId)
{
    const auto pl = m_db->playlist(playlistId);
    if (!pl || pl->kind != QLatin1String("user"))
        return;
    if (!ensureRelayConfigured(true))
        return;

    const QList<Track> localTracks = m_db->playlistTracks(playlistId);
    const QString me = displayName();
    QJsonArray tracksArr;
    int skipped = 0;
    for (const Track &t : localTracks) {
        if (!isValidYtId(t.ytId)) {
            ++skipped;
            continue;
        }
        tracksArr.append(trackToJson(t, t.playlistAddedBy.isEmpty() ? me : t.playlistAddedBy));
    }

    const QString relay = effectiveRelay();
    const QJsonObject body{
        {"name", pl->name},
        {"member", me},
        {"tracks", tracksArr},
    };
    QNetworkRequest req{QUrl(relay + QStringLiteral("/api/playlists"))};
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    beginBusy();
    setError({});

    QNetworkReply *reply = m_net.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, playlistId, relay, me, skipped, name = pl->name] {
        reply->deleteLater();
        endBusy();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QJsonObject resp = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() != QNetworkReply::NoError || (code != 200 && code != 201)) {
            const QString msg = resp.value("error").toString(reply->errorString());
            setError(msg);
            emit toast(QStringLiteral("Conversion impossible : %1").arg(msg), true);
            return;
        }
        const QString collabId = resp.value("id").toString();
        const QString editToken = resp.value("token").toString();
        const QJsonObject plJson = resp.value("playlist").toObject();
        if (!isValidCollabId(collabId) || !isValidToken(editToken)) {
            emit toast(QStringLiteral("Réponse invalide du relais"), true);
            return;
        }
        m_db->setPlaylistKind(playlistId, QStringLiteral("collab"), QStringLiteral("collab:") + collabId);
        CollabMeta meta;
        meta.playlistId = playlistId;
        meta.relayUrl = relay;
        meta.collabId = collabId;
        meta.editToken = editToken;
        meta.version = plJson.value("version").toInteger(1);
        meta.members = jsonStringList(plJson.value("members").toArray());
        if (meta.members.isEmpty())
            meta.members << me;
        meta.lastSynced = nowSecs();
        m_db->upsertCollabMeta(meta);
        applyRemotePlaylist(playlistId, meta, plJson, false);
        if (skipped > 0)
            emit toast(QStringLiteral("« %1 » est collaborative (%2 fichier(s) local/locaux ignoré(s))").arg(name).arg(skipped), false);
        else
            emit toast(QStringLiteral("« %1 » est maintenant collaborative").arg(name), false);
        emit playlistReady(playlistId);
    });
}

void CollabService::joinByInvite(const QString &inviteText)
{
    const ParsedInvite inv = parseInvite(inviteText, effectiveRelay());
    if (!inv.valid) {
        emit toast(QStringLiteral("Lien ou code d'invitation invalide"), true);
        return;
    }

    // Mémorise automatiquement le relais si aucun n'était encore configuré.
    if (m_db->setting(QStringLiteral("collab_relay_url")).trimmed().isEmpty()) {
        m_db->setSetting(QStringLiteral("collab_relay_url"), inv.relayUrl);
        emit settingsChanged();
    }

    if (const auto existing = m_db->collabPlaylistByRemoteId(inv.collabId)) {
        syncPlaylist(*existing, true);
        emit playlistReady(*existing);
        return;
    }

    const QString url = QStringLiteral("%1/api/playlists/%2").arg(inv.relayUrl, inv.collabId);
    QNetworkRequest req{QUrl(url)};
    req.setRawHeader("Authorization", "Bearer " + inv.editToken.toUtf8());
    beginBusy();
    setError({});

    QNetworkReply *reply = m_net.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, inv] {
        reply->deleteLater();
        endBusy();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QJsonObject resp = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() != QNetworkReply::NoError || code != 200) {
            const QString msg = resp.value("error").toString(reply->errorString());
            setError(msg);
            emit toast(QStringLiteral("Impossible de rejoindre : %1").arg(msg), true);
            return;
        }
        const QJsonObject plJson = resp.value("playlist").toObject();
        const QString name = plJson.value("name").toString(QStringLiteral("Playlist collaborative"));
        const qint64 pid = m_db->createPlaylist(name, QStringLiteral("collab"), QStringLiteral("collab:") + inv.collabId);
        CollabMeta meta;
        meta.playlistId = pid;
        meta.relayUrl = inv.relayUrl;
        meta.collabId = inv.collabId;
        meta.editToken = inv.editToken;
        meta.version = plJson.value("version").toInteger(1);
        meta.members = jsonStringList(plJson.value("members").toArray());
        meta.lastSynced = nowSecs();
        m_db->upsertCollabMeta(meta);
        applyRemotePlaylist(pid, meta, plJson, false);

        // Enregistre ce participant côté relais.
        const QJsonObject joinOp{{"opId", makeOpId()}, {"type", "join"}, {"member", displayName()}};
        enqueueAndFlush(pid, joinOp);
        emit toast(QStringLiteral("Playlist « %1 » rejointe").arg(name), false);
        emit playlistReady(pid);
    });
}

void CollabService::syncPlaylist(qint64 playlistId, bool userInitiated)
{
    if (playlistId <= 0 || m_syncingIds.contains(playlistId))
        return;
    const auto metaOpt = m_db->collabMeta(playlistId);
    if (!metaOpt)
        return;
    const CollabMeta meta = *metaOpt;
    const QList<CollabPendingOp> pending = m_db->pendingCollabOps(playlistId);

    m_syncingIds.insert(playlistId);
    if (userInitiated)
        beginBusy();

    if (!pending.isEmpty()) {
        QJsonArray opsArr;
        QStringList sentIds;
        for (const CollabPendingOp &p : pending) {
            const QJsonObject obj = QJsonDocument::fromJson(p.opJson.toUtf8()).object();
            if (!obj.isEmpty()) {
                opsArr.append(obj);
                sentIds.append(p.opId);
            }
        }
        const QJsonObject body{{"member", displayName()}, {"ops", opsArr}};
        QNetworkRequest req{QUrl(QStringLiteral("%1/api/playlists/%2/ops").arg(meta.relayUrl, meta.collabId))};
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        req.setRawHeader("Authorization", "Bearer " + meta.editToken.toUtf8());

        QNetworkReply *reply = m_net.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
        connect(reply, &QNetworkReply::finished, this, [this, reply, playlistId, meta, sentIds, userInitiated] {
            reply->deleteLater();
            m_syncingIds.remove(playlistId);
            if (userInitiated)
                endBusy();
            const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QJsonObject resp = QJsonDocument::fromJson(reply->readAll()).object();
            if (reply->error() != QNetworkReply::NoError || code != 200) {
                const QString msg = resp.value("error").toString(reply->errorString());
                if (userInitiated) {
                    setError(msg);
                    emit toast(QStringLiteral("Synchronisation impossible : %1").arg(msg), true);
                }
                return;
            }
            m_db->clearCollabOps(playlistId, sentIds);
            const QJsonObject plJson = resp.value("playlist").toObject();
            applyRemotePlaylist(playlistId, meta, plJson, true);
            if (userInitiated)
                emit toast(QStringLiteral("Playlist collaborative synchronisée"), false);
        });
        return;
    }

    const QString url = QStringLiteral("%1/api/playlists/%2?sinceVersion=%3")
                            .arg(meta.relayUrl, meta.collabId)
                            .arg(meta.version);
    QNetworkRequest req{QUrl(url)};
    req.setRawHeader("Authorization", "Bearer " + meta.editToken.toUtf8());
    QNetworkReply *reply = m_net.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, playlistId, meta, userInitiated] {
        reply->deleteLater();
        m_syncingIds.remove(playlistId);
        if (userInitiated)
            endBusy();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (code == 304) {
            CollabMeta fresh = meta;
            fresh.lastSynced = nowSecs();
            m_db->upsertCollabMeta(fresh);
            if (userInitiated)
                emit toast(QStringLiteral("Déjà à jour"), false);
            return;
        }
        const QJsonObject resp = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() != QNetworkReply::NoError || code != 200) {
            const QString msg = resp.value("error").toString(reply->errorString());
            if (userInitiated) {
                setError(msg);
                emit toast(QStringLiteral("Synchronisation impossible : %1").arg(msg), true);
            }
            return;
        }
        const QJsonObject plJson = resp.value("playlist").toObject();
        applyRemotePlaylist(playlistId, meta, plJson, true);
        if (userInitiated)
            emit toast(QStringLiteral("Playlist collaborative synchronisée"), false);
    });
}

void CollabService::syncAll()
{
    for (qint64 pid : m_db->allCollabPlaylistIds())
        syncPlaylist(pid, false);
}

void CollabService::applyRemotePlaylist(qint64 playlistId, const CollabMeta &meta, const QJsonObject &plJson,
                                        bool emitChanged)
{
    if (plJson.isEmpty())
        return;
    const auto localPl = m_db->playlist(playlistId);
    if (!localPl)
        return;

    bool changed = false;
    const QString remoteName = plJson.value("name").toString().trimmed();
    if (!remoteName.isEmpty() && remoteName != localPl->name) {
        m_db->renamePlaylist(playlistId, remoteName);
        changed = true;
    }

    QList<QPair<qint64, QString>> tracksWithAuthor;
    const QJsonArray arr = plJson.value("tracks").toArray();
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        const QString ytId = o.value("ytId").toString().trimmed();
        if (!isValidYtId(ytId))
            continue;
        Track t;
        t.ytId = ytId;
        t.title = o.value("title").toString(ytId);
        t.artist = o.value("artist").toString();
        t.album = o.value("album").toString();
        t.duration = o.value("duration").toDouble();
        t.thumbnail = o.value("thumbnail").toString();
        const Track saved = m_db->upsertTrack(t);
        tracksWithAuthor.append({saved.id, o.value("addedBy").toString()});
    }

    const QList<Track> prevTracks = m_db->playlistTracks(playlistId);
    if (prevTracks.size() != tracksWithAuthor.size()) {
        changed = true;
    } else {
        for (int i = 0; i < prevTracks.size(); ++i) {
            if (prevTracks[i].id != tracksWithAuthor[i].first
                || prevTracks[i].playlistAddedBy != tracksWithAuthor[i].second) {
                changed = true;
                break;
            }
        }
    }
    if (changed)
        m_db->replacePlaylistTracksOrder(playlistId, tracksWithAuthor);

    CollabMeta updated = meta;
    updated.version = plJson.value("version").toInteger(meta.version);
    const QStringList remoteMembers = jsonStringList(plJson.value("members").toArray());
    if (remoteMembers != meta.members)
        changed = true;
    if (!remoteMembers.isEmpty())
        updated.members = remoteMembers;
    updated.lastSynced = nowSecs();
    m_db->upsertCollabMeta(updated);

    if (emitChanged)
        emit playlistSynced(playlistId, changed);
}

void CollabService::enqueueAndFlush(qint64 playlistId, const QJsonObject &opObj)
{
    const QString opId = opObj.value("opId").toString();
    m_db->enqueueCollabOp(playlistId, opId, QString::fromUtf8(QJsonDocument(opObj).toJson(QJsonDocument::Compact)));
    syncPlaylist(playlistId, false);
}

void CollabService::recordLocalAdd(qint64 playlistId, const Track &t)
{
    if (!m_db->collabMeta(playlistId) || !isValidYtId(t.ytId))
        return;
    const QString me = displayName();
    enqueueAndFlush(playlistId, {
                                    {"opId", makeOpId()},
                                    {"type", "add"},
                                    {"member", me},
                                    {"track", trackToJson(t, me)},
                                });
}

void CollabService::recordLocalRemove(qint64 playlistId, const QString &ytId)
{
    if (!m_db->collabMeta(playlistId) || !isValidYtId(ytId))
        return;
    enqueueAndFlush(playlistId, {
                                    {"opId", makeOpId()},
                                    {"type", "remove"},
                                    {"member", displayName()},
                                    {"ytId", ytId},
                                });
}

void CollabService::recordLocalMove(qint64 playlistId, const QString &ytId, int toIndex)
{
    if (!m_db->collabMeta(playlistId) || !isValidYtId(ytId))
        return;
    enqueueAndFlush(playlistId, {
                                    {"opId", makeOpId()},
                                    {"type", "move"},
                                    {"member", displayName()},
                                    {"ytId", ytId},
                                    {"toIndex", toIndex},
                                });
}

void CollabService::recordLocalRename(qint64 playlistId, const QString &name)
{
    if (!m_db->collabMeta(playlistId) || name.trimmed().isEmpty())
        return;
    enqueueAndFlush(playlistId, {
                                    {"opId", makeOpId()},
                                    {"type", "rename"},
                                    {"member", displayName()},
                                    {"name", name.trimmed().left(120)},
                                });
}

QString CollabService::inviteUrl(qint64 playlistId) const
{
    const auto meta = m_db->collabMeta(playlistId);
    if (!meta)
        return {};
    return buildInviteUrl(meta->relayUrl, meta->collabId, meta->editToken);
}

QString CollabService::inviteDeepLink(qint64 playlistId) const
{
    const auto meta = m_db->collabMeta(playlistId);
    if (!meta)
        return {};
    return buildInviteDeepLink(meta->relayUrl, meta->collabId, meta->editToken);
}

void CollabService::copyInvite(qint64 playlistId)
{
    const QString url = inviteUrl(playlistId);
    if (url.isEmpty()) {
        emit toast(QStringLiteral("Aucun lien d'invitation disponible"), true);
        return;
    }
    if (QClipboard *cb = QGuiApplication::clipboard())
        cb->setText(url);
    emit toast(QStringLiteral("Lien d'invitation copié"), false);
}

void CollabService::shareInvite(qint64 playlistId)
{
    const QString url = inviteUrl(playlistId);
    const auto pl = m_db->playlist(playlistId);
    if (url.isEmpty() || !pl) {
        emit toast(QStringLiteral("Aucun lien d'invitation disponible"), true);
        return;
    }
#ifdef Q_OS_ANDROID
    const QString text = QStringLiteral("Rejoins ma playlist collaborative Orpheus « %1 » :\n%2").arg(pl->name, url);
    AndroidBridge::shareText(QStringLiteral("Inviter à la playlist"), text);
#elif defined(Q_OS_IOS)
    const QString text = QStringLiteral("Rejoins ma playlist collaborative Orpheus « %1 » :\n%2").arg(pl->name, url);
    IosBridge::shareText(QStringLiteral("Inviter à la playlist"), text);
#else
    copyInvite(playlistId);
#endif
}

void CollabService::setActivePlaylist(qint64 playlistId)
{
    m_activePlaylistId = (playlistId > 0 && m_db->collabMeta(playlistId).has_value()) ? playlistId : 0;
    if (m_activePlaylistId > 0) {
        m_pollTimer.start();
        syncPlaylist(m_activePlaylistId, false);
    } else {
        m_pollTimer.stop();
    }
}

bool CollabService::handleDeepLink(const QString &uri)
{
    if (!parseInvite(uri, effectiveRelay()).valid)
        return false;
    joinByInvite(uri);
    return true;
}
