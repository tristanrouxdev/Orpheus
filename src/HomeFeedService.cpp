#include "HomeFeedService.h"

#include <QDate>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSet>
#include <QUrl>
#include <QUrlQuery>
#include <algorithm>

#include "Matcher.h"

namespace {

constexpr qint64 kCacheTtlSecs = 6 * 3600;
constexpr int kRequestTimeoutMs = 8000;
const char *kCacheKey = "home_feed_cache_v1";
const char *kUa = "Orpheus/1.3 (+https://github.com/tristanrouxdev/Orpheus)";

QString trackCoverFromPaths(const Track &t, const Paths *paths)
{
    if (paths && !t.ytId.isEmpty()) {
        const QString local = paths->coverFile(t.ytId);
        if (QFileInfo::exists(local))
            return QUrl::fromLocalFile(local).toString();
    }
    if (t.thumbnail.startsWith(QLatin1String("http")))
        return t.thumbnail;
    if (t.isDeviceLocal())
        return {};
    return t.ytId.isEmpty() ? QString() : thumbUrl(t.ytId);
}

QVariantMap trackToVariant(const Track &t, const Paths *paths)
{
    return {
        {"id", t.id},
        {"ytId", t.ytId},
        {"title", t.title},
        {"artist", t.artist},
        {"album", t.album},
        {"duration", t.duration},
        {"thumbnail", t.thumbnail},
        {"cover", trackCoverFromPaths(t, paths)},
        {"state", t.state},
    };
}

Track trackFromVariant(const QVariantMap &m)
{
    Track t;
    t.id = m.value("id").toLongLong();
    t.ytId = m.value("ytId").toString();
    t.title = m.value("title").toString();
    t.artist = m.value("artist").toString();
    t.album = m.value("album").toString();
    t.duration = m.value("duration").toDouble();
    t.thumbnail = m.value("thumbnail").toString();
    if (t.thumbnail.isEmpty())
        t.thumbnail = m.value("cover").toString();
    t.state = m.value("state", QStringLiteral("remote")).toString();
    return t;
}

QJsonObject trackToJson(const Track &t)
{
    return {
        {"title", t.title},
        {"artist", t.artist},
        {"album", t.album},
        {"duration", t.duration},
        {"thumbnail", t.thumbnail},
    };
}

Track trackFromJson(const QJsonObject &o)
{
    Track t;
    t.title = o.value("title").toString();
    t.artist = o.value("artist").toString();
    t.album = o.value("album").toString();
    t.duration = o.value("duration").toDouble();
    t.thumbnail = o.value("thumbnail").toString();
    t.state = QStringLiteral("remote");
    return t;
}

QString accentForKey(const QString &key)
{
    static const char *kPalette[] = {"#1E3264", "#8D67AB", "#E13300", "#006450", "#B02897", "#477D95", "#BA5D07", "#27856A"};
    const uint idx = qHash(key) % uint(std::size(kPalette));
    return QString::fromLatin1(kPalette[idx]);
}

void rotateDaily(QList<Track> &list)
{
    if (list.size() <= 1)
        return;
    const qint64 day = QDate::currentDate().toJulianDay();
    const int offset = int(day % list.size());
    std::rotate(list.begin(), list.begin() + offset, list.end());
}

QString recordKindLabel(const QString &raw)
{
    const QString k = raw.toLower();
    if (k == QLatin1String("single"))
        return QStringLiteral("Single");
    if (k == QLatin1String("ep"))
        return QStringLiteral("EP");
    return QStringLiteral("Album");
}

QString upgradeAppleArtwork(const QString &url)
{
    QString out = url;
    out.replace(QLatin1String("100x100bb"), QStringLiteral("300x300bb"));
    out.replace(QLatin1String("200x200bb"), QStringLiteral("300x300bb"));
    return out;
}

}  // namespace

HomeFeedService::HomeFeedService(Database *db, const Paths *paths, QObject *parent)
    : QObject(parent), m_db(db), m_paths(paths), m_recents(paths), m_dailyRecs(paths), m_favorites(paths), m_hits(paths)
{
    m_net.setTransferTimeout(kRequestTimeoutMs);
    loadCache();
}

// ---------- Helpers purs ----------

QList<Track> HomeFeedService::parseDeezerTracks(const QByteArray &json)
{
    QList<Track> out;
    const QJsonArray arr = QJsonDocument::fromJson(json).object().value("data").toArray();
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        const QString title = o.value("title").toString().trimmed();
        if (title.isEmpty())
            continue;
        Track t;
        t.title = title;
        t.artist = o.value("artist").toObject().value("name").toString().trimmed();
        const QJsonObject alb = o.value("album").toObject();
        t.album = alb.value("title").toString().trimmed();
        t.duration = o.value("duration").toDouble();
        t.thumbnail = alb.value("cover_medium").toString(alb.value("cover").toString());
        t.state = QStringLiteral("remote");
        out.append(t);
    }
    return out;
}

QVariantList HomeFeedService::parseDeezerAlbums(const QByteArray &json)
{
    QVariantList out;
    const QJsonArray arr = QJsonDocument::fromJson(json).object().value("data").toArray();
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        const QString title = o.value("title").toString().trimmed();
        if (title.isEmpty())
            continue;
        const qint64 albumId = o.value("id").toVariant().toLongLong();
        const QString artist = o.value("artist").toObject().value("name").toString().trimmed();
        const QString cover = o.value("cover_medium").toString(o.value("cover").toString());
        const QString releaseDate = o.value("release_date").toString();
        const QString kind = recordKindLabel(o.value("record_type").toString());
        out.append(QVariantMap{
            {"albumId", albumId},
            {"title", title},
            {"artist", artist},
            {"cover", cover},
            {"releaseDate", releaseDate},
            {"year", releaseDate.left(4)},
            {"kind", kind},
            {"searchQuery", (artist + ' ' + title).simplified()},
        });
    }
    return out;
}

