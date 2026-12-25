/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 05/11/2026 by @author Tsukini

File Name:
##  @file Server.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Attribute
#define _Exception
#include <utils/utils.hpp>
#include "xmouse/net/web/Server.hpp"
#include "xmouse/core/Config.hpp"
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QHostAddress>
#include <QSslSocket>
#include <algorithm>
#include <QFileInfo>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QFile>

// Answer headers of every response
static const QByteArray SECURITY_HEADERS =
    "Content-Security-Policy: default-src 'self'; img-src 'self' blob: data:; connect-src 'self' https://api.github.com; style-src 'self' 'unsafe-inline'; script-src 'self'; worker-src 'self' blob:; frame-ancestors 'none'; base-uri 'none'; form-action 'none'\r\n"
    "X-Content-Type-Options: nosniff\r\n"
    "Referrer-Policy: no-referrer\r\n"
    "Cache-Control: no-store\r\n"
    "Cross-Origin-Opener-Policy: same-origin\r\n"
    "Cross-Origin-Resource-Policy: same-origin\r\n"
    "Permissions-Policy: camera=(self), microphone=(), geolocation=()\r\n"; // camera: QR code scanner of the web client

#define HELLO_TIMEOUT 8000 // ms to send the ClientHello and finish the handshake
#define HELLO_MAX 16389 // one TLS record: 5 + 16384
#define PENDING_PER_ADDRESS 8 // upgraded sockets of one address not authenticated yet
#define PENDING_MAX 128 // of every address together

static inline int be16(const unsigned char* b, const qsizetype at)
{
    return (b[at] << 8) | b[at + 1];
}

// Data of an extension of the ClientHello opening a connection (its first record): offset and length, -1 = not there
static qsizetype hello_extension(const QByteArray& data, const int wanted, int& length)
{
    const unsigned char* b = reinterpret_cast<const unsigned char*>(data.constData());
    const qsizetype size = data.size();
    qsizetype p = 5;
    qsizetype end = 0;

    if (size < 5 || b[0] != 0x16) return -1;
    end = 5 + be16(b, 3);
    if (size < end || end - p < 4 || b[p] != 0x01) return -1; // not all there / not a ClientHello
    p += 4 + 2 + 32; // handshake header, version, random
    if (p + 1 > end) return -1;
    p += 1 + b[p]; // session id
    if (p + 2 > end) return -1;
    p += 2 + be16(b, p); // cipher suites
    if (p + 1 > end) return -1;
    p += 1 + b[p]; // compression methods
    if (p + 2 > end) return -1;
    end = std::min(end, p + 2 + be16(b, p));
    p += 2;
    while (p + 4 <= end) {
        const int type = be16(b, p);
        length = be16(b, p + 2);
        p += 4;
        if (p + length > end) return -1;
        if (type == wanted) return p;
        p += length;
    }
    return -1;
}

QString xmouse::net::TlsServer::serverName(const QByteArray& data, bool& complete)
{
    const unsigned char* b = reinterpret_cast<const unsigned char*>(data.constData());
    const qsizetype size = data.size();
    qsizetype p = 0;
    int length = 0;

    complete = true;
    if (size > 0 && b[0] != 0x16) return ""; // not a handshake: the TLS layer refuses it
    if (size < 5 || size < 5 + be16(b, 3)) {complete = false; return "";}

    // server_name: list length (2), name type (1, 0 = host name), name length (2), name
    p = hello_extension(data, 0, length);
    if (p < 0 || length < 5 || b[p + 2] != 0 || 5 + be16(b, p + 3) > length) return "";
    return QString::fromLatin1(data.mid(p + 5, be16(b, p + 3))).toLower();
}

bool xmouse::net::TlsServer::offersProtocols(const QByteArray& hello)
{
    int length = 0;

    return hello_extension(hello, 16, length) >= 0; // application_layer_protocol_negotiation
}

static QByteArray content_type(const QString& path)
{
    const QString ext = QFileInfo(path).suffix().toLower();

    if (ext == "html") return "text/html; charset=utf-8";
    if (ext == "js" || ext == "mjs") return "text/javascript; charset=utf-8";
    if (ext == "css") return "text/css; charset=utf-8";
    if (ext == "svg") return "image/svg+xml";
    if (ext == "png") return "image/png";
    if (ext == "json" || ext == "webmanifest") return "application/manifest+json";
    if (ext == "apk") return "application/vnd.android.package-archive";
    if (ext == "txt") return "text/plain; charset=utf-8";
    return "application/octet-stream";
}

void xmouse::net::TlsServer::setNamed(const QString& name, const QSslConfiguration& config)
{
    this->_name = name.toLower();
    this->_named = config;
    if (!this->_name.isEmpty()) this->_named.setPeerVerifyMode(QSslSocket::VerifyNone);
}

