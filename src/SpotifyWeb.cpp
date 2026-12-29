#include "SpotifyWeb.h"

#include <QDateTime>
#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMessageAuthenticationCode>
#include <QNetworkCookie>
#include <QNetworkCookieJar>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QTimer>
#include <QUrlQuery>
#include <QtEndian>
#include <algorithm>

namespace {

const char *kUa = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/140.0.0.0 Safari/537.36";
const char *kWebPlayer = "https://open.spotify.com/";
const char *kTokenUrl = "https://open.spotify.com/api/token";
const char *kQueryUrl = "https://api-partner.spotify.com/pathfinder/v2/query";
// Liste communautaire des secrets TOTP du lecteur web, complétée à chaque rotation.
const char *kSecretsUrl = "https://raw.githubusercontent.com/xyloflake/spot-secrets-go/main/secrets/secretDict.json";

// Secret v61, utilisé par le lecteur web depuis janvier 2026 (vérifié en novembre 2026).
constexpr int kSecretVersion = 61;
const QList<int> &builtinSecret()
{
    static const QList<int> s{44, 55, 47, 42, 70, 40, 34, 114, 76, 74, 50, 111, 120, 97,
                              75, 76, 94, 102, 43, 69, 49, 120, 118, 80, 64, 78};
    return s;
}

// Empreintes des requêtes relevées en novembre 2026 ; relues dans le lecteur si refusées.
const QHash<QString, QString> &builtinHashes()
{
    static const QHash<QString, QString> h{
        {"fetchPlaylist", "21ea11a6ac75a5f3e01fd365d29c18e0a4a8b7dc09f89bbb5d73910190c6acaf"},
        {"libraryV3", "390c78e5b951029bad359785e69b07b536a509c581cbcd0aded5e5067f187455"},
        {"fetchLibraryTracks", "087278b20b743578a6262c2b0b4bcd20d879c503cc359a2285baf083ef944240"},
        {"searchTracks", "b02683192a98dde7966b5e6655a79eeb62713eab703eda9902c932818dd52751"},
        {"searchDesktop", "dd4baf2c2759133c5422531bda654eadd8363589991778e0496abb8b9d9a40bc"},
        {"queryArtistOverview", "eafb1620d783ece118e72fbfede2b0064483e029d3c1aafafa1c2de0e25a89e7"},
        {"getAlbum", "0b6ce3511e1b02e4a40fa95440f992acbe85080eb308af9194322d708fc1914f"},
    };
    return h;
}

const QString kLikedUri = QStringLiteral("spotify:collection:tracks");

// Réserve de cookies toujours vide. Avec la réserve par défaut, Qt garde les cookies posés
// par open.spotify.com (requête d'heure serveur) et les envoie À LA PLACE de l'en-tête
// « Cookie: sp_dc=… » ajouté à la main : Spotify ne voit alors qu'un visiteur anonyme.
class NoCookieJar : public QNetworkCookieJar {
public:
    using QNetworkCookieJar::QNetworkCookieJar;
    QList<QNetworkCookie> cookiesForUrl(const QUrl &) const override { return {}; }
    bool setCookiesFromUrl(const QList<QNetworkCookie> &, const QUrl &) override { return false; }
};

std::optional<Track> trackFrom(const QJsonObject &d, QString uri)
{
    if (d["__typename"].toString() != QLatin1String("Track"))
        return std::nullopt;  // épisode, fichier local, morceau supprimé…
    if (uri.isEmpty())
        uri = d["uri"].toString();
    if (!uri.startsWith(QLatin1String("spotify:track:")))
        return std::nullopt;
    Track t;
    t.title = d["name"].toString();
    if (t.title.isEmpty())
        return std::nullopt;
    QStringList artists;
    for (const QJsonValue &a : d["artists"].toObject()["items"].toArray())
        if (const QString n = a.toObject()["profile"].toObject()["name"].toString(); !n.isEmpty())
            artists << n;
    t.artist = artists.join(", ");
    const QJsonObject album = d["albumOfTrack"].toObject();
    t.album = album["name"].toString();
    const QJsonObject dur = d["trackDuration"].isObject() ? d["trackDuration"].toObject() : d["duration"].toObject();
    t.duration = dur["totalMilliseconds"].toDouble() / 1000.0;
    // Pochette ~300 px (la liste contient plusieurs tailles).
    for (const QJsonValue &s : album["coverArt"].toObject()["sources"].toArray())
        if (t.thumbnail.isEmpty() || s.toObject()["width"].toInt() == 300)
            t.thumbnail = s.toObject()["url"].toString();
    t.spotifyId = uri.section(':', -1);
    return t;
}

QJsonObject parseJson(const QByteArray &body)
{
    return QJsonDocument::fromJson(body).object();
}

QString pickImageUrl(const QJsonArray &sources, int preferredWidth)
{
    QString fallback;
    QString best;
    int bestDiff = 1 << 20;
    for (const QJsonValue &sv : sources) {
        const QJsonObject s = sv.toObject();
        const QString url = s.value(QLatin1String("url")).toString().trimmed();
        if (url.isEmpty())
            continue;
        if (fallback.isEmpty())
            fallback = url;
        const int w = s.value(QLatin1String("width")).toInt();
        if (w <= 0)
            continue;
        const int diff = std::abs(w - preferredWidth);
        if (diff < bestDiff) {
            bestDiff = diff;
            best = url;
        }
    }
    return best.isEmpty() ? fallback : best;
}

QString releaseTypeLabel(const QString &rawType)
{
    const QString low = rawType.trimmed().toLower();
    if (low == QLatin1String("single"))
        return QStringLiteral("Single");
    if (low == QLatin1String("ep"))
        return QStringLiteral("EP");
    if (low == QLatin1String("compilation"))
        return QStringLiteral("Compilation");
    return QStringLiteral("Album");
}

QString spotifyIdFromUri(const QString &uri, QLatin1String prefix)
{
    if (!uri.startsWith(prefix))
        return {};
    return uri.section(':', -1).trimmed();
}

QString joinArtistNames(const QJsonArray &artistItems, QString *firstArtistId = nullptr)
{
    QStringList names;
    for (const QJsonValue &av : artistItems) {
        const QJsonObject a = av.toObject();
        const QString n = a.value(QLatin1String("profile")).toObject().value(QLatin1String("name")).toString().trimmed();
        if (!n.isEmpty())
            names << n;
        if (firstArtistId && firstArtistId->isEmpty()) {
            const QString id = spotifyIdFromUri(a.value(QLatin1String("uri")).toString(), QLatin1String("spotify:artist:"));
            if (!id.isEmpty())
                *firstArtistId = id;
        }
    }
    return names.join(QStringLiteral(", "));
}

}  // namespace

