#include "LocalStreamProxy.h"

#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QTcpSocket>
#include <QTimer>

namespace {

constexpr int kMaxRegisteredStreams = 4;
constexpr int kHeaderTimeoutMs = 15000;

QString makeToken()
{
    return QString::number(QRandomGenerator::system()->generate64(), 16).rightJustified(16, '0')
           + QString::number(QRandomGenerator::system()->generate64(), 16).rightJustified(16, '0');
}

QByteArray statusReason(int code)
{
    switch (code) {
    case 200: return "OK";
    case 206: return "Partial Content";
    case 400: return "Bad Request";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 416: return "Range Not Satisfiable";
    case 502: return "Bad Gateway";
    case 504: return "Gateway Timeout";
    default: return "OK";
    }
}

qint64 totalLengthFromContentRange(const QByteArray &cr)
{
    const qsizetype slash = cr.lastIndexOf('/');
    if (slash < 0)
        return -1;
    const QByteArray tail = cr.mid(slash + 1).trimmed();
    if (tail.isEmpty() || tail == "*")
        return -1;
    bool ok = false;
    const qint64 total = tail.toLongLong(&ok);
    return (ok && total >= 0) ? total : -1;
}

void writeSimpleError(QTcpSocket *socket, int code, const char *msg)
{
    const QByteArray body(msg);
    socket->write("HTTP/1.1 " + QByteArray::number(code) + " " + statusReason(code)
                  + "\r\nContent-Type: text/plain\r\nContent-Length: " + QByteArray::number(body.size())
                  + "\r\nConnection: close\r\n\r\n" + body);
    socket->disconnectFromHost();
}

}  // namespace

LocalStreamProxy::LocalStreamProxy(QObject *parent) : QObject(parent)
{
    connect(&m_server, &QTcpServer::newConnection, this, &LocalStreamProxy::onNewConnection);
}

LocalStreamProxy::~LocalStreamProxy()
{
    clear();
}

bool LocalStreamProxy::ensureListening()
{
    if (m_server.isListening())
        return true;
    return m_server.listen(QHostAddress::LocalHost, 0);
}

QUrl LocalStreamProxy::registerStream(const QUrl &remoteUrl, const QString &userAgent)
{
    if (!remoteUrl.isValid() || !ensureListening())
        return {};
    const QString scheme = remoteUrl.scheme().toLower();
    if (scheme != QLatin1String("https") && scheme != QLatin1String("http"))
        return {};

    const QString token = makeToken();
    m_entries.insert(token, {remoteUrl, userAgent});
    m_order.append(token);
    while (m_order.size() > kMaxRegisteredStreams)
        m_entries.remove(m_order.takeFirst());

    QUrl out;
    out.setScheme(QStringLiteral("http"));
    out.setHost(QStringLiteral("127.0.0.1"));
    out.setPort(m_server.serverPort());
    out.setPath(QStringLiteral("/s/") + token);
    return out;
}

void LocalStreamProxy::clear()
{
    m_entries.clear();
    m_order.clear();
    for (const auto &r : std::exchange(m_replies, {})) {
        if (r)
            r->abort();
    }
}

void LocalStreamProxy::onNewConnection()
{
    while (QTcpSocket *socket = m_server.nextPendingConnection()) {
        auto buf = std::make_shared<QByteArray>();
        auto handled = std::make_shared<bool>(false);
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QTcpSocket::readyRead, this, [this, socket, buf, handled] {
            if (*handled)
                return;
            buf->append(socket->readAll());
            if (buf->size() > 32 * 1024) {
                *handled = true;
                writeSimpleError(socket, 400, "Headers too large");
                return;
            }
            const qsizetype end = buf->indexOf("\r\n\r\n");
            if (end < 0)
                return;
            *handled = true;
            handleRequest(socket, buf->left(end));
        });
    }
}

