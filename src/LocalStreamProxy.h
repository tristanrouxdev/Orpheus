#pragma once

#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QTcpServer>
#include <QUrl>

class QNetworkReply;

// Proxy HTTP local loopback (127.0.0.1) utilisé par Qt Multimedia sous Android
// pour transmettre les en-têtes HTTP (User-Agent, Range) aux flux YouTube HTTPS
// sans déclencher d'erreur 403 ni bloquer la lecture en attendant un téléchargement.
class LocalStreamProxy : public QObject {
    Q_OBJECT
public:
    explicit LocalStreamProxy(QObject *parent = nullptr);
    ~LocalStreamProxy() override;

    // Enregistre un flux distant et renvoie une URL http://127.0.0.1:<port>/s/<jeton>.
    // Retourne une URL vide si le serveur local n'a pas pu démarrer.
    QUrl registerStream(const QUrl &remoteUrl, const QString &userAgent);
    void clear();

private:
    struct StreamEntry {
        QUrl url;
        QString userAgent;
    };

    bool ensureListening();
    void onNewConnection();
    void handleRequest(class QTcpSocket *socket, const QByteArray &rawHeaders);

    QTcpServer m_server;
    QNetworkAccessManager m_net;
    QHash<QString, StreamEntry> m_entries;
    QStringList m_order;
    QList<QPointer<QNetworkReply>> m_replies;
};
