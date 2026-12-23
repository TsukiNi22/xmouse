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
##  @file pairing.cpp

File Description:
##  QR codes to pair a device or a phone, phones and pads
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
#include <QMessageBox>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QClipboard>
#include <functional>
#include <QPainter>
#include <QDialog>
#include <QUrl>

static QPixmap qr_pixmap(const QString& text, const int size)
{
    const qrcodegen::QrCode qr = qrcodegen::QrCode::encodeText(text.toUtf8().constData(), qrcodegen::QrCode::Ecc::MEDIUM);
    const int modules = qr.getSize() + 8;
    const int scale = std::max(1, size / modules);
    QImage image(modules * scale, modules * scale, QImage::Format_RGB32);

    image.fill(Qt::white); // before the painter
    QPainter p(&image);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::black);
    for (int y = 0; y < qr.getSize(); ++y)
        for (int x = 0; x < qr.getSize(); ++x)
            if (qr.getModule(x, y)) p.drawRect((x + 4) * scale, (y + 4) * scale, scale, scale);
    p.end();
    return QPixmap::fromImage(image);
}

// Dialog of a QR code: its title, an optional widget, the picture, the link under it (copied by a button); draw paints it again
static QDialog* qr_dialog(QWidget* parent, const QString& window, const QString& title, const QString& text, QWidget* choice, xmouse::security::PairingCode& code, const std::function<QString(void)>& target, std::function<void(void)>& draw)
{
    QDialog* dialog = new QDialog(parent);
    QVBoxLayout* layout = new QVBoxLayout(dialog);
    QLabel* image = new QLabel(dialog);
    QLabel* link = xmouse::ui::gui::make_label("", "mono");
    QPushButton* copy = xmouse::ui::gui::make_button("Copy the link", "ghost", "copy");
    QPushButton* close = xmouse::ui::gui::make_button("Close", "ghost");
    QHBoxLayout* buttons = new QHBoxLayout();

    dialog->setWindowTitle(window);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setFixedWidth(440);
    layout->setContentsMargins(24, 20, 24, 20);
    layout->setSpacing(10);
    layout->addWidget(xmouse::ui::gui::make_label(title, "title"));
    layout->addWidget(xmouse::ui::gui::make_label(text, "muted"));
    if (choice != nullptr) layout->addWidget(choice);
    image->setObjectName("qr");
    image->setAlignment(Qt::AlignCenter);
    layout->addWidget(image, 0, Qt::AlignHCenter);
    link->setWordWrap(true);
    link->setAlignment(Qt::AlignCenter);
    layout->addWidget(link);
    buttons->addWidget(copy);
    buttons->addStretch();
    buttons->addWidget(close);
    layout->addLayout(buttons);
    draw = [&code, image, link, target]() {
        const QString full = target();
        image->setPixmap(qr_pixmap(full, 300));
        link->setText(full.section('?', 0, 0) + "  ·  code " + code.display()); // the identity is too long to show: in the tooltip and the copy
        link->setToolTip(full);
        link->setProperty("full", full);
    };
    draw();
    QObject::connect(&code, &xmouse::security::PairingCode::changed, dialog, [draw](const QString&) {draw();}); // a used / expired code: a new QR
    QObject::connect(copy, &QPushButton::clicked, dialog, [link, copy]() {
        QGuiApplication::clipboard()->setText(link->property("full").toString());
        copy->setText("Copied");
        QTimer::singleShot(1500, copy, [copy]() {copy->setText("Copy the link");});
    });
    QObject::connect(close, &QPushButton::clicked, dialog, &QDialog::close);
    return dialog;
}

void xmouse::ui::gui::MainWindow::showQr_(const int endpoint)
{
    const QList<net::Endpoint> endpoints = this->_hub.exposure().endpoints();
    QComboBox* address = nullptr;
    QDialog* dialog = nullptr;
    std::function<void(void)> draw;
    int first = -1;

    if (!this->_hub.group().joined()) {
        QMessageBox::information(this, "QR code", "Create a network first: the QR code holds an address of this device and the code of the network.");
        return;
    }
    address = new QComboBox();

    // One entry per address another device can use (the chosen one, else the first that is not this device only)
    for (int i = 0; i < endpoints.size(); ++i) {
        if (endpoints[i].label == "This PC") continue;
        if (i == endpoint || (endpoint < 0 && first < 0)) first = address->count();
        address->addItem(endpoints[i].label + "  ·  " + (QUrl(endpoints[i].url).host().isEmpty() ? endpoints[i].host : QUrl(endpoints[i].url).host()) + ":" + QString::number(endpoints[i].port), i);
    }
    address->setCurrentIndex(std::max(0, first));
    dialog = qr_dialog(this, "QR code - xmouse", "Join this network", "Scan it with the phone app, or paste its link in Connect to a network on the other device: the address, the code and the identity of this device are inside.", address, this->_hub.code(), [this, address, endpoints]() {
        const int index = address->currentData().toInt();
        const QString host = index >= 0 && index < endpoints.size() ? (QUrl(endpoints[index].url).host().isEmpty() ? endpoints[index].host : QUrl(endpoints[index].url).host()) : QString();
        return host.isEmpty() ? this->_hub.joinLink() : this->_hub.joinLink(host, endpoints[index].port);
    }, draw);
    QObject::connect(address, &QComboBox::currentIndexChanged, dialog, [draw](const int) {draw();});
    dialog->show();
}

void xmouse::ui::gui::MainWindow::showPadQr_(void)
{
    std::function<void(void)> draw;

    if (!this->_hub.config().settings().pads) {QMessageBox::information(this, "Phones and pads", "The pads are refused by the settings of this device (Settings > Phones, pads and windows)."); return;}
    qr_dialog(this, "Pair a phone or a browser - xmouse", "Drive this device from a phone", "Scan it with the camera of the phone (or the xmouse app): the page of this device opens as a touchpad and a keyboard. Accept it here once.", nullptr, this->_hub.code(), [this]() {return this->_hub.padLink();}, draw)->show();
}

void xmouse::ui::gui::MainWindow::onPadApproval_(const QString& pending, const QString& name, const QString& kind)
{
    QMessageBox* box = new QMessageBox(QMessageBox::Question, "A pad wants to drive this device", "", QMessageBox::NoButton, this);

    box->setText("The " + kind.toHtmlEscaped() + " <b>" + name.toHtmlEscaped() + "</b> gave the right code and wants to drive the cursor and the keyboard of this device.<br><br>Refused by default in 30 s.");
    box->addButton("Accept", QMessageBox::AcceptRole);
    box->addButton("Refuse", QMessageBox::RejectRole);
    box->setAttribute(Qt::WA_DeleteOnClose);
    QObject::connect(box, &QMessageBox::buttonClicked, this, [this, box, pending](QAbstractButton* button) {
        this->_hub.approvePad(pending, box->buttonRole(button) == QMessageBox::AcceptRole);
    });
    QTimer::singleShot(30000, box, &QMessageBox::close);
    box->show();
    box->raise();
    if (this->_tray) this->_tray->showMessage("A pad wants to drive this device", name + " gave the right code", QSystemTrayIcon::Warning, 8000);
}
