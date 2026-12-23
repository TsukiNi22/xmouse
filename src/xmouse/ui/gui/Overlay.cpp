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
##  @file Overlay.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Attribute
#define _Trigo
#define _Math
#include <utils/utils.hpp>
#include "xmouse/net/link/Protocol.hpp"
#include "xmouse/ui/gui/Overlay.hpp"
#include "xmouse/core/Tools.hpp"
#include <QGuiApplication>
#include <QPainterPath>
#include <QFontMetrics>
#include <functional>
#include <QDateTime>
#include <QPainter>
#include <QWindow>
#include <cmath>

//----------------------------------------------------------------//
/* DEFINE */

#define ANIMATION_INTERVAL 30 // ms between two frames of the waves / trails
#define TRAIL_LIFETIME 700 // ms a point of a laser trail stays
#define PING_PERIOD 900 // ms of one wave
#define RAISE_INTERVAL 2000 // ms between two raises of a shown overlay (above a window opened meanwhile; never at every frame)
#define MIN_FRAME_INTERVAL 4 // ms, the fastest screens
#define IDLE_HIDE 3000 // ms a cursor stays drawn without moving
#define IDLE_FADE 600 // ms of its fade out

//----------------------------------------------------------------//
/* TOOLS */

_hot static double scale_of(const QScreen* screen) {return screen ? std::clamp(screen->logicalDotsPerInch() / 96.0, 1.0, 3.0) : 1.0;}

// A cursor that does not move fades out (its clicks alone never bring it back: they do not move it), drawn again at
// once when it moves; one holding a button or asking the panel stays
_hot static double idle_alpha(const xmouse::core::Foreign& f, const qint64 now)
{
    const qint64 idle = now - f.seen;

    if (f.buttons != 0 || f.state == xmouse::core::ForeignState::Asking || idle < IDLE_HIDE) return 1.0;
    return std::max(0.0, 1.0 - static_cast<double>(idle - IDLE_HIDE) / IDLE_FADE);
}

// Arrow cursor (12 x 19 at scale 1), tip at (0, 0)
_hot static QPainterPath arrow_path(const double s)
{
    QPainterPath path;

    path.moveTo(0, 0);
    path.lineTo(0, 17 * s);
    path.lineTo(4.4 * s, 13 * s);
    path.lineTo(7.6 * s, 19.4 * s);
    path.lineTo(10.2 * s, 18.2 * s);
    path.lineTo(7.1 * s, 12 * s);
    path.lineTo(12.6 * s, 12 * s);
    path.closeSubpath();
    return path;
}

_cold static QString state_text(const xmouse::core::Foreign& f, const int delay)
{
    if (f.passing) return "passing";
    switch (f.state) {
        case xmouse::core::ForeignState::Paused: return "locked: click again to ask";
        case xmouse::core::ForeignState::Asking: {
            const qint64 left = delay - (QDateTime::currentMSecsSinceEpoch() - f.askedAt) / 1000;
            return "access in " + QString::number(std::max<qint64>(0, left)) + " s";
        }
        case xmouse::core::ForeignState::Granted: return "panel access";
        default: return "";
    }
}

// Three rings growing out of a point ("look here")
_hot static void paint_wave(QPainter& p, const QPoint& at, const QColor& color, const double s)
{
    const double phase = static_cast<double>(xmouse::core::now_ms() % PING_PERIOD) / PING_PERIOD;

    p.save();
    p.setBrush(Qt::NoBrush);
    for (int i = 0; i < 3; ++i) {
        const double t = std::fmod(phase + i / 3.0, 1.0);
        QColor ring = color;
        ring.setAlphaF(std::max(0.0, 0.9 * (1.0 - t)));
        p.setPen(QPen(ring, 3.0 * s));
        p.drawEllipse(QPointF(at), (10 + 60 * t) * s, (10 + 60 * t) * s);
    }
    p.restore();
}

//----------------------------------------------------------------//
/* WINDOW */

xmouse::ui::gui::OverlayWindow::OverlayWindow(core::Hub& hub, Overlay& owner, QScreen* screen)
: QWidget(nullptr, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool | Qt::WindowTransparentForInput | Qt::WindowDoesNotAcceptFocus | Qt::X11BypassWindowManagerHint), _hub{hub}, _owner{owner}, _screen{screen}
{
    this->setAttribute(Qt::WA_TranslucentBackground);
    this->setAttribute(Qt::WA_TransparentForMouseEvents);
    this->setAttribute(Qt::WA_ShowWithoutActivating);
    this->setAttribute(Qt::WA_NoSystemBackground);
    this->setFocusPolicy(Qt::NoFocus);
    this->setWindowTitle("xmouse cursors");
    this->setProperty("xmouse_overlay", true);
}