void xmouse::net::TlsServer::incomingConnection(qintptr descriptor)
{
    QSslSocket* socket = new QSslSocket(this);
    QPointer<QSslSocket> guard = socket;

    socket->setSslConfiguration(this->sslConfiguration());
    if (!socket->setSocketDescriptor(descriptor)) {socket->deleteLater(); return;}
    socket->setProperty("xmouse_hello", true);
    QObject::connect(socket, &QSslSocket::readyRead, this, [this, socket]() {
        if (socket->property("xmouse_hello").toBool()) this->onHello_(socket);
    });
    QObject::connect(socket, &QSslSocket::encrypted, this, [this, socket]() {
        socket->disconnect(this);
        this->addPendingConnection(socket); // emits pendingConnectionAvailable
    });
    QObject::connect(socket, &QSslSocket::errorOccurred, this, [socket](QAbstractSocket::SocketError) {socket->deleteLater();});
    QObject::connect(socket, &QSslSocket::handshakeInterruptedOnError, this, [socket](const QSslError&) {socket->abort();});
    QTimer::singleShot(HELLO_TIMEOUT, this, [guard]() {
        if (guard && !guard->isEncrypted()) {guard->abort(); guard->deleteLater();}
    });
}

void xmouse::net::TlsServer::onHello_(QSslSocket* socket)
{
    bool complete = true;
    const QByteArray hello = socket->peek(HELLO_MAX); // not consumed: the TLS layer reads it again
    const QString name = TlsServer::serverName(hello, complete);

    if (!complete && hello.size() < HELLO_MAX) return; // next segment (big hellos: post-quantum key shares)
    socket->setProperty("xmouse_hello", false);
    QSslConfiguration config = !this->_name.isEmpty() && name == this->_name ? this->_named : socket->sslConfiguration();
    if (!TlsServer::offersProtocols(hello)) {
        config.setPeerVerifyMode(QSslSocket::QueryPeer); // self-signed: compared with the one pinned, not verified
        config.setCaCertificates({}); // no list of authorities asked for
    }
    socket->setSslConfiguration(config);
    socket->startServerEncryption();
}

xmouse::net::Server::Server(QObject* parent)
: QObject(parent)
{
    QObject::connect(&this->_server, &QSslServer::pendingConnectionAvailable, this, &Server::onConnection_);
}

void xmouse::net::Server::listen(const QString& address, const quint16 port, const QSslConfiguration& tls)
{
    QSslConfiguration config = tls;

    config.setPeerVerifyMode(QSslSocket::VerifyNone); // browsers: nothing asked (the native devices are, see onHello_)
    this->_server.setSslConfiguration(config);
    this->_server.setMaxPendingConnections(64);
    if (!this->_server.listen(QHostAddress(address), port)) _unlikely
        throw utils::exception::ErrorException(utils::exception::ExternalCode::Network, "Cannot listen on " + address.toStdString() + ":" + std::to_string(port) + ": " + this->_server.errorString().toStdString());
}

void xmouse::net::Server::onConnection_(void)
{
    while (this->_server.hasPendingConnections()) {
        QSslSocket* socket = qobject_cast<QSslSocket*>(this->_server.nextPendingConnection());
        QPointer<QSslSocket> guard = socket;

        if (!socket) continue;
        if (this->_filter && !this->_filter(socket->peerAddress())) {socket->abort(); socket->deleteLater(); continue;}
        socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
        socket->setProperty("xmouse_buffer", QByteArray());
        QObject::connect(socket, &QSslSocket::readyRead, this, [this, socket]() {this->onRequest_(socket);});
        QObject::connect(socket, &QSslSocket::disconnected, socket, &QObject::deleteLater);

        // Slow clients: 10 s to send the request
        QTimer::singleShot(10000, socket, [guard]() {
            if (guard && guard->property("xmouse_upgraded").toBool() == false) guard->abort();
        });
    }
}

bool xmouse::net::Server::crowded_(const QString& address)
{
    qsizetype same = 0;

    this->_pending.removeIf([](const QPointer<WebSocket>& ws) {return !ws || ws->isTrusted() || !ws->isOpen();});
    for (const QPointer<WebSocket>& ws: std::as_const(this->_pending))
        if (ws->property("xmouse_address").toString() == address) ++same;
    return same >= PENDING_PER_ADDRESS || this->_pending.size() >= PENDING_MAX;
}

