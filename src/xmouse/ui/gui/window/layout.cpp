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
##  Layout page: screens, profiles, member followed
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xmouse/ui/gui/window/MainWindow.hpp"
#include "xmouse/ui/gui/window/Widgets.hpp"
#include "xmouse/ui/gui/theme/Theme.hpp"
#include "xmouse/net/link/Protocol.hpp"
#include "xmouse/security/Crypto.hpp"
#include <qrcodegen/qrcodegen.hpp>
#include <QInputDialog>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QFrame>

QWidget* xmouse::ui::gui::MainWindow::buildLayout_(void)
{
    QWidget* page = new QWidget();
    QVBoxLayout* layout = new QVBoxLayout(page);
    QVBoxLayout* body = nullptr;
    QFrame* card = nullptr;
    QHBoxLayout* actions = new QHBoxLayout();
    QPushButton* reset = make_button("Side by side", "ghost", "refresh");

    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(14);
    layout->addWidget(make_page_head("Layout", "Drag the screens of the devices where they are on your desk: the cursor goes from one to the other through the borders that touch (the same layout on every member). The dots are the cursors of the members, live."));
    card = make_panel("Screens", body);
    this->_layoutView = new LayoutView(this->_hub, card);
    body->addWidget(this->_layoutView, 1);
    actions->addWidget(reset);
    actions->addSpacing(8);
    actions->addWidget(make_label("Profile", "muted"));
    this->_profiles = new QComboBox();
    this->_profiles->setMinimumWidth(150);
    this->_profiles->setToolTip("Saved layouts of the network (desk, travel...): applied for every member");
    actions->addWidget(this->_profiles);
    {
        QPushButton* apply = make_button("Apply", "ghost");
        QPushButton* save = make_button("Save as...", "ghost");
        QPushButton* drop = make_button("Delete", "ghost");
        actions->addWidget(apply);
        actions->addWidget(save);
        actions->addWidget(drop);
        QObject::connect(apply, &QPushButton::clicked, this, [this]() {if (!this->_profiles->currentText().isEmpty()) this->_hub.applyProfile(this->_profiles->currentText());});
        QObject::connect(drop, &QPushButton::clicked, this, [this]() {if (!this->_profiles->currentText().isEmpty()) this->_hub.deleteProfile(this->_profiles->currentText());});
        QObject::connect(save, &QPushButton::clicked, this, [this]() {
            bool ok = false;
            const QString name = QInputDialog::getText(this, "Save the layout", "Name of this layout (the same name replaces it)", QLineEdit::Normal, this->_profiles->currentText(), &ok);
            if (ok && !name.trimmed().isEmpty()) this->_hub.saveProfile(name);
        });
    }
    actions->addStretch();
    body->addLayout(actions);
    {
        QHBoxLayout* presence = new QHBoxLayout();
        QPushButton* ping = make_button("Look here", "ghost", "control");
        ping->setToolTip("A wave where your cursor is, on its screen and on every map");
        this->_laser = make_button("Laser", "ghost");
        this->_laser->setCheckable(true);
        this->_laser->setToolTip("Your cursor leaves a red trail on the screens it crosses");
        this->_follow = new QComboBox();
        this->_follow->setToolTip("An arrow at the border of your screen points at the cursor of this member");
        presence->addWidget(ping);
        presence->addWidget(this->_laser);
        presence->addSpacing(8);
        presence->addWidget(make_label("Follow", "muted"));
        presence->addWidget(this->_follow);
        presence->addStretch();
        this->_windowMove = new QCheckBox("Windows can move between devices (whole network)");
        this->_windowMove->setToolTip("On: a window dragged on an edge goes to the device on the other side (streamed there, driven from there; its document can be opened there). Off: the edge behaves as usual. Right click a device on the map to show a window there.");
        presence->addWidget(this->_windowMove);
        body->addLayout(presence);
        body->addWidget(make_label("Right click a device: follow its cursor, send it files or a link, show one of your windows there. Drop files on a device to send them.", "muted"));
        QObject::connect(ping, &QPushButton::clicked, &this->_hub, &core::Hub::ping);
        QObject::connect(this->_laser, &QPushButton::toggled, &this->_hub, &core::Hub::setLaser);
        QObject::connect(this->_follow, &QComboBox::activated, this, [this](const int index) {this->_hub.follow(this->_follow->itemData(index).toString());});
    }
    layout->addWidget(card, 3);
    card = make_panel("Where the cursors are", body);
    this->_where = make_label("", "");
    this->_where->setWordWrap(true);
    this->_where->setTextFormat(Qt::RichText);
    body->addWidget(this->_where);
    layout->addWidget(card, 1);
    QObject::connect(reset, &QPushButton::clicked, &this->_hub, &core::Hub::resetLayout);
    QObject::connect(this->_windowMove, &QCheckBox::toggled, this, [this](const bool on) {this->_hub.setNetworkSetting("windowMove", on);});
    return page;
}

void xmouse::ui::gui::MainWindow::refreshProfiles_(void)
{
    const QString current = this->_profiles ? this->_profiles->currentText() : QString();
    const QStringList names = this->_hub.profiles();

    if (!this->_profiles) return;
    this->_profiles->blockSignals(true);
    this->_profiles->clear();
    this->_profiles->addItems(names);
    if (names.contains(current)) this->_profiles->setCurrentText(current);
    this->_profiles->setEnabled(!names.isEmpty());
    this->_profiles->blockSignals(false);
}

void xmouse::ui::gui::MainWindow::refreshFollow_(void)
{
    if (!this->_follow) return;
    this->_follow->blockSignals(true);
    this->_follow->clear();
    this->_follow->addItem("Nobody", QString());
    for (const core::Member& m: this->_hub.members())
        if (!m.self && m.online) this->_follow->addItem(QIcon(color_dot(m.color)), m.name, m.id);
    this->_follow->setCurrentIndex(std::max(0, this->_follow->findData(this->_hub.following())));
    this->_follow->blockSignals(false);
}
