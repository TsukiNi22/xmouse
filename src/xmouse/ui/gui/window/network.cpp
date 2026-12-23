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
##  Network page: code, links, members, devices nearby, join requests
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xmouse/ui/gui/window/MainWindow.hpp"
#include "xmouse/ui/gui/window/Widgets.hpp"
#include "xmouse/ui/gui/theme/Theme.hpp"
#include "xmouse/net/link/Protocol.hpp"
#include "xmouse/security/Crypto.hpp"
#include <qrcodegen/qrcodegen.hpp>
#include <QGuiApplication>
#include <QHeaderView>
#include <QMessageBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QClipboard>
#include <QUrlQuery>
#include <QFrame>
#include <QUrl>

//----------------------------------------------------------------//
/* PAGES */
QWidget* xmouse::ui::gui::MainWindow::buildNetwork_(void)
{
    QWidget* page = new QWidget();
    QVBoxLayout* layout = new QVBoxLayout(page);
    QWidget* alone = new QWidget();
    QVBoxLayout* aloneLayout = new QVBoxLayout(alone);
    QWidget* joined = new QWidget();
    QHBoxLayout* joinedLayout = new QHBoxLayout(joined);
    QWidget* head = make_page_head("Network", "");
    QVBoxLayout* body = nullptr;
    QFrame* card = nullptr;

    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(16);
    this->_identity = head->findChildren<QLabel*>().last();
    this->_identity->setTextFormat(Qt::RichText);
    layout->addWidget(head);
    aloneLayout->setContentsMargins(0, 0, 0, 0);
    joinedLayout->setContentsMargins(0, 0, 0, 0);
    joinedLayout->setSpacing(16);

    // No network: this device creates it (the others join with its code)
    card = make_panel("Create a network", body);
    this->_createName = new QLineEdit();
    this->_createName->setPlaceholderText(this->_hub.config().deviceName() + " network");
    QPushButton* create = make_button("Create", "primary", "devices");
    QHBoxLayout* createRow = new QHBoxLayout();
    createRow->addWidget(this->_createName, 1);
    createRow->addWidget(create);
    body->addWidget(make_label("This device becomes the first member: the others join with its code. There is no server: the network lives as long as one of its members runs.", "muted"));
    body->addLayout(createRow);
    QObject::connect(create, &QPushButton::clicked, this, [this]() {this->_hub.createNetwork(this->_createName->text());});
    QObject::connect(this->_createName, &QLineEdit::returnPressed, create, &QPushButton::click);
    aloneLayout->addWidget(card);

    // In a network: the connection code (left) and the state of this device (right)
    {
        QVBoxLayout* code = nullptr;
        QFrame* codeCard = make_panel("Connection code", code);
        QHBoxLayout* buttons = new QHBoxLayout();
        QPushButton* copy = make_button("Copy", "", "copy");
        QPushButton* qr = make_button("QR code", "", "qr");
        QPushButton* renew = make_button("New code", "ghost", "refresh");
        QVBoxLayout* status = nullptr;
        QFrame* statusCard = make_panel("Status", status);
        QFormLayout* form = new QFormLayout();

        codeCard->setProperty("accent", true);
        code->addWidget(make_label("Give it to the device that joins (the address and this code, or the QR code): it works once, then changes", "muted"));
        this->_code = make_label("---", "code");
        code->addWidget(this->_code);
        this->_codeBar = new QProgressBar(codeCard);
        this->_codeBar->setTextVisible(false);
        this->_codeBar->setFixedHeight(3);
        code->addWidget(this->_codeBar);
        this->_codeTimer = make_label("", "muted");
        code->addWidget(this->_codeTimer);
        this->_fingerprint = make_label("", "muted");
        this->_fingerprint->setToolTip(security::fingerprint_text(this->_hub.fingerprint()));
        code->addWidget(this->_fingerprint);
        code->addStretch();
        buttons->addWidget(copy);
        buttons->addWidget(qr);
        buttons->addWidget(renew);
        buttons->addStretch();
        code->addLayout(buttons);
        copy->setToolTip("Copy the code");
        qr->setToolTip("A QR code with an address of this device and the code: scanned by the phone app, or its link pasted in Connect to a network");
        QObject::connect(copy, &QPushButton::clicked, this, [this, copy]() {
            QGuiApplication::clipboard()->setText(this->_hub.code().display());
            copy->setText("Copied");
            QTimer::singleShot(1500, copy, [copy]() {copy->setText("Copy");});
        });
        QObject::connect(qr, &QPushButton::clicked, this, [this]() {this->showQr_(-1);});
        QObject::connect(renew, &QPushButton::clicked, this, [this]() {this->_hub.code().rotate(); this->refreshCode_();});
        QObject::connect(&this->_hub.code(), &security::PairingCode::changed, this, &MainWindow::refreshCode_);

        form->setVerticalSpacing(12);
        form->setHorizontalSpacing(18);
        form->setLabelAlignment(Qt::AlignLeft | Qt::AlignTop);
        this->_statusEdges = make_label("-");
        this->_statusEdges->setWordWrap(true);
        this->_statusInput = make_label("-");
        this->_statusInput->setWordWrap(true);
        this->_statusTls = make_label(security::tls_summary());
        this->_statusTls->setWordWrap(true);
        this->_statusMembers = make_label("-");
        form->addRow(make_label("Edges", "muted"), this->_statusEdges);
        form->addRow(make_label("Input", "muted"), this->_statusInput);
        form->addRow(make_label("Encryption", "muted"), this->_statusTls);
        form->addRow(make_label("Members", "muted"), this->_statusMembers);
        status->addLayout(form);
        status->addStretch();
        joinedLayout->addWidget(codeCard, 3);
        joinedLayout->addWidget(statusCard, 2);
    }
    this->_aloneTop = alone;
    this->_joinedTop = joined;
    layout->addWidget(alone);
    layout->addWidget(joined); // only one of the two shown (refreshNetwork_): a hidden one takes no room

    // Who can reach this device: the paths of the exposure, chosen like in xdesk (the LAN is always open)
    {
        QFrame* reach = make_card();
        QVBoxLayout* reachLayout = new QVBoxLayout(reach);
        QHBoxLayout* reachHead = new QHBoxLayout();

        reachLayout->setContentsMargins(18, 14, 18, 8);
        reachLayout->setSpacing(6);
        this->_exposure = new QComboBox();
        this->_exposure->addItem("LAN only", "lan");
        this->_exposure->addItem("LAN + Tailscale", "tailscale");
        this->_exposure->addItem("LAN + internet (UPnP router port)", "upnp");
        this->_exposure->addItem("LAN + internet (bore.pub tunnel)", "bore");
        this->_exposure->addItem("LAN + internet (ngrok tunnel)", "ngrok");
        this->_exposure->addItem("LAN + internet (port forwarded by hand)", "manual");
        this->_exposure->setItemData(0, "Only the devices on the same network", Qt::ToolTipRole);
        this->_exposure->setItemData(1, "Also your devices signed in to the same tailnet (WireGuard)", Qt::ToolTipRole);
        this->_exposure->setItemData(2, "Also the devices on the internet: xmouse asks the router to open the port", Qt::ToolTipRole);
        this->_exposure->setItemData(3, "Also the devices on the internet, through bore.pub (TLS stays end to end)", Qt::ToolTipRole);
        this->_exposure->setItemData(4, "Also the devices on the internet, through ngrok (TLS stays end to end, account needed)", Qt::ToolTipRole);
        this->_exposure->setItemData(5, "Also the devices on the internet, through the port you forwarded on the router (public address in the settings)", Qt::ToolTipRole);
        this->_exposure->setMinimumWidth(250);
        reachHead->addWidget(make_label("Who can reach this device", "subtitle"));
        reachHead->addStretch();
        reachHead->addWidget(make_label("Open to", "muted"));
        reachHead->addWidget(this->_exposure);
        reachLayout->addLayout(reachHead);
        this->_exposureStatus = make_label("", "muted");
        reachLayout->addWidget(this->_exposureStatus);
        this->_endpointList = new QWidget(reach);
        new QVBoxLayout(this->_endpointList);
        this->_endpointList->layout()->setContentsMargins(0, 0, 0, 0);
        this->_endpointList->layout()->setSpacing(0);
        reachLayout->addWidget(this->_endpointList);
        QObject::connect(this->_exposure, &QComboBox::activated, this, [this](const int) {
            this->_hub.setExposure(core::exposure_from(this->_exposure->currentData().toString()));
            this->refreshEndpoints_();
        });
        QObject::connect(&this->_hub.exposure(), &net::Exposure::changed, this, &MainWindow::refreshEndpoints_);
        layout->addWidget(reach);
    }

    // Members of the network
    this->_membersCard = make_panel("Members", body);
    this->_members = new QTableWidget(0, 7);
    this->_members->setHorizontalHeaderLabels({"Device", "System", "Link", "Latency", "Address", "Allowed here", ""});
    this->_members->verticalHeader()->hide();
    this->_members->setSelectionMode(QAbstractItemView::NoSelection);
    this->_members->setEditTriggers(QAbstractItemView::NoEditTriggers);
    this->_members->horizontalHeader()->setStretchLastSection(false);
    this->_members->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    this->_members->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    this->_members->setMinimumHeight(200);
    Theme::decorate(this->_members);
    body->addWidget(this->_members);
    layout->addWidget(this->_membersCard);

    // Phones and web pads: they drive the cursor of this device (touchpad, keyboard), a phone also lends its screen
    {
        QHBoxLayout* row = new QHBoxLayout();
        QPushButton* add = make_button("Pair a phone or a browser", "primary", "qr");

        this->_padsCard = make_panel("Phones and web pads", body);
        body->addWidget(make_label("A phone (the xmouse app, or its browser) or any browser becomes a touchpad and a keyboard for this device; the Android app also puts its screen in the layout, the cursors of the network go on it. Scan the QR code with it, then accept it here.", "muted"));
        this->_pads = new QTableWidget(0, 4);
        this->_pads->setHorizontalHeaderLabels({"Pad", "Kind", "Now", ""});
        this->_pads->verticalHeader()->hide();
        this->_pads->setSelectionMode(QAbstractItemView::NoSelection);
        this->_pads->setEditTriggers(QAbstractItemView::NoEditTriggers);
        this->_pads->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        this->_pads->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
        this->_pads->setMinimumHeight(110);
        Theme::decorate(this->_pads);
        body->addWidget(this->_pads);
        row->addWidget(add);
        row->addStretch();
        body->addLayout(row);
        QObject::connect(add, &QPushButton::clicked, this, &MainWindow::showPadQr_);
        layout->addWidget(this->_padsCard);
    }

    // Connect to a network (the part of xmouse): the address of a member and its code, or its link / QR code
    {
        QFrame* connect = make_panel("Connect to a network", body);
        QHBoxLayout* row = new QHBoxLayout();
        QPushButton* join = make_button("Join", "primary", "control");

        this->_connectTitle = connect->findChildren<QLabel*>().first();
        this->_joinAddress = new QLineEdit();
        this->_joinCode = new QLineEdit();
        this->_joinAddress->setPlaceholderText("address[:port] of a member, or its https:// link");
        this->_joinCode->setPlaceholderText("K7F-29Q-XM4");
        this->_joinCode->setObjectName("codeInput");
        this->_joinCode->setMaximumWidth(170);
        row->addWidget(this->_joinAddress, 1);
        row->addWidget(this->_joinCode);
        row->addWidget(join);
        body->addWidget(make_label("The address and the code are on the Network page of any member (Connection code, Who can reach this device). The link of its QR code fills both.", "muted"));
        body->addLayout(row);
        this->_joinStatus = make_label("", "muted");
        body->addWidget(this->_joinStatus);
        this->_nearby = new QListWidget();
        this->_nearby->setMaximumHeight(120);
        body->addWidget(make_label("Devices running xmouse on this LAN (click to fill the address)", "muted"));
        body->addWidget(this->_nearby);
        QObject::connect(join, &QPushButton::clicked, this, &MainWindow::joinFromFields_);
        QObject::connect(this->_joinCode, &QLineEdit::returnPressed, join, &QPushButton::click);
        QObject::connect(this->_joinAddress, &QLineEdit::textChanged, this, [this](const QString& text) {
            const QString code = QUrlQuery(QUrl(text.trimmed())).queryItemValue("code");
            if ((text.trimmed().startsWith("https://") || text.trimmed().startsWith("xmouse://")) && !code.isEmpty()) this->_joinCode->setText(code); // a pasted link brings its code
        });
        QObject::connect(this->_nearby, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {this->_joinAddress->setText(item->data(Qt::UserRole).toString());});
        layout->addWidget(connect);
    }
    layout->addStretch();
    QObject::connect(&this->_hub.mesh(), &net::Mesh::announced, this, &MainWindow::refreshNearby_);
    return page;
}

