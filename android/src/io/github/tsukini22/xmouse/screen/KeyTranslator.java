/*
 * The screen of the phone in the layout of the network, shared by the two services that lend it:
 *  - OverlayService (phantom): the cursors of the members drawn over the apps with their name, nothing touched
 *    ("Display over other apps" only: no Accessibility, nothing blocked by Play Protect)
 *  - ScreenService (Accessibility): the same, and their clicks / drags / scrolls / text become touches (Actions)
 * It links to the device of the pad (role "screen"), or takes the events of the node of the phone when the phone is a
 * member itself (NodeService), tells the size of the screen, keeps the cursors and draws them.
*/
package io.github.tsukini22.xmouse.screen;

import android.content.Context;
import android.content.Intent;
import android.os.Build;
import android.util.DisplayMetrics;
import android.view.KeyEvent;

import java.util.Arrays;
import java.util.HashMap;
import java.util.HashSet;
import java.util.Map;
import java.util.Set;
import java.util.function.Supplier;

// The keys of the foreign cursors: the real key event in a text field, else what the key does on a computer
public final class KeyTranslator {
    private static final Set<String> MODIFIERS = new HashSet<>(Arrays.asList("ShiftLeft", "ShiftRight", "ControlLeft", "ControlRight", "AltLeft", "AltRight", "MetaLeft", "MetaRight", "OSLeft", "OSRight"));
    // Keys of the whole phone, never sent to an app as they are (Android acts on them: back, the media, the volume...)
    private static final Set<String> SYSTEM_KEYS = new HashSet<>(Arrays.asList("Escape", "PrintScreen", "ContextMenu", "AudioVolumeUp", "AudioVolumeDown", "AudioVolumeMute",
        "MediaPlayPause", "MediaPlay", "MediaPause", "MediaStop", "MediaTrackNext", "MediaTrackPrevious", "MediaFastForward", "MediaRewind", "MediaRecord", "Eject",
        "BrowserBack", "BrowserHome", "BrowserSearch", "LaunchMail", "LaunchApp1", "LaunchApp2", "MediaSelect", "Power", "Sleep", "WakeUp", "BrightnessUp", "BrightnessDown"));
    // The numpad without Num Lock (its digits come as text with it): its arrows, Home, End, PageUp, PageDown, Insert, Delete
    private static final Map<String, String> NUMPAD_NAVIGATION = new HashMap<>();

    static {
        String[][] pairs = {{"Numpad8", "ArrowUp"}, {"Numpad2", "ArrowDown"}, {"Numpad4", "ArrowLeft"}, {"Numpad6", "ArrowRight"}, {"Numpad7", "Home"},
            {"Numpad1", "End"}, {"Numpad9", "PageUp"}, {"Numpad3", "PageDown"}, {"Numpad0", "Insert"}, {"NumpadDecimal", "Delete"}};
        for (String[] pair: pairs) NUMPAD_NAVIGATION.put(pair[0], pair[1]);
    }

    private final Context _context;
    private final Actions _actions;
    private final Supplier<Actions> _current; // null: nothing acts now (phantom, private mode)
    private final Set<String> _held = new HashSet<>(); // the modifiers held by the cursors on this screen (Ctrl, Shift, Alt, Meta)
    private final Set<String> _native = new HashSet<>(); // keys pressed as real key events (released the same way)
    private boolean _metaAlone = false; // Meta pressed, no other key yet: alone it opens all the apps (the start menu)

    public KeyTranslator(Context context, Actions actions, Supplier<Actions> current) {
        this._context = context;
        this._actions = actions;
        this._current = current;
    }

    // Every cursor gone: nothing stays held
    public void release() {
        this._held.clear();
        this._native.clear();
    }

    // A zoom where the cursor is (Ctrl + wheel, Ctrl + plus / minus): two fingers apart (in) or together (out), both
    // inside the screen (a finger off the screen is no finger): narrower near a border, centred inward at the edges
    public void zoom(float x, float y, int direction, int amount) {
        DisplayMetrics m = this._context.getResources().getDisplayMetrics();
        float margin = 8 * m.density;
        float base = 32 * m.density;
        float far = Math.min(base + Math.min(220 * m.density, Math.max(40, amount) * 0.5f * m.density), m.widthPixels / 2f - margin);
        float cx = Math.max(far + margin, Math.min(m.widthPixels - far - margin, x));
        if (direction > 0) this._actions.pinch(cx, y, base, far, 220);
        else this._actions.pinch(cx, y, far, base, 220);
    }