QVariantMap HomeFeedService::parseDeezerArtist(const QByteArray &json)
{
    const QJsonArray arr = QJsonDocument::fromJson(json).object().value("data").toArray();
    if (arr.isEmpty())
        return {};
    const QJsonObject o = arr.first().toObject();
    const qint64 id = o.value("id").toVariant().toLongLong();
    if (id <= 0)
        return {};
    return {
        {"artistId", id},
        {"name", o.value("name").toString().trimmed()},
        {"cover", o.value("picture_medium").toString(o.value("picture").toString())},
    };
}

QVariantList HomeFeedService::parseAppleRssAlbums(const QByteArray &json)
{
    QVariantList out;
    const QJsonArray arr = QJsonDocument::fromJson(json).object().value("feed").toObject().value("results").toArray();
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        const QString title = o.value("name").toString().trimmed();
        const QString artist = o.value("artistName").toString().trimmed();
        if (title.isEmpty())
            continue;
        const QString releaseDate = o.value("releaseDate").toString();
        out.append(QVariantMap{
            {"albumId", 0},
            {"title", title},
            {"artist", artist},
            {"cover", upgradeAppleArtwork(o.value("artworkUrl100").toString())},
            {"releaseDate", releaseDate},
            {"year", releaseDate.left(4)},
            {"kind", QStringLiteral("Album")},
            {"searchQuery", (artist + ' ' + title).simplified()},
        });
    }
    return out;
}

QVariantMap HomeFeedService::pickLatestRelease(const QVariantList &albums)
{
    QVariantMap best;
    QString bestDate;
    for (const QVariant &v : albums) {
        const QVariantMap m = v.toMap();
        if (m.value("title").toString().isEmpty())
            continue;
        const QString d = m.value("releaseDate").toString();
        if (best.isEmpty() || (!d.isEmpty() && d > bestDate)) {
            best = m;
            bestDate = d;
        }
    }
    return best;
}

QVariantList HomeFeedService::buildLocalMixes(const QList<Track> &library, const Paths *paths)
{
    QVariantList out;
    if (library.isEmpty())
        return out;

    // 1. Mix par style dominant (jusqu'à 4).
    QHash<QString, QList<Track>> byStyle;
    QHash<QString, QString> styleDisplay;
    for (const Track &t : library) {
        for (const QString &s : t.styles) {
            const QString k = s.trimmed().toLower();
            if (k.isEmpty())
                continue;
            if (!styleDisplay.contains(k))
                styleDisplay.insert(k, s.trimmed());
            byStyle[k].append(t);
        }
    }
    QList<QString> styleKeys = byStyle.keys();
    std::sort(styleKeys.begin(), styleKeys.end(), [&](const QString &a, const QString &b) {
        return byStyle[a].size() > byStyle[b].size();
    });

    for (const QString &k : styleKeys) {
        if (out.size() >= 4)
            break;
        const QList<Track> &list = byStyle[k];
        if (list.size() < 2)
            continue;
        QStringList covers;
        QStringList artists;
        QSet<QString> seenArtists;
        QVariantList trackMaps;
        for (const Track &t : list) {
            if (trackMaps.size() >= 25)
                break;
            trackMaps.append(trackToVariant(t, paths));
            const QString c = trackCoverFromPaths(t, paths);
            if (!c.isEmpty() && !covers.contains(c) && covers.size() < 4)
                covers.append(c);
            const QString pa = Matcher::primaryArtist(t.artist);
            if (!pa.isEmpty() && !seenArtists.contains(pa.toLower()) && artists.size() < 3) {
                seenArtists.insert(pa.toLower());
                artists.append(pa);
            }
        }
        const QString title = QStringLiteral("Mix ") + styleDisplay.value(k);
        out.append(QVariantMap{
            {"id", QStringLiteral("style:") + k},
            {"title", title},
            {"subtitle", artists.isEmpty() ? QStringLiteral("%1 titres").arg(list.size()) : artists.join(QStringLiteral(", "))},
            {"accentColor", accentForKey(title)},
            {"cover", covers.isEmpty() ? QString() : covers.first()},
            {"covers", covers},
            {"tracks", trackMaps},
        });
    }

    // 2. Mix par artiste principal (complète jusqu'à 6).
    QHash<QString, QList<Track>> byArtist;
    QHash<QString, QString> artistDisplay;
    for (const Track &t : library) {
        const QString pa = Matcher::primaryArtist(t.artist).trimmed();
        if (pa.isEmpty())
            continue;
        const QString k = pa.toLower();
        if (!artistDisplay.contains(k))
            artistDisplay.insert(k, pa);
        byArtist[k].append(t);
    }
    QList<QString> artistKeys = byArtist.keys();
    std::sort(artistKeys.begin(), artistKeys.end(), [&](const QString &a, const QString &b) {
        return byArtist[a].size() > byArtist[b].size();
    });
    for (const QString &k : artistKeys) {
        if (out.size() >= 6)
            break;
        const QList<Track> &list = byArtist[k];
        if (list.size() < 2)
            continue;
        QStringList covers;
        QVariantList trackMaps;
        for (const Track &t : list) {
            if (trackMaps.size() >= 25)
                break;
            trackMaps.append(trackToVariant(t, paths));
            const QString c = trackCoverFromPaths(t, paths);
            if (!c.isEmpty() && !covers.contains(c) && covers.size() < 4)
                covers.append(c);
        }
        const QString name = artistDisplay.value(k);
        const QString title = QStringLiteral("Mix ") + name;
        out.append(QVariantMap{
            {"id", QStringLiteral("artist:") + k},
            {"title", title},
            {"subtitle", QStringLiteral("%1 titres de votre bibliothèque").arg(list.size())},
            {"accentColor", accentForKey(title)},
            {"cover", covers.isEmpty() ? QString() : covers.first()},
            {"covers", covers},
            {"tracks", trackMaps},
        });
    }
    return out;
}