//----------------------------------------------------------------//
/* REFRESH */
void xmouse::ui::gui::MainWindow::refreshNetwork_(void)
{
    const bool joined = this->_hub.group().joined();
    const QString name = this->_hub.state().value("net/name").toString(this->_hub.group().name());

    this->_aloneTop->setVisible(!joined);
    this->_joinedTop->setVisible(joined);
    this->_membersCard->setVisible(joined);
    this->_connectTitle->setText(joined ? "CONNECT TO ANOTHER NETWORK" : "CONNECT TO A NETWORK");
    this->_identity->setText("This device is <b>" + this->_hub.config().deviceName().toHtmlEscaped() + "</b>" + (joined ? ", in the network <b>" + name.toHtmlEscaped() + "</b>" : QString(", in no network yet: create one, or connect to the network of another device")));
    this->_leave->setText(joined ? "Leave the network" : "Create or join");
    this->_leave->setIcon(Theme::icon("power", joined ? QColor(Qt::white) : Theme::palette().accentText));
    set_prop(this->_leave, "on", joined); // the #share style: true = red, false = green
    this->_windowMove->blockSignals(true);
    this->_windowMove->setChecked(this->_hub.state().value("net/windowMove").toBool(true));
    this->_windowMove->setEnabled(joined);
    this->_windowMove->blockSignals(false);
    this->refreshCode_();
    this->refreshStatus_();
    this->refreshEndpoints_();
    this->refreshMembers_();
    this->refreshNearby_();
}