    public boolean ctrl() {return this._held.contains("ControlLeft") || this._held.contains("ControlRight");}

    private boolean shift() {return this._held.contains("ShiftLeft") || this._held.contains("ShiftRight");}

    private boolean alt() {return this._held.contains("AltLeft") || this._held.contains("AltRight");}

    private boolean meta() {return this._held.contains("MetaLeft") || this._held.contains("MetaRight");}

    // The modifiers held, as the meta state of a key event of Android
    private int metaState() {
        int meta = 0;
        if (this._held.contains("ShiftLeft")) meta |= KeyEvent.META_SHIFT_ON | KeyEvent.META_SHIFT_LEFT_ON;
        if (this._held.contains("ShiftRight")) meta |= KeyEvent.META_SHIFT_ON | KeyEvent.META_SHIFT_RIGHT_ON;
        if (this._held.contains("ControlLeft")) meta |= KeyEvent.META_CTRL_ON | KeyEvent.META_CTRL_LEFT_ON;
        if (this._held.contains("ControlRight")) meta |= KeyEvent.META_CTRL_ON | KeyEvent.META_CTRL_RIGHT_ON;
        if (this._held.contains("AltLeft")) meta |= KeyEvent.META_ALT_ON | KeyEvent.META_ALT_LEFT_ON;
        if (this._held.contains("AltRight")) meta |= KeyEvent.META_ALT_ON | KeyEvent.META_ALT_RIGHT_ON;
        if (this._held.contains("MetaLeft")) meta |= KeyEvent.META_META_ON | KeyEvent.META_META_LEFT_ON;
        if (this._held.contains("MetaRight")) meta |= KeyEvent.META_META_ON | KeyEvent.META_META_RIGHT_ON;
        return meta;
    }

    // A key of a cursor: a modifier is kept; in a focused text field the real key event (every shortcut of the app),
    // except the keys of the whole phone; else the action of the phone that does what the key does on a computer
    public void onKeyEvent(float x, float y, String code, String character, boolean down) {
        String key = NUMPAD_NAVIGATION.containsKey(code) ? NUMPAD_NAVIGATION.get(code) : code;
        boolean enter;
        int meta;

        if (key.startsWith("OS")) key = "Meta" + key.substring(2);
        if (MODIFIERS.contains(key)) {
            this.onModifier(key, down);
            // A text field sees Shift, Ctrl and Alt themselves (it selects with Shift + arrows only then); Meta never
            if (!key.startsWith("Meta") && this._current.get() != null) this._actions.key(key, "", down, this.metaState());
            return;
        }
        if (this._current.get() == null) return;
        // Enter as the keyboard of the phone: the action its Enter key shows (send, search, go, next), else a new line;
        // Shift / Ctrl + Enter: a new line, never the action; a field of one line takes none: its action, its press and
        // its release without Shift / Ctrl (a field acts on the release of an Enter without modifier)
        enter = (key.equals("Enter") || key.equals("NumpadEnter")) && !this.alt() && !this.meta();
        meta = enter ? this.metaState() & ~(KeyEvent.META_SHIFT_MASK | KeyEvent.META_CTRL_MASK) : this.metaState();
        if (!down) {
            if (this._native.remove(key)) this._actions.key(key, character, false, meta);
            return;
        }
        this._metaAlone = false;
        if (enter && this._actions.enterKey(this.shift() || this.ctrl())) return;
        if (!this.systemKey(key) && this._actions.key(key, character, true, meta)) {this._native.add(key); return;}
        this.onKey(x, y, key, character);
    }

    private void onModifier(String key, boolean down) {
        boolean meta = key.startsWith("Meta");

        if (down) {
            if (meta && !this.meta()) this._metaAlone = true; // the first Meta
            else if (!meta) this._metaAlone = false; // Meta + Shift + S...: not alone
            this._held.add(key);
            return;
        }
        this._held.remove(key);
        if (meta && this._metaAlone && !this.meta()) {
            this._metaAlone = false;
            if (this._current.get() != null) this._actions.global("allApps"); // Meta alone: all the apps (the start menu), like Android 14
        }
    }

