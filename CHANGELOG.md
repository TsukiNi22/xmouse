# Changelog
All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

| Scope | Content |
| ----- | ------- |
| `In Progress` | Work that hasn't been completed yet (typically listed under [pre-release]) |
| `Added`       | New features, files, or sections introduced in this release |
| `Removed`     | Existing features, files, or sections that have been deleted |
| `Changed`     | Existing features or sections that were modified (behavior, structure, or content) |
| `Fixed`       | Bugs or issues that have been resolved |

> [!NOTE]
> The `(unofficial)` version are sub-versions (typically fixes) that don't have associated tag.
> A package built at this version is not guaranteed!

---

## [pre-release] (empty)

## v1.0.21 - 2026-12-29
Security fixes, update advised.

### Changed
- Stricter group membership check: update every computer and phone of your network, a version older than 1.0.21 is no longer accepted by an updated one
- Stricter checks of what devices send and of connections: update every computer and phone of your network
- Android: a link is confirmed, with the address and the identity of its device, before the phone uses it
- GNOME extension: it works with an installed xmouse (log out and in after the update)
- No DEB / Arch package for this version, the ones of 1.0.20 and before do not install on Debian / Arch: build from the sources there

### Fixed
- Terminal panel: `quit` no longer hangs (the thread reading the input is stopped before the program leaves)
- A connection closed by the other side is ended within 1.5 s, even when the system never reports its end

## v1.0.20 - 2026-12-24
### Fixed
- **Data loss** in the Windows uninstaller: it removed the whole install folder, so files that were already in a folder you chose (installer page, `/D=` or `install.ps1 -Prefix`) were deleted with it. It now removes only the files it installed, and a folder that holds something else is refused. Before uninstalling a copy of 1.0.19 or older, run the new setup over it first (zip install: the new `install.ps1`, then `-Uninstall`)

## v1.0.19 - 2026-12-24
### Fixed
- Windows bundle: the DLLs of every Qt plugin are collected (style and image plugins included)
- Windows: the texts are written in UTF-8 on the console
- Windows: arguments, environment and paths with accents are read correctly (UTF-8 code page of the executable)

### Added
- Windows bundle: `licenses/` with the licence of every shipped DLL
- CI: the setup is installed, run and uninstalled on a real Windows before anything is published

## v1.0.18 - 2026-12-23
### Changed
- **Sources in domain folders**: `app/`, `core/` (`hub/`, `layout/`), `net/` (`link/`, `web/`), `desktop/` (`input/`, `window/`), `ui/gui/` (`window/`, `theme/`), tests mirrored; the Android app has `net/` and `screen/` sub-packages; no change of behaviour, options, files or protocol
- The hub, the main window, the theme and the accessibility service of the app are split by responsibility

### Fixed
- The `release`, `install_release` and `package_release` targets build one job per core (unlimited before: out of memory)

## v1.0.17 - 2026-12-02
### Fixed
- **The first stable packages are built**: the tag `v1.0.16` asked for libutils 4.x while the CI images ship libutils 5, so its build stopped at the configure step and no `v1.0.16` release or package exists; `v1.0.17` is the same code, built with libutils 5
- The CI also runs on a push that changes only `CMakeLists.txt` or `cmake/` (the `**.txt` filter skipped them)

### Changed
- Building from the sources requires libutils `5.x` (`>= 5.0.0`)

## v1.0.16 - 2026-12-01
### Changed
- **First stable version**: the code of `v1.0.16-pre` on the stable channel; the packages `xmouse` (rpm, deb, Arch, `mingw64-xmouse`) replace the `xmouse-pre` ones up to 1.0.16, and `setup.sh` without `--pre` installs them; every change since `v0.1.0-pre` is in the pre-release sections below
- The install command of the docs and of the page of a device installs the stable package (no more `--pre`)
- macOS: still not built (libutils does not build on macOS yet), Linux, Windows and Android only

