/*
 * The screen of the phone in the layout, with touches (Accessibility service): the cursors of the members drawn over
 * the apps (ScreenLink) and their clicks, drags, scrolls, keys and text turned into touches, key events and actions.
 * Enabled by the person in the Accessibility settings, off at any time; it replaces the phantom OverlayService.
 * A focused text field (Android 13+) gets the real key events through the input method of the service: every key and
 * shortcut of the app works there (Ctrl + arrows, Ctrl + Z, Ctrl + R, F5...); elsewhere the keys become actions.
*/
package io.github.tsukini22.xmouse.screen;

import android.accessibilityservice.AccessibilityService;
import android.os.Build;
import android.os.SystemClock;
import android.text.InputType;
import android.view.InputDevice;
import android.view.KeyCharacterMap;
import android.view.KeyEvent;
import android.view.inputmethod.EditorInfo;

import java.util.HashMap;
import java.util.HashSet;
import java.util.Map;
import java.util.Set;

// The real key events in a focused text field (Android 13+: the input method of the service)
public final class KeyInput {
    private final AccessibilityService _service;
    private final Map<Integer, Long> _keysDown = new HashMap<>(); // key code -> time of its press (its release and its repeats say it)
    private final Set<Integer> _fieldModifiers = new HashSet<>(); // the modifier keys the text field of the keys saw pressed
    private String _field = ""; // that field (its app and its id): another one starts with no modifier seen

    public KeyInput(AccessibilityService service) {this._service = service;}

    public boolean key(String code, String character, boolean down, int meta) {
        return Build.VERSION.SDK_INT >= 33 && Native.key(this, code, character, down, meta);
    }

    public boolean enter(boolean newLine) {
        return Build.VERSION.SDK_INT >= 33 && Native.enter(this, newLine);
    }

    public boolean commit(String text) {
        return Build.VERSION.SDK_INT >= 33 && Native.commit(this, text);
    }

    // Android 13+ only (the input method of an Accessibility service): its classes loaded only there
    private static final class Native {
        private Native() {}

        static android.accessibilityservice.InputMethod.AccessibilityInputConnection input(KeyInput service) {
            android.accessibilityservice.InputMethod method = service._service.getInputMethod();
            return method == null ? null : method.getCurrentInputConnection();
        }

        // The modifier keys a text field is told about, with their bit in the meta state: a field of Android selects with
        // Shift + arrows (Home, End, Ctrl + arrows...) only when it saw the Shift key itself, its key listener keeps it
        private static final int[][] MODIFIERS = {
            {KeyEvent.KEYCODE_SHIFT_LEFT, KeyEvent.META_SHIFT_LEFT_ON}, {KeyEvent.KEYCODE_SHIFT_RIGHT, KeyEvent.META_SHIFT_RIGHT_ON},
            {KeyEvent.KEYCODE_CTRL_LEFT, KeyEvent.META_CTRL_LEFT_ON}, {KeyEvent.KEYCODE_CTRL_RIGHT, KeyEvent.META_CTRL_RIGHT_ON},
            {KeyEvent.KEYCODE_ALT_LEFT, KeyEvent.META_ALT_LEFT_ON}, {KeyEvent.KEYCODE_ALT_RIGHT, KeyEvent.META_ALT_RIGHT_ON},
        };

        static boolean key(KeyInput service, String code, String character, boolean down, int meta) {
            android.accessibilityservice.InputMethod.AccessibilityInputConnection input = input(service);
            int keyCode = KeyCodes.of(code, character);
            long now = SystemClock.uptimeMillis();
            Long pressed;

            if (keyCode == KeyEvent.KEYCODE_UNKNOWN) return false;
            if (input != null) sync(service, input, meta, now);
            if (KeyEvent.isModifierKey(keyCode)) return input != null; // its press / release went with the sync
            pressed = service._keysDown.get(keyCode);
            if (!down) {
                service._keysDown.remove(keyCode);
                if (input == null || pressed == null) return true; // the field is gone: nothing to release there
                send(input, keyCode, false, 0, meta, pressed, now);
                return true;
            }
            if (input == null) return false; // no text field: the keys are actions of the phone
            if (pressed == null) service._keysDown.put(keyCode, now);
            send(input, keyCode, true, pressed == null ? 0 : 1, meta, pressed == null ? now : pressed, now);
            return true;
        }