QRegion xmouse::ui::gui::OverlayWindow::cursorRegion_(const qint64 now) const
{
    const QRect screen = this->_screen ? this->_screen->geometry() : QRect();
    const double s = scale_of(this->_screen);
    const bool pointerMode = this->_hub.config().settings().foreignMode == "pointer";
    QFont font = this->font();
    QRegion region;

    font.setPixelSize(static_cast<int>(12 * s));
    font.setBold(true);
    const QFontMetrics metrics(font);
    for (const core::Foreign& f: this->_hub.foreign()) {
        const QPoint at = pointerMode && !f.passing ? f.local : f.drawn(now);
        const QString extra = state_text(f, this->_hub.config().settings().focusRequestDelay);
        const int label = metrics.horizontalAdvance(extra.isEmpty() ? f.name : f.name + "  -  " + extra) + static_cast<int>(40 * s);
        if (!screen.contains(at) || idle_alpha(f, now) <= 0.0) continue; // gone after its fade: nothing to repaint
        // The arrow, its halo and its ring around the tip; the name on the right or the left, below or above
        region += QRect(at.x() - screen.x() - label - static_cast<int>(30 * s), at.y() - screen.y() - static_cast<int>(50 * s), 2 * label + static_cast<int>(60 * s), static_cast<int>(100 * s));
    }
    return region;
}

void xmouse::ui::gui::OverlayWindow::refresh(void)
{
    const qint64 now = core::now_ms();
    const bool animating = this->_owner.animating();
    QRegion cursors;

    if (!this->_screen) {this->hide(); return;}
    cursors = this->cursorRegion_(now);
    if (cursors.isEmpty() && !animating) {
        if (this->isVisible()) this->hide();
        this->_drawn = QRegion();
        return;
    }
    if (this->geometry() != this->_screen->geometry()) this->setGeometry(this->_screen->geometry());
    if (!this->isVisible()) {
        this->show();
        if (this->windowHandle()) this->windowHandle()->setFlag(Qt::WindowTransparentForInput, true); // set again once the native window exists
        this->update();
    }
    if (now - this->_raisedAt > RAISE_INTERVAL) {
        this->raise();
        this->_raisedAt = now;
    }

    // Only where a cursor was and is now (a full screen of pixels per frame lags under Xwayland); everything while a
    // wave / a trail / a follow arrow moves
    if (animating) this->update();
    else this->update(this->_drawn.united(cursors));
    this->_drawn = cursors;
}

void xmouse::ui::gui::OverlayWindow::paintFollow_(QPainter& p, const double s)
{
    const QString id = this->_hub.following();
    const core::Presence pr = this->_hub.presence().value(id);
    const QString self = this->_hub.group().self();
    const QRect screen = this->_screen->geometry();
    QPointF target;
    QPointF center;
    QPointF direction;
    QPointF edge;
    double length = 0;
    double k = 0;
    QColor color = core::Hub::colorOf(id);
    QString label;

    if (id.isEmpty() || pr.id.isEmpty()) return;
    // Only on the screen where my own cursor is (the primary one when it is away): one arrow, not one per screen
    QScreen* mine = QGuiApplication::screenAt(this->_hub.ownPointer());
    if (!mine) mine = QGuiApplication::primaryScreen();
    if (mine != this->_screen) return;
    target = QPointF(this->_owner.toLocal(this->_hub.presenceGlobal(pr)));
    if (pr.on == self && !(pr.flags & XMOUSE_PRESENCE_HIDDEN) && screen.contains(target.toPoint())) return; // here: its cursor is drawn with a halo
    center = QPointF(screen.center());
    direction = target - center;
    length = std::hypot(direction.x(), direction.y());
    if (length < 1) return;
    k = std::min((screen.width() / 2.0 - 40 * s) / std::max(1e-6, std::abs(direction.x())), (screen.height() / 2.0 - 40 * s) / std::max(1e-6, std::abs(direction.y())));
    edge = center + direction * std::min(1.0, k) - QPointF(screen.topLeft());
    label = this->_hub.layout().device(id).name + " on " + this->_hub.layout().device(pr.on).name;

    // A triangle pointing at it, its name beside
    p.save();
    p.translate(edge);
    p.rotate(utils::math::trigo::rad_to_deg(std::atan2(direction.y(), direction.x())));
    p.setPen(QPen(Qt::white, 1.5 * s));
    p.setBrush(color);
    p.drawPolygon(QPolygonF({QPointF(16 * s, 0), QPointF(-8 * s, -11 * s), QPointF(-8 * s, 11 * s)}));
    p.restore();
    p.setPen(color.darker(130));
    p.drawText(QRectF(edge + QPointF(-120 * s, 16 * s), QSizeF(240 * s, 20 * s)), Qt::AlignCenter, label);
}

