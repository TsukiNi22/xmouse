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
##  @file widgets.cpp

File Description:
##  Widgets shared by the pages of the main window
\**************************************************************/

#include "xmouse/ui/gui/window/Widgets.hpp"
#include "xmouse/ui/gui/theme/Theme.hpp"
#include <qrcodegen/qrcodegen.hpp>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QPainter>
#include <QFrame>

namespace xmouse::ui::gui { // namespace start

QFrame* make_card(QWidget* parent)
{
    QFrame* card = new QFrame(parent);

    card->setObjectName("card");
    return card;
}

QLabel* make_label(const QString& text, const QString& object, QWidget* parent)
{
    QLabel* label = new QLabel(object == "subtitle" ? text.toUpper() : text, parent);

    if (!object.isEmpty()) label->setObjectName(object);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    if (object == "muted") label->setWordWrap(true); // never wider than the page
    return label;
}

QPushButton* make_button(const QString& text, const QString& kind, const QString& icon)
{
    QPushButton* button = new QPushButton(text);

    if (!kind.isEmpty()) button->setProperty("kind", kind);
    if (!icon.isEmpty()) button->setIcon(xmouse::ui::gui::Theme::icon(icon, kind == "primary" ? xmouse::ui::gui::Theme::palette().accentText : QColor()));
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

// Style property: the style sheet is applied again only when the value changes
void set_prop(QWidget* widget, const char* name, const QVariant& value)
{
    if (widget->property(name) == value) return;
    widget->setProperty(name, value);
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
}

void set_tone(QLabel* label, const QString& tone)
{
    if (label->property("tone").toString() == tone) return;
    label->setProperty("tone", tone);
    label->style()->unpolish(label);
    label->style()->polish(label);
}

// Card with a title in small capitals, the caller fills the body layout
QFrame* make_panel(const QString& title, QVBoxLayout*& body)
{
    QFrame* card = make_card();

    body = new QVBoxLayout(card);
    body->setContentsMargins(18, 14, 18, 16);
    body->setSpacing(10);
    body->addWidget(make_label(title, "subtitle"));
    return card;
}

QWidget* make_page_head(const QString& title, const QString& text)
{
    QWidget* head = new QWidget();
    QVBoxLayout* layout = new QVBoxLayout(head);
    QLabel* sub = make_label(text, "muted");

    layout->setContentsMargins(0, 0, 0, 4);
    layout->setSpacing(2);
    layout->addWidget(make_label(title, "title"));
    sub->setWordWrap(true);
    layout->addWidget(sub);
    return head;
}

QWidget* scrolled(QWidget* page)
{
    QScrollArea* area = new QScrollArea();

    area->setWidget(page);
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    return area;
}

QPixmap color_dot(const QColor& color)
{
    QPixmap pix(12, 12);

    pix.fill(Qt::transparent); // before the painter: a pixmap being painted on cannot be filled
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawEllipse(1, 1, 10, 10);
    return pix;
}

} // namespace end
