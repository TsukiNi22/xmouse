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
##  @file cursor.cpp

File Description:
##  My cursor: it crosses to another device, moves there and comes back
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xmouse/desktop/input/Keymap.hpp"
#include "xmouse/net/link/Protocol.hpp"
#include "xmouse/core/hub/Hub.hpp"
#include "xmouse/core/Tools.hpp"
#include <QGuiApplication>
#include <algorithm>
#include <QScreen>

//----------------------------------------------------------------//
/* DEFINE */

#define BACKPRESSURE_LIMIT (256 * 1024) // bytes waiting on a link before the moves are skipped (the next one carries the position)
#define SLOW_MOVE_INTERVAL 15 // ms between two moves sent to a phone (its screen draws at 60 Hz: more only loads it)
#define AWAY_CHECK_TICKS 4 // presence ticks (50 ms) between two reads of the real pointer while away (200 ms)
#define AWAY_PAD_MOVE 24 // px the real pointer may move while the cursor is away with a pad (the person took the mouse)
#define AWAY_LOST_MOVE 120 // px a held pointer may be found away from where it is held (twice in a row: the capture is lost)

//----------------------------------------------------------------//
/* CROSSING */
void xmouse::core::Hub::onCrossed_(const QPoint& local, const QPoint& push)
{
    const QString self = this->_group.self();
    const QPoint global = this->_layout.toGlobal(self, local);
    const std::optional<Hit> hit = this->_layout.hit(global + push);

    // Nothing there (a layout changed meanwhile), the device cannot be reached, or the push came from a foreign cursor
    // driving the real pointer (pointer mode): the pointer stays here
    if (!hit || hit->device == self || !this->reachable(hit->device) || (this->injectingNow() && !this->_foreign.isEmpty())) {
        this->_capture->release(local - push * 2);
        return;
    }

    // Away with a pad, the real mouse pushes an edge now: it drives the cursor from where it is
    if (this->_away) {
        this->_awayByPad = false;
        this->_awayPointerSet = false; // the point the capture holds, read at the next check (not where it was pushed)
        this->_awayWatch = this->_capture->knowsPointer();
        this->_awayLost = 0;
        return;
    }
    this->_awayByPad = false;
    this->leaveTo_(global + push, hit->device, hit->local);
}

void xmouse::core::Hub::leaveTo_(const QPoint& global, const QString& device, const QPoint& local)
{
    this->_away = true;
    this->_target = device;
    this->_log.info("input", device, "my cursor goes to " + this->_layout.device(device).name + (this->_awayByPad ? " (a pad drives it)" : " (captured)"));
    this->_slowTarget = this->_pads.contains(device) || this->_state.value("device/" + device).toObject().value("kind").toString() == "phone";
    if (this->_injector) {
        const platform::LockKeys locks = this->_injector->lockKeys(); // a phone types as this keyboard is set now (Caps Lock, Num Lock)
        this->_capsLock = locks.caps;
        this->_numLock = locks.num;
    }
    this->_repeat.stop();
    this->_awayWatch = this->_capture && this->_capture->knowsPointer();
    // Left with a pad: the real pointer now (the person may take the mouse); captured: read at the first check, once the
    // capture holds it (the extension puts it at the middle of its screen: read now, it was taken for a lost capture)
    this->_awayPointer = this->_awayWatch && this->_awayByPad ? this->_capture->pointer() : QPoint();
    this->_awayPointerSet = this->_awayByPad;
    this->_awayLost = 0;
    this->_injectHeldTold = false;
    this->_global = QPointF(global);
    this->_targetLocal = local;
    this->_keysDown.clear();
    this->_textKeys.clear();
    this->_buttonsDown = 0;
    this->sendTo_(this->_target, QJsonObject{{"t", "enter"}, {"x", local.x()}, {"y", local.y()}, {"name", this->_config.deviceName()}});
    this->tellShowOnly_(device);
    if (this->_pads.contains(device)) this->clipToPads_(device); // the clipboard of this device is there to paste
    this->_moveDirty = true;
    this->_presenceDirty = true;
    this->_flush.start();
    emit this->awayChanged();
}