void LocalStreamProxy::handleRequest(QTcpSocket *socket, const QByteArray &rawHeaders)
{
    const QList<QByteArray> lines = rawHeaders.split('\n');
    if (lines.isEmpty()) {
        writeSimpleError(socket, 400, "Bad request");
        return;
    }
    const QList<QByteArray> reqLine = lines.first().trimmed().split(' ');
    if (reqLine.size() < 2) {
        writeSimpleError(socket, 400, "Bad request");
        return;
    }
    const QByteArray method = reqLine[0].toUpper();
    if (method != "GET" && method != "HEAD") {
        writeSimpleError(socket, 405, "Method not allowed");
        return;
    }
    const QString path = QString::fromUtf8(reqLine[1]);
    if (!path.startsWith(QLatin1String("/s/"))) {
        writeSimpleError(socket, 404, "Not found");
        return;
    }
    const QString token = path.mid(3).section('?', 0, 0);
    const auto it = m_entries.constFind(token);
    if (it == m_entries.cend()) {
        writeSimpleError(socket, 404, "Stream expired");
        return;
    }

    QByteArray rangeHeader;
    for (int i = 1; i < lines.size(); ++i) {
        const QByteArray line = lines[i].trimmed();
        const qsizetype colon = line.indexOf(':');
        if (colon <= 0)
            continue;
        if (line.left(colon).trimmed().toLower() == "range")
            rangeHeader = line.mid(colon + 1).trimmed();
    }

    QNetworkRequest req(it->url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    if (!it->userAgent.isEmpty())
        req.setHeader(QNetworkRequest::UserAgentHeader, it->userAgent);
    // googlevideo.com répond 403 à HEAD : on le traduit en GET Range: bytes=0-0.
    const bool isHead = (method == "HEAD");
    if (isHead)
        req.setRawHeader("Range", "bytes=0-0");
    else if (!rangeHeader.isEmpty())
        req.setRawHeader("Range", rangeHeader);

    QNetworkReply *reply = m_net.get(req);
    m_replies.append(reply);

    auto headersSent = std::make_shared<bool>(false);
    QPointer<QTcpSocket> sockGuard(socket);
    QPointer<QNetworkReply> replyGuard(reply);
    auto *headerTimer = new QTimer(reply);
    headerTimer->setSingleShot(true);
    connect(headerTimer, &QTimer::timeout, reply, [headersSent, sockGuard, replyGuard] {
        if (*headersSent)
            return;
        if (sockGuard)
            writeSimpleError(sockGuard, 504, "Upstream timeout");
        if (replyGuard)
            replyGuard->abort();
    });
    headerTimer->start(kHeaderTimeoutMs);

    auto sendHeaders = [headersSent, sockGuard, replyGuard, headerTimer, isHead] {
        if (*headersSent || !sockGuard || !replyGuard)
            return;
        const int code = replyGuard->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        // Ne jamais relayer les réponses 3xx intermédiaires avant la fin de la redirection.
        if (code < 100 || (code >= 300 && code < 400))
            return;
        *headersSent = true;
        headerTimer->stop();
        if (isHead) {
            QByteArray out;
            if (code == 200 || code == 206) {
                qint64 totalLen = totalLengthFromContentRange(replyGuard->rawHeader("Content-Range"));
                if (totalLen < 0 && code == 200) {
                    bool ok = false;
                    const qint64 parsed = replyGuard->rawHeader("Content-Length").trimmed().toLongLong(&ok);
                    if (ok && parsed >= 0)
                        totalLen = parsed;
                }
                out = "HTTP/1.1 200 OK\r\n";
                const QByteArray ct = replyGuard->rawHeader("Content-Type");
                if (!ct.isEmpty())
                    out += "Content-Type: " + ct + "\r\n";
                if (totalLen >= 0)
                    out += "Content-Length: " + QByteArray::number(totalLen) + "\r\n";
                out += "Accept-Ranges: bytes\r\nConnection: close\r\n\r\n";
            } else {
                out = "HTTP/1.1 " + QByteArray::number(code) + " " + statusReason(code)
                      + "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            }
            sockGuard->write(out);
            replyGuard->abort();
            sockGuard->disconnectFromHost();
            return;
        }
        QByteArray out = "HTTP/1.1 " + QByteArray::number(code) + " " + statusReason(code) + "\r\n";
        const QByteArray ct = replyGuard->rawHeader("Content-Type");
        if (!ct.isEmpty())
            out += "Content-Type: " + ct + "\r\n";
        const QByteArray cl = replyGuard->rawHeader("Content-Length");
        if (!cl.isEmpty())
            out += "Content-Length: " + cl + "\r\n";
        const QByteArray cr = replyGuard->rawHeader("Content-Range");
        if (!cr.isEmpty())
            out += "Content-Range: " + cr + "\r\n";
        out += "Accept-Ranges: bytes\r\nConnection: close\r\n\r\n";
        sockGuard->write(out);
    };

    connect(socket, &QTcpSocket::disconnected, reply, [replyGuard] {
        if (replyGuard)
            replyGuard->abort();
    });
    connect(reply, &QNetworkReply::metaDataChanged, socket, sendHeaders);
    if (!isHead) {
        connect(reply, &QNetworkReply::readyRead, socket, [sockGuard, replyGuard, sendHeaders] {
            if (!sockGuard || !replyGuard)
                return;
            sendHeaders();
            const QByteArray chunk = replyGuard->readAll();
            if (!chunk.isEmpty())
                sockGuard->write(chunk);
        });
    }
    connect(reply, &QNetworkReply::finished, this, [this, sockGuard, replyGuard, isHead, headersSent, headerTimer, sendHeaders] {
        headerTimer->stop();
        if (replyGuard) {
            m_replies.removeAll(replyGuard);
            if (sockGuard) {
                if (!isHead) {
                    const QByteArray rem = replyGuard->readAll();
                    sendHeaders();
                    if (!rem.isEmpty())
                        sockGuard->write(rem);
                } else {
                    sendHeaders();
                }
                if (!*headersSent)
                    writeSimpleError(sockGuard, 502, "Upstream error");
                else
                    sockGuard->disconnectFromHost();
            }
            replyGuard->deleteLater();
        }
    });
}