        // The field of the keys sees the modifiers held and only them: a Shift pressed before it had the focus is pressed
        // there, one released while another field had it is released; another field starts clean (no Shift left on it)
        private static void sync(KeyInput service, android.accessibilityservice.InputMethod.AccessibilityInputConnection input, int meta, long now) {
            android.accessibilityservice.InputMethod method = service._service.getInputMethod();
            EditorInfo info = method == null ? null : method.getCurrentInputEditorInfo();
            String field = info == null ? "" : info.packageName + "/" + info.fieldId;
            boolean held;

            if (!field.equals(service._field)) {
                service._field = field;
                service._fieldModifiers.clear();
                input.clearMetaKeyStates(KeyEvent.META_SHIFT_ON | KeyEvent.META_ALT_ON | KeyEvent.META_SYM_ON);
            }
            for (int[] modifier: MODIFIERS) {
                held = (meta & modifier[1]) != 0;
                if (held && service._fieldModifiers.add(modifier[0])) send(input, modifier[0], true, 0, meta, now, now);
                else if (!held && service._fieldModifiers.remove(modifier[0])) send(input, modifier[0], false, 0, meta, now, now);
            }
        }

        private static void send(android.accessibilityservice.InputMethod.AccessibilityInputConnection input, int keyCode, boolean down, int repeat, int meta, long downTime, long now) {
            input.sendKeyEvent(new KeyEvent(downTime, now, down ? KeyEvent.ACTION_DOWN : KeyEvent.ACTION_UP, keyCode, repeat, meta, KeyCharacterMap.VIRTUAL_KEYBOARD, 0, KeyEvent.FLAG_SOFT_KEYBOARD | KeyEvent.FLAG_KEEP_TOUCH_MODE, InputDevice.SOURCE_KEYBOARD));
        }

        // Enter in a field of several lines, as the keyboard of the phone: the action its Enter key shows (a field that asks
        // for one: send...), else a new line typed as text (an app that sends on the Enter key of a keyboard sent on a plain
        // Enter); newLine (Shift / Ctrl + Enter): a new line, never the action; false: no field of several lines
        static boolean enter(KeyInput service, boolean newLine) {
            android.accessibilityservice.InputMethod method = service._service.getInputMethod();
            android.accessibilityservice.InputMethod.AccessibilityInputConnection input = method == null ? null : method.getCurrentInputConnection();
            EditorInfo info = method == null ? null : method.getCurrentInputEditorInfo();
            int action;

            if (input == null || info == null) return false;
            if ((info.inputType & InputType.TYPE_MASK_CLASS) != InputType.TYPE_CLASS_TEXT || (info.inputType & InputType.TYPE_TEXT_FLAG_MULTI_LINE) == 0) return false;
            action = info.imeOptions & EditorInfo.IME_MASK_ACTION;
            if (!newLine && (info.imeOptions & EditorInfo.IME_FLAG_NO_ENTER_ACTION) == 0 && action != EditorInfo.IME_ACTION_UNSPECIFIED && action != EditorInfo.IME_ACTION_NONE) {
                input.performEditorAction(action);
                return true;
            }
            input.commitText("\n", 1, null);
            return true;
        }

        static boolean commit(KeyInput service, String text) {
            android.accessibilityservice.InputMethod.AccessibilityInputConnection input = input(service);
            if (input == null) return false;
            input.commitText(text, 1, null);
            return true;
        }
    }
}