    // The keys the phone does itself whatever has the focus: Meta + any key, Alt + Tab, the media...
    private boolean systemKey(String key) {
        boolean ctrl = this.ctrl();
        boolean shift = this.shift();
        boolean alt = this.alt();

        if (SYSTEM_KEYS.contains(key) || this.meta()) return true;
        if (alt && !ctrl && (key.equals("Tab") || key.equals("F4") || key.equals("ArrowLeft") || key.equals("ArrowRight") || key.equals("Home"))) return true;
        if (ctrl && alt && key.equals("Delete")) return true;
        if (ctrl && (key.equals("Equal") || key.equals("Minus") || key.equals("NumpadAdd") || key.equals("NumpadSubtract"))) return true; // a zoom where the cursor is
        if ((ctrl || shift) && key.equals("Insert")) return true;
        return shift && !ctrl && (key.equals("Delete") || key.equals("F10"));
    }

    // A key that is not given to an app as it is: the action of the phone that does what it does on a computer
    private void onKey(float x, float y, String key, String character) {
        // The letter of the layout of the computer (azerty Ctrl + A is the key KeyQ), else the one of the code
        String letter = (character.isEmpty() && key.startsWith("Key") ? key.substring(3) : character).toLowerCase(java.util.Locale.ROOT);
        boolean ctrl = this.ctrl();
        boolean shift = this.shift();
        boolean alt = this.alt();
        boolean editing;

        if (this.meta()) {this.onMetaKey(key, letter, shift, ctrl); return;}
        if (ctrl && alt && key.equals("Delete")) {this._actions.global("power"); return;} // Ctrl + Alt + Del: the power menu
        if (ctrl && key.equals("Escape")) {this._actions.global(shift ? "recents" : "allApps"); return;} // Ctrl + Shift + Esc: the apps running; Ctrl + Esc: the start menu
        if (alt && !ctrl) {
            switch (key) {
                case "Tab": this._actions.global("recents"); return;
                case "F4": case "ArrowLeft": this._actions.back(); return; // close, the page before
                case "Home": this._actions.home(); return;
                case "ArrowRight": return; // forward: Android has none
                default: break;
            }
        }
        if (ctrl) {
            switch (letter) {
                case "a": this._actions.selectAll(); return;
                case "c": this._actions.copy(); return;
                case "x": this._actions.cut(); return;
                case "v": this._actions.paste(); return; // Ctrl + Shift + V too: the text only
                case "z": if (shift) this._actions.redo(); else this._actions.undo(); return;
                case "y": this._actions.redo(); return;
                case "r": this._actions.refresh(x, y); return; // Ctrl + R, Ctrl + Shift + R: reload
                default: break;
            }
            switch (key) {
                case "Equal": case "NumpadAdd": this.zoom(x, y, 1, 120); return;
                case "Minus": case "NumpadSubtract": this.zoom(x, y, -1, 120); return;
                case "Insert": this._actions.copy(); return;
                case "F5": this._actions.refresh(x, y); return;
                default: break;
            }
        }
        if (shift && !ctrl) {
            switch (key) {
                case "Insert": this._actions.paste(); return;
                case "Delete": this._actions.cut(); return;
                case "F10": this._actions.longPress(x, y); return; // the context menu
                default: break;
            }
        }
        editing = this._actions.editing();
        switch (key) {
            case "Escape": case "BrowserBack": this._actions.back(); break;
            case "BrowserHome": this._actions.home(); break;
            case "F5": case "BrowserRefresh": this._actions.refresh(x, y); break;
            case "Backspace": this._actions.backspace(ctrl); break;
            case "Delete": this._actions.deleteForward(ctrl); break;
            case "Enter": case "NumpadEnter": this._actions.enter(shift || ctrl); break;
            case "Tab": this._actions.nextField(shift); break;
            case "ArrowLeft": this._actions.caret(ctrl ? Actions.BY_WORD : Actions.BY_CHARACTER, -1, shift); break;
            case "ArrowRight": this._actions.caret(ctrl ? Actions.BY_WORD : Actions.BY_CHARACTER, 1, shift); break;
            case "ArrowUp": this._actions.caret(Actions.BY_LINE, -1, shift); break;
            case "ArrowDown": this._actions.caret(Actions.BY_LINE, 1, shift); break;
            case "Home": if (editing) this._actions.caretEdge(false, ctrl, shift); else this._actions.scroll(x, y, -1, true); break;
            case "End": if (editing) this._actions.caretEdge(true, ctrl, shift); else this._actions.scroll(x, y, 1, true); break;
            case "PageUp": this._actions.scroll(x, y, -1, false); break;
            case "PageDown": this._actions.scroll(x, y, 1, false); break;
            case "PrintScreen": this._actions.global("screenshot"); break;
            case "ContextMenu": this._actions.longPress(x, y); break;
            case "AudioVolumeUp": this._actions.volume(1); break;
            case "AudioVolumeDown": this._actions.volume(-1); break;
            case "AudioVolumeMute": this._actions.volume(0); break;
            case "MediaPlayPause": this._actions.media(KeyEvent.KEYCODE_MEDIA_PLAY_PAUSE); break;
            case "MediaPlay": this._actions.media(KeyEvent.KEYCODE_MEDIA_PLAY); break;
            case "MediaPause": this._actions.media(KeyEvent.KEYCODE_MEDIA_PAUSE); break;
            case "MediaStop": this._actions.media(KeyEvent.KEYCODE_MEDIA_STOP); break;
            case "MediaTrackNext": this._actions.media(KeyEvent.KEYCODE_MEDIA_NEXT); break;
            case "MediaTrackPrevious": this._actions.media(KeyEvent.KEYCODE_MEDIA_PREVIOUS); break;
            case "MediaFastForward": this._actions.media(KeyEvent.KEYCODE_MEDIA_FAST_FORWARD); break;
            case "MediaRewind": this._actions.media(KeyEvent.KEYCODE_MEDIA_REWIND); break;
            case "MediaRecord": this._actions.media(KeyEvent.KEYCODE_MEDIA_RECORD); break;
            case "Eject": this._actions.media(KeyEvent.KEYCODE_MEDIA_EJECT); break;
            case "BrowserSearch": this._actions.launch("search"); break;
            case "LaunchMail": this._actions.launch(Intent.CATEGORY_APP_EMAIL); break;
            case "LaunchApp1": this._actions.launch(Build.VERSION.SDK_INT >= 29 ? Intent.CATEGORY_APP_FILES : Intent.CATEGORY_APP_GALLERY); break;
            case "LaunchApp2": this._actions.launch(Intent.CATEGORY_APP_CALCULATOR); break;
            case "MediaSelect": this._actions.launch(Intent.CATEGORY_APP_MUSIC); break;
            case "Power": case "Sleep": this._actions.global("lock"); break;
            default: break; // F1-F4, F6-F24, CapsLock...: Android has no action for them outside a text field
        }
    }