void xmouse::ui::gui::OverlayWindow::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    const QPoint origin = this->_screen ? this->_screen->geometry().topLeft() : QPoint();
    const double s = scale_of(this->_screen);
    const qint64 now = core::now_ms();
    const QString self = this->_hub.group().self();
    const bool pointerMode = this->_hub.config().settings().foreignMode == "pointer";
    QFont font = this->font();

    p.setRenderHint(QPainter::Antialiasing);
    font.setPixelSize(static_cast<int>(12 * s));
    font.setBold(true);
    p.setFont(font);

    // Laser trails: fading lines where the cursors went
    for (auto it = this->_owner.trails().constBegin(); it != this->_owner.trails().constEnd(); ++it) {
        const QList<QPair<qint64, QPoint>>& points = it.value();
        for (qsizetype i = 1; i < points.size(); ++i) {
            const double age = static_cast<double>(now - points[i].first) / TRAIL_LIFETIME;
            QColor red(235, 40, 50);
            if (age > 1.0) continue;
            red.setAlphaF(std::max(0.0, 0.85 * (1.0 - age)));
            p.setPen(QPen(red, (5.0 - 3.0 * age) * s, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(points[i - 1].second - origin, points[i].second - origin);
        }
    }

    // "Look here" waves of the cursors on this device (mine at home too)
    for (const core::Presence& pr: this->_hub.presence()) {
        if (!(pr.flags & XMOUSE_PRESENCE_PING) || pr.on != self) continue;
        paint_wave(p, pr.local - origin, core::Hub::colorOf(pr.id), s); // on this device: its own pixels
    }

    for (const core::Foreign& f: this->_hub.foreign()) {
        const QPoint at = (pointerMode && !f.passing ? f.local : f.drawn(now)) - origin; // pointer mode: where the real pointer was put
        const QString extra = state_text(f, this->_hub.config().settings().focusRequestDelay);
        const QString label = extra.isEmpty() ? f.name : f.name + "  -  " + extra;
        const QFontMetrics metrics(font);
        const QRect text = metrics.boundingRect(label).adjusted(-7 * s, -3 * s, 7 * s, 3 * s);
        QRect pill = text.translated(at + QPoint(static_cast<int>(14 * s), static_cast<int>(20 * s)) - text.topLeft());
        QColor color = f.color;

        if (!this->rect().contains(at) || idle_alpha(f, now) <= 0.0) continue;
        p.setOpacity(idle_alpha(f, now));
        if (f.state == core::ForeignState::Paused || f.state == core::ForeignState::Asking || f.passing) color = color.darker(160);

        // Followed member: a halo around its cursor
        if (this->_hub.following() == f.id) {
            QColor halo = color;
            halo.setAlpha(90);
            p.setPen(Qt::NoPen);
            p.setBrush(halo);
            p.drawEllipse(QPointF(at), 22 * s, 22 * s);
        }

        // Arrow: white border, the color of the member, held buttons shown as a filled ring; pointer mode: the real
        // pointer is the cursor (its name only), unless it is held on the panel
        p.save();
        p.translate(at);
        if (!pointerMode || f.passing || f.state == core::ForeignState::Paused || f.state == core::ForeignState::Asking) {
            p.setPen(QPen(Qt::white, 1.6 * s));
            p.setBrush(color);
            p.drawPath(arrow_path(s));
        }
        if (f.buttons != 0) {
            p.setPen(QPen(color, 2 * s));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QPointF(0, 0), 9 * s, 9 * s);
        }
        p.restore();

        // Name of the device (kept inside the screen)
        if (pill.right() > this->width()) pill.moveRight(at.x() - static_cast<int>(6 * s));
        if (pill.bottom() > this->height()) pill.moveBottom(at.y() - static_cast<int>(6 * s));
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawRoundedRect(pill, pill.height() / 2.0, pill.height() / 2.0);
        p.setPen(Qt::white);
        p.drawText(pill, Qt::AlignCenter, label);
        p.setOpacity(1.0);
    }
    this->paintFollow_(p, s);
}

//----------------------------------------------------------------//
/* OVERLAY */

xmouse::ui::gui::Overlay::Overlay(core::Hub& hub, QObject* parent)
: QObject(parent), _hub{hub}
{
    this->rebuild_();
    this->_anim.setInterval(ANIMATION_INTERVAL);
    this->_frame.setSingleShot(true);
    this->_frame.setTimerType(Qt::PreciseTimer);
    this->_fadeWake.setSingleShot(true);
    QObject::connect(&this->_fadeWake, &QTimer::timeout, this, &Overlay::refresh);
    QObject::connect(&this->_anim, &QTimer::timeout, this, &Overlay::tick_);
    QObject::connect(&this->_frame, &QTimer::timeout, this, &Overlay::draw_);
    QObject::connect(&hub, &core::Hub::foreignChanged, this, &Overlay::refresh);
    QObject::connect(&hub, &core::Hub::presenceChanged, this, [this]() {if (this->animating() && !this->_anim.isActive()) this->_anim.start();});
    QObject::connect(&hub, &core::Hub::followChanged, this, [this]() {this->_anim.start(); this->refresh();});
    QObject::connect(qGuiApp, &QGuiApplication::screenAdded, this, &Overlay::rebuild_);
    QObject::connect(qGuiApp, &QGuiApplication::screenRemoved, this, &Overlay::rebuild_);
}