void xmouse::ui::gui::MainWindow::refreshCode_(void)
{
    const int left = this->_hub.code().secondsLeft();
    const int lifetime = std::max(1, this->_hub.config().settings().codeLifetime);

    this->_code->setText(this->_hub.code().display());
    this->_codeBar->setVisible(left >= 0);
    this->_codeBar->setRange(0, lifetime);
    this->_codeBar->setValue(std::max(0, left));
    this->_codeTimer->setText(left >= 0 ? "Changes in " + QString::number(left / 60) + ":" + QString::number(left % 60).rightJustified(2, '0') + ", and after each use" : "Changes after each use");
    this->_fingerprint->setText("Device identity " + security::fingerprint_short(this->_hub.fingerprint()) + "  (the members pin it, the QR code carries it)");
}

void xmouse::ui::gui::MainWindow::refreshStatus_(void)
{
    const QList<core::Member> members = this->_hub.members();
    int online = 0;

    for (const core::Member& m: members)
        online += !m.self && m.online;
    this->_statusEdges->setText(this->_hub.captureName() + (this->_hub.captureError().isEmpty() ? "" : " - " + this->_hub.captureError()));
    set_tone(this->_statusEdges, this->_hub.captureName() == "none" || !this->_hub.captureError().isEmpty() ? "warning" : "success");
    this->_statusInput->setText(this->_hub.injectorError().isEmpty() ? this->_hub.injectorName() : "unavailable - " + this->_hub.injectorError());
    set_tone(this->_statusInput, this->_hub.injectorError().isEmpty() ? "success" : "warning");
    this->_statusMembers->setText(members.size() <= 1 ? QString("only this device: add one with the code") : QString::number(online) + " online of " + QString::number(members.size() - 1));
    set_tone(this->_statusMembers, online > 0 ? "success" : "muted");
}

