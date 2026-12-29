#pragma once

#include <QJsonObject>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QUrl>
#include <functional>
#include <memory>

#include "Matcher.h"
#include "Track.h"

class QNetworkReply;

// Client YouTube InnerTube pur Qt/C++ (utilisé sur iOS où yt-dlp/Python/QProcess sont indisponibles).
class InnerTube : public QObject {
    Q_OBJECT
public:
    struct AudioStream {
        QString url;
        QString userAgent;
        QString codec;
        QString ext;
        double bitrateKbps = 0;
        double duration = 0;
        qint64 contentLength = 0;
        QString title;
        QString channel;
        QString error;
        bool isHls = false;
    };

    struct PlaylistPage {
        QString title;
        QList<Track> tracks;
        QString continuation;
        QString error;
    };

    using SearchCb = std::function<void(QList<Track>, QList<Matcher::Candidate>, QString error)>;
    using PlaylistCb = std::function<void(QString title, QList<Track>, QString error)>;
    using StreamCb = std::function<void(AudioStream)>;
    using CancelFn = std::function<void()>;

    explicit InnerTube(QObject *parent = nullptr);

    void search(const QString &query, int limit, SearchCb cb);
    void playlist(const QString &urlOrId, PlaylistCb cb);
    void resolveAudio(const QString &ytId, StreamCb cb, bool verify = true, int startClientIdx = 0);

    // Télécharge une URL audio en blocs Range bornés (≤ 1 Mo) en parallèle (jusqu'à 4)
    // pour contourner le bridage GVS (~30 Ko/s sur GET simple -> >20 Mo/s).
    CancelFn downloadRangeFile(const QUrl &url, const QString &userAgent, qint64 contentLength,
                               const QString &partPath, std::function<void(double)> progress,
                               std::function<void(bool ok, int httpStatus, const QString &error)> done);

    // Helpers et parseurs statiques (testés unitairement dans tst_core.cpp).
    static double parseDurationText(const QString &text);
    static QString extractPlaylistId(const QString &urlOrId);
    static void parseSearchJson(const QByteArray &data, int limit, QList<Track> *tracks,
                                QList<Matcher::Candidate> *raws);
    static PlaylistPage parsePlaylistJson(const QByteArray &data);
    static AudioStream parsePlayerJson(const QByteArray &data, const QString &userAgent);

private:
    struct ClientProfile {
        QString name;
        QString userAgent;
        QJsonObject clientContext(const QString &visitorData = {}) const;
        const char *deviceMake = nullptr;
        const char *deviceModel = nullptr;
        const char *osName = nullptr;
        const char *osVersion = nullptr;
        const char *clientVersion = nullptr;
        const char *clientIdHeader = nullptr;
        int androidSdkVersion = 0;
    };

    QNetworkReply *postJson(const QString &endpoint, const QJsonObject &body, const QString &userAgent,
                            int timeoutMs = 20000, const QHash<QByteArray, QByteArray> &extraHeaders = {});
    void fetchPlaylistPage(const QString &listId, const QString &continuation, int page,
                           std::shared_ptr<PlaylistPage> acc, PlaylistCb cb);
    void ensureVisitorData(const ClientProfile &profile, std::function<void(QString)> cb);
    void verifyStream(const AudioStream &stream, std::function<void(bool ok)> cb);
    void tryPlayerClient(const QString &ytId, int clientIdx, const QString &lastError, bool verify, StreamCb cb);

    QNetworkAccessManager m_net;
    QHash<QString, QPair<QString, qint64>> m_visitorCache;
    QHash<QString, QList<std::function<void(QString)>>> m_visitorWaiters;
};
