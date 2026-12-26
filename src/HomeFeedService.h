#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

#include "Database.h"
#include "Paths.h"
#include "TrackModel.h"

// Flux d'accueil hybride style Spotify (bibliothèque locale + APIs publiques Deezer & Apple RSS).
// Aucune section vidéo/podcast. Les données en ligne sont mises en cache dans SQLite (6 h).
class HomeFeedService : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(QVariantMap latestRelease READ latestRelease NOTIFY changed)
    Q_PROPERTY(TrackModel *recentsModel READ recentsModel CONSTANT)
    Q_PROPERTY(TrackModel *dailyRecsModel READ dailyRecsModel CONSTANT)
    Q_PROPERTY(TrackModel *favoritesModel READ favoritesModel CONSTANT)
    Q_PROPERTY(TrackModel *hitsModel READ hitsModel CONSTANT)
    Q_PROPERTY(QVariantList mixes READ mixes NOTIFY changed)
    Q_PROPERTY(QVariantList radios READ radios NOTIFY changed)
    Q_PROPERTY(QVariantList albums READ albums NOTIFY changed)
    Q_PROPERTY(QVariantList newReleases READ newReleases NOTIFY changed)
    Q_PROPERTY(QVariantList favoriteArtists READ favoriteArtists NOTIFY changed)
    Q_PROPERTY(QVariantMap djState READ djState NOTIFY djChanged)
    Q_PROPERTY(QVariantList djVibes READ djVibes NOTIFY djChanged)

public:
    HomeFeedService(Database *db, const Paths *paths, QObject *parent = nullptr);

    bool loading() const { return m_pending > 0; }
    QVariantMap latestRelease() const { return m_latestRelease; }
    TrackModel *recentsModel() { return &m_recents; }
    TrackModel *dailyRecsModel() { return &m_dailyRecs; }
    TrackModel *favoritesModel() { return &m_favorites; }
    TrackModel *hitsModel() { return &m_hits; }
    QVariantList mixes() const { return m_mixes; }
    QVariantList radios() const { return m_radios; }
    QVariantList albums() const { return m_albums; }
    QVariantList newReleases() const { return m_newReleases; }
    QVariantList favoriteArtists() const { return m_favoriteArtists; }
    QVariantMap djState() const { return m_djState; }
    QVariantList djVibes() const { return m_djVibes; }

    Q_INVOKABLE void refresh(bool force = true);
    void refreshLocal();
    void refreshOnline(bool force = false);
    QList<Track> buildDjQueueForVibe(int vibeIndex);
    void fetchCollectionTracks(const QString &kind, const QVariantMap &item,
                               std::function<void(QList<Track>, QString)> cb);

    // Helpers purs (testés unitairement dans tests/tst_core.cpp).
    static QList<Track> parseDeezerTracks(const QByteArray &json);
    static QVariantList parseDeezerAlbums(const QByteArray &json);
    static QVariantMap parseDeezerArtist(const QByteArray &json);
    static QVariantList parseAppleRssAlbums(const QByteArray &json);
    static QVariantMap pickLatestRelease(const QVariantList &albums);
    static QVariantList buildLocalMixes(const QList<Track> &library, const Paths *paths);
    static QVariantList buildLocalAlbums(const QList<Track> &library, const Paths *paths);
    static QVariantList buildFavoriteArtists(const QList<TopArtist> &top, const QList<Track> &library,
                                             const Paths *paths);
    static QList<Track> buildDjQueue(const QString &vibeKey, const QList<Track> &library,
                                     const QList<Track> &favorites, const QList<Track> &dailyRecs,
                                     const QList<Track> &hits);

signals:
    void changed();
    void djChanged();

private:
    void loadCache();
    void saveCache();
    void rebuildDerived();
    void rebuildDjVibes(const QList<Track> &library, const QList<TopArtist> &top);
    Track enrichWithLocal(const Track &t) const;
    QList<Track> enrichList(const QList<Track> &list) const;
    QString resolveCover(const Track &t) const;
    void beginRequest();
    void endRequest();
    void fetchTopArtistData(const QString &artistName);
    void fetchAlbumTracksById(qint64 albumId, const QString &fallbackArtist, const QString &fallbackAlbum,
                              const QString &fallbackCover, std::function<void(QList<Track>, QString)> cb);
    void fetchDeezerSearchTracks(const QString &query, int limit, std::function<void(QList<Track>, QString)> cb);

    Database *m_db;
    const Paths *m_paths;
    QNetworkAccessManager m_net;

    TrackModel m_recents;
    TrackModel m_dailyRecs;
    TrackModel m_favorites;
    TrackModel m_hits;

    QVariantMap m_latestRelease;
    QVariantList m_mixes;
    QVariantList m_radios;
    QVariantList m_albums;
    QVariantList m_newReleases;
    QVariantList m_favoriteArtists;
    QVariantMap m_djState;
    QVariantList m_djVibes;

    // État en ligne mis en cache dans la clé SQLite "home_feed_cache_v1".
    qint64 m_cacheTimestamp = 0;
    QList<Track> m_cachedHits;
    QList<Track> m_cachedRadioTracks;
    QVariantList m_cachedChartAlbums;
    QVariantList m_cachedAppleAlbums;
    QVariantList m_cachedArtistAlbums;
    QVariantList m_cachedOnlineRadios;
    QHash<QString, QVariantMap> m_cachedArtists;  // artist lowercase -> { id, name, cover }

    // Tampons pendant refreshOnline() : on ne remplace le cache que si la requête réussit.
    QList<Track> m_stagedRadioTracks;
    QVariantList m_stagedArtistAlbums;
    QVariantList m_stagedOnlineRadios;
    bool m_anyOnlineSuccess = false;

    int m_pending = 0;
    int m_djVibeIndex = 0;
    bool m_djActive = false;
};
