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
##  @file tray.cpp

File Description:
##  Tray icon and its menu
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xmouse/ui/gui/window/MainWindow.hpp"
#include "xmouse/ui/gui/theme/Theme.hpp"
#include "xmouse/net/link/Protocol.hpp"
#include "xmouse/security/Crypto.hpp"
#include <qrcodegen/qrcodegen.hpp>
#include <QMenu>

void xmouse::ui::gui::MainWindow::buildTray_(void)
{
    QMenu* menu = new QMenu(this);

    if (!QSystemTrayIcon::isSystemTrayAvailable()) return;
    this->_tray = new QSystemTrayIcon(QIcon(Theme::logo(64)), this);
    menu->addAction("Show the panel", this, [this]() {this->showNormal(); this->raise(); this->activateWindow();});
    menu->addAction("Bring my cursor back", &this->_hub, &core::Hub::comeBack);
    menu->addAction("Look here (wave)", &this->_hub, &core::Hub::ping);
    {
        QAction* laser = menu->addAction("Laser pointer");
        laser->setCheckable(true);
        QObject::connect(laser, &QAction::toggled, this->_laser, &QPushButton::setChecked);
        QObject::connect(this->_laser, &QPushButton::toggled, laser, &QAction::setChecked);
    }
    menu->addAction("Send files to...", this, &MainWindow::sendFilesTo_);
    menu->addAction("Send a link to...", this, &MainWindow::sendLinkTo_);
    QAction* priv = menu->addAction("Private mode");
    priv->setCheckable(true);
    priv->setChecked(this->_hub.config().settings().privateMode);
    QObject::connect(priv, &QAction::toggled, this->_private, &QCheckBox::setChecked);
    QObject::connect(this->_private, &QCheckBox::toggled, priv, &QAction::setChecked);
    menu->addSeparator();
    menu->addAction("Quit", this, [this]() {this->_quitting = true; this->close();});
    this->_tray->setContextMenu(menu);
    this->_tray->setToolTip("xmouse");
    QObject::connect(this->_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger) {this->showNormal(); this->raise(); this->activateWindow();}
    });
    this->_tray->show();
}
