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
##  @file Hub.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Attribute
#define _Exception
#include <utils/utils.hpp>
#include "xmouse/security/Certificate.hpp"
#include "xmouse/security/PairingCode.hpp"
#include "xmouse/net/web/WebSocket.hpp"
#include "xmouse/security/Crypto.hpp"
#include "xmouse/security/Group.hpp"
#include "xmouse/net/link/Mesh.hpp"
#include "xmouse/core/hub/Hub.hpp"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <gtest/gtest.h>
#include <QJsonArray>
#include <QEventLoop>
#include <QSslKey>
#include <memory>
#include <QTimer>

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

// A device without screen on the loopback: its own folders, no discovery, no udp, no local approval
class HubTest: public ::testing::Test {
    protected:
        QTemporaryDir _home;
        std::unique_ptr<xmouse::core::Config> _config;
        std::unique_ptr<xmouse::core::Hub> _hub;

        void SetUp(void) override
        {
            ensure_app();
            qputenv("XMOUSE_HOME", this->_home.path().toUtf8());
            qunsetenv("DISPLAY"); // never the clipboard of the session
            qunsetenv("XDG_SESSION_TYPE");
            this->_config = std::make_unique<xmouse::core::Config>();
            xmouse::core::Settings& s = this->_config->settings();
            s.name = "desk";
            s.bind = "127.0.0.1";
            s.port = 0;
            s.discovery = false;
            s.udp = false;
            s.joinApproval = false;
            s.maxAuthFailures = 3;
            s.downloadDir = this->_home.filePath("received");
            this->_hub = std::make_unique<xmouse::core::Hub>(*this->_config);
            this->_hub->start();
            this->_hub->createNetwork("desk");
        };

        void TearDown(void) override
        {
            this->_hub.reset();
            this->_config.reset();
            qunsetenv("XMOUSE_HOME");
        };
};

// A web pad of the hub and what it was told
struct PadClient {
    std::unique_ptr<xmouse::net::WebSocket> socket;
    QStringList types;
    bool opened = false;
    bool ended = false; // closed, or never opened

    explicit PadClient(const quint16 port)
    {
        QSslConfiguration config = QSslConfiguration::defaultConfiguration();

        xmouse::security::configure_tls(config, true);
        this->socket.reset(xmouse::net::WebSocket::connectTo("127.0.0.1", port, "/padws", config));
        QObject::connect(this->socket.get(), &xmouse::net::WebSocket::opened, this->socket.get(), [this]() {this->opened = true;});
        QObject::connect(this->socket.get(), &xmouse::net::WebSocket::failed, this->socket.get(), [this]() {this->ended = true;});
        QObject::connect(this->socket.get(), &xmouse::net::WebSocket::closed, this->socket.get(), [this]() {this->ended = true;});
        QObject::connect(this->socket.get(), &xmouse::net::WebSocket::textReceived, this->socket.get(), [this](const QString& text) {
            this->types.append(QJsonDocument::fromJson(text.toUtf8()).object().value("t").toString());
        });
        (void)wait_for([this]() {return this->opened || this->ended;});
    };

    void pair(const QString& code)
    {
        const QJsonObject o{{"t", "pair"}, {"code", code}, {"name", "pad"}, {"kind", "web"}};

        this->socket->sendText(QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)));
    };
};

//----------------------------------------------------------------//
/* TESTS */

TEST_F(HubTest, FilesOfAMemberStricterOffer)
{
    QTemporaryDir dir;
    xmouse::security::Certificate cert{dir.path()};
    xmouse::security::Group group{dir.path()};
    xmouse::security::PairingCode code;
    xmouse::net::Mesh mesh;
    xmouse::net::PeerContext& ctx = mesh.context();
    QSslConfiguration server = QSslConfiguration::defaultConfiguration();
    QSslConfiguration client = QSslConfiguration::defaultConfiguration();
    const QString hub = this->_hub->group().self();

    cert.load();
    group.load();
    ctx.group = &group;
    ctx.code = &code;
    ctx.fingerprint = cert.fingerprint();
    ctx.name = "laptop";
    ctx.os = "linux";
    xmouse::security::configure_tls(client, true);
    client.setLocalCertificate(cert.certificate());
    client.setPrivateKey(cert.key());
    ctx.tls = client;
    ctx.tlsCompat = client;
    ctx.pinned = [](const QString&) {return QByteArray();};
    ctx.memberCheck = [](const QString&) {return QString();};
    ctx.state = []() {return QJsonObject();};
    server.setLocalCertificate(cert.certificate());
    server.setPrivateKey(cert.key());
    xmouse::security::configure_tls(server, false);
    mesh.start("127.0.0.1", 0, server, false);

    (void)mesh.join("127.0.0.1", this->_hub->mesh().port(), this->_hub->code().display());
    ASSERT_TRUE(wait_for([&]() {return mesh.isOnline(hub) && this->_hub->mesh().isOnline(group.self());}));
    mesh.send(hub, QJsonObject{{"t", "files"}, {"offer", "offer-1"}, {"reason", "open"}, {"files", QJsonArray{QJsonObject{{"name", "note.txt"}, {"size", "3"}}}}});
    ASSERT_TRUE(wait_for([&]() {return !this->_hub->transfers().isEmpty();}));
    EXPECT_EQ(this->_hub->transfers().front().reason, "drop");
    mesh.stop();
}

TEST_F(HubTest, StricterPadSetting)
{
    PadClient pad(this->_hub->mesh().port());

    ASSERT_TRUE(pad.opened);
    pad.pair(this->_hub->code().display());
    ASSERT_TRUE(wait_for([&]() {return pad.types.contains("paired");}));
    this->_config->settings().pads = false;
    EXPECT_TRUE(wait_for([&]() {return pad.ended;}, 5000));
}

TEST_F(HubTest, StricterPadCode)
{
    for (int i = 0; i < 3; ++i) {
        PadClient wrong(this->_hub->mesh().port());
        ASSERT_TRUE(wrong.opened) << i;
        wrong.pair("000-000-000");
        ASSERT_TRUE(wait_for([&]() {return wrong.ended;}));
    }
    PadClient late(this->_hub->mesh().port());
    if (late.opened && !late.ended) late.pair(this->_hub->code().display());
    EXPECT_TRUE(wait_for([&]() {return late.ended;}, 5000));
    EXPECT_FALSE(late.types.contains("paired"));
}
