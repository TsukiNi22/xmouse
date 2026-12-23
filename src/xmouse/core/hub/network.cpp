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
##  @file network.cpp

File Description:
##  Network of the devices: create, join, leave, members, names, links to give
\**************************************************************/

#define _Attribute
#define _Exception
#include <utils/utils.hpp>
#include "xmouse/core/layout/Routing.hpp"
#include "xmouse/net/link/Protocol.hpp"
#include "xmouse/security/Crypto.hpp"
#include "xmouse/core/hub/Hub.hpp"
#include "xmouse/core/Tools.hpp"
#include <QUrlQuery>
#include <algorithm>
#include <QFile>
#include <QUrl>

//----------------------------------------------------------------//
/* NETWORK */
void xmouse::core::Hub::createNetwork(const QString& name)
{
    const QString label = name.trimmed().isEmpty() ? this->_config.deviceName() + " network" : name.trimmed().left(64);

    if (this->_group.joined()) this->leave();
    this->_group.create(label);
    this->_udp.setKeys(this->_group.key(), this->_group.epoch(), QByteArray());
    this->_state.clear();
    this->_state.setSelf(this->_group.self());
    (void)this->_state.set("net/name", label);
    (void)this->_state.set("net/windowMove", true);
    this->_mesh.setNetworkName(label);
    this->_log.info("network", "", "network created: " + label);
    this->publishSelf_();
    for (const QString& id: this->_pads.keys())
        this->publishPad_(id);
    this->scheduleSave_();
    emit this->networkChanged();
}

void xmouse::core::Hub::join(const QString& link, const QString& code)
{
    QString host = link.trimmed();
    QString pin = code;
    QByteArray expected;
    quint16 port = XMOUSE_DEFAULT_PORT;

    // https://host:port/?code=..&fp=..&net=.. (QR code, copied link), the old xmouse:// links, host[:port]
    if (host.startsWith("https://") || host.startsWith("xmouse://")) {
        const QUrl url(host);
        const QUrlQuery query(url);
        host = url.host();
        if (url.port() > 0) port = static_cast<quint16>(url.port());
        if (pin.isEmpty()) pin = query.queryItemValue("code");
        expected = QByteArray::fromHex(query.queryItemValue("fp").toLatin1()); // the identity of the device that gave the link
    } else if (host.count(':') == 1) {
        port = static_cast<quint16>(host.section(':', 1).toUInt());
        host = host.section(':', 0, 0);
    }
    if (host.isEmpty() || port == 0) {emit this->joinResult(false, "invalid address"); return;}
    if (security::normalize_code(pin).size() < 6) {emit this->joinResult(false, "the code shown on the other device is needed"); return;}
    if (this->_group.joined()) this->leave();
    this->_log.info("network", "", "joining through " + host + ":" + QString::number(port));
    (void)this->_mesh.join(host, port, pin, expected.size() == 32 ? expected : QByteArray());
}

void xmouse::core::Hub::onJoined_(const QJsonObject& welcome, const QString& through)
{
    const QJsonObject g = welcome.value("group").toObject();

    try {
        this->_group.adopt(g.value("id").toString(), g.value("name").toString(), QByteArray::fromBase64(g.value("key").toString().toLatin1()), g.value("epoch").toInt());
    } catch (const std::exception& e) {
        emit this->joinResult(false, e.what());
        return;
    }
    this->_udp.setKeys(this->_group.key(), this->_group.epoch(), QByteArray());
    this->_state.clear();
    this->_state.setSelf(this->_group.self());
    (void)this->_state.merge(welcome.value("state").toObject());
    this->_mesh.setNetworkName(this->_group.name());
    this->_log.info("network", through, "joined the network " + this->_group.name());
    this->publishSelf_();
    for (const QString& id: this->_pads.keys())
        this->publishPad_(id);
    this->scheduleSave_();
    emit this->networkChanged();
    emit this->joinResult(true, "Joined " + this->_group.name());
}

void xmouse::core::Hub::leave(void)
{
    if (!this->_group.joined()) return;
    if (this->_away) this->comeBack();
    for (const QString& id: this->_streams.keys())
        this->stopStream(id);
    for (const QString& id: this->_transfers.keys())
        this->failTransfer_(id, "left the network", true);
    this->broadcastDelta_(this->_state.set("removed/" + this->_group.self(), true));
    this->_mesh.dropAll("left the network");
    this->_log.info("network", "", "left the network " + this->_group.name());
    for (const QString& id: this->_foreign.keys())
        this->foreignLeave_(id);
    this->_group.leave();
    this->_udp.setKeys(QByteArray(), 0, QByteArray());
    this->_udpUp.clear();
    this->_udpPath.clear();
    this->_state.clear();
    this->_presence.clear();
    (void)QFile::remove(Config::dataDir() + "/state.json");
    this->rebuildLayout_();
    emit this->networkChanged();
    emit this->presenceChanged();
}