void xmouse::ui::gui::MainWindow::refreshEndpoints_(void)
{
    const QList<net::Endpoint>& endpoints = this->_hub.exposure().endpoints();
    const bool joined = this->_hub.group().joined();
    QLayout* layout = this->_endpointList->layout();
    QString key = joined ? "on" : "off";

    this->_exposure->setCurrentIndex(std::max(0, this->_exposure->findData(core::exposure_name(this->_hub.config().settings().exposure))));
    // No network: every path is closed (like xdesk with the sharing off), the choice above applies once in one
    this->_exposureStatus->setText(joined ? this->_hub.exposure().status() + "." : QString("No network: every path is closed. The choice above applies once this device creates or joins a network."));

    // Rebuilt only when an address changes (refreshed every second)
    if (joined)
        for (const net::Endpoint& e: endpoints)
            key += "\n" + e.label + "|" + e.host + "|" + QString::number(e.port) + "|" + e.reach + "|" + e.ip;
    if (key == this->_endpointKey) return;
    this->_endpointKey = key;
    while (QLayoutItem* item = layout->takeAt(0)) {
        if (item->widget()) item->widget()->deleteLater();
        delete item;
    }
    if (!joined) return; // nothing to reach yet
    if (endpoints.isEmpty()) {
        layout->addWidget(make_label("Looking for the addresses of this device...", "muted"));
        return;
    }
    for (int i = 0; i < endpoints.size(); ++i) {
        const net::Endpoint& e = endpoints[i];
        const QString urlHost = QUrl(e.url).host().isEmpty() ? e.host : QUrl(e.url).host(); // the tailnet name only with its certificate (HSTS), else the address
        const QString address = "https://" + urlHost + ":" + QString::number(e.port);
        const QString kind = e.label == "Tailscale" ? "tailscale" : (e.label == "LAN" ? "lan" : (e.label == "This PC" ? "local" : "internet"));
        QFrame* row = new QFrame(this->_endpointList);
        QHBoxLayout* rowLayout = new QHBoxLayout(row);
        QVBoxLayout* texts = new QVBoxLayout();
        QLabel* tag = make_label(e.label == "This PC" ? QString("THIS DEVICE") : e.label.toUpper(), "tag");
        QLabel* reach = make_label(e.reach + (e.ip.isEmpty() ? QString() : "  ·  IP " + e.ip), "muted");
        QPushButton* copy = make_button("", "ghost", "copy");
        QPushButton* qr = make_button("", "ghost", "qr");

        // <tag> <address / who can use it> <copy> <qr>
        row->setObjectName("endpoint");
        row->setProperty("last", i == endpoints.size() - 1);
        row->setAttribute(Qt::WA_StyledBackground, true);
        rowLayout->setContentsMargins(0, 10, 0, 10);
        rowLayout->setSpacing(14);
        tag->setProperty("kind", kind);
        tag->setAlignment(Qt::AlignCenter);
        tag->setFixedWidth(104);
        texts->setSpacing(3);
        texts->addWidget(make_label(address, "address"));
        texts->addWidget(reach);
        copy->setToolTip("Copy " + address + " (Connect to a network on the other device, or a browser)");
        qr->setToolTip("QR code of this address (with the code)");
        qr->setVisible(kind != "local"); // "This device" only: no QR code for another device
        rowLayout->addWidget(tag, 0, Qt::AlignVCenter);
        rowLayout->addLayout(texts, 1);
        rowLayout->addWidget(copy);
        rowLayout->addWidget(qr);
        QObject::connect(copy, &QPushButton::clicked, this, [copy, text = address]() {
            QGuiApplication::clipboard()->setText(text);
            copy->setText("Copied");
            QTimer::singleShot(1500, copy, [copy]() {copy->setText("");});
        });
        QObject::connect(qr, &QPushButton::clicked, this, [this, i]() {this->showQr_(i);});
        layout->addWidget(row);
    }
}

