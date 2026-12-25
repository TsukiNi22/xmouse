/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 22/11/2026 by @author Tsukini

File Name:
##  @file Hub.cpp

File Description:
##  Life of the hub: construction, start, stop, injector, capture, housekeeping
\**************************************************************/

#define _Attribute
#define _Exception
#include <utils/utils.hpp>
#include "xmouse/core/layout/Routing.hpp"
#include "xmouse/net/link/Protocol.hpp"
#include "xmouse/security/Crypto.hpp"
#include "xmouse/core/hub/Hub.hpp"
#include "xmouse/core/Tools.hpp"
#include <QStandardPaths>
#include <QClipboard>
#include <functional>
#include <QFileInfo>
#include <algorithm>
#include <QSysInfo>
#include <QScreen>
#include <cstdio>
#include <QFile>

//----------------------------------------------------------------//
/* DEFINE */

#define FLUSH_INTERVAL 4 // ms between two moves sent (250 Hz at most, the latest position only)
#define KEY_REPEAT_INTERVAL 33 // ms between two repeats of a key held on a phone (30 a second, like a desktop)
#define PREDICT_INTERVAL 8 // ms between two predicted positions of a foreign cursor
#define PRESENCE_TTL 10000 // ms a presence stays on the map without news
#define JOIN_TIMEOUT 30000 // ms the local person has to accept a new device
#define PUBLISH_DELAY 300 // ms after a link change before the device entry is written
#define PAD_MAP_INTERVAL 100 // ms between two maps sent to the pads
#define STALLED_TRANSFER 45000 // ms without a chunk before a transfer is dropped
#define OFFER_LIFETIME (60 * 60 * 1000) // ms an offer of files can be fetched
#define STREAM_TIMEOUT 10000 // ms without a frame before a viewer closes

//----------------------------------------------------------------//
/* CLASS */

xmouse::core::Hub::Hub(Config& config, QObject* parent)
: QObject(parent), _config{config}, _log{Config::logDir()}, _certificate{Config::dataDir()}, _group{Config::dataDir()}
{
    this->_saveTimer.setSingleShot(true);
    this->_saveTimer.setInterval(1000);
    QObject::connect(&this->_saveTimer, &QTimer::timeout, this, [this]() {
        try {
            if (this->_group.joined()) this->_state.save(Config::dataDir() + "/state.json");
        } catch (const std::exception& e) {
            this->_log.warn("state", "", QString("cannot save the state: ") + e.what());
        }
    });
    this->_flush.setInterval(FLUSH_INTERVAL);
    this->_flush.setTimerType(Qt::PreciseTimer);
    QObject::connect(&this->_flush, &QTimer::timeout, this, &Hub::flushMove_);
    QObject::connect(&this->_repeat, &QTimer::timeout, this, [this]() {
        if (!this->_away || !this->_slowTarget) {this->_repeat.stop(); return;}
        this->sendBinaryTo_(this->_target, this->_repeatData);
        this->_repeat.setInterval(KEY_REPEAT_INTERVAL);
    });
    this->_presenceTimer.setInterval(XMOUSE_PRESENCE_INTERVAL);
    QObject::connect(&this->_presenceTimer, &QTimer::timeout, this, &Hub::sendPresence_);
    this->_housekeeping.setInterval(1000);
    QObject::connect(&this->_housekeeping, &QTimer::timeout, this, &Hub::housekeeping_);
    this->_restoreTimer.setSingleShot(true);
    QObject::connect(&this->_restoreTimer, &QTimer::timeout, this, &Hub::restorePointer_);
    this->_predict.setInterval(PREDICT_INTERVAL);
    this->_predict.setTimerType(Qt::PreciseTimer);
    QObject::connect(&this->_predict, &QTimer::timeout, this, &Hub::predict_);
    this->_udpProbe.setInterval(XMOUSE_UDP_PROBE_INTERVAL);
    QObject::connect(&this->_udpProbe, &QTimer::timeout, this, &Hub::probeUdp_);
    QObject::connect(&this->_udp, &net::Datagrams::received, this, &Hub::onDatagram_);
    this->_publishSoon.setSingleShot(true);
    this->_publishSoon.setInterval(PUBLISH_DELAY);
    QObject::connect(&this->_publishSoon, &QTimer::timeout, this, &Hub::publishSelf_);
    this->_transferPump.setInterval(2);
    QObject::connect(&this->_transferPump, &QTimer::timeout, this, &Hub::pumpTransfers_);
    QObject::connect(&this->_streamTimer, &QTimer::timeout, this, &Hub::pumpStreams_);
    this->_padTimer.setInterval(PAD_MAP_INTERVAL);
    QObject::connect(&this->_padTimer, &QTimer::timeout, this, &Hub::sendPadMaps_);
}