void xmouse::net::Server::answer_(QSslSocket* socket, const int status, const QByteArray& type, const QByteArray& body, const bool close)
{
    static const QHash<int, QByteArray> REASONS = {{200, "OK"}, {400, "Bad Request"}, {403, "Forbidden"}, {404, "Not Found"}, {405, "Method Not Allowed"}, {429, "Too Many Requests"}, {431, "Request Header Fields Too Large"}};
    QByteArray response = "HTTP/1.1 " + QByteArray::number(status) + " " + REASONS.value(status, "Error") + "\r\n";

    response += SECURITY_HEADERS;
    response += "Content-Type: " + type + "\r\n";
    response += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    response += close ? "Connection: close\r\n\r\n" : "Connection: keep-alive\r\n\r\n";
    if (!socket->property("xmouse_head").toBool()) response += body;
    socket->write(response);
    if (close) socket->disconnectFromHost();
}

void xmouse::net::Server::onRequest_(QSslSocket* socket)
{
    QByteArray buffer = socket->property("xmouse_buffer").toByteArray() + socket->readAll();
    const qsizetype end = buffer.indexOf("\r\n\r\n");
    QList<QByteArray> lines;
    QList<QByteArray> request;
    QHash<QByteArray, QByteArray> headers;
    QString path;
    QByteArray rest;

    if (end < 0) {
        if (buffer.size() > 16384) this->answer_(socket, 431, "text/plain", "Too large");
        else socket->setProperty("xmouse_buffer", buffer);
        return;
    }
    rest = buffer.mid(end + 4);
    lines = buffer.left(end).split('\n');
    request = lines.front().trimmed().split(' ');
    for (qsizetype i = 1; i < lines.size(); ++i) {
        const qsizetype colon = lines[i].indexOf(':');
        if (colon > 0) headers[lines[i].left(colon).trimmed().toLower()] = lines[i].mid(colon + 1).trimmed();
    }
    socket->setProperty("xmouse_buffer", QByteArray());
    if (request.size() != 3 || (request[0] != "GET" && request[0] != "HEAD")) {this->answer_(socket, 405, "text/plain", "GET only"); return;}
    socket->setProperty("xmouse_head", request[0] == "HEAD");
    path = QString::fromUtf8(QByteArray::fromPercentEncoding(request[1].split('?').front()));
    if (path.contains("..") || path.contains('\\') || !path.startsWith('/')) {this->answer_(socket, 400, "text/plain", "Bad path"); return;}

    // Websocket upgrade: the socket leaves the http server
    if (path == "/ws" || path == "/padws") {
        const QByteArray key = headers.value("sec-websocket-key");
        if (key.isEmpty() || !headers.value("upgrade").toLower().contains("websocket") || headers.value("sec-websocket-version") != "13") {
            this->answer_(socket, 400, "text/plain", "Websocket upgrade expected");
            return;
        }
        if (socket->peerAddress().isLoopback() && headers.contains("cf-connecting-ip")) socket->setProperty("xmouse_forwarded", QString::fromLatin1(headers.value("cf-connecting-ip")));
        const QString forwarded = socket->property("xmouse_forwarded").toString();
        const QString address = forwarded.isEmpty() ? socket->peerAddress().toString() : forwarded;
        if (this->crowded_(address)) {this->answer_(socket, 429, "text/plain", "Too many connections"); return;}
        const QByteArray accept = QCryptographicHash::hash(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", QCryptographicHash::Sha1).toBase64();
        socket->write("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + accept + "\r\n\r\n");
        socket->setProperty("xmouse_upgraded", true);
        socket->disconnect(this);
        QObject::disconnect(socket, &QSslSocket::disconnected, socket, &QObject::deleteLater);
        WebSocket* ws = new WebSocket(socket, true, rest);
        ws->setProperty("xmouse_address", address);
        this->_pending.append(ws);
        if (path == "/padws") emit this->newPad(ws, QString::fromUtf8(headers.value("user-agent")));
        else emit this->newSocket(ws, QString::fromUtf8(headers.value("user-agent")));
        return;
    }

    // Api
    if (path == "/api/info") {
        this->answer_(socket, 200, "application/json", QJsonDocument(this->_info ? this->_info() : QJsonObject()).toJson(QJsonDocument::Compact), false);
        return;
    }
    if (path == "/app/version" || path == "/app/xmouse.apk") {
        QFile file(path == "/app/version" ? ":/android/version.txt" : ":/android/xmouse.apk");
        if (!file.exists()) file.setFileName(core::Config::dataDir() + (path == "/app/version" ? "/version.txt" : "/xmouse.apk"));
        if (!file.open(QIODevice::ReadOnly)) {this->answer_(socket, 404, "text/plain", "No android application in this build"); return;}
        this->answer_(socket, 200, content_type(file.fileName()), file.readAll());
        return;
    }

    // Web client
    if (path == "/") path = "/index.html";
    if (path == "/pad") path = "/pad.html";
    QFile file(":/web" + path);
    if (!file.open(QIODevice::ReadOnly)) {this->answer_(socket, 404, "text/plain", "Not found"); return;}
    this->answer_(socket, 200, content_type(path), file.readAll(), false);
}
