#include "InnerTube.h"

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
constexpr char kAndroidVrUa[] =
    "com.google.android.apps.youtube.vr.oculus/1.65.10 (Linux; U; Android 12L; eureka-user Build/SQ3A.220605.009.A1) gzip";
constexpr char kIosYtUa[] =
    "com.google.ios.youtube/20.10.4 (iPhone16,2; U; CPU iOS 18_3_2 like Mac OS X)";
constexpr int kMaxPlaylistPages = 15;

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

QJsonObject InnerTube::ClientProfile::clientContext() const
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
    return QJsonObject{{QStringLiteral("client"), c}};
}

QNetworkReply *InnerTube::postJson(const QString &endpoint, const QJsonObject &body,
                                   const QString &userAgent, int timeoutMs)
{
    QNetworkRequest req(QUrl(QString::fromLatin1(kBaseUrl) + endpoint + QStringLiteral("?prettyPrint=false")));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setHeader(QNetworkRequest::UserAgentHeader, userAgent);
    req.setRawHeader("Accept-Language", "fr-FR,fr;q=0.9,en;q=0.8");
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

void InnerTube::tryPlayerClient(const QString &ytId, int clientIdx, const QString &lastError, StreamCb cb)
{
    static const QList<ClientProfile> kClients = {
        {QStringLiteral("ANDROID_VR"), QString::fromLatin1(kAndroidVrUa),
         "Oculus", "Quest 3", "Android", "12L", "1.65.10", 32},
        {QStringLiteral("IOS"), QString::fromLatin1(kIosYtUa),
         "Apple", "iPhone16,2", "iPhone", "18.3.2.22D82", "20.10.4", 0},
    };
    if (clientIdx >= kClients.size()) {
        AudioStream err;
        err.error = lastError.isEmpty() ? QStringLiteral("aucun flux audio disponible") : lastError;
        cb(err);
        return;
    }
    const ClientProfile &profile = kClients[clientIdx];
    const QJsonObject body{
        {QStringLiteral("context"), profile.clientContext()},
        {QStringLiteral("videoId"), ytId},
        {QStringLiteral("contentCheckOk"), true},
        {QStringLiteral("racyCheckOk"), true},
    };
    QNetworkReply *reply = postJson(QStringLiteral("player"), body, profile.userAgent);
    connect(reply, &QNetworkReply::finished, this, [this, reply, ytId, clientIdx, profile, cb] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            tryPlayerClient(ytId, clientIdx + 1, reply->errorString(), cb);
            return;
        }
        const AudioStream parsed = parsePlayerJson(reply->readAll(), profile.userAgent);
        if (!parsed.url.isEmpty()) {
            cb(parsed);
            return;
        }
        tryPlayerClient(ytId, clientIdx + 1, parsed.error, cb);
    });
}