## [v1.0.16-pre] - 2026-11-23
### Fixed
- **A loop of clicks without end**: with the cursor of a computer on the phone over the touchpad page of the app, a click there tapped that touchpad, which clicked the computer again, without end (xmouse had to be killed); on Linux the clicks of the touchpad of a phone on the computer also came back to the phone through the capture of the pointer while the mouse of the computer was on the phone. A cursor of a computer never taps the touchpad page of the app any more, the computer drops the presses of a touchpad on its own screen, it does not play the clicks and keys of the other cursors while its mouse is away under a capture that would take them (Linux: the portal, the GNOME extension, X11; the log says it once) and drops what such a capture gives back just after an injection; any loop of clicks is cut (more than 15 clicks in a second or 24 in 4 seconds, the log says it)
- **The wheel on the phone screen is smooth again**: each notch was a jump of a frame, and a finger lifted just after a jump was thrown thousands of pixels down; the finger of the wheel now glides where the notches take it, speeding up then slowing down (a spring solved exactly at each frame), 84 dp a notch (96 before), at most 3 notches behind the wheel and 2400 dp/s, and it lifts once arrived and still (the content stops with the wheel)

### Changed
- Phone screen: **Enter acts as the keyboard of the phone**: the action its Enter key shows for the field (send, search, go, next), else a new line (a note, a chat without a send key), typed as text like that keyboard; **Shift + Enter and Ctrl + Enter are always a new line**, never the send (in a field of one line, where no line fits, they validate like Enter)

## [v1.0.15-pre] - 2026-11-23
### Fixed
- **The GNOME extension moves the cursor on another device on GNOME 50**: under the grab of a capture, GNOME 50 gives the moves, the buttons and the wheel to no actor (only the keys reached the capture) and its seat moved (the pointer was never put back); the extension now reads every input of a capture with an event filter, holds the hidden pointer at the middle of its screen (room in every direction) and finds the seat where each GNOME version keeps it
- **The cursor came back 3 s after it left when the mouse stayed still** (GNOME extension): a capture that got no event in its first 3 s was ended; it now ends only when the real pointer moves while no input reaches it (the input going elsewhere), never because the person waits on the other device
- Super pressed alone on another device stayed held there and the next key was Super + that key: GNOME keeps the release of its overlay key; the extension sends it when the keyboard no longer holds Super (Super alone opens the menu of the other device, all the apps on a phone)
- Phone screen: Shift + arrows, Ctrl + Shift + arrows and Shift + Home / End select again in a text field (since 1.0.14 they moved the caret without selecting): Shift, Ctrl and Alt go to the field as key events, the modifiers held are told to it before each key
- Phone screen: the wheel scrolled nothing from a border of the phone (where a cursor comes in) or turned slowly over a row of a list: its finger now starts inside the borders, with a first step past the touch slop (a list takes the drag on that move and scrolls nothing in it)
- Phone screen: the pinch of Ctrl + wheel and of the zoom of the touchpad keeps its two fingers on the screen (they went up to 693 px from the cursor)
- The screen of the phone was not lent again to a computer whose touchpad opened after another one was paired ("xmouse: pair the app with a device first" until the Accessibility service was turned off and on): the touchpad page gives its token back to the app, and the screen goes to that computer at once
- Android 15+: the app keeps the room of the system bars (its title was under the clock)
- The hint of the touchpad tells the zoom and the back / forward gestures

## [v1.0.14-pre] - 2026-11-22
### Changed
- **The phone screen is touched live**: a cursor of a computer is a finger there (continued strokes of a frame): the left button puts it down and lifts it, a drag follows the cursor as it moves instead of being replayed at the release, a long press lasts what the button is held; the wheel moves a finger as it turns, lifted still after the last notch (never flung); the right button is a long press at once
- Phone screen, Android 13+: in a focused text field the keys are the real key events of a keyboard (the input method of the Accessibility service), so every key and shortcut of the app works there, and the text typed is the real input of the field (the undo of the app included)

