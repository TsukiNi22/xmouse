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
##  @file presence.cpp

File Description:
##  Where the cursors are told to be: presence, ping, laser, follow
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xmouse/desktop/input/Keymap.hpp"
#include "xmouse/net/link/Protocol.hpp"
#include "xmouse/core/hub/Hub.hpp"
#include "xmouse/core/Tools.hpp"

#define PING_DURATION 1500 // ms a "look here" wave is told

//----------------------------------------------------------------//
/* PRESENCE */
void xmouse::core::Hub::sendPresence_(void)
{
    Presence mine;
    QString on;
    QPoint global;
    QByteArray data;
    int flags = 0;

    if (!this->_group.joined()) return;
    if (this->_away) this->checkAway_();
    // At home: the pointer the platform tells is followed live (10 Hz), not only once a second
    if (!this->_away && this->_capture && this->_capture->knowsPointer() && (++this->_presenceTick % 2) == 0) {
        const QPoint now = this->localPointer_();
        if (now != this->_lastHomePointer) {this->_lastHomePointer = now; this->_presenceDirty = true;}
    }
    if (!this->_presenceDirty) return;
    this->_presenceDirty = false;
    if (this->_away) {
        on = this->_target;
        global = this->_global.toPoint();
        if (this->_buttonsDown) flags |= XMOUSE_PRESENCE_DOWN;
    } else {
        on = this->_group.self();
        global = this->_layout.toGlobal(on, this->localPointer_());
        flags |= XMOUSE_PRESENCE_HIDDEN;
        if (!(this->_capture && this->_capture->knowsPointer()) && this->_padPointer.isNull()) flags |= XMOUSE_PRESENCE_UNKNOWN; // never a stale position on the maps
    }
    if (now_ms() < this->_pingUntil) flags |= XMOUSE_PRESENCE_PING;
    if (this->_laser) flags |= XMOUSE_PRESENCE_LASER;
    mine = Presence{this->_group.self(), on, global, this->_away ? this->_targetLocal : this->localPointer_(), flags, now_ms(), ++this->_presenceSeq};
    this->_presence[mine.id] = mine;
    data = net::ByteWriter(net::Binary::Presence).u16(mine.seq).text8(on).i32(global.x()).i32(global.y()).u8(static_cast<std::uint8_t>(flags)).data();

    // Every member, the relayed ones too (udp to the direct ones when it passes)
    for (const QString& id: this->_state.ids("device/")) {
        if (id == this->_group.self() || this->_pads.contains(id) || !this->_state.value("device/" + id).toObject().value("via").toString().isEmpty()) continue;
        if (this->reachable(id)) this->sendHot_(id, data);
    }
    emit this->presenceChanged();
}

void xmouse::core::Hub::ping(void)
{
    this->_pingUntil = now_ms() + PING_DURATION;
    this->_presenceDirty = true;
    this->sendPresence_();
    QTimer::singleShot(PING_DURATION + 100, this, [this]() {this->_presenceDirty = true;}); // the end of the wave told too
}

void xmouse::core::Hub::setLaser(const bool enabled)
{
    if (this->_laser == enabled) return;
    this->_laser = enabled;
    this->_presenceDirty = true;
    this->sendPresence_();
    emit this->presenceChanged();
}

void xmouse::core::Hub::follow(const QString& id)
{
    this->_following = id == this->_group.self() ? QString() : id;
    emit this->followChanged();
    emit this->presenceChanged();
}

QPoint xmouse::core::Hub::presenceGlobal(const Presence& p) const
{
    // Mine: where it is now; the others: on their device as it is placed now
    if (p.id == this->_group.self() && !this->_away) return this->pointerGlobal();
    if (!p.on.isEmpty() && this->_layout.contains(p.on)) return this->_layout.toGlobal(p.on, p.local);
    return p.global;
}

QPoint xmouse::core::Hub::pointerGlobal(void) const
{
    if (this->_away) return this->_global.toPoint();
    return this->_layout.toGlobal(this->_group.self(), this->localPointer_());
}

QPoint xmouse::core::Hub::localPointer_(void) const
{
    if (this->_capture && this->_capture->knowsPointer()) return this->_capture->pointer();
    if (!this->_padPointer.isNull()) return this->_padPointer;
    return this->_layout.bounds(this->_group.self()).center();
}
