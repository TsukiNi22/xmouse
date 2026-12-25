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
##  @file links.cpp

File Description:
##  Messages of the members: a link ready or lost, what it says
\**************************************************************/

#define _Attribute
#define _Exception
#include <utils/utils.hpp>
#include "xmouse/core/layout/Routing.hpp"
#include "xmouse/net/link/Protocol.hpp"
#include "xmouse/security/Crypto.hpp"
#include "xmouse/core/hub/Hub.hpp"
#include "xmouse/core/Tools.hpp"

//----------------------------------------------------------------//
/* LINKS */
void xmouse::core::Hub::onPeerReady_(const QString& id)
{
    const net::Peer* peer = this->_mesh.peer(id);

    // A new member (the code was right and it was accepted here): it may join again after a leave / a removal
    if (peer && !peer->isOutgoing() && peer->mode() == "join") {
        this->broadcastDelta_(this->_state.remove("removed/" + id));
        this->_log.info("network", id, peer->name() + " joined the network");
        emit this->notice(peer->name() + " joined the network");
    }
    this->_mesh.send(id, QJsonObject{{"t", "state"}, {"d", this->_state.toJson()}});
    this->_log.info("network", id, "linked to " + (peer ? peer->name() : id) + (peer ? " (" + peer->address().toString() + ")" : QString()));
    if (this->_away && this->_target == id) this->_mesh.send(id, QJsonObject{{"t", "enter"}, {"x", this->_targetLocal.x()}, {"y", this->_targetLocal.y()}, {"name", this->_config.deviceName()}});
    this->_publishSoon.start(); // links of this device (the others may relay through it)
    this->probeUdp_();
    this->updateEdges_();
    emit this->membersChanged();
}

void xmouse::core::Hub::onPeerLost_(const QString& id, const QString& reason)
{
    this->_log.info("network", id, "link lost: " + reason);
    this->_udpUp.remove(id);
    this->_udpPath.remove(id);
    this->_udp.forget(id);
    this->_publishSoon.start();

    // Still reachable through another member: the cursors and the transfers go on through it
    if (!this->reachable(id)) {
        if (this->_away && this->_target == id) this->goHome_(this->_layout.clampTo(this->_group.self(), this->_global.toPoint()));
        this->foreignLeave_(id);
        this->_presence.remove(id);
    }
    this->updateEdges_();
    emit this->membersChanged();
    emit this->presenceChanged();
}

void xmouse::core::Hub::onMessage_(const QString& id, const QJsonObject& o)
{
    const QString type = o.value("t").toString();

    if (type == "relay") {this->onRelay_(id, o); return;}
    if (type == "state") {
        if (this->_mesh.isOnline(id)) this->applyDelta_(o.value("d").toObject(), id); // members only (never a relayed / pad sender)
        return;
    }
    if (type == "rekey") {
        if (!this->_mesh.isOnline(id)) return;
        this->_group.rekey(QByteArray::fromBase64(o.value("key").toString().toLatin1()), o.value("epoch").toInt(), o.value("members").toObject()); // the list of the sender: mine may be behind
        this->_udp.setKeys(this->_group.key(), this->_group.epoch());
        return;
    }
    if (type == "clip") {this->onRemoteClipboard_(id, o); return;}
    if (type == "files") {this->onFilesOffer_(id, o); return;}
    if (type == "fget") {this->onFileGet_(id, o); return;}
    if (type == "fend") {this->onFileEnd_(id, o); return;}
    if (type == "link") {this->onLink_(id, o); return;}
    if (type.startsWith("w")) {this->onStreamMessage_(id, o); return;} // window streams: wopen, wclose, winput, wdoc

    // Foreign cursor (it is the owner)
    if (type == "enter") {this->foreignEnter_(id, o); return;}
    if (type == "leave") {this->foreignLeave_(id); return;}

    // My cursor on the device id (it is the target)
    if (type == "deny" && this->_away && this->_target == id) {
        emit this->notice(this->_layout.device(id).name + " refused the cursor: " + o.value("reason").toString());
        this->goHome_(this->_layout.clampTo(this->_group.self(), this->_global.toPoint()));
        return;
    }
    if (type == "kick" && this->_away && this->_target == id) {
        this->goHome_(this->_layout.clampTo(this->_group.self(), this->_global.toPoint()));
        return;
    }
    if (type == "access") {
        emit this->notice(this->_layout.device(id).name + ": " + o.value("text").toString());
        return;
    }
}

void xmouse::core::Hub::onBinary_(const QString& id, const QByteArray& data)
{
    net::ByteReader r(data);

    if (data.isEmpty()) return;
    switch (static_cast<net::Binary>(static_cast<std::uint8_t>(data[0]))) {
        case net::Binary::Pointer: {
            const quint16 seq = r.u16();
            const int x = r.i32();
            const int y = r.i32();
            if (r.ok()) this->foreignPointer_(id, QPoint(x, y), seq, true);
            break;
        }
        case net::Binary::Button: {
            const std::uint8_t b = r.u8();
            const bool down = r.u8() != 0;
            if (!r.ok() || b > static_cast<std::uint8_t>(net::MouseButton::Forward)) break;
            if (r.remaining() >= 8) { // where the click is (the moves may come late by udp)
                const int x = r.i32();
                const int y = r.i32();
                if (r.ok()) this->foreignPointer_(id, QPoint(x, y), 0, false);
            }
            this->foreignButton_(id, static_cast<net::MouseButton>(b), down);
            break;
        }
        case net::Binary::Wheel: {
            const int dx = r.i16();
            const int dy = r.i16();
            if (r.ok()) this->foreignWheel_(id, dx, dy);
            break;
        }
        case net::Binary::Key: {
            const bool down = r.u8() != 0;
            QString code = r.text8();
            const QString character = r.remaining() > 0 ? r.text8() : QString(); // a shortcut of a phone: its letter
            if (!character.isEmpty() && this->_injector && !this->_injector->codeOf(character).isEmpty()) code = this->_injector->codeOf(character);
            if (r.ok() && !code.isEmpty()) this->foreignKey_(id, code, down);
            break;
        }
        case net::Binary::Text: {
            const QString text = QString::fromUtf8(r.rest()).left(4096);
            if (r.ok()) this->foreignText_(id, text);
            break;
        }
        case net::Binary::Presence: {
            Presence p;
            p.seq = r.u16();
            p.id = id;
            p.on = r.text8();
            const int x = r.i32(); // one read per statement: the order of the arguments of a call is not defined
            const int y = r.i32();
            p.global = QPoint(x, y);
            p.local = this->_layout.toLocal(p.on, p.global);
            p.flags = r.u8();
            p.seen = now_ms();
            if (!r.ok()) break;
            if (this->_presence.contains(id) && static_cast<qint16>(p.seq - this->_presence.value(id).seq) <= 0 && now_ms() - this->_presence.value(id).seen < 2000) break; // late (reordered udp)
            this->_presence[id] = p;
            emit this->presenceChanged();
            break;
        }
        case net::Binary::Relay:
            this->onRelayBinary_(id, data);
            break;
        case net::Binary::FileChunk:
            this->onFileChunk_(id, data);
            break;
        case net::Binary::WindowFrame:
            this->onWindowFrame_(id, data);
            break;
        default:
            break;
    }
}
