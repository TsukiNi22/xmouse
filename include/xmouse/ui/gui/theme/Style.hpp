/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 05/11/2026 by @author Tsukini

File Name:
##  @file Style.hpp

File Description:
##  Style sheet of the window and the painting of the table rows
\**************************************************************/

#ifndef STYLE_H
    #define STYLE_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp> // _cold, _nodiscard
    #include "Theme.hpp"       // xmouse::ui::gui::Palette
    #include <QString>         // QString

namespace xmouse::ui::gui { // namespace start

//----------------------------------------------------------------//
/* PROTOTYPE */

_cold _nodiscard QString style_sheet(const Palette& p); // the style sheet of the whole window in these colors

} // namespace end
#endif /* STYLE_H */
