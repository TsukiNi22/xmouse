/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file Server.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Attribute
#define _Exception
#include <utils/utils.hpp>
#include "xmouse/security/Certificate.hpp"
#include "xmouse/net/link/Protocol.hpp"
#include "xmouse/security/Crypto.hpp"
#include "xmouse/net/web/Server.hpp"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <gtest/gtest.h>
#include <QEventLoop>
#include <QPointer>
#include <QSslKey>
#include <QTimer>
#include <memory>
#include <vector>
#include <QList>

//----------------------------------------------------------------//
/* TOOLS */

static void ensure_app(void)
{
    static int argc = 1;
    static char name[] = "unit_tests";
    static char* argv[] = {name, nullptr};
    // Never destroyed: a static QCoreApplication deleted by exit() runs after the statics of Qt (crash at the end of a lone test)
    if (!QCoreApplication::instance()) (void)new QCoreApplication(argc, argv);
}

// Run the event loop until done() or the timeout (false = timeout)
template<typename Fn>
static bool wait_for(Fn done, const int milliseconds = 20000)
{
    QEventLoop loop;
    QTimer poll;
    QTimer timeout;

    if (done()) return true;
    QObject::connect(&poll, &QTimer::timeout, &loop, [&]() {if (done()) loop.quit();});
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    poll.start(20);
    timeout.start(milliseconds);
    loop.exec();
    return done();
}

// A web server on the loopback (random port) and what reaches it
struct Web {
    QTemporaryDir dir;
    xmouse::security::Certificate cert{dir.path()};
    xmouse::net::Server server;
    QList<xmouse::net::WebSocket*> accepted; // server side of the upgraded sockets
    QList<qsizetype> received; // sizes of the binary messages they got

    Web()
    {
        QSslConfiguration config = QSslConfiguration::defaultConfiguration();

        this->cert.load();
        config.setLocalCertificate(this->cert.certificate());
        config.setPrivateKey(this->cert.key());
        xmouse::security::configure_tls(config, false);
        this->server.listen("127.0.0.1", 0, config);
        QObject::connect(&this->server, &xmouse::net::Server::newSocket, &this->server, [this](xmouse::net::WebSocket* socket) {this->keep(socket);});
        QObject::connect(&this->server, &xmouse::net::Server::newPad, &this->server, [this](xmouse::net::WebSocket* socket) {this->keep(socket);});
    };

    void keep(xmouse::net::WebSocket* socket)
    {
        socket->setParent(&this->server);
        this->accepted.append(socket);
        QObject::connect(socket, &xmouse::net::WebSocket::binaryReceived, socket, [this](const QByteArray& data) {this->received.append(data.size());});
    };
};

struct Client {
    std::unique_ptr<xmouse::net::WebSocket> socket;
    bool opened = false;
    bool failed = false;
    bool closed = false;

    Client(const Web& web, const QString& path)
    {
        QSslConfiguration config = QSslConfiguration::defaultConfiguration();

        xmouse::security::configure_tls(config, true);
        this->socket.reset(xmouse::net::WebSocket::connectTo("127.0.0.1", web.server.port(), path, config));
        QObject::connect(this->socket.get(), &xmouse::net::WebSocket::opened, this->socket.get(), [this]() {this->opened = true;});
        QObject::connect(this->socket.get(), &xmouse::net::WebSocket::failed, this->socket.get(), [this]() {this->failed = true;});
        QObject::connect(this->socket.get(), &xmouse::net::WebSocket::closed, this->socket.get(), [this]() {this->closed = true;});
    };

    bool answered(void) {return wait_for([this]() {return this->opened || this->failed;});};
};

//----------------------------------------------------------------//
/* TESTS */

TEST(Server, StricterConnection1)
{
    ensure_app();
    Web web;

    for (const QString& path: {QString("/lane"), QString("/other")}) {
        Client client(web, path);
        ASSERT_TRUE(client.answered());
        EXPECT_FALSE(client.opened) << path.toStdString();
    }
    EXPECT_TRUE(web.accepted.isEmpty());
}

TEST(Server, StricterConnection2)
{
    ensure_app();
    Web web;
    Client client(web, "/ws");

    ASSERT_TRUE(client.answered());
    ASSERT_TRUE(client.opened);
    ASSERT_TRUE(wait_for([&]() {return web.accepted.size() == 1;}));
    client.socket->sendBinary(QByteArray(XMOUSE_MAX_HELLO + 1, 'a'));
    ASSERT_TRUE(wait_for([&]() {return client.closed;}));
    EXPECT_TRUE(web.received.isEmpty());
}

TEST(Server, StricterConnection3)
{
    ensure_app();
    Web web;
    Client client(web, "/ws");
    // A masked binary frame of 1 MiB: its header alone
    const QByteArray header = QByteArray::fromHex("82ff000000000010000001020304");

    ASSERT_TRUE(client.answered());
    ASSERT_TRUE(client.opened);
    client.socket->socket()->write(header);
    EXPECT_TRUE(wait_for([&]() {return client.closed;}));
}

TEST(Server, StricterConnection4)
{
    ensure_app();
    Web web;
    Client client(web, "/ws");

    ASSERT_TRUE(client.answered());
    ASSERT_TRUE(client.opened);
    ASSERT_TRUE(wait_for([&]() {return web.accepted.size() == 1;}));
    web.accepted.front()->trust();
    client.socket->sendBinary(QByteArray(2 * XMOUSE_MAX_HELLO, 'a'));
    ASSERT_TRUE(wait_for([&]() {return !web.received.isEmpty();}));
    EXPECT_EQ(web.received.front(), 2 * XMOUSE_MAX_HELLO);
}

TEST(Server, StricterConnection5)
{
    ensure_app();
    Web web;
    std::vector<std::unique_ptr<Client>> clients;

    for (int i = 0; i < 8; ++i) {
        clients.push_back(std::make_unique<Client>(web, i % 2 ? "/ws" : "/padws"));
        ASSERT_TRUE(clients.back()->answered());
        ASSERT_TRUE(clients.back()->opened) << i;
    }
    {
        Client one_more(web, "/ws");
        ASSERT_TRUE(one_more.answered());
        EXPECT_FALSE(one_more.opened);
    }
    ASSERT_TRUE(wait_for([&]() {return web.accepted.size() == 8;}));
    web.accepted.front()->trust();
    Client next(web, "/ws");
    ASSERT_TRUE(next.answered());
    EXPECT_TRUE(next.opened);
}