void xmouse::ui::gui::MainWindow::refreshMembers_(void)
{
    const QList<core::Member> members = this->_hub.members();

    if (!this->_members) return;
    this->_members->setRowCount(static_cast<int>(members.size()));
    for (int row = 0; row < members.size(); ++row) {
        const core::Member& m = members[row];
        QTableWidgetItem* name = new QTableWidgetItem(QIcon(color_dot(m.color)), m.name + (m.self ? "  (this device)" : ""));
        QWidget* rights = new QWidget();
        QHBoxLayout* rightsLayout = new QHBoxLayout(rights);
        const core::Rights r = this->_hub.config().rightsOf(m.id);

        this->_members->setItem(row, 0, name);
        this->_members->setItem(row, 1, new QTableWidgetItem(m.os + "  " + m.version));
        this->_members->setItem(row, 2, new QTableWidgetItem(m.self ? "-" : (!m.online ? "offline" : (!m.via.isEmpty() ? m.kind + " of " + this->_hub.layout().device(m.via).name : (m.relayed ? "relayed" : (m.udp ? "online, udp" : "online"))))));
        this->_members->setItem(row, 3, new QTableWidgetItem(m.self || m.rtt < 0 ? "-" : QString::number(m.rtt) + " ms"));
        this->_members->setItem(row, 4, new QTableWidgetItem(m.self ? "" : this->_hub.mesh().addressesOf(m.id).join(", ")));
        rightsLayout->setContentsMargins(4, 0, 4, 0);
        rightsLayout->setSpacing(8);
        if (!m.self && m.via.isEmpty()) { // a phone / pad drives its own device: no rights to give it here
            const std::array<std::pair<QString, int>, 6> boxes = {std::pair<QString, int>{"Mouse", 0}, {"Keys", 1}, {"Clipboard", 2}, {"Files", 3}, {"Links", 4}, {"Windows", 5}};
            for (const auto& [label, index]: boxes) {
                QCheckBox* box = new QCheckBox(label);
                const bool values[] = {r.mouse, r.keyboard, r.clipboard, r.files, r.links, r.windows};
                box->setChecked(values[index]);
                rightsLayout->addWidget(box);
                QObject::connect(box, &QCheckBox::toggled, this, [this, id = m.id, index](const bool on) {
                    core::Rights rr = this->_hub.config().rightsOf(id);
                    if (index == 0) rr.mouse = on;
                    else if (index == 1) rr.keyboard = on;
                    else if (index == 2) rr.clipboard = on;
                    else if (index == 3) rr.files = on;
                    else if (index == 4) rr.links = on;
                    else rr.windows = on;
                    this->_hub.setRights(id, rr);
                });
            }
        }
        this->_members->setCellWidget(row, 5, rights);
        if (!m.self) {
            QPushButton* remove = make_button("Remove", "ghost");
            const bool padOfThis = m.via == this->_hub.group().self();
            if (!m.via.isEmpty() && !padOfThis) remove->setEnabled(false); // the pad of another device: removed there
            QObject::connect(remove, &QPushButton::clicked, this, [this, id = m.id, name = m.name, padOfThis]() {
                const QString text = padOfThis ? name + " can no longer drive this device (it pairs again with a new code)." : name + " leaves the network: the key of the network changes, it needs a new code to come back.";
                if (QMessageBox::question(this, "Remove " + name, text) == QMessageBox::Yes) this->_hub.removeMember(id);
            });
            this->_members->setCellWidget(row, 6, remove);
        } else this->_members->setCellWidget(row, 6, nullptr);
        set_tone(this->_status, "muted");
    }
    this->refreshWhere_();
    this->refreshBackends_();
    this->refreshFollow_();
}

