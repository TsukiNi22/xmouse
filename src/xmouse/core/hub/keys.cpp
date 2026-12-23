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
##  @file keys.cpp

File Description:
##  Keys of my cursor on another device: characters, repeat
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xmouse/desktop/input/Keymap.hpp"
#include "xmouse/net/link/Protocol.hpp"
#include "xmouse/core/hub/Hub.hpp"
#include "xmouse/core/Tools.hpp"
#include <functional>

#define KEY_REPEAT_DELAY 500 // ms a key is held on a phone before it repeats (like a desktop)

//----------------------------------------------------------------//
/* TOOLS */

// The character of a key on the US layout (no layout known here): built once from the ascii table of Keymap
_hot static QString us_character(const QString& code, const bool shift)
{
    static QHash<QString, QString> table;

    if (table.isEmpty()) {
        for (char16_t c = 0x20; c < 0x7f; ++c) {
            const std::optional<xmouse::platform::TextKey> key = xmouse::platform::text_key(QChar(c));
            if (key) table.insert(key->code + (key->shift ? "+" : ""), QString(QChar(c)));
        }
    }
    return table.value(code + (shift ? "+" : ""));
}

void xmouse::core::Hub::onKey_(const QString& code, const bool down)
{
    const std::function<bool(const QString&, const QString&)> held = [this](const QString& a, const QString& b) {return this->_keysDown.contains(a) || this->_keysDown.contains(b);};

    if (!this->_away) return;
    if (down) this->_keysDown.insert(code);
    else this->_keysDown.remove(code);

    // Ctrl + Alt + Shift: back on this device at once (the modifiers are released on the other side)
    if (down && held("ControlLeft", "ControlRight") && held("AltLeft", "AltRight") && held("ShiftLeft", "ShiftRight")) {
        this->comeBack();
        return;
    }

    // A phone types characters, not keys: a key of the layout of this device becomes its character (azerty, Shift,
    // AltGr), the special keys and the shortcuts stay keys
    if (this->_slowTarget && down && code == "CapsLock") this->_capsLock = !this->_capsLock;
    if (this->_slowTarget && down && code == "NumLock") this->_numLock = !this->_numLock;
    if (!down && code == this->_repeatCode) this->_repeat.stop(); // released: no more repeats
    if (this->_slowTarget && !down && this->_textKeys.remove(code)) return; // its character went at the press
    if (this->_slowTarget && down) {
        const QString text = this->keyText_(code);
        if (!text.isEmpty()) {
            const QByteArray data = net::ByteWriter(net::Binary::Text).bytes(text.toUtf8()).data();
            this->_textKeys.insert(code);
            this->sendBinaryTo_(this->_target, data);
            this->repeatLater_(code, data);
            return;
        }
    }
    this->sendBinaryTo_(this->_target, this->keyPacket_(code, down, this->_target));
    if (this->_slowTarget && down) this->repeatLater_(code, this->keyPacket_(code, true, this->_target));
}

void xmouse::core::Hub::repeatLater_(const QString& code, const QByteArray& data)
{
    // The modifiers and the lock keys never repeat; the last key pressed repeats, like on a desktop
    if (code.startsWith("Shift") || code.startsWith("Control") || code.startsWith("Alt") || code.startsWith("Meta") || code.startsWith("OS") || code.endsWith("Lock")) return;
    this->_repeatCode = code;
    this->_repeatData = data;
    this->_repeat.setInterval(KEY_REPEAT_DELAY);
    this->_repeat.start();
}

QByteArray xmouse::core::Hub::keyPacket_(const QString& code, const bool down, const QString& target) const
{
    static const QHash<QString, QString> swap = {{"ControlLeft", "MetaLeft"}, {"ControlRight", "MetaRight"}, {"MetaLeft", "ControlLeft"}, {"MetaRight", "ControlRight"}};
    const QString os = this->_pads.contains(target) ? "android" : this->_state.value("device/" + target).toObject().value("os").toString();
    net::ByteWriter w(net::Binary::Key);
    QString letter = this->_injector ? this->_injector->characterOf(code, false, false) : QString();
    QString key = code;

    // Between a Mac and the others, Ctrl and Cmd change places: Ctrl + C copies on a Mac, Cmd + C on a PC or a phone
    if ((osName() == "macos") != (os == "macos") && swap.contains(code)) key = swap.value(code);

    // A letter key: the letter it types on the layout of this device goes after the code (azerty Ctrl + A is the key
    // KeyQ): the other side presses the key of that letter on its own layout, never Ctrl + Q (older ones read the code)
    if (letter.isEmpty()) letter = us_character(code, false);
    w.u8(down ? 1 : 0).text8(key);
    if (letter.size() == 1 && letter.front().unicode() < 128 && letter.front().isLetter()) w.text8(letter.toLower());
    return w.data();
}

QString xmouse::core::Hub::keyText_(const QString& code) const
{
    const bool shift = this->_keysDown.contains("ShiftLeft") || this->_keysDown.contains("ShiftRight");
    const bool altgr = this->_keysDown.contains("AltRight");
    QString text;

    for (const char* shortcut: {"ControlLeft", "ControlRight", "AltLeft", "MetaLeft", "MetaRight"})
        if (this->_keysDown.contains(shortcut)) return "";
    // The numpad: its signs always, its digits with Num Lock on (else its arrows, Home, End... stay keys)
    if (code.startsWith("Numpad")) {
        static const QHash<QString, QString> signs = {{"NumpadDivide", "/"}, {"NumpadMultiply", "*"}, {"NumpadSubtract", "-"}, {"NumpadAdd", "+"}, {"NumpadEqual", "="}, {"NumpadComma", ","}};
        if (signs.contains(code)) return signs.value(code);
        if (!this->_numLock) return "";
        if (code == "NumpadDecimal") return ".";
        return code.size() == 7 && code.at(6).isDigit() ? QString(code.at(6)) : QString();
    }
    if (this->_injector) text = this->_injector->characterOf(code, shift, altgr);
    if (text.isEmpty() && !altgr) text = us_character(code, shift);
    if (text.isEmpty() || !text.front().isPrint()) return ""; // Enter, Tab, Backspace...: keys
    if (this->_capsLock && text.size() == 1 && text.front().isLetter()) text = shift ? text.toLower() : text.toUpper();
    return text;
}
