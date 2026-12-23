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
##  @file InputCapture.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#ifdef _WIN32
    #include <windows.h>
#endif
#define _Attribute
#include <utils/utils.hpp>
#include "xmouse/desktop/input/IInputCapture.hpp"
#include "xmouse/desktop/input/GrabCapture.hpp"
#ifdef _WIN32
    #include "xmouse/platform/windows/HookCapture.hpp"
#elif defined(__APPLE__)
    #include "xmouse/platform/macos/MacCapture.hpp"
#elif defined(XMOUSE_HAS_DBUS)
    #include "xmouse/platform/linux/PortalCapture.hpp"
    #include "xmouse/platform/linux/ShellCapture.hpp"
#endif
#include <QtGlobal>

std::unique_ptr<xmouse::platform::IInputCapture> xmouse::platform::create_input_capture(QObject* parent)
{
    #ifdef _WIN32
        return std::make_unique<HookCapture>(parent);
    #elif defined(__APPLE__)
        return std::make_unique<MacCapture>(parent); // event tap (Accessibility permission)
    #else
        // Wayland: only the compositor knows the pointer, the portal InputCapture is the way (the session type, not the Qt platform: xmouse may run on Xwayland)
        const bool wayland = qEnvironmentVariable("XDG_SESSION_TYPE") == "wayland" || qEnvironmentVariableIsSet("WAYLAND_DISPLAY");
        #if defined(XMOUSE_HAS_DBUS)
            // GNOME: the xmouse extension when it is enabled (no dialog). Installed but not loaded yet (GNOME loads it at
            // the next login): no edge until then rather than the portal, which asks at every run and may keep the
            // pointer hidden or frozen (XMOUSE_PORTAL=1 forces it). Elsewhere (KDE, wlroots): the portal
            const bool portal = qEnvironmentVariableIsSet("XMOUSE_PORTAL");
            if (wayland && !portal && (ShellCapture::available() || ShellCapture::installed())) return std::make_unique<ShellCapture>(parent);
            if (wayland) return std::make_unique<PortalCapture>(parent);
        #else
            (void)wayland;
        #endif
        return std::make_unique<GrabCapture>(parent);
    #endif
}