void xmouse::ui::gui::MainWindow::refreshPads_(void)
{
    const QList<core::Pad> pads = this->_hub.pads();

    if (!this->_pads) return;
    this->_pads->setRowCount(static_cast<int>(pads.size()));
    for (int row = 0; row < pads.size(); ++row) {
        const core::Pad& pad = pads[row];
        QPushButton* remove = make_button("Forget", "ghost");
        QString now = pad.control || pad.display ? "connected" : "offline";

        if (pad.display && pad.screenOn) now += ", screen " + QString::number(pad.screen.width()) + " x " + QString::number(pad.screen.height()) + " in the layout";
        this->_pads->setItem(row, 0, new QTableWidgetItem(pad.name));
        this->_pads->setItem(row, 1, new QTableWidgetItem(pad.kind == "phone" ? "phone (app)" : "browser"));
        this->_pads->setItem(row, 2, new QTableWidgetItem(now));
        QObject::connect(remove, &QPushButton::clicked, this, [this, id = pad.id, name = pad.name]() {
            if (QMessageBox::question(this, "Forget " + name, name + " can no longer drive this device (it pairs again with a new code).") == QMessageBox::Yes) this->_hub.removePad(id);
        });
        this->_pads->setCellWidget(row, 3, remove);
    }
}

void xmouse::ui::gui::MainWindow::refreshNearby_(void)
{
    this->_nearby->clear();
    for (const net::Announce& a: this->_hub.nearby()) {
        QListWidgetItem* item = new QListWidgetItem(a.name + "  -  " + a.host + ":" + QString::number(a.port) + (a.network.isEmpty() ? "  (no network)" : "  (network " + a.network + ")"));
        item->setData(Qt::UserRole, a.host + ":" + QString::number(a.port));
        this->_nearby->addItem(item);
    }
}