void xmouse::core::Hub::removeMember(const QString& id)
{
    QByteArray key;

    if (id == this->_group.self()) {this->leave(); return;}
    if (this->_pads.contains(id)) {this->removePad(id); return;}
    if (!this->_group.joined() || !this->_state.contains("device/" + id)) return;
    this->broadcastDelta_(this->_state.set("removed/" + id, true));
    this->broadcastDelta_(this->_state.remove("layout/" + id));

    // New key for the others only: the removed device keeps an old key that opens nothing
    key = security::random_bytes(XMOUSE_GROUP_KEY_SIZE);
    this->_group.rekey(key, this->_group.epoch() + 1);
    this->_udp.setKeys(this->_group.key(), this->_group.epoch(), this->_group.previous());
    for (const QString& peer: this->_mesh.ids())
        if (peer != id) this->_mesh.send(peer, QJsonObject{{"t", "rekey"}, {"key", QString::fromLatin1(key.toBase64())}, {"epoch", this->_group.epoch()}});
    this->_mesh.drop(id, "removed from the network");
    this->foreignLeave_(id);
    this->_log.alert("network", id, "member removed (key rotated, epoch " + QString::number(this->_group.epoch()) + ")");
    this->rebuildLayout_();
}

void xmouse::core::Hub::renameNetwork(const QString& name)
{
    if (!this->_group.joined() || name.trimmed().isEmpty()) return;
    this->broadcastDelta_(this->_state.set("net/name", name.trimmed().left(64)));
    this->_mesh.setNetworkName(name.trimmed().left(64));
    emit this->networkChanged();
}

void xmouse::core::Hub::setExposure(const Exposure exposure)
{
    Settings settings = this->_config.settings();

    if (exposure == settings.exposure) return;
    this->_config.settings().exposure = exposure;
    this->_config.save();
    settings.exposure = exposure;
    settings.discovery = false; // the LAN announce is the one of the mesh
    this->_exposure.start(settings, this->_mesh.port(), this->_config.deviceName(), security::fingerprint_short(this->_certificate.fingerprint()));
    this->_log.info("settings", "", "reachable through " + exposure_name(exposure));
}

void xmouse::core::Hub::renameDevice(const QString& name)
{
    this->_config.settings().name = name.trimmed().left(64);
    this->_config.save();
    this->_mesh.context().name = this->_config.deviceName();
    this->publishSelf_();
}

QString xmouse::core::Hub::joinLink(const QString& host, const quint16 port) const
{
    QString target = host;
    quint16 targetPort = port;
    QUrl url;
    QUrlQuery query;

    // The first address another device can use (the public / tailnet ones come first, "This PC" last)
    for (const net::Endpoint& e: this->_exposure.endpoints()) {
        if (!target.isEmpty() || e.host.isEmpty() || e.label == "This PC") continue;
        target = QUrl(e.url).host().isEmpty() ? e.host : QUrl(e.url).host(); // a browser opens it: the tailnet name only with its certificate
        targetPort = e.port;
    }
    if (target.isEmpty() && !net::Exposure::lanAddresses().isEmpty()) target = net::Exposure::lanAddresses().front();
    if (target.isEmpty()) target = "127.0.0.1";
    url.setScheme("https"); // a browser opens the page of the device (how to join), xmouse joins with it
    url.setHost(target);
    url.setPort(targetPort == 0 ? this->_mesh.port() : targetPort);
    url.setPath("/");
    query.addQueryItem("code", this->_code.display());
    query.addQueryItem("fp", QString::fromLatin1(this->_certificate.fingerprint().toHex()));
    query.addQueryItem("net", this->_group.name());
    url.setQuery(query);
    return url.toString();
}

QString xmouse::core::Hub::padLink(const QString& host, const quint16 port) const
{
    QUrl url(this->joinLink(host, port));
    QUrlQuery query(url);

    url.setPath("/pad");
    query.removeQueryItem("net");
    url.setQuery(query);
    return url.toString();
}

QList<xmouse::core::Member> xmouse::core::Hub::members(void) const
{
    QList<Member> out;

    for (const QString& id: this->_state.ids("device/")) {
        const QJsonObject d = this->_state.value("device/" + id).toObject();
        const net::Peer* peer = this->_mesh.peer(id);
        const Route route = this->routeTo_(id);
        Member m;

        if (this->_state.contains("removed/" + id)) continue;
        m.id = id;
        m.name = d.value("name").toString();
        m.os = d.value("os").toString();
        m.kind = d.value("kind").toString("desktop");
        m.version = d.value("version").toString();
        m.via = d.value("via").toString();
        m.self = id == this->_group.self();
        m.online = m.self || route.kind != RouteKind::None;
        if (!m.via.isEmpty()) m.online = d.value("online").toBool(false) && (m.via == this->_group.self() || this->reachable(m.via)); // a pad: connected to its device now
        m.relayed = route.kind == RouteKind::Relay && m.via.isEmpty();
        m.udp = this->udpUp(id);
        m.rtt = peer ? peer->rtt() : -1;
        m.port = static_cast<quint16>(d.value("port").toInt());
        m.screens = screens_from_json(d.value("screens").toArray());
        m.color = colorOf(id);
        for (const QJsonValue& a: d.value("addresses").toArray())
            m.addresses.append(a.toString());
        out.append(m);
    }
    std::sort(out.begin(), out.end(), [](const Member& a, const Member& b) {return a.self != b.self ? a.self : a.name.toLower() < b.name.toLower();});
    return out;
}

QList<xmouse::net::Announce> xmouse::core::Hub::nearby(void) const
{
    QList<net::Announce> out;

    for (const net::Announce& a: this->_mesh.announces())
        if (!this->_group.joined() || a.group != this->_group.tag()) out.append(a);
    return out;
}