QVariantList HomeFeedService::buildLocalAlbums(const QList<Track> &library, const Paths *paths)
{
    QHash<QString, QList<Track>> grouped;
    QHash<QString, QPair<QString, QString>> meta;  // key -> (album, artist)
    for (const Track &t : library) {
        const QString alb = t.album.trimmed();
        if (alb.isEmpty())
            continue;
        const QString pa = Matcher::primaryArtist(t.artist).trimmed();
        const QString key = Matcher::normalize(pa + ' ' + alb);
        if (key.isEmpty())
            continue;
        if (!meta.contains(key))
            meta.insert(key, {alb, pa});
        grouped[key].append(t);
    }

    QList<QString> keys = grouped.keys();
    std::sort(keys.begin(), keys.end(), [&](const QString &a, const QString &b) {
        return grouped[a].size() > grouped[b].size();
    });

    QVariantList out;
    for (const QString &k : keys) {
        if (out.size() >= 10)
            break;
        const QList<Track> &list = grouped[k];
        if (list.size() < 2)
            continue;
        QString cover;
        QVariantList trackMaps;
        for (const Track &t : list) {
            trackMaps.append(trackToVariant(t, paths));
            if (cover.isEmpty())
                cover = trackCoverFromPaths(t, paths);
        }
        const auto [alb, art] = meta.value(k);
        out.append(QVariantMap{
            {"albumId", 0},
            {"title", alb},
            {"artist", art},
            {"cover", cover},
            {"year", QString()},
            {"kind", QStringLiteral("Album")},
            {"tracks", trackMaps},
        });
    }
    return out;
}

QVariantList HomeFeedService::buildFavoriteArtists(const QList<TopArtist> &top, const QList<Track> &library,
                                                   const Paths *paths)
{
    QVariantList out;
    QSet<QString> seen;

    auto fallbackCover = [&](const QString &name) -> QString {
        const QString key = Matcher::normalize(name);
        for (const Track &t : library) {
            if (Matcher::normalize(Matcher::primaryArtist(t.artist)) == key) {
                const QString c = trackCoverFromPaths(t, paths);
                if (!c.isEmpty())
                    return c;
            }
        }
        return {};
    };

    for (const TopArtist &a : top) {
        const QString pa = Matcher::primaryArtist(a.name).trimmed();
        const QString k = pa.toLower();
        if (pa.isEmpty() || seen.contains(k))
            continue;
        seen.insert(k);
        out.append(QVariantMap{
            {"name", pa},
            {"cover", fallbackCover(pa)},
            {"artistId", 0},
            {"trackCount", a.tracks},
            {"plays", a.plays},
        });
        if (out.size() >= 10)
            return out;
    }

    QHash<QString, int> counts;
    QHash<QString, QString> display;
    for (const Track &t : library) {
        const QString pa = Matcher::primaryArtist(t.artist).trimmed();
        if (pa.isEmpty())
            continue;
        const QString k = pa.toLower();
        counts[k] += 1;
        if (!display.contains(k))
            display.insert(k, pa);
    }
    QList<QString> keys = counts.keys();
    std::sort(keys.begin(), keys.end(), [&](const QString &a, const QString &b) {
        return counts[a] > counts[b];
    });
    for (const QString &k : keys) {
        if (seen.contains(k))
            continue;
        seen.insert(k);
        const QString name = display.value(k);
        out.append(QVariantMap{
            {"name", name},
            {"cover", fallbackCover(name)},
            {"artistId", 0},
            {"trackCount", counts[k]},
            {"plays", 0},
        });
        if (out.size() >= 10)
            break;
    }
    return out;
}

QList<Track> HomeFeedService::buildDjQueue(const QString &vibeKey, const QList<Track> &library,
                                           const QList<Track> &favorites, const QList<Track> &dailyRecs,
                                           const QList<Track> &hits)
{
    QList<Track> primary;
    QList<Track> secondary;

    if (vibeKey == QLatin1String("hits")) {
        primary = hits;
        secondary = dailyRecs + favorites;
    } else if (vibeKey == QLatin1String("classics")) {
        primary = favorites;
        secondary = library;
    } else if (vibeKey.startsWith(QLatin1String("style:"))) {
        const QString wanted = vibeKey.mid(6);
        for (const Track &t : library) {
            if (std::any_of(t.styles.cbegin(), t.styles.cend(),
                            [&](const QString &s) { return s.compare(wanted, Qt::CaseInsensitive) == 0; }))
                primary.append(t);
        }
        secondary = dailyRecs + favorites;
    } else if (vibeKey.startsWith(QLatin1String("artist:"))) {
        const QString wanted = vibeKey.mid(7);
        for (const Track &t : library) {
            if (Matcher::primaryArtist(t.artist).compare(wanted, Qt::CaseInsensitive) == 0)
                primary.append(t);
        }
        secondary = dailyRecs + hits;
    } else {
        // "mix" : équilibre favoris, découvertes et hits.
        primary = favorites;
        secondary = dailyRecs + hits + library;
    }

    // Place les morceaux prêts localement en tête pour une lecture instantanée.
    QList<Track> readyPool;
    QList<Track> remotePool;
    QSet<QString> seen;
    auto push = [&](const Track &t) {
        const QString key = !t.ytId.isEmpty() ? t.ytId : Matcher::matchKey(t.artist, t.title);
        if (key.isEmpty() || seen.contains(key))
            return;
        seen.insert(key);
        if (t.state == QLatin1String("ready"))
            readyPool.append(t);
        else
            remotePool.append(t);
    };
    for (const Track &t : primary)
        push(t);
    for (const Track &t : secondary)
        push(t);

    // Évite les enchaînements du même artiste quand possible.
    auto spreadArtists = [](const QList<Track> &in) {
        QList<Track> src = in;
        QList<Track> out;
        QString prevArtist;
        while (!src.isEmpty() && out.size() < 25) {
            int pick = 0;
            for (int i = 0; i < src.size(); ++i) {
                const QString a = Matcher::normalize(Matcher::primaryArtist(src[i].artist));
                if (a.isEmpty() || a != prevArtist) {
                    pick = i;
                    break;
                }
            }
            const Track t = src.takeAt(pick);
            prevArtist = Matcher::normalize(Matcher::primaryArtist(t.artist));
            out.append(t);
        }
        return out;
    };

    QList<Track> combined = spreadArtists(readyPool);
    for (const Track &t : spreadArtists(remotePool)) {
        if (combined.size() >= 25)
            break;
        combined.append(t);
    }
    return combined;
}