void xmouse::ui::gui::MainWindow::refreshWhere_(void)
{
    QStringList lines;
    QHash<QString, QString> names;

    if (!this->_where) return;
    for (const core::Member& m: this->_hub.members())
        names.insert(m.id, m.name);
    for (const core::Member& m: this->_hub.members()) {
        const core::Presence p = this->_hub.presence().value(m.id);
        QString where = "on itself";
        if (!p.on.isEmpty() && p.on != m.id) where = "on <b>" + names.value(p.on, p.on).toHtmlEscaped() + "</b>";
        if (m.self && this->_hub.isAway()) where = "on <b>" + names.value(this->_hub.target()).toHtmlEscaped() + "</b>";
        if (!m.online) where = "offline";
        lines.append("<span style='color:" + m.color.name() + "'>&#9679;</span> <b>" + m.name.toHtmlEscaped() + "</b>: cursor and keyboard " + where);
    }
    for (const core::Foreign& f: this->_hub.foreign())
        if (f.state != core::ForeignState::Free) lines.append("<i>" + f.name.toHtmlEscaped() + " is held on this panel</i>");
    this->_where->setText(lines.isEmpty() ? "No member yet" : lines.join("<br>"));
    this->_status->setText(this->_hub.isAway() ? "Your cursor is on " + names.value(this->_hub.target()) + " (Ctrl + Alt + Shift to come back)" : this->_hub.status());
}

void xmouse::ui::gui::MainWindow::joinFromFields_(void)
{
    if (this->_hub.group().joined() && QMessageBox::question(this, "Join another network", "This device leaves its current network to join the other one.") != QMessageBox::Yes) return;
    this->_joinStatus->setText("Joining...");
    set_tone(this->_joinStatus, "muted");
    this->_hub.join(this->_joinAddress->text(), this->_joinCode->text());
}

void xmouse::ui::gui::MainWindow::onJoinApproval_(net::Peer* peer)
{
    QMessageBox* box = new QMessageBox(QMessageBox::Question, "A device wants to join", "", QMessageBox::NoButton, this);
    QPointer<net::Peer> guard = peer;

    box->setText("<b>" + peer->name().toHtmlEscaped() + "</b> (" + peer->os().toHtmlEscaped() + ", " + peer->address().toString() + ") gave the right code and wants to join the network.<br><br>Refused by default in 30 s.");
    box->addButton("Accept", QMessageBox::AcceptRole);
    box->addButton("Refuse", QMessageBox::RejectRole);
    box->setAttribute(Qt::WA_DeleteOnClose);
    QObject::connect(box, &QMessageBox::buttonClicked, this, [box, guard](QAbstractButton* button) {
        if (guard) guard->approve(box->buttonRole(button) == QMessageBox::AcceptRole);
    });
    QObject::connect(peer, &net::Peer::closed, box, &QMessageBox::close);
    QTimer::singleShot(30000, box, &QMessageBox::close);
    box->show();
    box->raise();
    if (this->_tray) this->_tray->showMessage("A device wants to join", peer->name() + " gave the right code", QSystemTrayIcon::Warning, 8000);
}
