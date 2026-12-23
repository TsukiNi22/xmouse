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
##  @file layout.cpp

File Description:
##  Layout of the screens, saved profiles and network settings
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
/* LAYOUT */
void xmouse::core::Hub::placeDevice(const QString& id, const QPoint& position)
{
    if (!this->_group.joined() || !this->_layout.contains(id)) return;
    this->broadcastDelta_(this->_state.set("layout/" + id, QJsonObject{{"x", position.x()}, {"y", position.y()}}));
    this->rebuildLayout_();
}

void xmouse::core::Hub::resetLayout(void)
{
    QStringList ids = this->_layout.devices().keys();
    int x = 0;

    ids.sort();
    for (const QString& id: ids) {
        const QRect b = this->_layout.bounds(id);
        if (b.isEmpty()) continue;
        this->broadcastDelta_(this->_state.set("layout/" + id, QJsonObject{{"x", x}, {"y", 0}}));
        x += b.width();
    }
    this->rebuildLayout_();
}

QStringList xmouse::core::Hub::profiles(void) const
{
    QStringList names = this->_state.ids("profile/");

    names.sort(Qt::CaseInsensitive);
    return names;
}

void xmouse::core::Hub::saveProfile(const QString& name)
{
    const QString label = name.trimmed().left(48).replace('/', '-');
    QJsonObject layout;

    if (!this->_group.joined() || label.isEmpty()) return;
    for (const Device& d: this->_layout.devices())
        layout[d.id] = QJsonObject{{"x", d.position.x()}, {"y", d.position.y()}};
    this->broadcastDelta_(this->_state.set("profile/" + label, QJsonObject{{"layout", layout}, {"saved", QString::number(now_ms())}, {"by", this->_config.deviceName()}}));
    this->_log.info("layout", "", "layout profile saved: " + label);
    emit this->layoutChanged();
}

void xmouse::core::Hub::applyProfile(const QString& name)
{
    const QHash<QString, QPoint> positions = profile_positions(this->_state, name);

    if (!this->_group.joined() || positions.isEmpty()) return;
    for (auto it = positions.constBegin(); it != positions.constEnd(); ++it)
        if (this->_layout.contains(it.key())) this->broadcastDelta_(this->_state.set("layout/" + it.key(), QJsonObject{{"x", it.value().x()}, {"y", it.value().y()}}));
    this->_log.info("layout", "", "layout profile applied: " + name);
    this->rebuildLayout_();
}

void xmouse::core::Hub::deleteProfile(const QString& name)
{
    if (!this->_group.joined()) return;
    this->broadcastDelta_(this->_state.remove("profile/" + name));
    emit this->layoutChanged();
}

void xmouse::core::Hub::setNetworkSetting(const QString& name, const QJsonValue& value)
{
    if (!this->_group.joined()) return;
    this->broadcastDelta_(this->_state.set("net/" + name, value));
    if (name == "windowMove") {
        if (this->_capture) this->_capture->setWindowMove(value.toBool() && this->_windows != nullptr);
        if (!value.toBool())
            for (const QString& id: this->_streams.keys())
                this->stopStream(id);
    }
    emit this->networkChanged();
}
