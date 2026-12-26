#pragma once

#include <QList>
#include <QString>
#include <QStringList>

class Database;

// Détection automatique des fichiers audio de l'appareil (Download, Music, sous-dossiers).
// Les fichiers restent en place : Orpheus ne les déplace ni ne les supprime jamais.
namespace LocalScanner {

struct ScannedTrack {
    QString filePath;
    QString title;
    QString artist;
    QString album;
    double duration = 0;  // secondes
    qint64 fileSize = 0;  // octets
    QString codec;        // MIME ou extension
};

struct SyncResult {
    qint64 playlistId = 0;
    int total = 0;
    int added = 0;
    int removed = 0;
};

// Identifiant stable sans caractère spécial (utilisé pour tracks.yt_id et covers/<id>.jpg).
QString trackIdForPath(const QString &filePath);
bool isAudioExtension(const QString &suffix);
QString codecFromMimeOrExt(const QString &mime, const QString &filePath);
void normalizeMetadata(ScannedTrack &t);

QList<ScannedTrack> scanDirectories(const QStringList &dirs);
QList<ScannedTrack> parseAndroidJson(const QString &json);

// Synchronise la playlist permanente « Fichiers locaux » avec la liste détectée.
SyncResult syncTracks(Database &db, const QList<ScannedTrack> &scanned);

}  // namespace LocalScanner