void xmouse::core::Hub::onMotion_(const double dx, const double dy)
{
    QPoint from;
    QPoint to;
    std::optional<Hit> hit;

    if (!this->_away) return;
    from = this->_global.toPoint();
    this->_global += QPointF(dx, dy);
    to = this->_layout.move(from, this->_global.toPoint() - from);
    if (to != this->_global.toPoint()) this->_global = QPointF(to); // stopped on a border: no hidden drift
    hit = this->_layout.hit(to);
    if (!hit) {this->keepAway_(); return;} // between the screens: its device changed under it
    if (hit->device == this->_group.self()) {this->goHome_(to); return;}
    if (hit->device != this->_target) {
        if (!this->reachable(hit->device)) {this->_global = QPointF(from); return;} // an unreachable device is a wall
        this->switchTarget_(hit->device);
    }
    this->_targetLocal = hit->local;
    this->_moveDirty = true;
    this->_presenceDirty = true;
    if (!this->_flush.isActive()) this->_flush.start();
}

void xmouse::core::Hub::flushMove_(void)
{
    if (!this->_away) {this->_flush.stop(); return;}
    if (!this->_moveDirty) return;
    if (this->pendingTo_(this->_target) > BACKPRESSURE_LIMIT) return; // a slow link: the next flush sends the latest position
    if (this->_slowTarget && now_ms() - this->_lastSlowMove < SLOW_MOVE_INTERVAL) return; // a phone: the latest position, 60 times a second
    this->_lastSlowMove = now_ms();
    this->sendHot_(this->_target, net::ByteWriter(net::Binary::Pointer).u16(++this->_seq).i32(this->_targetLocal.x()).i32(this->_targetLocal.y()).data());
    this->_moveDirty = false;
}

void xmouse::core::Hub::switchTarget_(const QString& device)
{
    // Nothing stays held on the device left (a drag across devices drops there)
    for (int b = 0; b <= static_cast<int>(net::MouseButton::Forward); ++b)
        if (this->_buttonsDown & (1 << b)) this->sendBinaryTo_(this->_target, net::ByteWriter(net::Binary::Button).u8(static_cast<std::uint8_t>(b)).u8(0).data());
    for (const QString& code: this->_keysDown)
        this->sendBinaryTo_(this->_target, this->keyPacket_(code, false, this->_target)); // with its letter: the key pressed there is the one released
    this->_buttonsDown = 0;
    this->sendTo_(this->_target, QJsonObject{{"t", "leave"}});
    this->_target = device;
    this->_slowTarget = this->_pads.contains(device) || this->_state.value("device/" + device).toObject().value("kind").toString() == "phone";
    this->_textKeys.clear();
    this->_repeat.stop();
    this->sendTo_(this->_target, QJsonObject{{"t", "enter"}, {"x", this->_targetLocal.x()}, {"y", this->_targetLocal.y()}, {"name", this->_config.deviceName()}});
    this->tellShowOnly_(device);
    if (this->_pads.contains(device)) this->clipToPads_(device);
    emit this->awayChanged();
}

void xmouse::core::Hub::keepAway_(void)
{
    const QPoint at = this->_global.toPoint();
    std::optional<Hit> hit;
    QPoint to;

    if (!this->_away) return;
    // Its device left the layout (a screen lent no more, removed): back here, never held on nothing
    if (!this->_layout.contains(this->_target) || this->_layout.bounds(this->_target).isEmpty()) {
        this->_log.info("input", this->_target, "the device of the cursor left the layout: the cursor comes back");
        this->comeBack();
        return;
    }

    // Its screens changed (a phone turned, a device moved): the cursor stays on it, at the closest point
    hit = this->_layout.hit(at);
    if (hit && hit->device == this->_target) return;
    to = this->_layout.clampTo(this->_target, at);
    hit = this->_layout.hit(to);
    if (!hit || hit->device != this->_target) {this->comeBack(); return;}
    this->_global = QPointF(to);
    this->_targetLocal = hit->local;
    this->_moveDirty = true;
    this->_presenceDirty = true;
    if (!this->_flush.isActive()) this->_flush.start();
}