### Fixed
- **Every key combination on the phone screen**: with Ctrl held, only Ctrl + A / C / X / V did something; now Ctrl + arrows (by word), Ctrl + Shift + arrows (select by word), Up / Down (by line, Shift selects), Ctrl + Home / End, Ctrl + Backspace / Delete (a word), Ctrl + Z / Y / Shift + Z (undo / redo of the edits made from the computers), Ctrl / Shift + Insert, Shift + Delete, Ctrl + Enter, Page Up / Down (the list under the cursor), Home / End outside a field (its top / bottom), F5 / Ctrl + R / the reload key (a pull down at the cursor), Ctrl + plus / minus (a zoom where the cursor is), Esc / Alt + Left / Alt + F4 (back), Super alone / Ctrl + Esc (all the apps), Super + D / H / Enter (home), Alt + Tab / Super + Tab / Ctrl + Shift + Esc (recent apps), Super + N / A / L / X / I (notifications, quick settings, lock, power menu, settings), Print Screen / Super + Shift + S (screenshot), Super + B / C / E / K / M / P / S / U (the apps of the phone), Menu / Shift + F10 (long press), the media and volume keys, the numpad without Num Lock; the modifiers are kept per key (both Ctrl, both Shift)
- A key held while my cursor is on a phone repeats (a phone repeats nothing by itself); Caps Lock and Num Lock follow the keyboard of the computer (its lights when the cursor leaves), the numpad types its digits with Num Lock
- Missing keys between computers: F17 - F24, the browser keys (back, forward, reload, stop, search, favorites, home), mail, calculator, my computer, media select, play, pause, fast forward, rewind, record, eject, power, sleep, wake up, brightness, the edit keys of some keyboards (help, undo, again, copy, paste, cut, find), the Japanese and Korean keys, the numpad parentheses; macOS: Menu, the JIS keys
- Windows, macOS and X11 type the characters of their own layout on a phone and keep the letter of a shortcut (they used the US layout); a key that does not exist on Windows is no longer sent as a key 0
- Between a Mac and a PC or a phone, Ctrl and Cmd change places (Ctrl + C copies on a Mac, Cmd + C on a PC), from the computers and from the touchpad of a phone member
- The keys of a pad that drives its own cursor on another device carry their letter, and the keys released when a phone member comes back too (never a key stuck)

### Added
- The keyboard of the touchpad: AltGr, Ins, Super alone, Menu, Print Screen, F1 - F24, a media row (previous, play / pause, next, stop, mute, volume), the shortcuts cut, redo, reload, find, save, new tab, close tab, Alt + F4; a key button held repeats

## [v1.0.13-pre] - 2026-11-22
### Fixed
- **The cursor came back by itself when it stayed still on another device** (GNOME, input capture portal): every refresh of the edges (a pad that sends its screen, a state applied, about every 30 s) set the barriers again; GNOME refuses them on an enabled session, xmouse then disabled the session and the capture ended under the cursor. The edges are now sent to the capture only when they change, and the portal backend never sets barriers under a capture (they wait for its end, the session disabled first then enabled again); the log says when the compositor ends a capture
- **Shortcuts across keyboard layouts**: every key sent to another device carries the letter it types on the layout of the sender, and the other side presses the key of that letter on its own layout (AZERTY Ctrl + A was Ctrl + Q on a QWERTY computer or a phone member); the touchpad of a phone member sends it too; the keys released when the cursor comes back carry it as well (never a key stuck)
- Phone screen: Shift + Enter is a new line (never the send of a chat), Shift + Tab the previous field, Caps Lock changes the case of the letters typed there

### Added
- Touchpad: two fingers apart / together zoom where the cursor is (Ctrl + wheel), three fingers to the right / left are back / forward
- Phone screen: Ctrl + wheel (a zoom on a computer) is a pinch of two fingers where the cursor is
- Phone screen: it stays on while a cursor of a computer drives it (5 minutes after its last input), else Android turned it off and locked it under the cursor

## [v1.0.12-pre] - 2026-11-22
### Fixed
- **The clicks on a phone worked one time in two**: when Android stopped the Accessibility service (battery saving, the app swiped away), the app lent the screen again without it, and the two links of the screen took turns; the app no longer lends the screen without the service while it is turned on in the settings, a link replaced by the other one stops instead of coming back, and the guide adds Battery > Unrestricted
- Android: the overlay service declares itself in the foreground before stopping at once (else Android ends the app)

