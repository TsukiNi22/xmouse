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
##  @file Server.hpp

File Description:
##  HTTPS server of the host: web client, android app, api, websocket upgrade
\**************************************************************/

#ifndef SERVER_H
    #define SERVER_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>   // _cold, _nodiscard
    #include "WebSocket.hpp"     // xmouse::net::WebSocket
    #include <QSslConfiguration> // QSslConfiguration
    #include <QJsonObject>       // QJsonObject
    #include <QSslServer>        // QSslServer
    #include <QByteArray>        // QByteArray
    #include <functional>        // std::function
    #include <QPointer>          // QPointer
    #include <QObject>           // QObject
    #include <QString>           // QString
    #include <QList>             // QList

namespace xmouse::net { // namespace start
//----------------------------------------------------------------//
/* CLASS */

/*
 * QSslServer reading the name asked by the client (SNI of the ClientHello) before the handshake:
 *  - the named name (the tailnet name with its tailscale certificate) -> the named configuration
 *  - anything else (an address, no SNI: the native clients) -> the default one (self-signed, pinned)
 * A client without ALPN (the native devices; every browser sends it) is asked for its certificate: a member shows it
 * A socket is pending once encrypted (like QSslServer)
*/
class TlsServer final: public QSslServer {
    private:
        QString _name = ""; // "" = one certificate for everybody
        QSslConfiguration _named;

        // ---------- Pre-Function -------- //
        void onHello_(QSslSocket* socket); // ClientHello complete: certificate chosen, handshake started

    protected:
        // ---------- Pre-Function -------- //
        void incomingConnection(qintptr descriptor) override;

    public:
        // ---------- Pre-Function -------- //
        void setNamed(const QString& name, const QSslConfiguration& config); // "" = removed
        _cold _nodiscard static QString serverName(const QByteArray& hello, bool& complete); // SNI of a ClientHello (lower case, "" = none), complete = false while the record is not all there
        _cold _nodiscard static bool offersProtocols(const QByteArray& hello); // ALPN in a complete ClientHello

        // ------------ Function ---------- //
        /* getter */
        _cold _nodiscard inline const QString& named(void) const {return this->_name;};

        // ---------- Constructor --------- //
        explicit TlsServer(QObject* parent = nullptr): QSslServer(parent) { /* Nothing */ };

        // ----------- Destructor --------- //
        ~TlsServer() override = default;
};

/*
 * Routes (GET only):
 *  /                -> web client (qrc :/web/index.html), the android app banner shown on phones
 *  /<file>          -> qrc :/web/<file>
 *  /app/xmouse.apk   -> android application (qrc :/android/xmouse.apk, or <data>/xmouse.apk)
 *  /api/info        -> {"name", "version", "apk": version, "fingerprint", "pq": true}
 *  /ws              -> websocket upgrade of a member (newSocket)
 *  /pad             -> the touchpad page (qrc :/web/pad.html)
 *  /padws           -> websocket upgrade of a phone / web pad (newPad)
 * An upgraded socket takes small messages only until it is authenticated, and their number is limited per address
 * Every answer has strict security headers (CSP self, no-store, nosniff, frame-ancestors none)
*/
class Server: public QObject {
    Q_OBJECT

    private:
        TlsServer _server;
        std::function<QJsonObject(void)> _info; // /api/info content
        std::function<bool(const QHostAddress&)> _filter; // false = connection dropped (banned address)

        QList<QPointer<WebSocket>> _pending; // upgraded sockets not authenticated yet

        // ---------- Pre-Function -------- //
        _cold _nodiscard bool crowded_(const QString& address); // too many sockets not authenticated (of this address, or of all)
        void onConnection_(void);
        void onRequest_(QSslSocket* socket);
        void answer_(QSslSocket* socket, const int status, const QByteArray& type, const QByteArray& body, const bool close = true);

    public:
        // ---------- Pre-Function -------- //
        void listen(const QString& address, const quint16 port, const QSslConfiguration& tls); // throws Network

        // ------------ Function ---------- //
        /* setter */
        _cold inline void setNamedCertificate(const QString& name, const QSslConfiguration& tls) {this->_server.setNamed(name, tls);}; // served to the clients asking this name ("" = none)
        inline void stop(void)                           {this->_server.close();};
        inline void setInfo(const std::function<QJsonObject(void)>& info)                        {this->_info = info;};
        inline void setFilter(const std::function<bool(const QHostAddress&)>& filter)            {this->_filter = filter;};
        _cold _nodiscard inline quint16 port(void) const {return this->_server.serverPort();};

        // ---------- Constructor --------- //
        explicit Server(QObject* parent = nullptr);

        // ----------- Destructor --------- //
        ~Server() override = default;

    signals:
        void newSocket(xmouse::net::WebSocket* socket, const QString& userAgent); // owned by the receiver
        void newPad(xmouse::net::WebSocket* socket, const QString& userAgent); // /padws: a phone / web pad (owned by the receiver, not authenticated yet)
};

} // namespace end
#endif /* SERVER_H */