xmouse::ui::gui::Overlay::~Overlay()
{
    qDeleteAll(this->_windows);
}

void xmouse::ui::gui::Overlay::rebuild_(void)
{
    double rate = 60;

    qDeleteAll(this->_windows);
    this->_windows.clear();
    for (QScreen* screen: QGuiApplication::screens()) {
        this->_windows.append(new OverlayWindow(this->_hub, *this, screen));
        rate = std::max(rate, screen->refreshRate());
    }
    this->_frameInterval = std::max(MIN_FRAME_INTERVAL, static_cast<int>(1000.0 / rate));
    this->refresh();
}

QPoint xmouse::ui::gui::Overlay::toLocal(const QPoint& global) const
{
    const QString self = this->_hub.group().self();

    return global - this->_hub.layout().device(self).position + this->_hub.layout().bounds(self).topLeft();
}

bool xmouse::ui::gui::Overlay::fading(void) const
{
    const qint64 now = core::now_ms();

    for (const core::Foreign& f: this->_hub.foreign()) {
        const double alpha = idle_alpha(f, now);
        if (alpha > 0.0 && alpha < 1.0) return true;
    }
    return false;
}

bool xmouse::ui::gui::Overlay::animating(void) const
{
    const QString self = this->_hub.group().self();

    if (!this->_trails.isEmpty() || !this->_hub.following().isEmpty()) return true;
    for (const core::Presence& pr: this->_hub.presence())
        if (pr.on == self && (pr.flags & (XMOUSE_PRESENCE_PING | XMOUSE_PRESENCE_LASER))) return true;
    return this->_hub.laser() && !this->_hub.isAway();
}

void xmouse::ui::gui::Overlay::tick_(void)
{
    const qint64 now = core::now_ms();
    const QString self = this->_hub.group().self();
    const std::function<void(const QString&, const QPoint&)> sample = [this, now](const QString& id, const QPoint& at) {
        QList<QPair<qint64, QPoint>>& points = this->_trails[id];
        if (points.isEmpty() || points.back().second != at) points.append({now, at});
    };

    // Laser: my own cursor at home, the foreign cursors here whose presence says laser
    if (this->_hub.laser() && !this->_hub.isAway()) sample(self, this->_hub.ownPointer());
    for (const core::Foreign& f: this->_hub.foreign())
        if (this->_hub.presence().value(f.id).flags & XMOUSE_PRESENCE_LASER) sample(f.id, f.drawn(now));
    for (auto it = this->_trails.begin(); it != this->_trails.end();) {
        while (!it->isEmpty() && now - it->front().first > TRAIL_LIFETIME)
            it->removeFirst();
        if (it->isEmpty()) it = this->_trails.erase(it);
        else ++it;
    }
    this->refresh();
    if (!this->animating() && !this->fading()) this->_anim.stop();
}

void xmouse::ui::gui::Overlay::refresh(void)
{
    const qint64 since = core::now_ms() - this->_lastFrame;

    // One frame per refresh of the screen at most: at once when the last one is old enough (no added latency),
    // else at the next refresh with the latest state (the moves and the predictions come up to 250 times a second)
    if (this->_frame.isActive()) return;
    if (since < this->_frameInterval) {this->_frame.start(static_cast<int>(this->_frameInterval - since)); return;}
    this->draw_();
}

void xmouse::ui::gui::Overlay::draw_(void)
{
    const qint64 now = core::now_ms();
    qint64 wake = -1;

    this->_lastFrame = now;
    if ((this->animating() || this->fading()) && !this->_anim.isActive()) this->_anim.start();
    for (OverlayWindow* w: this->_windows)
        w->refresh();

    // The next cursor to fade: woken then (a still cursor sends nothing that would redraw it)
    for (const core::Foreign& f: this->_hub.foreign()) {
        const qint64 left = f.seen + IDLE_HIDE - now;
        if (left > 0 && f.buttons == 0 && (wake < 0 || left < wake)) wake = left;
    }
    if (wake >= 0) this->_fadeWake.start(static_cast<int>(wake) + 1);
}

QList<QWidget*> xmouse::ui::gui::Overlay::windows(void) const
{
    QList<QWidget*> out;

    for (OverlayWindow* w: this->_windows)
        out.append(w);
    return out;
}