## [v1.0.11-pre] - 2026-11-22
### Fixed
- **A frozen mouse on GNOME**: when the xmouse extension is installed but not loaded yet (GNOME loads it at the next login), xmouse no longer falls back to the input capture portal, which could keep the pointer frozen or hidden, steal the screenshot tool or ask at every start: no edge until the next login, the status and a notice say it (`XMOUSE_PORTAL=1` forces the portal)

### Added
- The log says where my cursor goes (captured or driven by a pad) and when it comes back

## [v1.0.10-pre] - 2026-11-22
### Added
- **The keys of a computer on a phone screen**: Enter runs the action of the field (send, search, next; a new line in a multi-line field), the arrows / Home / End move in the text (with Shift: select) or move the focus outside a field (Android 13+), Delete, Tab (next field), Page Up / Down (a page), Alt+Tab (recent apps), Print Screen (screenshot), play / pause; the back button of the mouse goes back, the forward one no longer taps
- **Still cursors fade out**: a foreign cursor that does not move for 3 s fades (on the computers and the phones), back at once when it moves; its clicks alone do not bring it back
- Touchpad: Back / Forward buttons of the mouse

### Fixed
- Touchpad: Shift + a letter typed the qwerty key (a Q on an azerty computer); a shortcut (Ctrl, Alt, Super + a letter, the Copy / Paste / All / Undo buttons) is now the key of that letter on the layout of the device (azerty Ctrl+A is no longer Ctrl+Q); a special key is pressed and released at once (a soft keyboard may never send its release)

## [v1.0.9-pre] - 2026-11-22
### Fixed
- GNOME extension: **never a capture while a screen of GNOME holds the input** (the screenshot tool stayed grey and stuck when an edge was pushed meanwhile, the overview, a dialog); the pointer is always shown again when a capture ends, even when GNOME took the grab back first
- Portal capture: a capture kept by the compositor is first released (its last activation, the pointer shown again where it was), disabled and armed again only when the input still comes (disabling it during a capture could leave the pointer hidden)
### Added
- **Documentation site** (`docs/site`, built into `docs/`, EN / FR, search): user guide (install, network, layout, phone, cursors and privacy, sharing, settings), concepts explained at two levels with animations (how the cursor crosses the screens, the mesh / relay / UDP, the security), troubleshooting, downloads and known limits

## [v1.0.8-pre] - 2026-11-22
### Added
- **Typing on a phone screen**: the keys of the computer arrive as the characters of its layout (azerty, Shift, AltGr read from the keyboard layout of the session, US otherwise) in the focused field; Ctrl+V / C / X / A paste, copy, cut and select all there (the letter of the layout); the special keys stay keys
- **The clipboard to the phone screens**: its text is sent to a phone in touchpad mode when it changes and when a cursor enters its screen (to paste there)
- `XkbLayout::character` (the character of a key on the layout, every key and level) with its unit tests

### Changed
- **A granted access to the panel stays until Revoke**: the banner stays with a Revoke button; the clicks of the local person in the panel no longer end a request nor a granted access

### Fixed
- **Accept did nothing**: pressing the button was taken for the local person using the panel, which ended the request before the button acted

## [v1.0.7-pre] - 2026-11-22
### Added
- A phone screen that only shows the cursors (no Accessibility service) is told: its mode in the log of the computer, a notice the first time a cursor goes there (its clicks, scroll and keys do nothing there, and how to turn the touch on), a toast on the phone at the first click
- Android: **Let them touch** guided: the steps to turn on the Accessibility service "xmouse screen", with the "Allow restricted settings" step of an app installed from the browser (buttons to the Accessibility settings and to the App info page)

## [v1.0.6-pre] - 2026-11-22
### Added
- GNOME: when the xmouse extension is installed but not loaded yet (GNOME loads a new extension only at the next login), the status and a notice say so: log out and back in once, the input capture dialog never comes back (the portal of Fedora is at version 1: no restore token, a dialog at every start)

