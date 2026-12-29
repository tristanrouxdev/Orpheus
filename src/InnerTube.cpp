#include "InnerTube.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSet>
#include <QUrl>
#include <QUrlQuery>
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

void InnerTube::resolveAudio(const QString &ytId, StreamCb cb)
{
    if (ytId.isEmpty()) {
        AudioStream err;
        err.error = QStringLiteral("identifiant YouTube manquant");
        cb(err);
        return;
    }
    tryPlayerClient(ytId, 0, {}, std::move(cb));
}

void InnerTube::ensureVisitorData(const ClientProfile &profile, std::function<void(QString)> cb)
{
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    const auto it = m_visitorCache.constFind(profile.name);
    if (it != m_visitorCache.cend() && !it->first.isEmpty() && now - it->second < kVisitorTtlSecs) {
        cb(it->first);
        return;
    }
    const QJsonObject body{
        {QStringLiteral("context"), QJsonObject{
            {QStringLiteral("client"), QJsonObject{
                {QStringLiteral("clientName"), profile.name},
                {QStringLiteral("clientVersion"), QString::fromLatin1(profile.clientVersion)},
            }},
        }},
    };
    QNetworkReply *reply = postJson(QStringLiteral("visitor_id"), body, profile.userAgent, 6000);
    connect(reply, &QNetworkReply::finished, this, [this, reply, clientName = profile.name, cb] {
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
        cb(vd);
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

void InnerTube::tryPlayerClient(const QString &ytId, int clientIdx, const QString &lastError, StreamCb cb)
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
    ensureVisitorData(profile, [this, ytId, clientIdx, profile, cb](QString visitorData) {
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
        connect(reply, &QNetworkReply::finished, this, [this, reply, ytId, clientIdx, profile, cb] {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                tryPlayerClient(ytId, clientIdx + 1, reply->errorString(), cb);
                return;
            }
            const AudioStream parsed = parsePlayerJson(reply->readAll(), profile.userAgent);
            if (parsed.url.isEmpty()) {
                tryPlayerClient(ytId, clientIdx + 1, parsed.error, cb);
                return;
            }
            if (parsed.isHls) {
                cb(parsed);
                return;
            }
            verifyStream(parsed, [this, ytId, clientIdx, parsed, cb](bool ok) {
                if (ok)
                    cb(parsed);
                else
                    tryPlayerClient(ytId, clientIdx + 1, QStringLiteral("flux audio refusé (403)"), cb);
            });
        });
    });
}