xmouse::core::Hub::~Hub()
{
    this->stop();
}

QColor xmouse::core::Hub::colorOf(const QString& id)
{
    const QByteArray h = security::sha256(id.toUtf8());
    const int hue = (static_cast<unsigned char>(h[0]) * 256 + static_cast<unsigned char>(h[1])) % 360;

    return QColor::fromHsl(hue, 190, 120);
}

QString xmouse::core::Hub::osName(void)
{
    const QString type = QSysInfo::productType();

    if (type == "windows" || type == "macos" || type == "android") return type;
    if (type == "osx") return "macos";
    return "linux";
}

void xmouse::core::Hub::setStatus_(const QString& status)
{
    if (status == this->_status) return;
    this->_status = status;
    emit this->statusChanged(status);
}

//----------------------------------------------------------------//
/* START */
void xmouse::core::Hub::start(void)
{
    const Settings& s = this->_config.settings();
    QSslConfiguration server = QSslConfiguration::defaultConfiguration();
    QSslConfiguration client = QSslConfiguration::defaultConfiguration();
    net::PeerContext& ctx = this->_mesh.context();
    Settings exposure = s;

    // Identity: certificate (pinned by the others), device id, network
    this->_certificate.load();
    this->_group.load();
    this->_state.setSelf(this->_group.self());
    if (this->_group.joined()) this->_state.load(Config::dataDir() + "/state.json");
    this->_code.configure(s.codeLength, s.codeLifetime);
    this->loadPads_();

    // Links
    ctx.group = &this->_group;
    ctx.code = &this->_code;
    ctx.fingerprint = this->_certificate.fingerprint();
    ctx.name = this->_config.deviceName();
    ctx.os = osName();
    security::configure_tls(client, true); // devices: post-quantum only
    client.setSslOption(QSsl::SslOptionDisableServerNameIndication, true); // no SNI: the pinned certificate, even on the tailnet name (the browsers asking it get the tailscale one)
    client.setLocalCertificate(this->_certificate.certificate()); // shown to the member dialed: it compares it with the one it pinned
    client.setPrivateKey(this->_certificate.key());
    ctx.tls = client;
    ctx.tlsCompat = QSslConfiguration::defaultConfiguration();
    security::configure_tls(ctx.tlsCompat, false);
    ctx.tlsCompat.setSslOption(QSsl::SslOptionDisableServerNameIndication, true);
    ctx.tlsCompat.setLocalCertificate(this->_certificate.certificate());
    ctx.tlsCompat.setPrivateKey(this->_certificate.key());
    ctx.postQuantum = [this](const QString& id) {return this->_state.value("device/" + id).toObject().value("pq").toBool(true);};
    ctx.memberCheck = [this](const QString& id) -> QString {
        if (!this->_group.joined()) return "not in a network";
        if (this->_state.contains("removed/" + id)) return "removed from the network";
        if (!this->_state.contains("device/" + id)) return "unknown member (not in the network yet)";
        if (!this->_state.value("device/" + id).toObject().value("via").toString().isEmpty()) return "a phone / pad links through its device only";
        return "";
    };
    ctx.pinned = [this](const QString& id) {
        return QByteArray::fromHex(this->_state.value("device/" + id).toObject().value("fp").toString().toLatin1());
    };
    ctx.state = [this]() {return this->_state.toJson();};
    server.setLocalCertificate(this->_certificate.certificate());
    server.setPrivateKey(this->_certificate.key());
    security::configure_tls(server, false); // browsers (the web pad) may not speak ML-KEM yet
    this->_serverTls = server;
    this->_mesh.setMaxFailures(s.maxAuthFailures);
    this->_mesh.setNetworkName(this->_group.name());
    QObject::connect(&this->_mesh, &net::Mesh::peerReady, this, &Hub::onPeerReady_);
    QObject::connect(&this->_mesh, &net::Mesh::peerLost, this, &Hub::onPeerLost_);
    QObject::connect(&this->_mesh, &net::Mesh::message, this, &Hub::onMessage_);
    QObject::connect(&this->_mesh, &net::Mesh::binary, this, &Hub::onBinary_);
    QObject::connect(&this->_mesh, &net::Mesh::joined, this, &Hub::onJoined_);
    QObject::connect(&this->_mesh, &net::Mesh::joinFailed, this, [this](const QString& reason) {
        this->_log.warn("network", "", "join failed: " + reason);
        emit this->joinResult(false, reason);
    });
    QObject::connect(&this->_mesh, &net::Mesh::announced, this, &Hub::membersChanged);
    QObject::connect(&this->_mesh, &net::Mesh::joinRequest, this, [this](net::Peer* peer) {
        this->_log.info("network", peer->id(), "join request of " + peer->name() + " (" + peer->address().toString() + "), code valid");
        if (!this->_config.settings().joinApproval) {peer->approve(true); return;}
        QTimer::singleShot(JOIN_TIMEOUT, peer, [peer]() {peer->approve(false);}); // nobody answered: refused
        emit this->joinApproval(peer);
    });
    QObject::connect(&this->_mesh.server(), &net::Server::newPad, this, &Hub::onPadSocket_);
    this->_mesh.start(s.bind, s.port, server, s.discovery);

    // Encrypted udp of the moves on the same port number (tcp only when it is taken or disabled)
    this->_udp.setSelf(this->_group.self());
    this->_udp.setKeys(this->_group.key(), this->_group.epoch());
    if (s.udp && !this->_udp.start(s.bind, this->_mesh.port())) this->_log.warn("network", "", "udp port " + QString::number(this->_mesh.port()) + " taken: the moves go by tcp");

    // https://<address>:<port>/ shows what this device is and how to join (its /api/info: nothing secret)
    this->_mesh.server().setInfo([this]() {
        QFile apk(":/android/version.txt"); // the android app embedded in this build ("" = none: the page says so)
        if (!apk.exists()) apk.setFileName(Config::dataDir() + "/version.txt");
        return QJsonObject{
            {"apk", apk.open(QIODevice::ReadOnly) ? QString::fromUtf8(apk.readAll()).trimmed().left(32) : QString()},
            {"app", "xmouse"},
            {"version", XMOUSE_VERSION},
            {"name", this->_config.deviceName()},
            {"network", this->_group.joined() ? this->_state.value("net/name").toString(this->_group.name()) : QString()},
            {"identity", security::fingerprint_short(this->_certificate.fingerprint())},
            {"pads", this->_config.settings().pads},
        };
    });

    // How the others reach this device (the LAN announce of the mesh replaces the one of the exposure)
    exposure.discovery = false;
    this->_exposure.start(exposure, this->_mesh.port(), ctx.name, security::fingerprint_short(ctx.fingerprint));
    QObject::connect(&this->_exposure, &net::Exposure::changed, this, &Hub::publishSelf_);

    // The browsers asking the tailnet name (HSTS preloaded: a self-signed certificate is refused without exception) get the tailscale certificate
    QObject::connect(&this->_exposure, &net::Exposure::certificateChanged, this, [this]() {
        const QString name = this->_exposure.certificateName();
        QSslConfiguration named = this->_serverTls;
        named.setLocalCertificateChain(this->_exposure.certificateChain());
        named.setPrivateKey(this->_exposure.certificateKey());
        this->_mesh.server().setNamedCertificate(name, name.isEmpty() ? QSslConfiguration() : named);
        if (!name.isEmpty()) this->_log.info("server", "", "Tailscale certificate for " + name + ": the browsers can open the page on this name");
    });

    // Clipboard: Qt sees text, images and files, the X11 bridge (native Wayland) only text
    if (this->_clipboard.backend() == "qt") QObject::connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, &Hub::onLocalClipboard_);
    else QObject::connect(&this->_clipboard, &platform::Clipboard::changed, this, &Hub::onLocalClipboard_);

    // Screens plugged / moved / resized
    if (is_gui()) {
        const std::function<void(void)> screens = [this]() {this->publishSelf_(); this->startInjector_();};
        QObject::connect(qGuiApp, &QGuiApplication::screenAdded, this, [this, screens](QScreen* screen) {
            QObject::connect(screen, &QScreen::geometryChanged, this, screens);
            screens();
        });
        QObject::connect(qGuiApp, &QGuiApplication::screenRemoved, this, screens);
        for (QScreen* screen: QGuiApplication::screens())
            QObject::connect(screen, &QScreen::geometryChanged, this, screens);
        if (QGuiApplication::platformName() != "offscreen") this->_windows = platform::create_windows();
    }

    this->publishSelf_();
    this->rebuildLayout_();
    this->startInjector_();
    this->startCapture_();
    this->_housekeeping.start();
    this->_presenceTimer.start();
    this->_udpProbe.start();
    this->_padTimer.start();
    this->_streamTimer.setInterval(1000 / std::max(1, s.windowFps));
    this->_log.info("device", "", "started " + ctx.name + " on port " + QString::number(this->_mesh.port()) + " (" + security::tls_summary() + (this->_udp.isBound() ? ", udp" : "") + ")");
}

