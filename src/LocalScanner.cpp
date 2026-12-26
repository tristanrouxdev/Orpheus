#include "LocalScanner.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

#include "Database.h"
#include "Matcher.h"

namespace LocalScanner {

namespace {

constexpr qint64 kMinAudioSizeBytes = 16384;

bool hasHiddenSegment(const QString &path)
{
    const QStringList parts = QDir::cleanPath(path).split('/', Qt::SkipEmptyParts);
    for (const QString &seg : parts) {
        if (seg.startsWith('.'))
            return true;
    }
    return false;
}

bool isGenericFolderAlbum(const QString &album)
{
    const QString low = album.trimmed().toLower();
    return low.isEmpty() || low == QLatin1String("<unknown>") || low == QLatin1String("download")
           || low == QLatin1String("downloads") || low == QLatin1String("music");
}

}  // namespace

QString trackIdForPath(const QString &filePath)
{
    const QByteArray digest = QCryptographicHash::hash(QDir::cleanPath(filePath).toUtf8(), QCryptographicHash::Sha1).toHex();
    return QStringLiteral("local_") + QString::fromLatin1(digest.left(16));
}

bool isAudioExtension(const QString &suffix)
{
    const QString ext = suffix.trimmed().toLower();
    static const QSet<QString> kExts = {
        QStringLiteral("mp3"), QStringLiteral("m4a"), QStringLiteral("opus"),
        QStringLiteral("flac"), QStringLiteral("ogg"), QStringLiteral("wav"),
        QStringLiteral("aac"), QStringLiteral("m4b"), QStringLiteral("webm"),
    };
    return kExts.contains(ext);
}

QString codecFromMimeOrExt(const QString &mime, const QString &filePath)
{
    const QString m = mime.trimmed().toLower();
    if (m == QLatin1String("audio/mp4") || m == QLatin1String("audio/x-m4a") || m == QLatin1String("audio/m4a"))
        return QStringLiteral("m4a");
    if (m == QLatin1String("audio/mpeg") || m == QLatin1String("audio/mp3"))
        return QStringLiteral("mp3");
    if (m == QLatin1String("audio/flac") || m == QLatin1String("audio/x-flac"))
        return QStringLiteral("flac");
    if (m == QLatin1String("audio/ogg") || m == QLatin1String("application/ogg"))
        return QStringLiteral("ogg");
    if (m == QLatin1String("audio/opus"))
        return QStringLiteral("opus");
    if (m == QLatin1String("audio/wav") || m == QLatin1String("audio/x-wav") || m == QLatin1String("audio/wave"))
        return QStringLiteral("wav");
    if (m == QLatin1String("audio/aac") || m == QLatin1String("audio/aacp"))
        return QStringLiteral("aac");
    return QFileInfo(filePath).suffix().toLower();
}

void normalizeMetadata(ScannedTrack &t)
{
    t.filePath = QDir::cleanPath(t.filePath);
    t.title = t.title.trimmed();
    t.artist = t.artist.trimmed();
    t.album = t.album.trimmed();

    if (t.artist.compare(QLatin1String("<unknown>"), Qt::CaseInsensitive) == 0)
        t.artist.clear();

    const QFileInfo fi(t.filePath);
    const QString parentName = fi.dir().dirName();
    if (isGenericFolderAlbum(t.album)
        || (t.artist.isEmpty() && !parentName.isEmpty() && t.album.compare(parentName, Qt::CaseInsensitive) == 0)) {
        t.album.clear();
    }

    if (t.title.isEmpty())
        t.title = fi.completeBaseName().trimmed();

    if (t.artist.isEmpty()) {
        const auto split = Matcher::splitYoutubeTitle(t.title, {});
        if (!split.first.trimmed().isEmpty()) {
            t.artist = split.first.trimmed();
            if (!split.second.trimmed().isEmpty())
                t.title = split.second.trimmed();
        }
    }

    t.codec = codecFromMimeOrExt(t.codec, t.filePath);
}

QList<ScannedTrack> scanDirectories(const QStringList &dirs)
{
    QList<ScannedTrack> out;
    QSet<QString> seenPaths;
    for (const QString &dir : dirs) {
        if (dir.isEmpty() || !QDir(dir).exists())
            continue;
        const QString baseClean = QDir::cleanPath(dir);
        QDirIterator it(baseClean, QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString rawPath = it.next();
            const QFileInfo fi(rawPath);
            if (!fi.isFile() || fi.size() < kMinAudioSizeBytes)
                continue;
            const QString clean = QDir::cleanPath(rawPath);
            const QString rel = QDir(baseClean).relativeFilePath(clean);
            if (hasHiddenSegment(rel))
                continue;
            if (!isAudioExtension(fi.suffix()))
                continue;
            const QString canon = fi.canonicalFilePath().isEmpty() ? clean : QDir::cleanPath(fi.canonicalFilePath());
            if (seenPaths.contains(canon))
                continue;
            seenPaths.insert(canon);

            ScannedTrack st;
            st.filePath = clean;
            st.title = fi.completeBaseName();
            st.fileSize = fi.size();
            st.codec = fi.suffix().toLower();
            normalizeMetadata(st);
            out.append(st);
        }
    }
    return out;
}

QList<ScannedTrack> parseAndroidJson(const QString &json)
{
    QList<ScannedTrack> out;
    if (json.trimmed().isEmpty())
        return out;
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
    if (!doc.isArray())
        return out;
    const QJsonArray arr = doc.array();
    out.reserve(arr.size());
    for (const QJsonValue &v : arr) {
        if (!v.isObject())
            continue;
        const QJsonObject obj = v.toObject();
        const QString path = QDir::cleanPath(obj.value(QLatin1String("path")).toString());
        const qint64 size = static_cast<qint64>(obj.value(QLatin1String("size")).toDouble());
        if (path.isEmpty() || size < kMinAudioSizeBytes)
            continue;
        ScannedTrack st;
        st.filePath = path;
        st.title = obj.value(QLatin1String("title")).toString();
        st.artist = obj.value(QLatin1String("artist")).toString();
        st.album = obj.value(QLatin1String("album")).toString();
        st.duration = qMax(0.0, obj.value(QLatin1String("duration")).toDouble());
        st.fileSize = size;
        st.codec = obj.value(QLatin1String("mime")).toString();
        normalizeMetadata(st);
        out.append(st);
    }
    return out;
}

SyncResult syncTracks(Database &db, const QList<ScannedTrack> &scanned)
{
    QList<ScannedTrack> filtered;
    QSet<QString> seenPaths;
    for (const ScannedTrack &raw : scanned) {
        ScannedTrack st = raw;
        st.filePath = QDir::cleanPath(st.filePath);
        if (st.filePath.isEmpty() || seenPaths.contains(st.filePath))
            continue;
        seenPaths.insert(st.filePath);
        // Ignore les fichiers déjà gérés par Orpheus (ex. playlists téléchargées dans Music/<Playlist>/).
        if (const auto existing = db.trackByFilePath(st.filePath); existing && !existing->isDeviceLocal())
            continue;
        normalizeMetadata(st);
        filtered.append(st);
    }

    auto pidOpt = db.playlistBySource(QStringLiteral("local"), QStringLiteral("device"));
    if (filtered.isEmpty() && !pidOpt)
        return {};
    const qint64 pid = pidOpt ? *pidOpt
                              : db.createPlaylist(QStringLiteral("Fichiers locaux"), QStringLiteral("local"),
                                                  QStringLiteral("device"));

    const QList<Track> prevTracks = db.playlistTracks(pid);
    QSet<qint64> prevIds;
    for (const Track &t : prevTracks)
        prevIds.insert(t.id);

    SyncResult res;
    res.playlistId = pid;
    QSet<qint64> seenIds;
    for (const ScannedTrack &st : filtered) {
        Track t;
        t.ytId = trackIdForPath(st.filePath);
        t.title = st.title;
        t.artist = st.artist;
        t.album = st.album;
        t.duration = st.duration;
        const Track saved = db.upsertTrack(t);
        db.setFile(saved.id, st.filePath, st.codec, 0, st.fileSize, st.duration);
        if (saved.title != st.title || saved.artist != st.artist || saved.album != st.album)
            db.enrichMetadata(saved.id, st.title, st.artist, st.album);
        if (!prevIds.contains(saved.id))
            ++res.added;
        db.addToPlaylist(pid, saved.id);
        seenIds.insert(saved.id);
    }

    for (const Track &old : prevTracks) {
        if (old.isDeviceLocal() && !seenIds.contains(old.id)) {
            db.removeFromPlaylist(pid, old.id);
            ++res.removed;
        }
    }
    res.total = int(seenIds.size());
    return res;
}

}  // namespace LocalScanner
