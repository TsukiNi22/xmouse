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
##  @file IInputInjector.hpp

File Description:
##  Interface of the input injection backends (Linux uinput / XTest, Windows SendInput, macOS CGEvent)
\**************************************************************/

#ifndef IINPUTINJECTOR_H
    #define IINPUTINJECTOR_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>              // _hot, _cold, _nodiscard
    #include "../../net/link/Protocol.hpp"  // xmouse::net::MouseButton
    #include "Keymap.hpp"                   // xmouse::platform::LockKeys
    #include <QString>                      // QString
    #include <memory>                       // std::unique_ptr
    #include <QSize>                        // QSize

namespace xmouse::platform { // namespace start
//----------------------------------------------------------------//
/* CLASS */

/*
 * Coordinates are absolute pixels of the captured screen (IScreenCapture::size)
 * Key codes are the KeyboardEvent.code names ("KeyA", "Digit1", "ShiftLeft", "ArrowUp", "F5"...)
 * releaseAll() is called when a session stops controlling (no stuck modifier)
*/
class IInputInjector {
    public:
        // ---------- Pre-Function -------- //
        _cold virtual bool start(const QSize& screen) = 0; // false = backend unavailable (error() says why)
        _hot virtual void mouseMove(const int x, const int y) = 0;
        _hot virtual void mouseButton(const net::MouseButton button, const bool down) = 0;
        _hot virtual void mouseWheel(const int dx, const int dy) = 0; // 1/120 of a notch
        _hot virtual void key(const QString& code, const bool down) = 0;
        _hot virtual void text(const QString& text) = 0; // unicode text (best effort on Linux uinput: ascii)
        _cold virtual void releaseAll(void) = 0;
        _cold _nodiscard virtual QString name(void) const = 0; // "uinput", "xtest", "sendinput"...
        _cold _nodiscard virtual QString error(void) const = 0;

        // ------------ Function ---------- //
        /* layout */
        _hot _nodiscard virtual inline QString characterOf(const QString& code, const bool shift, const bool altgr) const {(void)code; (void)shift; (void)altgr; return "";}; // the character this key types on the layout of the session ("" = unknown)
        _hot _nodiscard virtual inline QString codeOf(const QString& character) const                                     {(void)character; return "";}; // the key typing this character on the layout of the session ("" = unknown)

        /* locks */
        _cold _nodiscard virtual inline LockKeys lockKeys(void) const {return LockKeys{};}; // Caps Lock and Num Lock of this device now (unknown: off, on)

        // ----------- Destructor --------- //
        virtual ~IInputInjector() = default;
};

//----------------------------------------------------------------//
/* PROTOTYPE */

_cold _nodiscard std::unique_ptr<IInputInjector> create_input_injector(const QSize& screen, QString& error); // best backend (started), nullptr when none works (error = why)

} // namespace end
#endif /* IINPUTINJECTOR_H */