// ---------- Cache & rafraîchissements ----------

void HomeFeedService::loadCache()
{
    const QByteArray raw = m_db->setting(QLatin1String(kCacheKey)).toUtf8();
    if (raw.isEmpty())
        return;
    const QJsonObject root = QJsonDocument::fromJson(raw).object();
    m_cacheTimestamp = root.value("ts").toInteger();

    m_cachedHits.clear();
    for (const QJsonValue &v : root.value("hits").toArray())
        m_cachedHits.append(trackFromJson(v.toObject()));

    m_cachedRadioTracks.clear();
    for (const QJsonValue &v : root.value("radioTracks").toArray())
        m_cachedRadioTracks.append(trackFromJson(v.toObject()));

    m_cachedChartAlbums = root.value("chartAlbums").toArray().toVariantList();
    m_cachedAppleAlbums = root.value("appleAlbums").toArray().toVariantList();
    m_cachedArtistAlbums = root.value("artistAlbums").toArray().toVariantList();
    m_cachedOnlineRadios = root.value("onlineRadios").toArray().toVariantList();

    m_cachedArtists.clear();
    const QJsonObject artObj = root.value("artists").toObject();
    for (auto it = artObj.begin(); it != artObj.end(); ++it)
        m_cachedArtists.insert(it.key(), it.value().toObject().toVariantMap());
}

void HomeFeedService::saveCache()
{
    QJsonArray hitsArr;
    for (const Track &t : std::as_const(m_cachedHits))
        hitsArr.append(trackToJson(t));

    QJsonArray radioArr;
    for (const Track &t : std::as_const(m_cachedRadioTracks))
        radioArr.append(trackToJson(t));

    QJsonObject artObj;
    for (auto it = m_cachedArtists.cbegin(); it != m_cachedArtists.cend(); ++it)
        artObj.insert(it.key(), QJsonObject::fromVariantMap(it.value()));

    const QJsonObject root{
        {"ts", m_cacheTimestamp > 0 ? m_cacheTimestamp : nowSecs()},
        {"hits", hitsArr},
        {"radioTracks", radioArr},
        {"chartAlbums", QJsonArray::fromVariantList(m_cachedChartAlbums)},
        {"appleAlbums", QJsonArray::fromVariantList(m_cachedAppleAlbums)},
        {"artistAlbums", QJsonArray::fromVariantList(m_cachedArtistAlbums)},
        {"onlineRadios", QJsonArray::fromVariantList(m_cachedOnlineRadios)},
        {"artists", artObj},
    };
    m_db->setSetting(QLatin1String(kCacheKey), QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact)));
}

Track HomeFeedService::enrichWithLocal(const Track &t) const
{
    if (!t.ytId.isEmpty() && t.id > 0)
        return t;
    if (const auto local = m_db->findLocalMatch({}, t.artist, t.title)) {
        Track merged = *local;
        if (merged.thumbnail.isEmpty())
            merged.thumbnail = t.thumbnail;
        return merged;
    }
    return t;
}

QList<Track> HomeFeedService::enrichList(const QList<Track> &list) const
{
    QList<Track> out;
    out.reserve(list.size());
    for (const Track &t : list)
        out.append(enrichWithLocal(t));
    return out;
}

QString HomeFeedService::resolveCover(const Track &t) const
{
    return trackCoverFromPaths(t, m_paths);
}

void HomeFeedService::refresh(bool force)
{
    refreshLocal();
    refreshOnline(force);
}

void HomeFeedService::refreshLocal()
{
    rebuildDerived();
}