void xmouse::core::Hub::stop(void)
{
    if (this->_away) this->comeBack();
    for (const QString& id: this->_streams.keys())
        this->stopStream(id);
    for (const QString& id: this->_transfers.keys())
        this->failTransfer_(id, "xmouse stopped", true);
    for (Pad& pad: this->_pads) {
        if (pad.control) pad.control->close(1001, "xmouse stopped");
        if (pad.display) pad.display->close(1001, "xmouse stopped");
    }
    if (this->_capture) this->_capture->stop();
    if (this->_injector) this->_injector->releaseAll();
    this->_housekeeping.stop();
    this->_presenceTimer.stop();
    this->_flush.stop();
    this->_predict.stop();
    this->_udpProbe.stop();
    this->_padTimer.stop();
    this->_streamTimer.stop();
    this->_transferPump.stop();
    this->_udp.stop();
    this->_mesh.stop();
    this->_exposure.stop();
    if (this->_saveTimer.isActive()) {
        this->_saveTimer.stop();
        try {
            if (this->_group.joined()) this->_state.save(Config::dataDir() + "/state.json");
        } catch (const std::exception& e) {
            std::fprintf(stderr, "xmouse: cannot save the state: %s\n", e.what());
        }
    }
}

void xmouse::core::Hub::startInjector_(void)
{
    QRect desktop = this->_layout.bounds(this->_group.self());

    if (desktop.isEmpty() && is_gui() && QGuiApplication::primaryScreen()) desktop = QGuiApplication::primaryScreen()->virtualGeometry();
    if (desktop.isEmpty()) {this->_injectorError = "no screen"; return;}
    if (this->_injector) this->_injector->releaseAll();
    this->_injectorError.clear();
    this->_injector = platform::create_input_injector(desktop.size(), this->_injectorError);
    if (!this->_injector) this->_log.warn("input", "", "no input injection: " + this->_injectorError + " (the cursors of the others are shown, not clicked)");
}

