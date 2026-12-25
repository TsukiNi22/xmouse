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
##  @file sync.cpp

File Description:
##  Shared state of the network: own entry, addresses to dial, changes merged and told
\**************************************************************/

#define _Attribute
#define _Exception
#include <utils/utils.hpp>
#include "xmouse/core/layout/Routing.hpp"
#include "xmouse/net/link/Protocol.hpp"
#include "xmouse/security/Crypto.hpp"
#include "xmouse/core/hub/Hub.hpp"
#include "xmouse/core/Tools.hpp"
#include <QGuiApplication>
#include <QJsonArray>
#include <QScreen>

//----------------------------------------------------------------//
/* TOOLS */

_cold static QList<xmouse::core::Screen> local_screens(void)
{
    QList<xmouse::core::Screen> screens;

    if (!xmouse::core::is_gui()) return screens;
    for (QScreen* s: QGuiApplication::screens())
        screens.append(xmouse::core::Screen{s->name(), s->geometry(), s->devicePixelRatio()});
    return screens;
}

//----------------------------------------------------------------//
/* STATE */
void xmouse::core::Hub::publishSelf_(void)
{
    const QString key = "device/" + this->_group.self();
    const QJsonObject old = this->_state.value(key).toObject();
    QJsonArray addresses;
    QJsonObject entry;

    if (!this->_group.joined()) return;
    // Every path of the exposure ("host" on the port of this device, "host:port" through a tunnel), then the LAN / tailnet ones
    for (const net::Endpoint& e: this->_exposure.endpoints()) {
        if (e.label == "This PC" || e.host.isEmpty()) continue;
        addresses.append(e.port == this->_mesh.port() ? e.host : e.host + ":" + QString::number(e.port));
        if (!e.ip.isEmpty()) addresses.append(e.port == this->_mesh.port() ? e.ip : e.ip + ":" + QString::number(e.port));
    }
    for (const QString& a: net::Exposure::lanAddresses())
        addresses.append(a);
    if (!net::Exposure::tailscaleAddress().isEmpty()) addresses.append(net::Exposure::tailscaleAddress());
    if (!this->_exposure.tailnet().dns.isEmpty()) addresses.append(this->_exposure.tailnet().dns);
    if (!this->_config.settings().publicHost.isEmpty()) addresses.append(this->_config.settings().publicHost);
    {
        QStringList unique;
        for (const QJsonValue& a: addresses)
            if (!unique.contains(a.toString())) unique.append(a.toString());
        addresses = QJsonArray::fromStringList(unique);
    }
    entry["name"] = this->_config.deviceName();
    entry["os"] = osName();
    entry["kind"] = net::device_kind_name(net::DeviceKind::Desktop);
    entry["version"] = XMOUSE_VERSION;
    entry["fp"] = QString::fromLatin1(this->_certificate.fingerprint().toHex());
    entry["pq"] = security::pq_available(); // the others dial this device post-quantum only when it can
    entry["port"] = this->_mesh.port();
    entry["addresses"] = addresses;
    entry["screens"] = screens_to_json(local_screens());
    entry["links"] = QJsonArray::fromStringList(this->links_()); // the others relay through this device to them
    entry["relay"] = this->_config.settings().relay;
    entry["udp"] = this->_udp.isBound();
    entry["windows"] = this->_windows != nullptr;
    entry["joined"] = old.contains("joined") ? old.value("joined") : QJsonValue(QString::number(now_ms()));
    this->broadcastDelta_(this->_state.set(key, entry));
    this->rebuildLayout_();
}

QJsonObject xmouse::core::Hub::identities_(void) const
{
    QJsonObject members;

    for (const QString& id: this->_state.ids("device/")) {
        const QJsonObject device = this->_state.value("device/" + id).toObject();

        if (this->_state.contains("removed/" + id) || !device.value("via").toString().isEmpty()) continue;
        members[id] = device.value("fp");
    }
    return members;
}

