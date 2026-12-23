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
##  @file MainWindow.cpp

File Description:
##  Main window: construction, window events, notices
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xmouse/ui/gui/window/MainWindow.hpp"
#include "xmouse/ui/gui/window/Widgets.hpp"
#include "xmouse/ui/gui/theme/Theme.hpp"
#include "xmouse/net/link/Protocol.hpp"
#include "xmouse/security/Crypto.hpp"
#include <qrcodegen/qrcodegen.hpp>
#include <QApplication>
#include <QMessageBox>
#include <QCloseEvent>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QDateTime>
#include <QFrame>

//----------------------------------------------------------------//
/* CLASS */

xmouse::ui::gui::MainWindow::MainWindow(core::Hub& hub, QWidget* parent)
: QMainWindow(parent), _hub{hub}, _overlay{hub}, _shelf{hub}
{
    QWidget* root = new QWidget(this);
    QHBoxLayout* rootLayout = new QHBoxLayout(root);
    QWidget* sidebar = new QWidget(root);
    QVBoxLayout* sideLayout = new QVBoxLayout(sidebar);
    QHBoxLayout* brand = new QHBoxLayout();
    QLabel* logo = new QLabel(sidebar);
    QWidget* main = new QWidget(root);
    QVBoxLayout* mainLayout = new QVBoxLayout(main);
    QFrame* rule = new QFrame(sidebar);
    QPushButton* comeBack = make_button("Bring my cursor back", "ghost", "control");

    this->setWindowTitle("xmouse - network of screens");
    this->setWindowIcon(QIcon(Theme::logo(64)));
    this->resize(1120, 760);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // Sidebar: brand, pages, theme, private mode
    sidebar->setObjectName("sidebar");
    sidebar->setAttribute(Qt::WA_StyledBackground, true);
    sidebar->setFixedWidth(220);
    sideLayout->setContentsMargins(14, 18, 14, 16);
    sideLayout->setSpacing(6);
    logo->setPixmap(Theme::logo(30));
    brand->addWidget(logo);
    brand->addWidget(make_label("xmouse", "brand"));
    brand->addStretch();
    brand->addWidget(make_label(QString("v") + XMOUSE_VERSION, "version"));
    sideLayout->addLayout(brand);
    sideLayout->addSpacing(16);
    this->_nav = new QListWidget(sidebar);
    this->_nav->setObjectName("nav");
    this->_nav->setFrameShape(QFrame::NoFrame);
    this->_nav->setIconSize(QSize(18, 18));
    for (const std::pair<QString, QString>& entry: {std::pair<QString, QString>{"Network", "devices"}, {"Layout", "screen"}, {"Activity", "logs"}, {"Settings", "settings"}})
        this->_nav->addItem(new QListWidgetItem(Theme::icon(entry.second), entry.first));
    sideLayout->addWidget(this->_nav, 1);
    sideLayout->addWidget(make_label("Theme", "subtitle"));
    sideLayout->addWidget(Theme::switcher([this](const QString& theme) {this->_hub.config().settings().theme = theme; this->_hub.config().save();}, sidebar));
    sideLayout->addSpacing(12);
    rule->setObjectName("rule");
    sideLayout->addWidget(rule);
    sideLayout->addSpacing(8);
    this->_private = new QCheckBox("Private mode", sidebar);
    this->_private->setToolTip("Every foreign cursor is refused: they stay at the edge of this device");
    this->_private->setChecked(hub.config().settings().privateMode);
    sideLayout->addWidget(this->_private);
    sideLayout->addWidget(comeBack);
    this->_status = make_label("", "muted");
    this->_status->setWordWrap(true);
    sideLayout->addWidget(this->_status);

    // Network switch at the bottom (always in reach, like the sharing switch of xdesk): red = leave, green = create / join
    this->_leave = make_button("", "", "power");
    this->_leave->setObjectName("share");
    sideLayout->addSpacing(6);
    sideLayout->addWidget(this->_leave);
    QObject::connect(this->_leave, &QPushButton::clicked, this, [this]() {
        if (!this->_hub.group().joined()) {this->showPage(0); this->_createName->setFocus(); return;}
        if (QMessageBox::question(this, "Leave the network",
            "This device leaves the network <b>" + this->_hub.state().value("net/name").toString(this->_hub.group().name()).toHtmlEscaped() + "</b>.<br><br>"
            "The other members stay linked together: there is no server, the network lives as long as one of its members runs. "
            "To come back, this device needs a new code of a member.") == QMessageBox::Yes) this->_hub.leave();
    });
    QObject::connect(this->_private, &QCheckBox::toggled, this, [this](const bool on) {this->_hub.setPrivateMode(on);});
    QObject::connect(comeBack, &QPushButton::clicked, &hub, &core::Hub::comeBack);

    // Banners: access asked by a foreign cursor, notices
    mainLayout->setContentsMargins(26, 22, 26, 22);
    mainLayout->setSpacing(14);
    this->_accessBanner = new QWidget(main);
    this->_accessBanner->setObjectName("focusBanner");
    this->_accessBanner->setAttribute(Qt::WA_StyledBackground, true);
    QHBoxLayout* accessLayout = new QHBoxLayout(this->_accessBanner);
    accessLayout->setContentsMargins(14, 10, 10, 10);
    this->_accessText = new QLabel(this->_accessBanner);
    this->_accessText->setWordWrap(true);
    this->_accessAccept = make_button("Accept", "primary");
    this->_accessRefuse = make_button("Refuse", "danger");
    this->_accessRevoke = make_button("Revoke", "danger");
    accessLayout->addWidget(this->_accessText, 1);
    accessLayout->addWidget(this->_accessAccept);
    accessLayout->addWidget(this->_accessRefuse);
    accessLayout->addWidget(this->_accessRevoke);
    this->_accessBanner->hide();
    QObject::connect(this->_accessAccept, &QPushButton::clicked, this, [this]() {this->_hub.grantAccess(this->_accessId);});
    QObject::connect(this->_accessRefuse, &QPushButton::clicked, this, [this]() {this->_hub.refuseAccess(this->_accessId);});
    QObject::connect(this->_accessRevoke, &QPushButton::clicked, this, [this]() {
        this->_hub.revokeAccess(this->_accessId);
        this->_accessBanner->hide();
    });
    mainLayout->addWidget(this->_accessBanner);
    this->_noticeBanner = new QWidget(main);
    this->_noticeBanner->setObjectName("banner");
    this->_noticeBanner->setAttribute(Qt::WA_StyledBackground, true);
    QHBoxLayout* noticeLayout = new QHBoxLayout(this->_noticeBanner);
    noticeLayout->setContentsMargins(14, 10, 10, 10);
    this->_noticeText = new QLabel(this->_noticeBanner);
    this->_noticeText->setWordWrap(true);
    QPushButton* dismiss = make_button("Dismiss", "ghost");
    dismiss->setStyleSheet("color: white;");
    noticeLayout->addWidget(this->_noticeText, 1);
    noticeLayout->addWidget(dismiss);
    this->_noticeBanner->hide();
    QObject::connect(dismiss, &QPushButton::clicked, this->_noticeBanner, &QWidget::hide);
    mainLayout->addWidget(this->_noticeBanner);

    // Pages
    this->_pages = new QStackedWidget(main);
    this->_pages->addWidget(scrolled(this->buildNetwork_()));
    this->_pages->addWidget(this->buildLayout_());
    this->_pages->addWidget(this->buildActivity_());
    this->_pages->addWidget(scrolled(this->buildSettings_()));
    mainLayout->addWidget(this->_pages, 1);
    QObject::connect(this->_nav, &QListWidget::currentRowChanged, this->_pages, &QStackedWidget::setCurrentIndex);
    this->_nav->setCurrentRow(0);
    rootLayout->addWidget(sidebar);
    rootLayout->addWidget(main, 1);
    this->setCentralWidget(root);

    // Hub
    QObject::connect(&hub, &core::Hub::membersChanged, this, &MainWindow::refreshMembers_);
    QObject::connect(&hub, &core::Hub::networkChanged, this, &MainWindow::refreshNetwork_);
    QObject::connect(&hub, &core::Hub::presenceChanged, this, &MainWindow::refreshWhere_);
    QObject::connect(&hub, &core::Hub::awayChanged, this, &MainWindow::refreshWhere_);
    QObject::connect(&hub, &core::Hub::statusChanged, this, [this](const QString&) {this->refreshBackends_();});
    QObject::connect(&hub, &core::Hub::joinApproval, this, &MainWindow::onJoinApproval_);
    QObject::connect(&hub, &core::Hub::notice, this, [this](const QString& text) {
        this->showNotice_(text);
        if (this->_tray && !this->isActiveWindow()) this->_tray->showMessage("xmouse", text, QSystemTrayIcon::Information, 5000);
    });
    QObject::connect(&hub, &core::Hub::joinResult, this, [this](const bool ok, const QString& message) {
        this->_joinStatus->setText(message);
        set_tone(this->_joinStatus, ok ? "success" : "danger");
        if (ok) {this->_joinCode->clear(); this->refreshNetwork_();}
    });
    QObject::connect(&hub, &core::Hub::accessRequested, this, [this](const QString& id, const QString& name, const int) {
        this->_accessId = id;
        this->_accessBanner->setProperty("name", name);
        this->_accessAccept->show();
        this->_accessRefuse->show();
        this->_accessRevoke->hide();
        this->_accessBanner->show();
        this->raise();
        if (this->_tray) this->_tray->showMessage("Access to the panel asked", name + " asks to use the xmouse panel of this device", QSystemTrayIcon::Warning, 8000);
    });
    QObject::connect(&hub, &core::Hub::accessEnded, this, [this](const QString& id, const bool granted) {
        if (id != this->_accessId) return;
        if (!granted) {this->_accessBanner->hide(); return;}

        // Granted: the banner stays, the access is taken back only with Revoke (the clicks here never end it)
        this->_accessText->setText("<b>" + this->_accessBanner->property("name").toString().toHtmlEscaped() + "</b> can use this xmouse panel with its cursor, until you revoke it.");
        this->_accessAccept->hide();
        this->_accessRefuse->hide();
        this->_accessRevoke->show();
        this->_accessBanner->show();
    });
    QObject::connect(&hub, &core::Hub::padsChanged, this, &MainWindow::refreshPads_);
    QObject::connect(&hub, &core::Hub::padApproval, this, &MainWindow::onPadApproval_);
    QObject::connect(&hub, &core::Hub::linkReceived, this, &MainWindow::onLink_);
    QObject::connect(&hub, &core::Hub::layoutChanged, this, &MainWindow::refreshProfiles_);
    QObject::connect(&hub, &core::Hub::followChanged, this, &MainWindow::refreshFollow_);
    QObject::connect(&hub, &core::Hub::transfersChanged, this, &MainWindow::refreshTransfers_);
    QObject::connect(&hub, &core::Hub::filesReceived, this, [this](const QString& from, const QStringList& paths, const QString& folder) {
        if (this->_tray) this->_tray->showMessage("Files from " + from, QString::number(paths.size()) + " file(s) in " + folder, QSystemTrayIcon::Information, 6000);
        this->refreshTransfers_();
    });

    // Windows of the other devices shown here (one viewer per stream)
    QObject::connect(&hub, &core::Hub::streamStarted, this, [this](const QString& id, const QString& from, const QString& title, const QString& document) {
        WindowViewer* viewer = new WindowViewer(this->_hub, id, from, title, document);
        this->_viewers.insert(id, viewer);
        viewer->show();
        viewer->raise();
    });
    QObject::connect(&hub, &core::Hub::streamFrame, this, [this](const QString& id, const QImage& frame, const QSize& size) {
        if (this->_viewers.value(id)) this->_viewers.value(id)->setFrame(frame, size);
    });
    QObject::connect(&hub, &core::Hub::streamEnded, this, [this](const QString& id) {
        QPointer<WindowViewer> viewer = this->_viewers.take(id);
        if (viewer) viewer->ended();
    });
    QObject::connect(&hub.log(), &core::AuditLog::entry, this, [this](const QJsonObject& e) {
        const QString line = QDateTime::fromMSecsSinceEpoch(e.value("ts").toVariant().toLongLong()).toString("HH:mm:ss") + "  " + e.value("cat").toString().leftJustified(8) + "  " + e.value("msg").toString();
        this->_log->addItem(line);
        if (this->_log->count() > 2000) delete this->_log->takeItem(0);
        this->_log->scrollToBottom();
    });

    // 1 s: code countdown, access countdown, latencies
    this->_tick.setInterval(1000);
    QObject::connect(&this->_tick, &QTimer::timeout, this, [this]() {
        this->refreshCode_();
        this->refreshStatus_();
        this->refreshEndpoints_();
        if (this->_accessBanner->isVisible() && this->_accessAccept->isVisible()) { // asking: its countdown
            const core::Foreign f = this->_hub.foreign().value(this->_accessId);
            const qint64 left = this->_hub.config().settings().focusRequestDelay - (QDateTime::currentMSecsSinceEpoch() - f.askedAt) / 1000;
            this->_accessText->setText("<b>" + f.name.toHtmlEscaped() + "</b> asks to use this xmouse panel with its cursor: granted in <b>" + QString::number(std::max<qint64>(0, left)) + " s</b> unless you refuse, or at once if you accept.");
        }
    });
    this->_tick.start();
    qApp->installEventFilter(this);
    this->buildTray_();
    this->refreshNetwork_();
    this->refreshBackends_();
    this->refreshPads_();
    this->refreshProfiles_();
    this->refreshFollow_();
    this->refreshTransfers_();
    for (const QJsonObject& e: hub.log().recent(300))
        emit hub.log().entry(e);
}