QVariantMap SpotifyArtistSummary::toMap() const
{
    return {
        {QStringLiteral("id"), id},
        {QStringLiteral("name"), name},
        {QStringLiteral("image"), image},
    };
}

QVariantMap SpotifyAlbumSummary::toMap() const
{
    return {
        {QStringLiteral("id"), id},
        {QStringLiteral("name"), name},
        {QStringLiteral("artist"), artist},
        {QStringLiteral("artistId"), artistId},
        {QStringLiteral("cover"), cover},
        {QStringLiteral("year"), year},
        {QStringLiteral("kind"), kind.isEmpty() ? QStringLiteral("Album") : kind},
        {QStringLiteral("trackCount"), trackCount},
    };
}

QVariantMap SpotifyPlaylistSummary::toMap() const
{
    return {
        {QStringLiteral("id"), id},
        {QStringLiteral("name"), name},
        {QStringLiteral("owner"), owner},
        {QStringLiteral("cover"), cover},
    };
}

// ---------- Fonctions pures ----------

QString spotifyTotp(const QList<int> &cipher, qint64 unixTime)
{
    // Secret : chaque octet XOR ((i % 33) + 9), nombres décimaux mis bout à bout.
    QByteArray key;
    for (int i = 0; i < cipher.size(); ++i)
        key += QByteArray::number(cipher[i] ^ ((i % 33) + 9));
    QByteArray counter(8, 0);
    qToBigEndian<quint64>(quint64(unixTime / 30), counter.data());
    const QByteArray h = QMessageAuthenticationCode::hash(counter, key, QCryptographicHash::Sha1);
    const int o = h.at(h.size() - 1) & 0x0f;
    const quint32 bin = (quint32(uchar(h[o]) & 0x7f) << 24) | (quint32(uchar(h[o + 1])) << 16)
                        | (quint32(uchar(h[o + 2])) << 8) | quint32(uchar(h[o + 3]));
    return QStringLiteral("%1").arg(bin % 1000000, 6, 10, QChar('0'));
}

qint64 httpDateSecs(const QByteArray &date)
{
    // Qt lit les décalages numériques (« +0000 ») mais pas « GMT », imposé par HTTP.
    QString s = QString::fromLatin1(date).trimmed();
    if (s.endsWith(QLatin1String(" GMT")))
        s = s.chopped(4) + QStringLiteral(" +0000");
    const QDateTime dt = QDateTime::fromString(s, Qt::RFC2822Date);
    return dt.isValid() ? dt.toSecsSinceEpoch() : 0;
}

QHash<QString, QString> pathfinderHashes(const QString &js)
{
    static const QRegularExpression re(
        QStringLiteral(R"(["']([A-Za-z0-9_]+)["']\s*,\s*["'](?:query|mutation)["']\s*,\s*["']([0-9a-f]{64})["'])"));
    QHash<QString, QString> out;
    for (auto it = re.globalMatch(js); it.hasNext();) {
        const auto m = it.next();
        out.insert(m.captured(1), m.captured(2));
    }
    return out;
}

QList<QUrl> spotifySearchChunkUrls(const QString &mainJs, const QUrl &mainJsUrl)
{
    static const QRegularExpression idRe(QStringLiteral(R"((\d+)\s*:\s*["']xpui-routes-search["'])"));
    const auto idMatch = idRe.match(mainJs);
    if (!idMatch.hasMatch())
        return {};
    const QString chunkId = idMatch.captured(1);
    const QRegularExpression hashRe(
        QStringLiteral(R"((?<!\d)%1\s*:\s*["']([0-9a-f]{6,16})["'])").arg(QRegularExpression::escape(chunkId)));
    QList<QUrl> out;
    QStringList seen;
    for (auto it = hashRe.globalMatch(mainJs); it.hasNext();) {
        const QString h = it.next().captured(1);
        if (seen.contains(h))
            continue;
        seen.append(h);
        out.append(mainJsUrl.resolved(QUrl(QStringLiteral("xpui-routes-search.%1.js").arg(h))));
    }
    return out;
}

QList<Track> pathfinderPlaylistTracks(const QJsonObject &playlistV2, int *total, QString *name)
{
    if (name)
        *name = playlistV2["name"].toString();
    const QJsonObject content = playlistV2["content"].toObject();
    if (total)
        *total = content["totalCount"].toInt(-1);
    QList<Track> out;
    for (const QJsonValue &v : content["items"].toArray()) {
        const QJsonObject d = v.toObject()["itemV2"].toObject()["data"].toObject();
        if (auto t = trackFrom(d, {}))
            out.append(*t);
    }
    return out;
}

QList<Track> pathfinderLikedTracks(const QJsonObject &tracksPage, int *total)
{
    if (total)
        *total = tracksPage["totalCount"].toInt(-1);
    QList<Track> out;
    for (const QJsonValue &v : tracksPage["items"].toArray()) {
        const QJsonObject wrapper = v.toObject()["track"].toObject();
        if (auto t = trackFrom(wrapper["data"].toObject(), wrapper["_uri"].toString()))
            out.append(*t);
    }
    return out;
}

QList<RemotePlaylist> pathfinderLibrary(const QJsonObject &libraryPage, int *total)
{
    if (total)
        *total = libraryPage["totalCount"].toInt(-1);
    QList<RemotePlaylist> out;
    for (const QJsonValue &v : libraryPage["items"].toArray()) {
        const QJsonObject item = v.toObject()["item"].toObject();
        const QString type = item["__typename"].toString();
        const QJsonObject d = item["data"].toObject();
        const QString uri = d["uri"].toString(item["_uri"].toString());
        if (type == QLatin1String("PlaylistResponseWrapper") && d["__typename"].toString() == QLatin1String("Playlist")) {
            const QString id = uri.section(':', -1);
            if (!uri.startsWith(QLatin1String("spotify:playlist:")) || id.isEmpty())
                continue;
            const QJsonObject content = d["content"].toObject();
            out.append({id, d["name"].toString(id), "https://open.spotify.com/playlist/" + id,
                        content.contains("totalCount") ? content["totalCount"].toInt(-1) : -1});
        } else if (type.contains(QLatin1String("PseudoPlaylist")) && uri == kLikedUri) {
            out.append({"liked", QStringLiteral("Titres likés"), "spotify:liked", d.contains("count") ? d["count"].toInt(-1) : -1});
        }
        // Dossiers, artistes, albums, podcasts : ignorés.
    }
    return out;
}

// ---------- Session ----------

SpotifyWeb::SpotifyWeb(Database *db, QObject *parent) : QObject(parent), m_db(db)
{
    m_net.setTransferTimeout(30000);
    m_net.setCookieJar(new NoCookieJar(&m_net));
}