void HomeFeedService::rebuildDjVibes(const QList<Track> &library, const QList<TopArtist> &top)
{
    QVariantList vibes{
        QVariantMap{{"key", "mix"}, {"title", "Favoris & Découvertes"}, {"subtitle", "Un mix taillé pour vous"},
                    {"accentStart", "#0D2B52"}, {"accentEnd", "#0F5132"}},
        QVariantMap{{"key", "hits"}, {"title", "Énergie & Hits"}, {"subtitle", "Les sons du moment"},
                    {"accentStart", "#1A3A2A"}, {"accentEnd", "#0B5345"}},
        QVariantMap{{"key", "classics"}, {"title", "Vos anciens favoris"}, {"subtitle", "Les titres que vous adorez"},
                    {"accentStart", "#2E1A47"}, {"accentEnd", "#134E4A"}},
    };

    // Ajoute le style le plus présent en bibliothèque.
    QHash<QString, int> styleCounts;
    QHash<QString, QString> styleNames;
    for (const Track &t : library) {
        for (const QString &s : t.styles) {
            const QString k = s.toLower();
            styleCounts[k] += 1;
            if (!styleNames.contains(k))
                styleNames.insert(k, s);
        }
    }
    if (!styleCounts.isEmpty()) {
        QString bestStyle;
        int bestCount = 0;
        for (auto it = styleCounts.cbegin(); it != styleCounts.cend(); ++it) {
            if (it.value() > bestCount) {
                bestCount = it.value();
                bestStyle = styleNames.value(it.key());
            }
        }
        if (!bestStyle.isEmpty() && bestCount >= 2) {
            vibes.append(QVariantMap{
                {"key", QStringLiteral("style:") + bestStyle},
                {"title", QStringLiteral("Ambiance ") + bestStyle},
                {"subtitle", QStringLiteral("Sélection %1 de votre bibliothèque").arg(bestStyle)},
                {"accentStart", "#102A43"},
                {"accentEnd", "#1E6F5C"},
            });
        }
    }

    // Ajoute l'artiste favori s'il est connu.
    const QString favArtist = !top.isEmpty()
                                  ? Matcher::primaryArtist(top.first().name)
                                  : (!m_favoriteArtists.isEmpty() ? m_favoriteArtists.first().toMap().value("name").toString()
                                                                  : QString());
    if (!favArtist.isEmpty()) {
        vibes.append(QVariantMap{
            {"key", QStringLiteral("artist:") + favArtist},
            {"title", QStringLiteral("Spécial ") + favArtist},
            {"subtitle", QStringLiteral("Votre artiste du moment et ses proches")},
            {"accentStart", "#1B263B"},
            {"accentEnd", "#2D6A4F"},
        });
    }

    m_djVibes = vibes;
    if (m_djVibeIndex >= m_djVibes.size())
        m_djVibeIndex = 0;
    const QVariantMap cur = m_djVibes.value(m_djVibeIndex).toMap();
    m_djState = {
        {"active", m_djActive},
        {"vibeIndex", m_djVibeIndex},
        {"vibeKey", cur.value("key")},
        {"vibeTitle", cur.value("title")},
        {"vibeSubtitle", cur.value("subtitle")},
        {"accentStart", cur.value("accentStart")},
        {"accentEnd", cur.value("accentEnd")},
        {"trackCount", library.size() + m_hits.count()},
    };
    emit djChanged();
}

void HomeFeedService::rebuildDerived()
{
    const QList<Track> library = m_db->allLibraryTracks(500);
    const QList<TopArtist> topArt = m_db->topArtists(0, 10);

    // 1. Récents (écoutés récemment, puis ajoutés récemment).
    QList<Track> recents = m_db->recentTracks(15);
    QSet<qint64> seenRecent;
    for (const Track &t : std::as_const(recents))
        seenRecent.insert(t.id);
    if (recents.size() < 15) {
        for (const Track &t : m_db->recentlyAddedTracks(20)) {
            if (!seenRecent.contains(t.id)) {
                seenRecent.insert(t.id);
                recents.append(t);
            }
            if (recents.size() >= 15)
                break;
        }
    }
    m_recents.setTracks(recents);

    // 2. Anciens favoris (plus écoutés, sinon bibliothèque locale).
    QList<Track> favs;
    for (const TopTrack &tt : m_db->topTracks(0, 15))
        favs.append(tt.track);
    if (favs.size() < 6) {
        QSet<qint64> seenFav;
        for (const Track &t : std::as_const(favs))
            seenFav.insert(t.id);
        for (const Track &t : library) {
            if (!seenFav.contains(t.id)) {
                seenFav.insert(t.id);
                favs.append(t);
            }
            if (favs.size() >= 12)
                break;
        }
    }
    m_favorites.setTracks(favs);

    // 3. 100% hits (Deezer chart).
    const QList<Track> hits = enrichList(m_cachedHits);
    m_hits.setTracks(hits.mid(0, 15));

    // 4. Recommandations du jour (radios artistes en ligne + pépites locales, rotation quotidienne).
    QList<Track> daily;
    QSet<QString> seenDaily;
    auto pushDaily = [&](const Track &t) {
        const QString k = Matcher::matchKey(t.artist, t.title);
        if (k.isEmpty() || seenDaily.contains(k))
            return;
        seenDaily.insert(k);
        daily.append(t);
    };
    for (const Track &t : enrichList(m_cachedRadioTracks))
        pushDaily(t);
    for (const Track &t : library) {
        if (daily.size() >= 20)
            break;
        pushDaily(t);
    }
    rotateDaily(daily);
    m_dailyRecs.setTracks(daily.mid(0, 15));

    // 5. Mix préférés (locaux).
    m_mixes = buildLocalMixes(library, m_paths);

    // 6. Radios recommandées (radios en ligne + repli local par artiste).
    QVariantList radios = m_cachedOnlineRadios;
    if (radios.size() < 4) {
        QSet<QString> existing;
        for (const QVariant &v : std::as_const(radios))
            existing.insert(v.toMap().value("title").toString().toLower());
        for (const QVariant &v : buildFavoriteArtists(topArt, library, m_paths)) {
            if (radios.size() >= 6)
                break;
            const QVariantMap am = v.toMap();
            const QString artName = am.value("name").toString();
            const QString title = QStringLiteral("Radio ") + artName;
            if (existing.contains(title.toLower()))
                continue;
            existing.insert(title.toLower());
            QVariantList rTracks;
            for (const Track &t : library) {
                if (Matcher::primaryArtist(t.artist).compare(artName, Qt::CaseInsensitive) == 0)
                    rTracks.append(trackToVariant(t, m_paths));
            }
            radios.append(QVariantMap{
                {"id", QStringLiteral("local-radio:") + artName.toLower()},
                {"title", title},
                {"subtitle", QStringLiteral("Avec ") + artName},
                {"cover", am.value("cover")},
                {"accentColor", accentForKey(title)},
                {"tracks", rTracks},
            });
        }
    }
    m_radios = radios;

    // 7. Albums sélectionnés (locaux + Deezer artistes/chart).
    QVariantList albums = buildLocalAlbums(library, m_paths);
    QSet<QString> seenAlb;
    for (const QVariant &v : std::as_const(albums))
        seenAlb.insert(Matcher::normalize(v.toMap().value("artist").toString() + ' ' + v.toMap().value("title").toString()));
    auto appendUniqueAlbums = [&](const QVariantList &src, int maxTotal) {
        for (const QVariant &v : src) {
            if (albums.size() >= maxTotal)
                break;
            const QVariantMap m = v.toMap();
            const QString k = Matcher::normalize(m.value("artist").toString() + ' ' + m.value("title").toString());
            if (!k.isEmpty() && !seenAlb.contains(k)) {
                seenAlb.insert(k);
                albums.append(m);
            }
        }
    };
    appendUniqueAlbums(m_cachedArtistAlbums, 12);
    appendUniqueAlbums(m_cachedChartAlbums, 12);
    m_albums = albums;

    // 8. Top des nouveautés musicales (Apple RSS + Deezer chart).
    QVariantList releases;
    QSet<QString> seenRel;
    auto pushRelease = [&](const QVariant &v) {
        if (releases.size() >= 12)
            return;
        const QVariantMap m = v.toMap();
        const QString k = Matcher::normalize(m.value("artist").toString() + ' ' + m.value("title").toString());
        if (!k.isEmpty() && !seenRel.contains(k)) {
            seenRel.insert(k);
            releases.append(m);
        }
    };
    for (const QVariant &v : std::as_const(m_cachedAppleAlbums))
        pushRelease(v);
    for (const QVariant &v : std::as_const(m_cachedChartAlbums))
        pushRelease(v);
    m_newReleases = releases;

    // 9. Dernière sortie rien que pour vous (sortie la plus récente d'un artiste favori, sinon chart).
    QVariantMap latest = pickLatestRelease(m_cachedArtistAlbums);
    if (latest.isEmpty())
        latest = pickLatestRelease(m_cachedAppleAlbums);
    if (latest.isEmpty())
        latest = pickLatestRelease(m_cachedChartAlbums);
    m_latestRelease = latest;

    // 10. Artistes préférés (enrichis avec portraits Deezer si disponibles).
    QVariantList favArtists = buildFavoriteArtists(topArt, library, m_paths);
    for (int i = 0; i < favArtists.size(); ++i) {
        QVariantMap am = favArtists[i].toMap();
        const QString k = am.value("name").toString().toLower();
        if (m_cachedArtists.contains(k)) {
            const QVariantMap cached = m_cachedArtists.value(k);
            if (!cached.value("cover").toString().isEmpty())
                am["cover"] = cached.value("cover");
            am["artistId"] = cached.value("artistId");
            favArtists[i] = am;
        }
    }
    m_favoriteArtists = favArtists;

    rebuildDjVibes(library, topArt);
    emit changed();
}