void xmouse::core::Hub::rebuildLayout_(void)
{
    Layout layout;
    const QString self = this->_group.self();

    for (const QString& id: this->_state.ids("device/")) {
        const QJsonObject device = this->_state.value("device/" + id).toObject();
        const QJsonObject position = this->_state.value("layout/" + id).toObject();

        if (this->_state.contains("removed/" + id)) continue;
        layout.setDevice(id, device.value("name").toString(), screens_from_json(device.value("screens").toArray()));
        if (!position.isEmpty()) layout.setPosition(id, QPoint(position.value("x").toInt(), position.value("y").toInt()));
    }
    layout.placeUnplaced();
    this->_layout = layout;

    // This device has no place yet: the default one is written (only by itself, the others keep a guess); its pads too
    if (this->_group.joined()) {
        for (const QString& id: this->_layout.devices().keys()) {
            const bool mine = id == self || this->_pads.contains(id);
            if (!mine || this->_state.contains("layout/" + id) || this->_layout.bounds(id).isEmpty()) continue;
            const QPoint p = this->_layout.device(id).position;
            this->broadcastDelta_(this->_state.set("layout/" + id, QJsonObject{{"x", p.x()}, {"y", p.y()}}));
        }
    }
    this->refreshCandidates_();
    this->updateEdges_();
    if (this->_away) this->keepAway_(); // the device of my cursor changed under it
    emit this->layoutChanged();
    emit this->membersChanged();
    emit this->presenceChanged(); // the cursors follow their devices
}

void xmouse::core::Hub::refreshCandidates_(void)
{
    for (const QString& id: this->_state.ids("device/")) {
        const QJsonObject device = this->_state.value("device/" + id).toObject();
        const quint16 port = static_cast<quint16>(device.value("port").toInt(XMOUSE_DEFAULT_PORT));
        QList<QPair<QString, quint16>> addresses;

        if (id == this->_group.self()) continue;
        if (this->_state.contains("removed/" + id) || !device.value("via").toString().isEmpty()) {this->_mesh.setCandidates(id, {}); continue;} // a pad is reached through its device
        for (const QString& a: this->_mesh.addressesOf(id))
            addresses.append({a, port});
        for (const QJsonValue& a: device.value("addresses").toArray()) {
            // "host" on the port of the member, "host:port" through a tunnel (bore, ngrok, UPnP)
            const QString text = a.toString();
            const QPair<QString, quint16> address = text.count(':') == 1 ? QPair<QString, quint16>(text.section(':', 0, 0), static_cast<quint16>(text.section(':', 1).toUInt())) : QPair<QString, quint16>(text, port);
            if (!address.first.isEmpty() && address.second != 0 && !addresses.contains(address)) addresses.append(address);
        }
        this->_mesh.setCandidates(id, addresses);
    }
}

void xmouse::core::Hub::broadcastDelta_(const QJsonObject& delta)
{
    if (delta.isEmpty()) return;
    this->_mesh.broadcast(QJsonObject{{"t", "state"}, {"d", delta}});
    this->scheduleSave_();
}

void xmouse::core::Hub::applyDelta_(const QJsonObject& delta, const QString& from)
{
    const QStringList changed = this->_state.merge(delta);
    QJsonObject forward;
    bool layout = false;

    if (changed.isEmpty()) return;
    for (const QString& key: changed) {
        forward[key] = delta.value(key);
        if (key.startsWith("device/") || key.startsWith("layout/") || key.startsWith("removed/")) layout = true;
    }

    // Gossip: the members not linked to the sender get it through this device
    this->_mesh.broadcast(QJsonObject{{"t", "state"}, {"d", forward}}, from);
    this->scheduleSave_();

    // Removed from the network by another member
    if (changed.contains("removed/" + this->_group.self())) {
        emit this->notice("This device was removed from the network");
        this->_log.alert("network", from, "this device was removed from the network");
        this->leave();
        return;
    }
    for (const QString& key: changed) {
        if (!key.startsWith("removed/")) continue;
        const QString id = key.mid(8);
        if (this->_state.contains(key)) {this->_mesh.drop(id, "removed from the network"); this->foreignLeave_(id);}
    }
    if (changed.contains("net/name")) {
        this->_mesh.setNetworkName(this->_state.value("net/name").toString());
        emit this->networkChanged();
    }
    if (changed.contains("net/windowMove")) {
        if (this->_capture) this->_capture->setWindowMove(this->windowMoveEnabled() && this->_windows != nullptr);
        if (!this->windowMoveEnabled())
            for (const QString& id: this->_streams.keys())
                this->stopStream(id);
        emit this->networkChanged();
    }
    for (const QString& key: changed)
        if (key.startsWith("profile/")) {emit this->layoutChanged(); break;}
    if (layout) this->rebuildLayout_();
}