void xmouse::core::Hub::checkAway_(void)
{
    QPoint now;
    int moved = 0;

    // The real pointer of this device, read 5 times a second while away: left with a pad, it moves = the person took
    // the mouse here; captured, it is found far from where it is held twice in a row = the capture was lost (the
    // compositor, an old extension): the cursor comes back where the pointer is, never stuck away
    if (!this->_capture || (++this->_awayTick % AWAY_CHECK_TICKS) != 0) return;

    // Away with the capture, but the capture holds nothing any more (ended without a word, any backend): back here
    if (!this->_awayByPad && !this->_capture->capturing()) {
        if (++this->_awayLost < 2) return;
        this->_log.info("input", this->_target, "the capture of the pointer ended without a word: the cursor comes back");
        this->goHome_(this->_layout.clampTo(this->_group.self(), this->_global.toPoint()));
        return;
    }
    if (!this->_awayWatch) return;
    now = this->_capture->pointer();
    if (!this->_awayPointerSet) {this->_awayPointer = now; this->_awayPointerSet = true; return;} // the point the capture holds
    if (this->injectingNow()) {this->_awayPointer = now; return;} // a foreign cursor moved it (pointer mode)
    moved = (now - this->_awayPointer).manhattanLength();
    if (moved < (this->_awayByPad ? AWAY_PAD_MOVE : AWAY_LOST_MOVE)) {this->_awayLost = 0; return;}
    if (!this->_awayByPad && ++this->_awayLost < 2) return;
    this->_log.info("input", this->_target, this->_awayByPad ? "the real mouse moved here: the cursor comes back" : "the capture of the pointer was lost: the cursor comes back");
    this->_homePad.clear(); // the person drives, not the pad
    this->goHome_(this->_layout.toGlobal(this->_group.self(), now));
}

void xmouse::core::Hub::goHome_(const QPoint& global)
{
    const QString self = this->_group.self();
    const std::optional<Hit> hit = this->_layout.hit(global);
    const QPoint local = hit && hit->device == self ? hit->local : this->_layout.bounds(self).center();

    if (!this->_away) return;
    this->_log.info("input", this->_target, "my cursor comes back from " + this->_layout.device(this->_target).name);
    for (int b = 0; b <= static_cast<int>(net::MouseButton::Forward); ++b)
        if (this->_buttonsDown & (1 << b)) this->sendBinaryTo_(this->_target, net::ByteWriter(net::Binary::Button).u8(static_cast<std::uint8_t>(b)).u8(0).data());
    for (const QString& code: this->_keysDown)
        this->sendBinaryTo_(this->_target, this->keyPacket_(code, false, this->_target)); // with its letter: the key pressed there is the one released
    this->sendTo_(this->_target, QJsonObject{{"t", "leave"}});
    this->_repeat.stop();
    this->_away = false;
    this->_target.clear();
    this->_keysDown.clear();
    this->_buttonsDown = 0;
    this->_flush.stop();
    this->_global = QPointF(global);
    if (this->_awayByPad && this->padPhantom_() && this->_pads.contains(this->_homePad)) {
        // Left with a pad in phantom / private mode: its own cursor comes back here, the real pointer is not touched
        this->padPhantomAt_(this->_homePad, local);
    } else if (this->_awayByPad) {
        // Left with a pad: the local pointer was never held, it is put where the cursor comes back
        this->_padPointer = local;
        if (this->_injector) this->_injector->mouseMove(this->injectPoint_(local).x(), this->injectPoint_(local).y());
    } else if (this->_capture) this->_capture->release(local);
    this->_awayByPad = false;
    this->_presenceDirty = true;
    emit this->awayChanged();
}

void xmouse::core::Hub::comeBack(void)
{
    QScreen* primary = is_gui() ? QGuiApplication::primaryScreen() : nullptr;

    if (!this->_away) return;
    this->goHome_(this->_layout.toGlobal(this->_group.self(), primary ? primary->geometry().center() : this->_layout.bounds(this->_group.self()).center()));
}

//----------------------------------------------------------------//
/* INPUT WHILE AWAY */
void xmouse::core::Hub::onButton_(const net::MouseButton button, const bool down)
{
    const int bit = 1 << static_cast<int>(button);

    if (!this->_away) return;
    if (!down && !(this->_buttonsDown & bit)) return; // its press was not sent (an echo, a loop cut): its release neither
    if (down && this->clickLoop_()) return;
    if (down) this->_buttonsDown |= bit;
    else this->_buttonsDown &= ~bit;
    this->flushMove_(); // the click lands where the cursor is drawn
    this->sendBinaryTo_(this->_target, net::ByteWriter(net::Binary::Button).u8(static_cast<std::uint8_t>(button)).u8(down ? 1 : 0).i32(this->_targetLocal.x()).i32(this->_targetLocal.y()).data());
    this->_presenceDirty = true;
}

void xmouse::core::Hub::onWheel_(const int dx, const int dy)
{
    if (!this->_away || (dx == 0 && dy == 0)) return;
    this->flushMove_();
    this->sendBinaryTo_(this->_target, net::ByteWriter(net::Binary::Wheel).i16(static_cast<std::int16_t>(std::clamp(dx, -32000, 32000))).i16(static_cast<std::int16_t>(std::clamp(dy, -32000, 32000))).data());
}