    // Meta (Super, Windows) + a key: the actions of the whole phone, by the letter of the layout of the computer
    private void onMetaKey(String key, String letter, boolean shift, boolean ctrl) {
        switch (key) {
            case "Tab": this._actions.global("recents"); return;
            case "Backspace": case "ArrowLeft": case "Backquote": case "Escape": this._actions.back(); return;
            case "Enter": this._actions.home(); return;
            case "PrintScreen": this._actions.global("screenshot"); return;
            case "ArrowUp": this._actions.global("split"); return;
            default: break;
        }
        if (ctrl && letter.equals("s")) {this._actions.global("screenshot"); return;} // Meta + Ctrl + S, like Android
        switch (letter) {
            case "d": case "h": this._actions.home(); return; // the desktop
            case "n": this._actions.global("notifications"); return;
            case "a": this._actions.global("quickSettings"); return;
            case "l": this._actions.global("lock"); return;
            case "x": this._actions.global("power"); return;
            case "i": this._actions.launch("settings"); return;
            case "s": if (shift) this._actions.global("screenshot"); else this._actions.launch(Intent.CATEGORY_APP_MESSAGING); return;
            case "b": this._actions.launch(Intent.CATEGORY_APP_BROWSER); return;
            case "c": this._actions.launch(Intent.CATEGORY_APP_CONTACTS); return;
            case "e": this._actions.launch(Build.VERSION.SDK_INT >= 29 ? Intent.CATEGORY_APP_FILES : Intent.CATEGORY_APP_EMAIL); return;
            case "k": this._actions.launch(Intent.CATEGORY_APP_CALENDAR); return;
            case "m": this._actions.launch(Intent.CATEGORY_APP_MAPS); return;
            case "p": this._actions.launch(Intent.CATEGORY_APP_MUSIC); return;
            case "u": this._actions.launch(Intent.CATEGORY_APP_CALCULATOR); return;
            default: break;
        }
    }
}