### Fixed
- **A dead mouse and keyboard with the portal capture**: the compositor could keep the capture after a release (lost, or refused for an old activation) and every input was ignored; input coming while nothing is captured now disables the capture and arms it again (the pointer given back at once)
- The cursor comes back when the capture holds nothing any more although it is away (ended without a word, every backend)

## [v1.0.5-pre] - 2026-11-22
### Added
- Panel access request: an **Accept** button (granted at once, no waiting for the delay)

### Changed
- **The own cursor of a pad travels under its own name** (phantom / private mode): through a border it goes to the other device as the cursor of the phone (its moves, clicks, wheel, keys, text relayed with its identity), the cursor of this device stays with the person; it comes back as its own cursor, ends when its pad or its device goes; the Home button of the pad brings it back
- An access to the panel stays given to its cursor when it comes back (a pad that reconnects, a cursor that went away) until the local person uses the panel

### Fixed
- The pad of a phone in phantom mode sent the cursor of this device to the phone screen (the mouse of the computer then shown there and stuck)
- An access to the panel was asked again at the first click: the injected click of the cursor was taken for the local person using the panel (150 ms window; the map did not check at all): 600 ms or a button of a foreign cursor held

## [v1.0.4-pre] - 2026-11-22
### Changed
- **No lag of the drawn cursors**: the overlay repaints only around the cursors (a whole screen of pixels per frame lagged under Xwayland), one frame per refresh of the screen at most (at once when the last one is old enough), raised above the windows when shown then every 2 s (it was at every move, up to 250 times a second)
- A phone (pad or member) receives the moves of a cursor 60 times a second (it was 250: its screen draws at 60 Hz), the lent screen of the app draws once per frame
- A click of my cursor on a phone that only shows it is told on the desktop (Accessibility service needed to touch); the app says the mode of its lent screen (cursors shown / touch / off)

### Fixed
- **The cursor stuck away** (shown on the phone while the mouse is on the computer, or the mouse held): it comes back when the real mouse moves while it left with a pad, when the capture of the pointer is lost without a word (twice in a row), when the screen of the phone it is on goes; it stays on a device whose screens change under it (a phone turned), comes back if that device leaves the layout; the real mouse pushing an edge while the cursor is away with a pad takes it over

## [v1.0.3-pre] - 2026-11-22
### Added
- Android: a crash is written down and shown at the next launch with its trace (Copy), the lent screen and the network of the phone turned off so that it cannot come back at every launch

### Fixed
- Android: **the app stopped at every launch** once its lent screen reached its computer (1.0.2): the size of the screen was written on the network from the main thread (Android ends the app then); the websocket of the screen writes and closes on its own thread
- Android: the home was drawn again every second (a link could not be typed): only when the network or its members change; the notification of the network only when its text changes

## [v1.0.2-pre] - 2026-11-22
### Added
- Android: **a home like the panel of a computer**, the app opens on it: the network of the phone with its **QR code** and its code (time left, new code, share the link), create / join (scan a QR code or paste a link) / **disconnect - connect** / leave, the members (remove), the touchpad and the screen lent, the touchpad of a paired computer, the **settings** (name, private mode of the screen, updates at every launch, check now); every phone is a member and a server of its network by default
- Android: **updates from the xmouse website** (`app/version.json` + `app/xmouse.apk` on gh-pages, synced by the CI with the packages, the sha256 checked) and from the device, the newest one: a phone alone needs no computer to update
- Android: a QR code encoder (port of the qrcodegen of Project Nayuki, MIT)

### Changed
- **The pad of a phone / browser in phantom or private mode** has its own cursor on its device (drawn over the apps with its name, on the maps too) instead of moving the real pointer: private mode, it passes over and acts on nothing; phantom mode, a click moves the real pointer there only for the click (pointer mode unchanged)

### Fixed
- Android: the screen lent and the updates failed on a device reached by its Tailscale name (the device gives its Tailscale certificate there, the app wanted only the pinned one): a real certificate made for that name is accepted too, as the touchpad page does
- Android: the screen lent while the phone is in no network goes to the paired computer (not to the node of the phone)