xmouse::ui::gui::MainWindow::~MainWindow()
{
    qApp->removeEventFilter(this);
}

void xmouse::ui::gui::MainWindow::showNotice_(const QString& text, const QString& tone)
{
    (void)tone;
    this->_noticeText->setText(text);
    this->_noticeBanner->show();
    QTimer::singleShot(10000, this->_noticeBanner, &QWidget::hide);
}

//----------------------------------------------------------------//
/* EVENTS */
void xmouse::ui::gui::MainWindow::reportPanel_(void)
{
    QList<QRect> rects;

    // Every window of xmouse that a cursor could click (not the click-through overlays)
    for (QWidget* top: QApplication::topLevelWidgets()) {
        if (!top->isVisible() || top->testAttribute(Qt::WA_TransparentForMouseEvents)) continue;
        if (top->windowFlags() & Qt::WindowTransparentForInput) continue;
        if (top->property("xmouse_not_panel").toBool()) continue; // streamed windows, drop shelf: used like any app
        rects.append(top->frameGeometry());
    }
    this->_hub.setPanelRects(rects);
    this->_hub.setPanelFocused(QApplication::activeWindow() != nullptr);
}

void xmouse::ui::gui::MainWindow::closeEvent(QCloseEvent* event)
{
    if (!this->_quitting && this->_tray && QSystemTrayIcon::isSystemTrayAvailable()) {
        event->ignore();
        this->hide();
        this->_tray->showMessage("xmouse keeps running", "The screens stay linked. Quit from the tray menu.", QSystemTrayIcon::Information, 4000);
        return;
    }
    event->accept();
    QApplication::quit();
}

void xmouse::ui::gui::MainWindow::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::ActivationChange) this->reportPanel_();
}

void xmouse::ui::gui::MainWindow::moveEvent(QMoveEvent* event)
{
    QMainWindow::moveEvent(event);
    this->reportPanel_();
}

void xmouse::ui::gui::MainWindow::resizeEvent(QResizeEvent* event)
{
    QMainWindow::resizeEvent(event);
    this->reportPanel_();
}

void xmouse::ui::gui::MainWindow::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);
    this->reportPanel_();
}

void xmouse::ui::gui::MainWindow::hideEvent(QHideEvent* event)
{
    QMainWindow::hideEvent(event);
    QTimer::singleShot(0, this, &MainWindow::reportPanel_);
}

bool xmouse::ui::gui::MainWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::WindowActivate || event->type() == QEvent::WindowDeactivate) QTimer::singleShot(0, this, &MainWindow::reportPanel_);
    return QMainWindow::eventFilter(watched, event);
}