void HomeFeedService::beginRequest()
{
    if (++m_pending == 1)
        emit changed();
}

void HomeFeedService::endRequest()
{
    if (m_pending > 0 && --m_pending == 0) {
        if (!m_stagedArtistAlbums.isEmpty())
            m_cachedArtistAlbums = std::move(m_stagedArtistAlbums);
        if (!m_stagedOnlineRadios.isEmpty())
            m_cachedOnlineRadios = std::move(m_stagedOnlineRadios);
        if (!m_stagedRadioTracks.isEmpty())
            m_cachedRadioTracks = std::move(m_stagedRadioTracks);
        m_stagedArtistAlbums.clear();
        m_stagedOnlineRadios.clear();
        m_stagedRadioTracks.clear();

        if (m_anyOnlineSuccess) {
            m_anyOnlineSuccess = false;
            m_cacheTimestamp = nowSecs();
            saveCache();
        }
        rebuildDerived();
    }
}

void HomeFeedService::refreshOnline(bool force)
{
    if (!force && m_cacheTimestamp > 0 && (nowSecs() - m_cacheTimestamp) < kCacheTtlSecs && !m_cachedHits.isEmpty())
        return;

    if (m_pending == 0) {
        m_stagedArtistAlbums.clear();
        m_stagedOnlineRadios.clear();
        m_stagedRadioTracks.clear();
        m_anyOnlineSuccess = false;
    }

    // 1. 100% hits (Deezer chart tracks)
    {
        QNetworkRequest req{QUrl(QStringLiteral("https://api.deezer.com/chart/0/tracks?limit=15"))};
        req.setHeader(QNetworkRequest::UserAgentHeader, kUa);
        beginRequest();
        QNetworkReply *r = m_net.get(req);
        connect(r, &QNetworkReply::finished, this, [this, r] {
            r->deleteLater();
            if (r->error() == QNetworkReply::NoError) {
                const QList<Track> parsed = parseDeezerTracks(r->readAll());
                if (!parsed.isEmpty()) {
                    m_cachedHits = parsed;
                    m_anyOnlineSuccess = true;
                }
            }
            endRequest();
        });
    }

    // 2. Albums chart Deezer
    {
        QNetworkRequest req{QUrl(QStringLiteral("https://api.deezer.com/chart/0/albums?limit=12"))};
        req.setHeader(QNetworkRequest::UserAgentHeader, kUa);
        beginRequest();
        QNetworkReply *r = m_net.get(req);
        connect(r, &QNetworkReply::finished, this, [this, r] {
            r->deleteLater();
            if (r->error() == QNetworkReply::NoError) {
                const QVariantList parsed = parseDeezerAlbums(r->readAll());
                if (!parsed.isEmpty()) {
                    m_cachedChartAlbums = parsed;
                    m_anyOnlineSuccess = true;
                }
            }
            endRequest();
        });
    }

    // 3. Top des nouveautés musicales (Apple Music FR RSS)
    {
        QNetworkRequest req{QUrl(QStringLiteral("https://rss.marketingtools.apple.com/api/v2/fr/music/most-played/12/albums.json"))};
        req.setHeader(QNetworkRequest::UserAgentHeader, kUa);
        beginRequest();
        QNetworkReply *r = m_net.get(req);
        connect(r, &QNetworkReply::finished, this, [this, r] {
            r->deleteLater();
            if (r->error() == QNetworkReply::NoError) {
                const QVariantList parsed = parseAppleRssAlbums(r->readAll());
                if (!parsed.isEmpty()) {
                    m_cachedAppleAlbums = parsed;
                    m_anyOnlineSuccess = true;
                }
            }
            endRequest();
        });
    }

    // 4. Pour les 4 artistes principaux de l'utilisateur : portrait, sorties récentes & radio.
    const QList<Track> lib = m_db->allLibraryTracks(300);
    const QVariantList favs = buildFavoriteArtists(m_db->topArtists(0, 8), lib, m_paths);
    int fetched = 0;
    for (const QVariant &v : favs) {
        if (fetched >= 4)
            break;
        const QString name = v.toMap().value("name").toString().trimmed();
        if (name.isEmpty())
            continue;
        ++fetched;
        fetchTopArtistData(name);
    }
}