## [v1.0.1-pre] - 2026-11-22
### Added
- **The Android app as a member** (This phone in a network): it creates its own network or joins one with the code / QR code, computers join it with its link, approvals by dialog or notification, its touchpad drives its own cursor across every device, its screen lent to the layout, text of the clipboard and links of the members; the member core in plain Java (`android/src/.../core`: JSON, Argon2id, the link handshake, the replicated state, the layout, the mesh, the node), its identity in the Android KeyStore, a foreground service; `scripts/check_android_core.sh` checks it against xmouse
- Foreign cursors: **pointer** mode (default: the cursor of a member moves the real pointer of the device) and **phantom** mode (drawn over the apps, the real pointer stays yours), `foreignMode` in the settings
- Android: the screen lent **without Accessibility** (phantom: the cursors drawn over the apps, "Display over other apps", a foreground service), the Accessibility service taking over to touch; the update checked at every launch / return to the app
- Map: **Recenter** button in the corner, the background dragged to move the view, wheel zoom

### Changed
- macOS shown as **soon** (orange): the macOS build runs on every push, green with a warning while libutils does not build on macOS; the notes of a release, the device page and the README say it
- **Private mode**: the cursors (members and the pads of the device) pass over a private device to reach the others, nothing is clicked / scrolled / typed there (they were sent back)
- The phones and web pads are in the members as soon as they connect (online / offline), not only once a screen is lent
- The map never recenters by itself; my cursor is followed live at home (10 Hz), an unknown position is not drawn

### Fixed
- The cursors of the map (and of the pads, the waves) follow a device moved on the layout (kept on their device, no stale dot)
- The buttons of the tables were cut (rows too low)
- Two cursors of one member could fight with the crossing of an edge in pointer mode (the injected moves never cross)

## [v1.0.0-pre] - 2026-11-22
### Added
- **Encrypted UDP** for the moves and the presence (`net::Datagrams`): AES-256-GCM with a key derived from the network key (rotated with it), nonce = salt of the run + counter, probes every second, TCP when it does not pass (`udp` setting)
- **Prediction and reordering** on lossy links: a late or replayed move is dropped (sequence numbers), a foreign cursor is drawn ahead along its speed while its next packet is late (80 ms at most), a click carries its position
- **Relay through a member**: two members that cannot reach each other go through one linked to both (`links` and `relay` in the device entries, 3 hops at most), json and binary messages (cursor, clipboard, files, windows)
- **Layout profiles** of the network (`profile/<name>`): save, apply, delete (Layout page, `profile` command)
- **Look here** (waves where the cursor is, on its screen and on the maps), **laser pointer** (a fading trail), **follow a member** (arrow at the border of the screen, halo, ring on the map)
- **Files**: copied files follow the clipboard (fetched at once up to `clipboardFilesLimit`, then pasted like local ones), files dropped on a device of the map, **Send files to...** (tray, map, `send` command), a **drop shelf** at an edge while a file is dragged there; chunked transfers with back pressure, `Downloads/xmouse`, never overwriting, limits; the Files card of the Activity page
- **Send a link** to a member (asked there by default: `links` = `ask`, `open`, `never`), rights `links` and `windows`
- **Web pad** `https://device:47900/pad`: pairing with the code + the local approval, then a token; touchpad (acceleration, tap, two fingers scroll / right click, three fingers middle, tap then hold drag), keyboard with sticky modifiers, special keys, combos, F-keys, live map, look here, laser, send a link; the Phones and web pads card of the Network page (QR code, forget)
- **Android app** (`android/`, `scripts/build_apk.sh`, no Gradle): the pad in a pinned WebView, QR scanner, updates from the device, and its **screen in the layout** (Accessibility service: the foreign cursors drawn over the apps, their clicks / drags / scrolls as touches, their text in the focused field); built by the CI, embedded in every binary, attached to the releases
- **macOS** backends: edges with an event tap (cursor dissociated and hidden), injection with CGEvent (double clicks, unicode text), key map, the Accessibility permission asked once; not built yet: libutils does not build on macOS (`Build - macOS (CI)`, by hand, says it)
- **Windows between devices** with the network wide switch: a window dragged on an edge (GNOME extension 2, Windows) or chosen on the map is streamed to the other device (JPEG frames up to `windowFps`), driven from there, given back by closing it; its document can be opened there instead (handoff); backends `WinWindows`, `ShellWindows`, `X11Windows`
- GNOME extension 2: window drags given to xmouse (or the usual border when the switch is off), held buttons, windows listed / pictured / focused
- Linux tarball `xmouse-linux-x86_64.tar.gz` (`scripts/bundle_linux.sh`: the binary stripped, menu entry, icon, GNOME extension, unpacked into `~/.local`) for the distributions without the package repository, built by the CI
- `SHA256SUMS` of every file of a release, the link on the page of a device
- `xmouse.exe` carries its icon and its version (Windows resource `packaging/windows/xmouse.rc.in`)
- Windows installer `xmouse-windows-x64-setup.exe` (NSIS, LZMA: 22 MB): Start menu, firewall of the private networks, start with Windows as an option, Add or remove programs, uninstaller; built by the CI and attached to the releases
- Page of a device: a button per file of the newest release (pre-releases included, through the GitHub API): installer and zip for Windows, `.rpm` / `.deb` / `.pkg.tar.zst` for Linux, the `.apk`; a missing file is shown disabled

