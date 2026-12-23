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
##  @file settings.cpp

File Description:
##  Settings page and the backends in use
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
#include <QFormLayout>
#include <QVBoxLayout>
#include <functional>
#include <QFrame>

QWidget* xmouse::ui::gui::MainWindow::buildSettings_(void)
{
    QWidget* page = new QWidget();
    QVBoxLayout* layout = new QVBoxLayout(page);
    QVBoxLayout* body = nullptr;
    QFrame* card = nullptr;
    core::Settings& s = this->_hub.config().settings();
    QFormLayout* form = nullptr;
    const std::function<void(void)> save = [this]() {this->_hub.config().save();};
    const std::function<QCheckBox*(const QString&, bool&, const QString&)> check = [save](const QString& text, bool& value, const QString& tip) {
        QCheckBox* box = new QCheckBox(text);
        box->setChecked(value);
        box->setToolTip(tip);
        QObject::connect(box, &QCheckBox::toggled, box, [&value, save](const bool on) {value = on; save();});
        return box;
    };

    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(14);
    layout->addWidget(make_page_head("Settings", "Settings of this device (the network wide ones are on the Layout page)."));

    card = make_panel("This device", body);
    form = new QFormLayout();
    this->_deviceName = new QLineEdit(s.name);
    this->_deviceName->setPlaceholderText(this->_hub.config().deviceName());
    form->addRow("Name", this->_deviceName);
    QSpinBox* port = new QSpinBox();
    port->setRange(1, 65535);
    port->setValue(s.port);
    form->addRow("Port (restart)", port);
    QLineEdit* publicHost = new QLineEdit(s.publicHost);
    publicHost->setPlaceholderText("public address (port forwarded by hand)");
    form->addRow("Public address", publicHost);
    body->addLayout(form);
    QObject::connect(this->_deviceName, &QLineEdit::editingFinished, this, [this]() {this->_hub.renameDevice(this->_deviceName->text());});
    QObject::connect(port, &QSpinBox::valueChanged, this, [this, save](const int v) {this->_hub.config().settings().port = static_cast<std::uint16_t>(v); save();});
    QObject::connect(publicHost, &QLineEdit::editingFinished, this, [this, publicHost, save]() {this->_hub.config().settings().publicHost = publicHost->text().trimmed(); save();});
    layout->addWidget(card);

    card = make_panel("Access", body);
    body->addWidget(check("A new device must also be accepted here (after its code)", s.joinApproval, ""));
    body->addWidget(check("A foreign cursor may ask the access to this panel", s.focusRequest, "Like xdesk: its clicks on the panel are held, a second click asks, granted after the delay unless refused"));
    form = new QFormLayout();
    QSpinBox* delay = new QSpinBox();
    delay->setRange(5, 3600);
    delay->setSuffix(" s");
    delay->setValue(s.focusRequestDelay);
    form->addRow("Delay before the access is granted", delay);
    body->addLayout(form);
    QObject::connect(delay, &QSpinBox::valueChanged, this, [this, save](const int v) {this->_hub.config().settings().focusRequestDelay = v; save();});
    layout->addWidget(card);

    card = make_panel("Input and clipboard", body);
    body->addWidget(check("Copies of this device go to the members (text and images)", s.clipboard, ""));
    form = new QFormLayout();
    {
        QComboBox* mode = new QComboBox();
        mode->addItem("Move the real pointer (like a second mouse)", "pointer");
        mode->addItem("Phantom cursors drawn over the apps (Canva-like)", "phantom");
        mode->setCurrentIndex(std::max(0, mode->findData(s.foreignMode)));
        mode->setToolTip("Pointer: the cursor of a member moves the pointer of this device. Phantom: it is drawn with its name over the apps, your pointer stays yours (it only jumps for one of its clicks, then comes back)");
        form->addRow("The cursors of the others here", mode);
        QObject::connect(mode, &QComboBox::currentIndexChanged, this, [this, mode, save](const int) {this->_hub.config().settings().foreignMode = mode->currentData().toString(); save(); this->_overlay.refresh();});
    }
    body->addLayout(form);
    body->addWidget(check("Phantom mode: the real pointer goes back after a foreign click (X11, Windows, GNOME extension)", s.restorePointer, ""));
    body->addWidget(make_label("Ctrl + Alt + Shift brings the cursor of this device back at once.", "muted"));
    layout->addWidget(card);

    card = make_panel("Network", body);
    body->addWidget(check("Moves and presence by encrypted udp when it passes (tcp otherwise)", s.udp, "AES-256-GCM with a key of the network; the late packets are dropped and the cursor is drawn ahead while one is missing (restart)"));
    body->addWidget(check("Carry the messages of two members that cannot reach each other (relay)", s.relay, "The members not linked directly reach each other through this device (still end to end in the network)"));
    layout->addWidget(card);

    card = make_panel("Files and links", body);
    form = new QFormLayout();
    {
        QSpinBox* clipLimit = new QSpinBox();
        QSpinBox* filesLimit = new QSpinBox();
        QLineEdit* folder = new QLineEdit(s.downloadDir);
        QComboBox* links = new QComboBox();
        clipLimit->setRange(0, 4096);
        clipLimit->setSuffix(" MiB");
        clipLimit->setValue(s.clipboardFilesLimit);
        filesLimit->setRange(1, 1024 * 1024);
        filesLimit->setSuffix(" MiB");
        filesLimit->setValue(s.filesLimit);
        folder->setPlaceholderText(this->_hub.downloadDir());
        links->addItem("Ask what to do", "ask");
        links->addItem("Open them at once", "open");
        links->addItem("Refuse them", "never");
        links->setCurrentIndex(std::max(0, links->findData(s.links)));
        form->addRow("Copied files fetched at once up to", clipLimit);
        form->addRow("Biggest transfer accepted", filesLimit);
        form->addRow("Received files go to", folder);
        form->addRow("Links sent by the members", links);
        QObject::connect(clipLimit, &QSpinBox::valueChanged, this, [this, save](const int v) {this->_hub.config().settings().clipboardFilesLimit = v; save();});
        QObject::connect(filesLimit, &QSpinBox::valueChanged, this, [this, save](const int v) {this->_hub.config().settings().filesLimit = v; save();});
        QObject::connect(folder, &QLineEdit::editingFinished, this, [this, folder, save]() {this->_hub.config().settings().downloadDir = folder->text().trimmed(); save();});
        QObject::connect(links, &QComboBox::currentIndexChanged, this, [this, links, save](const int) {this->_hub.config().settings().links = links->currentData().toString(); save();});
    }
    body->addLayout(form);
    layout->addWidget(card);

    card = make_panel("Phones, pads and windows", body);
    body->addWidget(check("A phone or a browser may pair with the code and drive this device", s.pads, "The page /pad of this device and the Android app; each new one is accepted here"));
    form = new QFormLayout();
    {
        QSpinBox* fps = new QSpinBox();
        fps->setRange(1, 30);
        fps->setSuffix(" frames / s");
        fps->setValue(s.windowFps);
        form->addRow("A window streamed from here", fps);
        QObject::connect(fps, &QSpinBox::valueChanged, this, [this, save](const int v) {this->_hub.config().settings().windowFps = v; save();});
    }
    body->addLayout(form);
    layout->addWidget(card);

    card = make_panel("Backends", body);
    this->_backends = make_label("", "mono");
    this->_backends->setWordWrap(true);
    body->addWidget(this->_backends);
    layout->addWidget(card);
    layout->addStretch();
    return page;
}

void xmouse::ui::gui::MainWindow::refreshBackends_(void)
{
    QStringList lines;

    if (!this->_backends) return;
    lines.append("edges      " + this->_hub.captureName() + (this->_hub.captureError().isEmpty() ? "" : "  (" + this->_hub.captureError() + ")"));
    lines.append("injection  " + this->_hub.injectorName() + (this->_hub.injectorError().isEmpty() ? "" : "  (" + this->_hub.injectorError() + ")"));
    lines.append("display    " + QGuiApplication::platformName() + " (" + qEnvironmentVariable("XDG_SESSION_TYPE", "native") + " session)");
    lines.append("security   " + security::tls_summary());
    lines.append("identity   " + security::fingerprint_short(this->_hub.fingerprint()));
    lines.append("port       " + QString::number(this->_hub.mesh().port()));
    this->_backends->setText(lines.join("\n"));
    if (!this->_hub.isAway()) this->_status->setText(this->_hub.status());
}