void SpotifyWeb::logout()
{
    for (const char *k : {"spotify_sp_dc", "spotify_sp_dc_source"})
        m_db->removeSetting(k);
    m_user = {};
}

void SpotifyWeb::connectCookie(const QString &raw, const QString &source, std::function<void(QString)> cb)
{
    // Valeur seule, ou « sp_dc=… » copié depuis les outils du navigateur.
    QString v = raw.trimmed();
    if (v.startsWith(QLatin1String("sp_dc="), Qt::CaseInsensitive))
        v = v.mid(6);
    v = v.section(';', 0, 0).trimmed();
    if (v.startsWith('"') && v.endsWith('"') && v.size() > 1)
        v = v.mid(1, v.size() - 2);
    if (v.isEmpty()) {
        cb(QStringLiteral("cookie sp_dc vide"));
        return;
    }
    fetchToken(v, [this, v, source, cb](Token t, QString err) {
        if (!err.isEmpty()) {
            cb(err);
            return;
        }
        m_db->setSetting("spotify_sp_dc", v);
        m_db->setSetting("spotify_sp_dc_source", source);
        m_user = t;
        cb({});
    });
}

QHash<int, QList<int>> SpotifyWeb::secrets() const
{
    QHash<int, QList<int>> out{{kSecretVersion, builtinSecret()}};
    const QJsonObject cached = parseJson(m_db->setting("spotify_totp_secrets").toUtf8());
    for (auto it = cached.begin(); it != cached.end(); ++it) {
        bool ok = false;
        const int version = it.key().toInt(&ok);
        QList<int> bytes;
        for (const QJsonValue &b : it.value().toArray())
            bytes << b.toInt();
        if (ok && !bytes.isEmpty())
            out.insert(version, bytes);
    }
    return out;
}

void SpotifyWeb::loadRemoteSecrets(std::function<void(bool)> cb)
{
    if (m_remoteSecretsLoaded) {
        cb(false);
        return;
    }
    m_remoteSecretsLoaded = true;
    QNetworkRequest req{QUrl(kSecretsUrl)};
    req.setHeader(QNetworkRequest::UserAgentHeader, kUa);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply *r = m_net.get(req);
    connect(r, &QNetworkReply::finished, this, [this, r, cb] {
        r->deleteLater();
        if (r->error() != QNetworkReply::NoError) {
            cb(false);
            return;
        }
        const QByteArray body = r->read(256 * 1024 + 1);
        if (body.size() > 256 * 1024) {
            cb(false);
            return;
        }
        const auto known = secrets().keys();
        const int before = known.isEmpty() ? 0 : *std::max_element(known.begin(), known.end());
        const QJsonObject dict = parseJson(body);
        // Format attendu : {"61": [44, 55, …], …} ; tout le reste est ignoré.
        QJsonObject valid = parseJson(m_db->setting("spotify_totp_secrets").toUtf8());
        int after = before;
        for (auto it = dict.begin(); it != dict.end(); ++it) {
            bool ok = false;
            const int version = it.key().toInt(&ok);
            const QJsonArray bytes = it.value().toArray();
            const bool allInts = !bytes.isEmpty() && bytes.size() <= 128
                                 && std::all_of(bytes.begin(), bytes.end(), [](const QJsonValue &b) {
                                        return b.isDouble() && b.toDouble() >= 0 && b.toDouble() < 256
                                               && b.toDouble() == b.toInt();
                                    });
            if (!ok || version <= 0 || !allInts)
                continue;
            valid.insert(it.key(), bytes);
            after = std::max(after, version);
        }
        if (!valid.isEmpty())
            m_db->setSetting("spotify_totp_secrets", QString::fromUtf8(QJsonDocument(valid).toJson(QJsonDocument::Compact)));
        cb(after > before);
    });
}

void SpotifyWeb::token(bool user, bool force, TokenCb cb)
{
    Token &t = user ? m_user : m_anon;
    if (!force && !t.access.isEmpty() && t.expiresMs > QDateTime::currentMSecsSinceEpoch() + 60000) {
        cb(t, {});
        return;
    }
    const QString spDc = user ? m_db->setting("spotify_sp_dc") : QString();
    if (user && spDc.isEmpty()) {
        cb({}, QStringLiteral("compte Spotify non connecté (Paramètres → Compte Spotify)"));
        return;
    }
    QList<TokenCb> &waiters = m_waiters[user ? 1 : 0];
    waiters.append(cb);
    if (waiters.size() > 1)
        return;  // une demande est déjà en cours
    fetchToken(spDc, [this, user](Token tok, QString err) {
        if (err.isEmpty())
            (user ? m_user : m_anon) = tok;
        for (const TokenCb &w : std::exchange(m_waiters[user ? 1 : 0], {}))
            w(tok, err);
    });
}

void SpotifyWeb::fetchToken(const QString &spDc, TokenCb cb)
{
    // Le code TOTP se calcule sur l'heure du serveur (en-tête Date) : une horloge
    // locale décalée de plus de 30 s le rendrait invalide.
    QNetworkRequest req{QUrl(kWebPlayer)};
    req.setHeader(QNetworkRequest::UserAgentHeader, kUa);
    QNetworkReply *r = m_net.head(req);
    connect(r, &QNetworkReply::finished, this, [this, r, spDc, cb] {
        r->deleteLater();
        qint64 now = httpDateSecs(r->rawHeader("Date"));
        if (now <= 0)
            now = QDateTime::currentSecsSinceEpoch();
        const auto versions = secrets().keys();
        const int newest = *std::max_element(versions.begin(), versions.end());
        requestToken(spDc, now, newest, spDc.isEmpty() ? QStringLiteral("init") : QStringLiteral("transport"), false, cb);
    });
}