void HomeFeedService::fetchTopArtistData(const QString &artistName)
{
    QUrl url(QStringLiteral("https://api.deezer.com/search/artist"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("q"), artistName);
    q.addQueryItem(QStringLiteral("limit"), QStringLiteral("1"));
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, kUa);
    beginRequest();
    QNetworkReply *r = m_net.get(req);
    connect(r, &QNetworkReply::finished, this, [this, r, artistName] {
        r->deleteLater();
        if (r->error() == QNetworkReply::NoError) {
            const QVariantMap art = parseDeezerArtist(r->readAll());
            const qint64 artistId = art.value("artistId").toLongLong();
            if (artistId > 0) {
                m_cachedArtists.insert(artistName.toLower(), art);
                const QString artCover = art.value("cover").toString();

                // Albums / dernières sorties de l'artiste
                QNetworkRequest aReq{QUrl(QStringLiteral("https://api.deezer.com/artist/%1/albums?limit=5").arg(artistId))};
                aReq.setHeader(QNetworkRequest::UserAgentHeader, kUa);
                beginRequest();
                QNetworkReply *ar = m_net.get(aReq);
                connect(ar, &QNetworkReply::finished, this, [this, ar, artistName] {
                    ar->deleteLater();
                    if (ar->error() == QNetworkReply::NoError) {
                        for (const QVariant &v : parseDeezerAlbums(ar->readAll())) {
                            QVariantMap m = v.toMap();
                            if (m.value("artist").toString().isEmpty())
                                m["artist"] = artistName;
                            m_stagedArtistAlbums.append(m);
                            m_anyOnlineSuccess = true;
                        }
                    }
                    endRequest();
                });

                // Radio de l'artiste -> Radios recommandées + Recommandations du jour
                QNetworkRequest rdReq{QUrl(QStringLiteral("https://api.deezer.com/artist/%1/radio?limit=15").arg(artistId))};
                rdReq.setHeader(QNetworkRequest::UserAgentHeader, kUa);
                beginRequest();
                QNetworkReply *rdr = m_net.get(rdReq);
                connect(rdr, &QNetworkReply::finished, this, [this, rdr, artistName, artCover] {
                    rdr->deleteLater();
                    if (rdr->error() == QNetworkReply::NoError) {
                        const QList<Track> tracks = parseDeezerTracks(rdr->readAll());
                        if (!tracks.isEmpty()) {
                            QVariantList trackMaps;
                            QStringList subtitleNames;
                            QSet<QString> seen;
                            for (const Track &t : tracks) {
                                trackMaps.append(trackToVariant(t, m_paths));
                                m_stagedRadioTracks.append(t);
                                const QString pa = Matcher::primaryArtist(t.artist);
                                if (!pa.isEmpty() && !seen.contains(pa.toLower()) && subtitleNames.size() < 3) {
                                    seen.insert(pa.toLower());
                                    subtitleNames.append(pa);
                                }
                            }
                            m_stagedOnlineRadios.append(QVariantMap{
                                {"id", QStringLiteral("dz-radio:") + artistName.toLower()},
                                {"title", QStringLiteral("Radio ") + artistName},
                                {"subtitle", subtitleNames.join(QStringLiteral(", "))},
                                {"cover", artCover},
                                {"accentColor", accentForKey(artistName)},
                                {"tracks", trackMaps},
                            });
                            m_anyOnlineSuccess = true;
                        }
                    }
                    endRequest();
                });
            }
        }
        endRequest();
    });
}

QList<Track> HomeFeedService::buildDjQueueForVibe(int vibeIndex)
{
    if (m_djVibes.isEmpty())
        refreshLocal();
    if (m_djVibes.isEmpty())
        return {};
    if (vibeIndex < 0)
        m_djVibeIndex = (m_djVibeIndex + 1) % int(m_djVibes.size());
    else
        m_djVibeIndex = qBound(0, vibeIndex, int(m_djVibes.size()) - 1);

    m_djActive = true;
    const QVariantMap cur = m_djVibes[m_djVibeIndex].toMap();
    const QString key = cur.value("key").toString();

    const QList<Track> library = m_db->allLibraryTracks(500);
    const QList<Track> queue = buildDjQueue(key, library, m_favorites.tracks(), m_dailyRecs.tracks(), m_hits.tracks());

    m_djState = {
        {"active", true},
        {"vibeIndex", m_djVibeIndex},
        {"vibeKey", key},
        {"vibeTitle", cur.value("title")},
        {"vibeSubtitle", cur.value("subtitle")},
        {"accentStart", cur.value("accentStart")},
        {"accentEnd", cur.value("accentEnd")},
        {"trackCount", queue.size()},
    };
    emit djChanged();
    return queue;
}

