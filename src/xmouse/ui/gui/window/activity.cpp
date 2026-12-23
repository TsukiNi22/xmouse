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
##  @file activity.cpp

File Description:
##  Activity page: transfers, links and files sent
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xmouse/ui/gui/window/MainWindow.hpp"
#include "xmouse/ui/gui/window/Widgets.hpp"
#include "xmouse/ui/gui/theme/Theme.hpp"
#include "xmouse/net/link/Protocol.hpp"
#include "xmouse/security/Crypto.hpp"
#include <qrcodegen/qrcodegen.hpp>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QInputDialog>
#include <QFileDialog>
#include <QMessageBox>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QClipboard>
#include <QFrame>
#include <QUrl>

QWidget* xmouse::ui::gui::MainWindow::buildActivity_(void)
{
    QWidget* page = new QWidget();
    QVBoxLayout* layout = new QVBoxLayout(page);
    QVBoxLayout* body = nullptr;
    QFrame* card = nullptr;

    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(14);
    layout->addWidget(make_page_head("Activity", "Links, joins, cursors entering this device, access requests to the panel, files (also in " + core::Config::logDir() + ")."));
    {
        QHBoxLayout* row = new QHBoxLayout();
        QPushButton* cancel = make_button("Cancel the selected transfer", "ghost");
        QPushButton* folder = make_button("Open the received files", "ghost");

        card = make_panel("Files", body);
        this->_transfers = new QListWidget();
        this->_transfers->setMaximumHeight(140);
        body->addWidget(this->_transfers);
        row->addWidget(cancel);
        row->addWidget(folder);
        row->addStretch();
        body->addLayout(row);
        layout->addWidget(card);
        QObject::connect(cancel, &QPushButton::clicked, this, [this]() {
            if (this->_transfers->currentItem()) this->_hub.cancelTransfer(this->_transfers->currentItem()->data(Qt::UserRole).toString());
        });
        QObject::connect(folder, &QPushButton::clicked, this, [this]() {QDesktopServices::openUrl(QUrl::fromLocalFile(this->_hub.downloadDir()));});
    }
    card = make_panel("Journal", body);
    this->_log = new QListWidget();
    this->_log->setObjectName("mono");
    this->_log->setFont(QFont(Theme::monospaceFamily()));
    body->addWidget(this->_log, 1);
    layout->addWidget(card, 1);
    return page;
}

void xmouse::ui::gui::MainWindow::refreshTransfers_(void)
{
    if (!this->_transfers) return;
    this->_transfers->clear();
    for (const core::Transfer& t: this->_hub.transfers()) {
        const qint64 percent = t.total > 0 ? t.done * 100 / t.total : 100;
        QListWidgetItem* item = new QListWidgetItem(QString(t.incoming ? "From " : "To ") + t.peerName + ":  " + QString::number(t.files.size()) + " file(s), " + QString::number(percent) + "%" + (t.files.size() == 1 ? "  (" + t.files.front().name + ")" : QString()));
        item->setData(Qt::UserRole, t.id);
        this->_transfers->addItem(item);
    }
    if (this->_transfers->count() == 0) this->_transfers->addItem("No file on the way. Drop files on a device of the Layout page, copy files (they follow the clipboard), or drag one to an edge.");
}

void xmouse::ui::gui::MainWindow::onLink_(const QString& id, const QString& name, const QString& url)
{
    QMessageBox* box = new QMessageBox(QMessageBox::Question, "Link from " + name, "", QMessageBox::NoButton, this);
    QPushButton* open = box->addButton("Open", QMessageBox::AcceptRole);
    QPushButton* copy = box->addButton("Copy", QMessageBox::ActionRole);

    (void)id;
    box->addButton("Ignore", QMessageBox::RejectRole);
    box->setText("<b>" + name.toHtmlEscaped() + "</b> sends you a link:<br><br><span style='font-family: monospace'>" + url.toHtmlEscaped() + "</span>");
    box->setAttribute(Qt::WA_DeleteOnClose);
    QObject::connect(box, &QMessageBox::buttonClicked, this, [open, copy, url](QAbstractButton* button) {
        if (button == open) QDesktopServices::openUrl(QUrl(url));
        else if (button == copy) QGuiApplication::clipboard()->setText(url);
    });
    box->show();
    box->raise();
    if (this->_tray) this->_tray->showMessage("Link from " + name, url, QSystemTrayIcon::Information, 6000);
}

void xmouse::ui::gui::MainWindow::sendFilesTo_(void)
{
    QStringList names;
    QStringList ids;
    QString chosen;
    QStringList files;
    bool ok = false;

    for (const core::Member& m: this->_hub.members())
        if (!m.self && m.online) {names.append(m.name); ids.append(m.id);}
    if (names.isEmpty()) {QMessageBox::information(this, "Send files", "No member online."); return;}
    chosen = QInputDialog::getItem(this, "Send files", "To", names, 0, false, &ok);
    if (!ok) return;
    files = QFileDialog::getOpenFileNames(this, "Send files to " + chosen);
    if (!files.isEmpty()) (void)this->_hub.sendFiles(ids[names.indexOf(chosen)], files);
}

void xmouse::ui::gui::MainWindow::sendLinkTo_(void)
{
    QStringList names;
    QStringList ids;
    QString chosen;
    QString url;
    bool ok = false;

    for (const core::Member& m: this->_hub.members())
        if (!m.self && m.online) {names.append(m.name); ids.append(m.id);}
    if (names.isEmpty()) {QMessageBox::information(this, "Send a link", "No member online."); return;}
    chosen = QInputDialog::getItem(this, "Send a link", "To", names, 0, false, &ok);
    if (!ok) return;
    url = QInputDialog::getText(this, "Send a link", "Link opened on " + chosen, QLineEdit::Normal, QGuiApplication::clipboard()->text().startsWith("http") ? QGuiApplication::clipboard()->text() : QString("https://"), &ok);
    if (ok && !url.trimmed().isEmpty()) this->_hub.sendLink(ids[names.indexOf(chosen)], url);
}