### Changed
- The Windows binaries are stripped (the zip: 48 MB -> 33 MB)
- The commands of the page show in full (scrolled, no more cut)
- The hub is split by feature (`Hub.cpp`, `Hub-cursor`, `Hub-foreign`, `Hub-route`, `Hub-files`, `Hub-pads`, `Hub-windows`)
- No crossing while a button is held at an edge (a drag): the drop shelf shows there instead
- The members table tells relayed / udp links, the pads of a device; the macOS card of the device page is available (Homebrew)

### Fixed
- GNOME extension backend: the motion, button and wheel signals were never connected (`SLOT(this->...)` strings)
- `scripts/bundle_linux.sh` refuses a Debug / Asan binary (the tests build the same `./xmouse`)

## [v0.1.1-pre] - 2026-11-22
### Changed
- **[MAJOR]** The links of a device are `https://host:port/?code=..&fp=..&net=..` (QR code, copied link, addresses shown), no more `xmouse://` (still accepted when joining); joining with a link checks that the device answering has the identity of the link
- The paths of `Who can reach this device` only show once the device is in a network (like xdesk with the sharing off)

### Added
- Page of every device on its address (`web/`, embedded): the device and its network (`/api/info`), the code of the link, how to install xmouse on the platform of the visitor first (Linux packages, Windows zip, the Android app the device carries, macOS planned, iOS not available, the sources), then how to join
- Windows zip `xmouse-windows-x64.zip` (`scripts/bundle_windows.sh`: xmouse.exe, Qt, OpenSSL, `install.ps1`), built by the CI and attached to the releases; `scripts/install.ps1` (PATH, Start menu, firewall, autostart, uninstall; takes the newest release, pre-releases included)
- GNOME Shell extension `xmouse@tsukini22.github.io` and its backend `ShellCapture`: barriers and input capture on GNOME Wayland without the portal dialog, the pointer position (the real pointer goes back after a foreign click on Wayland too); only `xmouse` may call it (sender checked), unicast signals, released when xmouse stops, Ctrl + Alt + Shift and a watchdog give the input back; the portal stays the fallback
- `scripts/install.sh --gnome`, the extension installed by the packages in `share/gnome-shell/extensions`
- Network page in the way of the overview of xdesk: connection code card (countdown bar, identity, `Copy` / `QR code` / `New code`), status card (edges, input, encryption, members), `Who can reach this device` with `Open to` (LAN only, Tailscale, UPnP, bore, ngrok, manual: applied at once) and a row per address (copy, QR code), then `Connect to a network`; the QR code in its own window with the choice of the address
- The addresses of a member through a tunnel (`host:port`) are published and dialed
- Network switch at the bottom of the sidebar (like the sharing switch of xdesk): red `Leave the network` (the others stay linked, there is no server), green `Create or join`