void xmouse::core::Hub::startCapture_(void)
{
    if (!is_gui()) {this->_captureError = "no display"; return;} // a member without screen: links, clipboard, relay
    if (QGuiApplication::platformName() == "offscreen") {this->_captureError = "offscreen"; return;} // snapshots, tests: no portal dialog
    this->_capture = platform::create_input_capture(this);
    this->_edgesKnown = false; // a new capture: its edges sent at the first update
    QObject::connect(this->_capture.get(), &platform::IInputCapture::crossed, this, &Hub::onCrossed_);
    // What a capture of Linux gives just after an input was injected here for a foreign cursor is its echo (it takes the
    // injected events too): its presses, moves and wheel are not sent on, the releases always are
    QObject::connect(this->_capture.get(), &platform::IInputCapture::motion, this, [this](const double dx, const double dy) {if (!this->echoNow()) this->onMotion_(dx, dy);});
    QObject::connect(this->_capture.get(), &platform::IInputCapture::button, this, [this](const net::MouseButton button, const bool down) {if (!down || !this->echoNow()) this->onButton_(button, down);});
    QObject::connect(this->_capture.get(), &platform::IInputCapture::wheel, this, [this](const int dx, const int dy) {if (!this->echoNow()) this->onWheel_(dx, dy);});
    QObject::connect(this->_capture.get(), &platform::IInputCapture::key, this, [this](const QString& code, const bool down) {if (!down || !this->echoNow()) this->onKey_(code, down);});
    QObject::connect(this->_capture.get(), &platform::IInputCapture::windowCrossed, this, &Hub::onWindowCrossed_);
    QObject::connect(this->_capture.get(), &platform::IInputCapture::ready, this, [this]() {
        this->_captureError.clear();
        this->updateEdges_();
        this->_capture->setWindowMove(this->windowMoveEnabled() && this->_windows != nullptr);
        if (this->_capture->name() == "portal" && qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains("GNOME", Qt::CaseInsensitive)) {
            // Installed but not running: GNOME loads a new extension only at the next login (Wayland)
            const QString uuid = "/gnome-shell/extensions/xmouse@tsukini22.github.io/extension.js";
            const bool installed = QFileInfo::exists(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + uuid) || QFileInfo::exists("/usr/share" + uuid);
            if (installed) {
                this->setStatus_("edges: portal (the xmouse GNOME extension is installed but not loaded yet: log out and back in once, then no dialog)");
                this->_log.warn("input", "", "the xmouse GNOME extension is installed but GNOME has not loaded it: log out and back in once (the portal asks at every start until then)");
                emit this->notice("The xmouse GNOME extension is installed but not loaded yet: log out and back in once, the input capture dialog then never comes back");
            } else this->setStatus_("edges: portal (GNOME asks once per run: scripts/install.sh --gnome removes the dialog)");
        } else this->setStatus_("edges: " + this->_capture->name());
    });
    QObject::connect(this->_capture.get(), &platform::IInputCapture::failed, this, [this](const QString& error) {
        this->_captureError = error;
        this->_log.warn("input", "", "edge capture: " + error);
        emit this->notice("Edge capture: " + error);
        this->setStatus_("edges unavailable: " + error);
    });
    QObject::connect(this->_capture.get(), &platform::IInputCapture::ended, this, [this]() {
        if (!this->_away || this->_awayByPad) return;
        this->_log.info("input", this->_target, "the compositor ended the capture of the pointer (" + this->_capture->name() + "): the cursor comes back");
        this->goHome_(this->_layout.clampTo(this->_group.self(), this->_global.toPoint()));
    });
    if (!this->_capture->start()) {
        this->_captureError = this->_capture->error();
        this->_log.warn("input", "", "no edge capture: " + this->_captureError + " (the cursor of this device cannot leave it)");
        this->setStatus_("edges unavailable: " + this->_captureError);
        QTimer::singleShot(1500, this, [this]() {emit this->notice("Edges: " + this->_captureError);}); // once the panel is up
    }
}