void SpotifyWeb::requestToken(const QString &spDc, qint64 serverTime, int version, const QString &reason, bool remoteTried,
                              TokenCb cb)
{
    const QString code = spotifyTotp(secrets().value(version), serverTime);
    QUrl url(kTokenUrl);
    QUrlQuery q;
    q.addQueryItem("reason", reason);
    q.addQueryItem("productType", "web-player");
    q.addQueryItem("totp", code);
    q.addQueryItem("totpServer", code);
    q.addQueryItem("totpVer", QString::number(version));
    url.setQuery(q);
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, kUa);
    req.setRawHeader("Accept", "application/json");
    req.setRawHeader("Referer", kWebPlayer);
    req.setRawHeader("App-Platform", "WebPlayer");
    if (!spDc.isEmpty())
        req.setRawHeader("Cookie", "sp_dc=" + spDc.toLatin1());
    QNetworkReply *r = m_net.get(req);
    connect(r, &QNetworkReply::finished, this, [=, this] {
        r->deleteLater();
        const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QJsonObject v = parseJson(r->readAll());
        const QString access = v["accessToken"].toString();
        if (status == 200 && !access.isEmpty()) {
            if (!spDc.isEmpty() && v["isAnonymous"].toBool()) {
                // Le lecteur web essaie « transport », puis « init ».
                if (reason == QLatin1String("transport"))
                    requestToken(spDc, serverTime, version, QStringLiteral("init"), remoteTried, cb);
                else
                    cb({}, QStringLiteral("cookie Spotify expiré ou invalide : reconnectez-vous à open.spotify.com dans "
                                          "votre navigateur, puis de nouveau dans Orpheus (Paramètres)"));
                return;
            }
            Token t;
            t.access = access;
            t.clientId = v["clientId"].toString();
            t.expiresMs = qint64(v["accessTokenExpirationTimestampMs"].toDouble());
            if (t.expiresMs <= 0)
                t.expiresMs = QDateTime::currentMSecsSinceEpoch() + 30 * 60 * 1000;
            cb(t, {});
            return;
        }
        if (status == 0) {
            cb({}, QStringLiteral("Spotify injoignable : %1").arg(r->errorString()));
            return;
        }
        if (!spDc.isEmpty() && reason == QLatin1String("transport")) {
            requestToken(spDc, serverTime, version, QStringLiteral("init"), remoteTried, cb);
            return;
        }
        // Secret refusé : Spotify l'a peut-être changé ; la liste communautaire est consultée.
        if (!remoteTried) {
            loadRemoteSecrets([=, this](bool newer) {
                if (!newer) {
                    cb({}, QStringLiteral("Spotify a refusé la connexion du lecteur web (HTTP %1). Son fonctionnement a "
                                          "peut-être changé : mettez Orpheus à jour.").arg(status));
                    return;
                }
                const auto versions = secrets().keys();
                const int newest = *std::max_element(versions.begin(), versions.end());
                qInfo() << "Spotify : nouveau secret du lecteur web, version" << newest;
                requestToken(spDc, serverTime, newest, spDc.isEmpty() ? QStringLiteral("init") : QStringLiteral("transport"),
                             true, cb);
            });
            return;
        }
        cb({}, QStringLiteral("Spotify a refusé la connexion du lecteur web (HTTP %1). Son fonctionnement a peut-être "
                              "changé : mettez Orpheus à jour.").arg(status));
    });
}

// ---------- Requêtes GraphQL ----------

QString SpotifyWeb::hash(const QString &op) const
{
    const QString cached = parseJson(m_db->setting("spotify_gql_hashes").toUtf8())[op].toString();
    return cached.isEmpty() ? builtinHashes().value(op) : cached;
}