### Fixed
- Tailscale: the page on the tailnet name was refused by the browsers (`*.ts.net` is HSTS preloaded, the self-signed certificate has no exception): the Tailscale certificate is served to the browsers asking the name, the links use the address until it is there, the members (no SNI) keep the pinned certificate
- The rows of `Who can reach this device` stayed highlighted (hover style of xdesk on rows that are not clickable)
- The `setup.sh` options `--pre` and `--windows` never changed the package installed
- Wayland: the input capture was never armed after the dialog (`session_handle` is an object path)
- Wayland: the input capture dialog only shows once an edge opens on a device online (not at every start); remembered with a restore token on the portals >= v2 (`CreateSession2` + `Start`, `persist_mode` 2), GNOME 50 implements the version 1 only
- Flood of `QPixmap::fill` warnings on every refresh of the members
- Windows: the links failed with the OpenSSL 3.2 of the MinGW build (no ML-KEM): `X25519` fallback, the devices tell `pq` in the network and are dialed with the compatible groups
- Unit tests: a lone test crashed at exit (static `QCoreApplication`), the unix rights checked on Windows

## [v0.1.0-pre] - 2026-11-22
### Added
- **[MAJOR]** First version of `xmouse`: a network of screens where one cursor, one keyboard and one clipboard go from one device to the other (set up from [cpp_project_template](https://github.com/TsukiNi22/cpp_project_template), the network, security and input modules taken from [xdesk](https://github.com/TsukiNi22/xdesk))
- Network of devices (`Group`): created by the first device, a new one joins with the one time code (or the QR code `xmouse://host:port?fp=..&code=..`) of any member, `HMAC(Argon2id(code), transcript)` proofs on both sides, optional local approval (30 s, refused by default)
- Links between members (`Mesh`, `Peer`): TLS 1.3 with the `X25519MLKEM768` hybrid key exchange, 256 bits group key proof bound to the TLS session, certificates pinned in the network, one link per pair, pings and dead link detection, LAN discovery (`47901` udp), every known address dialed (LAN, Tailscale, public), 1 h ban after `maxAuthFailures` wrong codes
- Member removal with key rotation (epoch, previous key accepted once for a member that missed the rotation)
- Replicated state (`State`): last writer wins per key with Lamport clocks, gossiped to the members not linked to the sender, saved in `state.json`
- Layout of the screens (`Layout`): every screen of every member in one global space, moves sliding along the borders, the openings between devices, snapping, overlap refused; editor with the live cursors (`LayoutView`)
- Cursor through the borders: Wayland edges with the portal `InputCapture` + libei (loaded at run time, vendored header), Windows low level hooks, X11 / macOS pointer grab; moves at 250 Hz at most (latest position only, back pressure), buttons, wheel, keys, `Ctrl + Alt + Shift` to come back
- Foreign cursors: overlays above every app with the name and the color of the member, teleported clicks (the real pointer goes back on X11 / Windows), drags, keyboard where the cursor clicked, injection by uinput / XTest / SendInput (whole virtual desktop)
- Panel protection like xdesk: the clicks / keys of a foreign cursor on the panel are held, a second click asks the access, granted after `focusRequestDelay` (60 s) unless refused or the panel is used locally
- Rights per member (mouse, keyboard, clipboard, files) and the private mode
- Shared clipboard: text and PNG images, no echo back
- Graphical panel (Network with code / QR / members / join, Layout with the live map, Activity, Settings, tray) and terminal panel (`--tty`: status, members, layout, create, join, accept, place, private, remove, leave)
- Commands `xmouse`, `xmouse join <address> [code]`, `xmouse scan`, `xmouse paths`, flags `--tty`, `--gui`, `--port`, `--name`, `--regen-cert`
- `scripts/install.sh` (`--deps`, `--uinput`, `--autostart`, `--uninstall`), the xmouse logo
- Unit tests: replicated state, layout, group, the command line and real loopback links (join with the right / a wrong code, local refusal, member key, foreign key, removed member, messages)

[v0.1.1-pre]: https://github.com/TsukiNi22/xmouse/compare/v0.1.0-pre...v0.1.1-pre
[v0.1.0-pre]: https://github.com/TsukiNi22/xmouse/releases/tag/v0.1.0-pre