void xmouse::core::Hub::updateEdges_(void)
{
    QList<Edge> edges;

    if (!this->_capture) return;
    for (const Edge& e: this->_layout.exits(this->_group.self()))
        if (this->reachable(e.target)) edges.append(e); // an offline device is a wall
    // The same edges (a pad that sends its screen again, a state applied, every 30 s): the capture keeps its barriers,
    // the portal of GNOME ended the capture under the cursor when they were set again (the cursor came back by itself)
    if (this->_edgesKnown && edges == this->_edgesSent) return;
    this->_edgesSent = edges;
    this->_edgesKnown = true;
    this->_capture->setEdges(edges);
}

//----------------------------------------------------------------//
/* HOUSEKEEPING */
void xmouse::core::Hub::housekeeping_(void)
{
    const qint64 now = now_ms();
    bool presence = false;
    static int ticks = 0;

    // Access requests at the end of their delay
    for (Foreign& f: this->_foreign) {
        if (f.state != ForeignState::Asking || now - f.askedAt < static_cast<qint64>(this->_config.settings().focusRequestDelay) * 1000) continue;
        f.state = ForeignState::Granted;
        this->_granted.insert(f.id);
        this->_log.warn("access", f.id, "access to the panel granted to " + f.name + " (not refused in time)");
        this->sendTo_(f.id, QJsonObject{{"t", "access"}, {"text", "access to the panel granted"}});
        emit this->accessEnded(f.id, true);
        emit this->foreignChanged();
    }
    for (const QString& id: this->_foreign.keys())
        if (!this->_pads.contains(id) && !this->reachable(id)) this->foreignLeave_(id); // the own cursor of a pad goes with its socket
    for (const QString& pad: this->_padAway.keys()) // the own cursor of a pad on a device gone
        if (!this->_layout.contains(this->_padAway.value(pad).target) || !this->reachable(this->_padAway.value(pad).target)) this->padAwayEnd_(pad);
    for (auto it = this->_presence.begin(); it != this->_presence.end();) {
        const bool padHere = this->_pads.contains(it.key()) && this->_foreign.contains(it.key()); // still, but still here
        if (it.key() != this->_group.self() && !padHere && now - it->seen > PRESENCE_TTL) {it = this->_presence.erase(it); presence = true;}
        else ++it;
    }
    if (presence) emit this->presenceChanged();
    if (!this->_config.settings().pads) this->closePads_();
    if (!this->_away) this->_presenceDirty = this->_capture && this->_capture->knowsPointer();

    // Files: stalled transfers dropped, old offers forgotten
    for (const QString& id: this->_transfers.keys())
        if (now - this->_transfers.value(id).touched > STALLED_TRANSFER) this->failTransfer_(id, "stalled", true);
    for (auto it = this->_offers.begin(); it != this->_offers.end();) {
        if (now - it->created > OFFER_LIFETIME) it = this->_offers.erase(it);
        else ++it;
    }

    // Windows: a viewer without frames for a while is closed
    for (const QString& id: this->_streams.keys()) {
        const Stream s = this->_streams.value(id);
        if (!s.outgoing && s.lastFrame != 0 && now - s.lastFrame > STREAM_TIMEOUT) this->stopStream(id);
        else if (!this->reachable(s.peer)) this->stopStream(id);
    }
    if (++ticks % 30 == 0) this->publishSelf_(); // addresses (dhcp, tailscale up / down)
    emit this->membersChanged(); // latencies
}