void SpotifyWeb::discoverHashes(std::function<void(QString)> cb)
{
    const QString fail = QStringLiteral("requêtes du lecteur web Spotify introuvables : mettez Orpheus à jour");
    QNetworkRequest req{QUrl(kWebPlayer)};
    req.setHeader(QNetworkRequest::UserAgentHeader, kUa);
    QNetworkReply *r = m_net.get(req);
    connect(r, &QNetworkReply::finished, this, [this, r, cb, fail] {
        r->deleteLater();
        static const QRegularExpression scriptRe(
            QStringLiteral(R"(<script[^>]+src=["']([^"']*/web-player/web-player\.[^"'/?]+\.js)["'])"));
        const auto m = scriptRe.match(QString::fromUtf8(r->readAll()));
        if (!m.hasMatch()) {
            cb(fail);
            return;
        }
        const QUrl mainJsUrl = QUrl(kWebPlayer).resolved(QUrl(m.captured(1)));
        QNetworkRequest jsReq{mainJsUrl};
        jsReq.setHeader(QNetworkRequest::UserAgentHeader, kUa);
        QNetworkReply *js = m_net.get(jsReq);
        connect(js, &QNetworkReply::finished, this, [this, js, mainJsUrl, cb, fail] {
            js->deleteLater();
            const QString mainSource = QString::fromUtf8(js->readAll());
            auto found = std::make_shared<QHash<QString, QString>>(pathfinderHashes(mainSource));
            auto persist = [this, found, cb, fail] {
                QJsonObject keep = parseJson(m_db->setting("spotify_gql_hashes").toUtf8());
                int added = 0;
                for (auto it = builtinHashes().cbegin(); it != builtinHashes().cend(); ++it) {
                    if (found->contains(it.key())) {
                        keep.insert(it.key(), found->value(it.key()));
                        ++added;
                    }
                }
                if (added == 0) {
                    cb(fail);
                    return;
                }
                m_db->setSetting("spotify_gql_hashes", QString::fromUtf8(QJsonDocument(keep).toJson(QJsonDocument::Compact)));
                cb({});
            };
            QList<QUrl> chunks = spotifySearchChunkUrls(mainSource, mainJsUrl);
            if (chunks.size() > 3)
                chunks = chunks.mid(0, 3);
            if (chunks.isEmpty()) {
                persist();
                return;
            }
            auto pending = std::make_shared<int>(int(chunks.size()));
            for (const QUrl &chunkUrl : std::as_const(chunks)) {
                QNetworkRequest creq{chunkUrl};
                creq.setHeader(QNetworkRequest::UserAgentHeader, kUa);
                QNetworkReply *cr = m_net.get(creq);
                connect(cr, &QNetworkReply::finished, this, [cr, found, pending, persist] {
                    cr->deleteLater();
                    if (cr->error() == QNetworkReply::NoError) {
                        const QHash<QString, QString> ch = pathfinderHashes(QString::fromUtf8(cr->readAll()));
                        for (auto it = ch.cbegin(); it != ch.cend(); ++it)
                            found->insert(it.key(), it.value());
                    }
                    if (--(*pending) == 0)
                        persist();
                });
            }
        });
    });
}

void SpotifyWeb::query(const QString &op, const QJsonObject &vars, bool user, JsonCb cb, int attempt, bool refreshed,
                       bool rediscovered)
{
    token(user, false, [=, this](Token tok, QString err) {
        if (!err.isEmpty()) {
            cb({}, err);
            return;
        }
        const QJsonObject body{
            {"variables", vars},
            {"operationName", op},
            {"extensions", QJsonObject{{"persistedQuery", QJsonObject{{"version", 1}, {"sha256Hash", hash(op)}}}}},
        };
        QNetworkRequest req{QUrl(kQueryUrl)};
        req.setHeader(QNetworkRequest::UserAgentHeader, kUa);
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json;charset=UTF-8");
        req.setRawHeader("Accept", "application/json");
        req.setRawHeader("App-Platform", "WebPlayer");
        req.setRawHeader("Authorization", "Bearer " + tok.access.toLatin1());
        if (!tok.clientId.isEmpty())
            req.setRawHeader("Client-Id", tok.clientId.toLatin1());
        QNetworkReply *r = m_net.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
        connect(r, &QNetworkReply::finished, this, [=, this] {
            r->deleteLater();
            const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QJsonObject v = parseJson(r->readAll());
            if (status == 401 && !refreshed) {
                token(user, true, [=, this](Token, QString e) {
                    if (!e.isEmpty())
                        cb({}, e);
                    else
                        query(op, vars, user, cb, attempt, true, rediscovered);
                });
                return;
            }
            if ((status == 429 || status >= 500 || status == 0) && attempt < 4) {
                int wait = r->rawHeader("Retry-After").toInt();
                if (wait <= 0)
                    wait = 1 << attempt;
                QTimer::singleShot(std::min(wait, 30) * 1000, this,
                                   [=, this] { query(op, vars, user, cb, attempt + 1, refreshed, rediscovered); });
                return;
            }
            QStringList messages;
            for (const QJsonValue &e : v["errors"].toArray())
                messages << e.toObject()["message"].toString();
            const QString msg = messages.join(" · ");
            // Empreinte périmée (Spotify répond 412) : relue dans le code actuel du lecteur, puis nouvel essai.
            if (!rediscovered
                && (status == 412 || status == 400 || status == 404 || msg.contains(QLatin1String("ersisted")))) {
                discoverHashes([=, this](QString e) {
                    if (!e.isEmpty())
                        cb({}, e);
                    else
                        query(op, vars, user, cb, attempt, refreshed, true);
                });
                return;
            }
            const QJsonObject data = v["data"].toObject();
            // Erreur sur un élément isolé (données partielles) : sans gravité. Racine absente : échec.
            const bool rootMissing =
                data.isEmpty() || std::all_of(data.begin(), data.end(), [](const QJsonValue &x) { return x.isNull(); });
            if (status != 200 || rootMissing) {
                if (msg.contains(QLatin1String("not authorized"), Qt::CaseInsensitive))
                    cb({}, user ? QStringLiteral("session Spotify expirée : reconnectez-vous (Paramètres → Compte Spotify)")
                                : QStringLiteral("compte Spotify requis (Paramètres → Compte Spotify)"));
                else
                    cb({}, QStringLiteral("lecteur web Spotify (%1) : %2")
                               .arg(status)
                               .arg(msg.isEmpty() ? r->errorString() : msg.left(200)));
                return;
            }
            cb(data, {});
        });
    });
}

void SpotifyWeb::pagedTracks(const QString &op, const QJsonObject &vars, bool user, int pageSize, PageParser parse, TracksCb cb)
{
    struct State {
        QList<Track> tracks;
        QString name;
        int offset = 0;
    };
    auto st = std::make_shared<State>();
    auto step = std::make_shared<std::function<void()>>();
    std::weak_ptr<std::function<void()>> weak = step;  // pas de cycle (fuite)
    *step = [=, this] {
        QJsonObject v = vars;
        v["offset"] = st->offset;
        v["limit"] = pageSize;
        query(op, v, user, [=, step = weak.lock()](QJsonObject data, QString err) {
            if (!err.isEmpty()) {
                cb(st->name, {}, err);
                return;
            }
            int total = -1, raw = 0;
            QString name, perr;
            const QList<Track> page = parse(data, &total, &raw, &name, &perr);
            if (!perr.isEmpty()) {
                cb(st->name, {}, perr);
                return;
            }
            if (st->name.isEmpty())
                st->name = name;
            st->tracks += page;
            st->offset += raw;
            if (raw > 0 && (total < 0 || st->offset < total) && st->offset < 20000)
                (*step)();
            else
                cb(st->name, st->tracks, {});
        });
    };
    (*step)();
}

void SpotifyWeb::playlistTracks(const QString &id, TracksCb cb)
{
    PageParser parse = [id](const QJsonObject &data, int *total, int *raw, QString *name, QString *error) {
        const QJsonObject p = data["playlistV2"].toObject();
        if (p["__typename"].toString() != QLatin1String("Playlist")) {
            *error = QStringLiteral("playlist introuvable ou privée (connectez le compte Spotify qui y a accès)");
            return QList<Track>();
        }
        *raw = int(p["content"].toObject()["items"].toArray().size());
        return pathfinderPlaylistTracks(p, total, name);
    };
    pagedTracks("fetchPlaylist", {{"uri", "spotify:playlist:" + id}, {"enableWatchFeedEntrypoint", false}}, isConnected(), 500,
                parse, [cb](QString name, QList<Track> tracks, QString err) {
                    cb(name.isEmpty() ? QStringLiteral("Playlist Spotify") : name, tracks, err);
                });
}

void SpotifyWeb::likedTracks(TracksCb cb)
{
    if (!isConnected()) {
        cb({}, {}, QStringLiteral("connectez votre compte Spotify (Paramètres) pour importer les titres likés"));
        return;
    }
    PageParser parse = [](const QJsonObject &data, int *total, int *raw, QString *, QString *error) {
        const QJsonObject page = data["me"].toObject()["library"].toObject()["tracks"].toObject();
        if (page.isEmpty()) {
            *error = QStringLiteral("titres likés illisibles (réponse Spotify inattendue)");
            return QList<Track>();
        }
        *raw = int(page["items"].toArray().size());
        return pathfinderLikedTracks(page, total);
    };
    // Pages de 50, comme le lecteur web.
    pagedTracks("fetchLibraryTracks", {}, true, 50, parse, [cb](QString, QList<Track> tracks, QString err) {
        cb(QStringLiteral("Titres likés (Spotify)"), tracks, err);
    });
}

void SpotifyWeb::playlists(std::function<void(QList<RemotePlaylist>, QString)> cb)
{
    if (!isConnected()) {
        cb({}, QStringLiteral("connectez votre compte Spotify (Paramètres)"));
        return;
    }
    libraryPage(true, std::make_shared<QList<RemotePlaylist>>(), 0, [cb](QList<RemotePlaylist> list, QString err) {
        if (!err.isEmpty()) {
            cb({}, err);
            return;
        }
        // « Titres likés » toujours proposés, en tête.
        const auto liked = std::find_if(list.begin(), list.end(), [](const RemotePlaylist &p) { return p.id == "liked"; });
        RemotePlaylist likedEntry{"liked", QStringLiteral("Titres likés"), "spotify:liked", -1};
        if (liked != list.end()) {
            likedEntry = *liked;
            list.erase(liked);
        }
        list.prepend(likedEntry);
        cb(list, {});
    });
}

void SpotifyWeb::libraryPage(bool flatten, std::shared_ptr<QList<RemotePlaylist>> acc, int offset,
                             std::function<void(QList<RemotePlaylist>, QString)> cb)
{
    // « flatten » : le contenu des dossiers est listé à plat (dossiers eux-mêmes ignorés).
    QJsonObject vars{
        {"filters", QJsonArray{"Playlists"}},
        {"order", QJsonValue::Null},
        {"textFilter", ""},
        {"features", QJsonArray{"LIKED_SONGS", "YOUR_EPISODES_V2", "PRERELEASES", "PRERELEASES_V2", "EVENTS"}},
        {"limit", 50},
        {"offset", offset},
        {"flatten", flatten},
        {"folderUri", QJsonValue::Null},
        {"includeFoldersWhenFlattening", true},
    };
    if (!flatten)
        vars["expandedFolders"] = QJsonArray();
    query("libraryV3", vars, true, [=, this](QJsonObject data, QString err) {
        const QJsonObject page = data["me"].toObject()["libraryV3"].toObject();
        if (err.isEmpty() && page["__typename"].toString() != QLatin1String("LibraryPage"))
            err = QStringLiteral("bibliothèque Spotify illisible (réponse inattendue)");
        if (!err.isEmpty()) {
            // Repli : liste « dépliée » comme l'affiche le lecteur web.
            if (flatten && offset == 0 && !err.contains(QLatin1String("expir")) && !err.contains(QLatin1String("non connecté")))
                libraryPage(false, acc, 0, cb);
            else
                cb({}, err);
            return;
        }
        int total = -1;
        *acc += pathfinderLibrary(page, &total);
        const int raw = int(page["items"].toArray().size());
        const int next = offset + raw;
        if (raw > 0 && (total < 0 || next < total) && next < 5000)
            libraryPage(flatten, acc, next, cb);
        else
            cb(*acc, {});
    });
}

QList<Track> parseSpotifyApiSearchTracks(const QJsonObject &root)
{
    QList<Track> out;
    for (const QJsonValue &v : root.value(QLatin1String("tracks")).toObject().value(QLatin1String("items")).toArray()) {
        const QJsonObject o = v.toObject();
        if (o.isEmpty() || o.value(QLatin1String("is_local")).toBool())
            continue;
        const QString title = o.value(QLatin1String("name")).toString().trimmed();
        if (title.isEmpty())
            continue;
        QStringList artists;
        for (const QJsonValue &av : o.value(QLatin1String("artists")).toArray()) {
            const QString n = av.toObject().value(QLatin1String("name")).toString().trimmed();
            if (!n.isEmpty())
                artists << n;
        }
        const QJsonObject album = o.value(QLatin1String("album")).toObject();
        Track t;
        t.title = title;
        t.artist = artists.join(QStringLiteral(", "));
        t.album = album.value(QLatin1String("name")).toString();
        t.duration = o.value(QLatin1String("duration_ms")).toDouble() / 1000.0;
        t.spotifyId = o.value(QLatin1String("id")).toString();
        for (const QJsonValue &iv : album.value(QLatin1String("images")).toArray()) {
            const QJsonObject img = iv.toObject();
            if (t.thumbnail.isEmpty() || img.value(QLatin1String("width")).toInt() == 300)
                t.thumbnail = img.value(QLatin1String("url")).toString();
        }
        out.append(t);
    }
    return out;
}

QList<Track> pathfinderSearchTracks(const QJsonObject &data)
{
    QList<Track> out;
    const QJsonArray items = data.value(QLatin1String("searchV2"))
                                 .toObject()
                                 .value(QLatin1String("tracksV2"))
                                 .toObject()
                                 .value(QLatin1String("items"))
                                 .toArray();
    for (const QJsonValue &v : items) {
        const QJsonObject d = v.toObject().value(QLatin1String("item")).toObject().value(QLatin1String("data")).toObject();
        if (auto t = trackFrom(d, {}))
            out.append(*t);
    }
    return out;
}

void SpotifyWeb::searchTracks(const QString &queryText, int limit, std::function<void(QList<Track>, QString)> cb)
{
    const QString qText = queryText.trimmed();
    if (qText.isEmpty()) {
        cb({}, {});
        return;
    }
    const int cappedLimit = qBound(1, limit, 50);
    const QJsonObject vars{
        {"searchTerm", qText},
        {"offset", 0},
        {"limit", cappedLimit},
        {"numberOfTopResults", 5},
        {"includeAudiobooks", false},
        {"includeArtistHasConcertsField", false},
        {"includePreReleases", false},
        {"includeLocalConcertsField", false},
        {"includeAuthors", false},
    };
    const bool preferUser = isConnected();

    auto runDesktop = [this, vars, preferUser, cb](bool useUser, const QString &prevErr) {
        query(QStringLiteral("searchDesktop"), vars, useUser, [this, vars, useUser, prevErr, cb](QJsonObject data, QString err) {
            if (err.isEmpty()) {
                cb(pathfinderSearchTracks(data), {});
                return;
            }
            if (useUser) {
                query(QStringLiteral("searchDesktop"), vars, false, [prevErr, cb](QJsonObject anonData, QString anonErr) {
                    if (anonErr.isEmpty())
                        cb(pathfinderSearchTracks(anonData), {});
                    else
                        cb({}, anonErr.isEmpty() ? prevErr : anonErr);
                });
                return;
            }
            cb({}, err.isEmpty() ? prevErr : err);
        });
    };

    query(QStringLiteral("searchTracks"), vars, preferUser, [this, vars, preferUser, cb, runDesktop](QJsonObject data, QString err) {
        if (err.isEmpty()) {
            const QList<Track> parsed = pathfinderSearchTracks(data);
            if (!parsed.isEmpty()) {
                cb(parsed, {});
                return;
            }
            runDesktop(preferUser, {});
            return;
        }
        if (preferUser) {
            query(QStringLiteral("searchTracks"), vars, false, [err, cb, runDesktop](QJsonObject anonData, QString anonErr) {
                if (anonErr.isEmpty()) {
                    const QList<Track> parsed = pathfinderSearchTracks(anonData);
                    if (!parsed.isEmpty()) {
                        cb(parsed, {});
                        return;
                    }
                    runDesktop(false, {});
                    return;
                }
                runDesktop(false, anonErr.isEmpty() ? err : anonErr);
            });
            return;
        }
        runDesktop(false, err);
    });
}

SpotifySearchCatalog pathfinderSearchCatalog(const QJsonObject &data)
{
    SpotifySearchCatalog out;
    out.tracks = pathfinderSearchTracks(data);
    const QJsonObject sv2 = data.value(QLatin1String("searchV2")).toObject();

    for (const QJsonValue &v : sv2.value(QLatin1String("artists")).toObject().value(QLatin1String("items")).toArray()) {
        const QJsonObject d = v.toObject().value(QLatin1String("data")).toObject();
        const QString id = spotifyIdFromUri(d.value(QLatin1String("uri")).toString(), QLatin1String("spotify:artist:"));
        const QString name = d.value(QLatin1String("profile")).toObject().value(QLatin1String("name")).toString().trimmed();
        if (id.isEmpty() || name.isEmpty())
            continue;
        const QJsonArray sources = d.value(QLatin1String("visuals")).toObject()
                                       .value(QLatin1String("avatarImage")).toObject()
                                       .value(QLatin1String("sources")).toArray();
        out.artists.append({id, name, pickImageUrl(sources, 320)});
    }

    for (const QJsonValue &v : sv2.value(QLatin1String("albumsV2")).toObject().value(QLatin1String("items")).toArray()) {
        const QJsonObject d = v.toObject().value(QLatin1String("data")).toObject();
        const QString id = spotifyIdFromUri(d.value(QLatin1String("uri")).toString(), QLatin1String("spotify:album:"));
        const QString name = d.value(QLatin1String("name")).toString().trimmed();
        if (id.isEmpty() || name.isEmpty())
            continue;
        QString artistId;
        const QString artist = joinArtistNames(d.value(QLatin1String("artists")).toObject().value(QLatin1String("items")).toArray(), &artistId);
        const QString cover = pickImageUrl(d.value(QLatin1String("coverArt")).toObject().value(QLatin1String("sources")).toArray(), 300);
        const int yearNum = d.value(QLatin1String("date")).toObject().value(QLatin1String("year")).toInt();
        const QString year = yearNum > 0 ? QString::number(yearNum) : QString();
        out.albums.append({id, name, artist, artistId, cover, year, QStringLiteral("Album"), 0});
    }

    for (const QJsonValue &v : sv2.value(QLatin1String("playlists")).toObject().value(QLatin1String("items")).toArray()) {
        const QJsonObject d = v.toObject().value(QLatin1String("data")).toObject();
        const QString id = spotifyIdFromUri(d.value(QLatin1String("uri")).toString(), QLatin1String("spotify:playlist:"));
        const QString name = d.value(QLatin1String("name")).toString().trimmed();
        if (id.isEmpty() || name.isEmpty())
            continue;
        const QString owner = d.value(QLatin1String("ownerV2")).toObject()
                                  .value(QLatin1String("data")).toObject()
                                  .value(QLatin1String("name")).toString().trimmed();
        QString cover;
        const QJsonArray imgItems = d.value(QLatin1String("images")).toObject().value(QLatin1String("items")).toArray();
        if (!imgItems.isEmpty())
            cover = pickImageUrl(imgItems.first().toObject().value(QLatin1String("sources")).toArray(), 300);
        out.playlists.append({id, name, owner, cover});
    }
    return out;
}

SpotifyArtistOverview pathfinderArtistOverview(const QJsonObject &data)
{
    SpotifyArtistOverview out;
    const QJsonObject au = data.value(QLatin1String("artistUnion")).toObject();
    if (au.isEmpty())
        return out;
    out.id = spotifyIdFromUri(au.value(QLatin1String("uri")).toString(), QLatin1String("spotify:artist:"));
    out.name = au.value(QLatin1String("profile")).toObject().value(QLatin1String("name")).toString().trimmed();
    out.image = pickImageUrl(au.value(QLatin1String("visuals")).toObject()
                                 .value(QLatin1String("avatarImage")).toObject()
                                 .value(QLatin1String("sources")).toArray(),
                             640);
    out.monthlyListeners = static_cast<qint64>(
        au.value(QLatin1String("stats")).toObject().value(QLatin1String("monthlyListeners")).toDouble());

    const QJsonObject disc = au.value(QLatin1String("discography")).toObject();
    for (const QJsonValue &v : disc.value(QLatin1String("topTracks")).toObject().value(QLatin1String("items")).toArray()) {
        const QJsonObject tr = v.toObject().value(QLatin1String("track")).toObject();
        const QString spId = spotifyIdFromUri(tr.value(QLatin1String("uri")).toString(), QLatin1String("spotify:track:"));
        const QString title = tr.value(QLatin1String("name")).toString().trimmed();
        if (spId.isEmpty() || title.isEmpty())
            continue;
        Track t;
        t.spotifyId = spId;
        t.title = title;
        t.artist = joinArtistNames(tr.value(QLatin1String("artists")).toObject().value(QLatin1String("items")).toArray());
        if (t.artist.isEmpty())
            t.artist = out.name;
        const QJsonObject alb = tr.value(QLatin1String("albumOfTrack")).toObject();
        t.album = alb.value(QLatin1String("name")).toString().trimmed();
        t.thumbnail = pickImageUrl(alb.value(QLatin1String("coverArt")).toObject().value(QLatin1String("sources")).toArray(), 300);
        t.duration = tr.value(QLatin1String("duration")).toObject().value(QLatin1String("totalMilliseconds")).toDouble() / 1000.0;
        t.state = QStringLiteral("remote");
        out.topTracks.append(t);
    }

    auto parseReleaseGroup = [&out](const QJsonArray &items, const QString &defaultKind) {
        QList<SpotifyAlbumSummary> list;
        for (const QJsonValue &gv : items) {
            for (const QJsonValue &rv : gv.toObject().value(QLatin1String("releases")).toObject().value(QLatin1String("items")).toArray()) {
                const QJsonObject rel = rv.toObject();
                const QString id = spotifyIdFromUri(rel.value(QLatin1String("uri")).toString(), QLatin1String("spotify:album:"));
                const QString name = rel.value(QLatin1String("name")).toString().trimmed();
                if (id.isEmpty() || name.isEmpty())
                    continue;
                const QString cover = pickImageUrl(rel.value(QLatin1String("coverArt")).toObject().value(QLatin1String("sources")).toArray(), 300);
                const int yearNum = rel.value(QLatin1String("date")).toObject().value(QLatin1String("year")).toInt();
                const QString year = yearNum > 0 ? QString::number(yearNum) : QString();
                const QString rawType = rel.value(QLatin1String("type")).toString();
                const QString kind = rawType.isEmpty() ? defaultKind : releaseTypeLabel(rawType);
                const int trackCount = rel.value(QLatin1String("tracks")).toObject().value(QLatin1String("totalCount")).toInt();
                list.append({id, name, out.name, out.id, cover, year, kind, trackCount});
            }
        }
        return list;
    };

    out.albums = parseReleaseGroup(disc.value(QLatin1String("albums")).toObject().value(QLatin1String("items")).toArray(), QStringLiteral("Album"));
    out.singles = parseReleaseGroup(disc.value(QLatin1String("singles")).toObject().value(QLatin1String("items")).toArray(), QStringLiteral("Single"));
    return out;
}

SpotifyAlbumDetail pathfinderAlbumDetail(const QJsonObject &data)
{
    SpotifyAlbumDetail out;
    const QJsonObject au = data.value(QLatin1String("albumUnion")).toObject();
    if (au.isEmpty())
        return out;
    out.id = spotifyIdFromUri(au.value(QLatin1String("uri")).toString(), QLatin1String("spotify:album:"));
    out.name = au.value(QLatin1String("name")).toString().trimmed();
    const QJsonObject dateObj = au.value(QLatin1String("date")).toObject();
    const QString iso = dateObj.value(QLatin1String("isoString")).toString().trimmed();
    if (iso.size() >= 4)
        out.year = iso.left(4);
    else if (dateObj.value(QLatin1String("year")).toInt() > 0)
        out.year = QString::number(dateObj.value(QLatin1String("year")).toInt());
    out.kind = releaseTypeLabel(au.value(QLatin1String("type")).toString());
    out.cover = pickImageUrl(au.value(QLatin1String("coverArt")).toObject().value(QLatin1String("sources")).toArray(), 300);
    out.artist = joinArtistNames(au.value(QLatin1String("artists")).toObject().value(QLatin1String("items")).toArray(), &out.artistId);

    const QJsonObject tracksObj = au.value(QLatin1String("tracksV2")).isObject()
                                      ? au.value(QLatin1String("tracksV2")).toObject()
                                      : au.value(QLatin1String("tracks")).toObject();
    for (const QJsonValue &v : tracksObj.value(QLatin1String("items")).toArray()) {
        const QJsonObject tr = v.toObject().value(QLatin1String("track")).toObject();
        const QString spId = spotifyIdFromUri(tr.value(QLatin1String("uri")).toString(), QLatin1String("spotify:track:"));
        const QString title = tr.value(QLatin1String("name")).toString().trimmed();
        if (spId.isEmpty() || title.isEmpty())
            continue;
        Track t;
        t.spotifyId = spId;
        t.title = title;
        t.artist = joinArtistNames(tr.value(QLatin1String("artists")).toObject().value(QLatin1String("items")).toArray());
        if (t.artist.isEmpty())
            t.artist = out.artist;
        t.album = out.name;
        t.thumbnail = out.cover;
        t.duration = tr.value(QLatin1String("duration")).toObject().value(QLatin1String("totalMilliseconds")).toDouble() / 1000.0;
        t.state = QStringLiteral("remote");
        out.tracks.append(t);
    }
    return out;
}

void SpotifyWeb::searchCatalog(const QString &queryText, int limit,
                               std::function<void(SpotifySearchCatalog, QString)> cb)
{
    const QString qText = queryText.trimmed();
    if (qText.isEmpty()) {
        cb({}, {});
        return;
    }
    const int cappedLimit = qBound(1, limit, 50);
    const QJsonObject vars{
        {"searchTerm", qText},
        {"offset", 0},
        {"limit", cappedLimit},
        {"numberOfTopResults", 5},
        {"includeAudiobooks", false},
        {"includeArtistHasConcertsField", false},
        {"includePreReleases", false},
        {"includeLocalConcertsField", false},
        {"includeAuthors", false},
    };
    const bool preferUser = isConnected();
    auto handle = [this, qText, cappedLimit, cb](QJsonObject data, QString err) {
        if (!err.isEmpty()) {
            cb({}, err);
            return;
        }
        SpotifySearchCatalog cat = pathfinderSearchCatalog(data);
        if (cat.tracks.isEmpty()) {
            searchTracks(qText, cappedLimit, [cat, cb](QList<Track> tracks, QString) mutable {
                cat.tracks = tracks;
                cb(cat, {});
            });
            return;
        }
        cb(cat, {});
    };
    query(QStringLiteral("searchDesktop"), vars, preferUser, [this, vars, preferUser, cb, handle](QJsonObject data, QString err) {
        if (err.isEmpty() || !preferUser) {
            handle(data, err);
            return;
        }
        query(QStringLiteral("searchDesktop"), vars, false, handle);
    });
}

void SpotifyWeb::artistOverview(const QString &artistId, std::function<void(SpotifyArtistOverview, QString)> cb)
{
    const QString id = artistId.trimmed();
    if (id.isEmpty()) {
        cb({}, QStringLiteral("identifiant d'artiste manquant"));
        return;
    }
    const QJsonObject vars{
        {"uri", QStringLiteral("spotify:artist:") + id},
        {"locale", QStringLiteral("fr")},
        {"includePrerelease", false},
    };
    const bool preferUser = isConnected();
    auto handle = [cb](QJsonObject data, QString err) {
        if (!err.isEmpty()) {
            cb({}, err);
            return;
        }
        const SpotifyArtistOverview ov = pathfinderArtistOverview(data);
        if (ov.name.isEmpty())
            cb({}, QStringLiteral("artiste introuvable sur Spotify"));
        else
            cb(ov, {});
    };
    query(QStringLiteral("queryArtistOverview"), vars, preferUser, [this, vars, preferUser, handle](QJsonObject data, QString err) {
        if (err.isEmpty() || !preferUser) {
            handle(data, err);
            return;
        }
        query(QStringLiteral("queryArtistOverview"), vars, false, handle);
    });
}

void SpotifyWeb::albumDetail(const QString &albumId, std::function<void(SpotifyAlbumDetail, QString)> cb)
{
    const QString id = albumId.trimmed();
    if (id.isEmpty()) {
        cb({}, QStringLiteral("identifiant d'album manquant"));
        return;
    }
    const QJsonObject vars{
        {"uri", QStringLiteral("spotify:album:") + id},
        {"locale", QStringLiteral("fr")},
        {"offset", 0},
        {"limit", 100},
    };
    const bool preferUser = isConnected();
    auto handle = [cb](QJsonObject data, QString err) {
        if (!err.isEmpty()) {
            cb({}, err);
            return;
        }
        const SpotifyAlbumDetail det = pathfinderAlbumDetail(data);
        if (det.name.isEmpty())
            cb({}, QStringLiteral("album introuvable sur Spotify"));
        else
            cb(det, {});
    };
    query(QStringLiteral("getAlbum"), vars, preferUser, [this, vars, preferUser, handle](QJsonObject data, QString err) {
        if (err.isEmpty() || !preferUser) {
            handle(data, err);
            return;
        }
        query(QStringLiteral("getAlbum"), vars, false, handle);
    });
}
