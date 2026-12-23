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
##  @file Widgets.hpp

File Description:
##  Widgets shared by the pages of the main window
\**************************************************************/

#ifndef WIDGETS_H
    #define WIDGETS_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>                  // _cold, _nodiscard
    #include <QPushButton>                      // QPushButton
    #include <QVBoxLayout>                      // QVBoxLayout
    #include <QVariant>                         // QVariant
    #include <QPixmap>                          // QPixmap
    #include <QString>                          // QString
    #include <QWidget>                          // QWidget
    #include <QColor>                           // QColor
    #include <QFrame>                           // QFrame
    #include <QLabel>                           // QLabel

namespace xmouse::ui::gui { // namespace start

//----------------------------------------------------------------//
/* PROTOTYPE */

_cold QFrame* make_card(QWidget* parent = nullptr);
_cold QLabel* make_label(const QString& text, const QString& object = "", QWidget* parent = nullptr);
_cold QPushButton* make_button(const QString& text, const QString& kind = "", const QString& icon = "");
// Style property: the style sheet is applied again only when the value changes
_cold void set_prop(QWidget* widget, const char* name, const QVariant& value);
_cold void set_tone(QLabel* label, const QString& tone);
// Card with a title in small capitals, the caller fills the body layout
_cold QFrame* make_panel(const QString& title, QVBoxLayout*& body);
_cold QWidget* make_page_head(const QString& title, const QString& text);
_cold QWidget* scrolled(QWidget* page);
_cold QPixmap color_dot(const QColor& color);

} // namespace end
#endif /* WIDGETS_H */