void HomeFeedService::fetchAlbumTracksById(qint64 albumId, const QString &fallbackArtist, const QString &fallbackAlbum,
                                           const QString &fallbackCover, std::function<void(QList<Track>, QString)> cb)
{
    QNetworkRequest req{QUrl(QStringLiteral("https://api.deezer.com/album/%1/tracks?limit=50").arg(albumId))};
    req.setHeader(QNetworkRequest::UserAgentHeader, kUa);
    QNetworkReply *r = m_net.get(req);
    connect(r, &QNetworkReply::finished, this, [this, r, fallbackArtist, fallbackAlbum, fallbackCover, cb] {
        r->deleteLater();
        if (r->error() != QNetworkReply::NoError) {
            cb({}, r->errorString());
            return;
        }
        QList<Track> out;
        const QJsonArray arr = QJsonDocument::fromJson(r->readAll()).object().value("data").toArray();
        for (const QJsonValue &v : arr) {
            const QJsonObject o = v.toObject();
            const QString title = o.value("title").toString().trimmed();
            if (title.isEmpty())
                continue;
            Track t;
            t.title = title;
            t.artist = o.value("artist").toObject().value("name").toString(fallbackArtist);
            t.album = fallbackAlbum;
            t.duration = o.value("duration").toDouble();
            t.thumbnail = fallbackCover;
            t.state = QStringLiteral("remote");
            out.append(enrichWithLocal(t));
        }
        cb(out, {});
    });
}

void HomeFeedService::fetchDeezerSearchTracks(const QString &query, int limit,
                                              std::function<void(QList<Track>, QString)> cb)
{
    QUrl url(QStringLiteral("https://api.deezer.com/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("q"), query);
    q.addQueryItem(QStringLiteral("limit"), QString::number(limit));
    url.setQuery(q);
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, kUa);
    QNetworkReply *r = m_net.get(req);
    connect(r, &QNetworkReply::finished, this, [this, r, cb] {
        r->deleteLater();
        if (r->error() != QNetworkReply::NoError) {
            cb({}, r->errorString());
            return;
        }
        cb(enrichList(parseDeezerTracks(r->readAll())), {});
    });
}

void HomeFeedService::fetchCollectionTracks(const QString &kind, const QVariantMap &item,
                                            std::function<void(QList<Track>, QString)> cb)
{
    // 1. Pistes déjà embarquées (mix local, album local, radio en cache).
    const QVariantList embedded = item.value("tracks").toList();
    if (!embedded.isEmpty()) {
        QList<Track> out;
        out.reserve(embedded.size());
        for (const QVariant &v : embedded)
            out.append(enrichWithLocal(trackFromVariant(v.toMap())));
        cb(out, {});
        return;
    }

    // 2. Artiste : fusionne ses titres locaux et son top Deezer.
    if (kind == QLatin1String("artist")) {
        const QString rawName = item.value("name").toString().trimmed();
        const QString name = rawName.isEmpty() ? item.value("title").toString().trimmed() : rawName;
        const qint64 artistId = item.value("artistId").toLongLong();
        QList<Track> localArt;
        for (const Track &t : m_db->allLibraryTracks(500)) {
            if (Matcher::primaryArtist(t.artist).compare(name, Qt::CaseInsensitive) == 0)
                localArt.append(t);
        }
        if (artistId <= 0) {
            cb(localArt, {});
            return;
        }
        QNetworkRequest req{QUrl(QStringLiteral("https://api.deezer.com/artist/%1/top?limit=20").arg(artistId))};
        req.setHeader(QNetworkRequest::UserAgentHeader, kUa);
        QNetworkReply *r = m_net.get(req);
        connect(r, &QNetworkReply::finished, this, [this, r, localArt, cb] {
            r->deleteLater();
            QList<Track> merged = localArt;
            QSet<QString> seen;
            for (const Track &t : localArt)
                seen.insert(Matcher::matchKey(t.artist, t.title));
            if (r->error() == QNetworkReply::NoError) {
                for (const Track &t : enrichList(parseDeezerTracks(r->readAll()))) {
                    const QString k = Matcher::matchKey(t.artist, t.title);
                    if (!k.isEmpty() && !seen.contains(k)) {
                        seen.insert(k);
                        merged.append(t);
                    }
                }
            }
            cb(merged, {});
        });
        return;
    }

    // 3. Album avec id Deezer connu.
    const qint64 albumId = item.value("albumId").toLongLong();
    if (albumId > 0) {
        fetchAlbumTracksById(albumId, item.value("artist").toString(), item.value("title").toString(),
                             item.value("cover").toString(), cb);
        return;
    }

    // 4. Repli : recherche d'album Deezer (ex. sortie Apple RSS), puis recherche de titres.
    const QString rawQuery = item.value("searchQuery").toString().trimmed();
    const QString query = rawQuery.isEmpty()
                              ? (item.value("artist").toString() + ' ' + item.value("title").toString()).simplified()
                              : rawQuery;
    if (query.isEmpty()) {
        cb({}, QStringLiteral("Aucun contenu à charger"));
        return;
    }
    QUrl url(QStringLiteral("https://api.deezer.com/search/album"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("q"), query);
    q.addQueryItem(QStringLiteral("limit"), QStringLiteral("1"));
    url.setQuery(q);
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, kUa);
    QNetworkReply *r = m_net.get(req);
    connect(r, &QNetworkReply::finished, this, [this, r, item, query, cb] {
        r->deleteLater();
        if (r->error() == QNetworkReply::NoError) {
            const QVariantList found = parseDeezerAlbums(r->readAll());
            if (!found.isEmpty()) {
                const qint64 aid = found.first().toMap().value("albumId").toLongLong();
                if (aid > 0) {
                    fetchAlbumTracksById(aid, item.value("artist").toString(), item.value("title").toString(),
                                         item.value("cover").toString(), cb);
                    return;
                }
            }
        }
        fetchDeezerSearchTracks(query, 12, cb);
    });
}
