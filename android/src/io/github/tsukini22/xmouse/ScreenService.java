/*
 * The screen of the phone in the layout, with touches (Accessibility service): the cursors of the members drawn over
 * the apps (ScreenLink) and their clicks, drags, scrolls, keys and text turned into touches, key events and actions.
 * Enabled by the person in the Accessibility settings, off at any time; it replaces the phantom OverlayService.
 * A focused text field (Android 13+) gets the real key events through the input method of the service: every key and
 * shortcut of the app works there (Ctrl + arrows, Ctrl + Z, Ctrl + R, F5...); elsewhere the keys become actions.
*/
package io.github.tsukini22.xmouse;

import io.github.tsukini22.xmouse.screen.Actions;
import io.github.tsukini22.xmouse.screen.KeyInput;
import io.github.tsukini22.xmouse.screen.TextFields;
import io.github.tsukini22.xmouse.screen.TouchGestures;

import android.accessibilityservice.AccessibilityService;
import android.accessibilityservice.GestureDescription;
import android.content.Intent;
import android.content.res.Configuration;
import android.media.AudioManager;
import android.os.Build;
import android.graphics.Path;
import android.view.KeyEvent;
import android.view.WindowManager;
import android.view.accessibility.AccessibilityEvent;


public class ScreenService extends AccessibilityService implements Actions {
    private static ScreenService _running; // the activity asks if the screen is lent

    private final TouchGestures _gestures = new TouchGestures(this);
    private final KeyInput _keys = new KeyInput(this);
    private final TextFields _fields = new TextFields(this, this._keys);
    private ScreenLink _link;

    static boolean running() {return _running != null;}

    // ---------------------------------------------------------------- //
    // Life cycle

    @Override
    protected void onServiceConnected() {
        _running = this;
        OverlayService.stopIfRunning(); // the phantom one gives its place: one link of the screen at a time
        this._link = new ScreenLink(this, this, WindowManager.LayoutParams.TYPE_ACCESSIBILITY_OVERLAY);
        this._link.start();
    }

    @Override
    public void onAccessibilityEvent(AccessibilityEvent event) {
        // Nothing read: the service only draws and touches
    }

    @Override
    public void onInterrupt() {
        // Nothing to stop
    }

    @Override
    public void onConfigurationChanged(Configuration configuration) {
        super.onConfigurationChanged(configuration);
        if (this._link != null) this._link.screenChanged();
    }

    @Override
    public void onDestroy() {
        _running = null;
        if (this._link != null) this._link.stop();
        this._gestures.clear();
        super.onDestroy();
    }

    // ---------------------------------------------------------------- //
    // Touches

    @Override
    public void gesture(Path path, long duration) {this._gestures.gesture(path, duration);}
    @Override
    public void touch(int kind, float x, float y) {this._gestures.touch(kind, x, y);}
    @Override
    public void swipe(float x, float y, float dx, float dy, long duration) {this._gestures.swipe(x, y, dx, dy, duration);}
    @Override
    public void longPress(float x, float y) {this._gestures.longPress(x, y);}
    @Override
    public void pinch(float x, float y, float from, float to, long duration) {this._gestures.pinch(x, y, from, to, duration);}
    @Override
    public void scroll(float x, float y, int direction, boolean toEdge) {this._gestures.scroll(x, y, direction, toEdge);}
    @Override
    public boolean ownTouchpadAt(float x, float y) {return this._gestures.ownTouchpadAt(x, y);}
    @Override
    public void refresh(float x, float y) {this._gestures.refresh(x, y);}

    // ---------------------------------------------------------------- //
    // The whole phone

    @Override
    public void back() {this.performGlobalAction(GLOBAL_ACTION_BACK);}

    @Override
    public void home() {this.performGlobalAction(GLOBAL_ACTION_HOME);}

    // The actions of the whole phone a key may give: the d-pad (Android 13+), the recent apps, the notifications, the quick
    // settings, the power menu, the lock (Android 9+), a screenshot (Android 9+), all the apps (Android 12+, else home)
    @Override
    public void global(String name) {
        int action;
        switch (name) {
            case "home": action = GLOBAL_ACTION_HOME; break;
            case "back": action = GLOBAL_ACTION_BACK; break;
            case "recents": action = GLOBAL_ACTION_RECENTS; break;
            case "notifications": action = GLOBAL_ACTION_NOTIFICATIONS; break;
            case "quickSettings": action = GLOBAL_ACTION_QUICK_SETTINGS; break;
            case "power": action = GLOBAL_ACTION_POWER_DIALOG; break;
            case "split": action = GLOBAL_ACTION_TOGGLE_SPLIT_SCREEN; break;
            case "lock": if (Build.VERSION.SDK_INT < 28) return; action = GLOBAL_ACTION_LOCK_SCREEN; break;
            case "screenshot": if (Build.VERSION.SDK_INT < 28) return; action = GLOBAL_ACTION_TAKE_SCREENSHOT; break;
            case "allApps": action = Build.VERSION.SDK_INT >= 31 ? GLOBAL_ACTION_ACCESSIBILITY_ALL_APPS : GLOBAL_ACTION_HOME; break;
            case "up": if (Build.VERSION.SDK_INT < 33) return; action = GLOBAL_ACTION_DPAD_UP; break;
            case "down": if (Build.VERSION.SDK_INT < 33) return; action = GLOBAL_ACTION_DPAD_DOWN; break;
            case "left": if (Build.VERSION.SDK_INT < 33) return; action = GLOBAL_ACTION_DPAD_LEFT; break;
            case "right": if (Build.VERSION.SDK_INT < 33) return; action = GLOBAL_ACTION_DPAD_RIGHT; break;
            case "center": if (Build.VERSION.SDK_INT < 33) return; action = GLOBAL_ACTION_DPAD_CENTER; break;
            default: return;
        }
        this.performGlobalAction(action);
    }

    // A media key (KeyEvent.KEYCODE_MEDIA_*): to the player of the phone
    @Override
    public void media(int keyCode) {
        AudioManager audio = (AudioManager) this.getSystemService(AUDIO_SERVICE);
        if (audio == null) return;
        audio.dispatchMediaKeyEvent(new KeyEvent(KeyEvent.ACTION_DOWN, keyCode));
        audio.dispatchMediaKeyEvent(new KeyEvent(KeyEvent.ACTION_UP, keyCode));
    }

    // The volume: up (1), down (-1), mute / unmute (0), its bar shown
    @Override
    public void volume(int direction) {
        AudioManager audio = (AudioManager) this.getSystemService(AUDIO_SERVICE);
        int adjust = direction > 0 ? AudioManager.ADJUST_RAISE : (direction < 0 ? AudioManager.ADJUST_LOWER : AudioManager.ADJUST_TOGGLE_MUTE);
        try {
            if (audio != null) audio.adjustSuggestedStreamVolume(adjust, AudioManager.USE_DEFAULT_STREAM_TYPE, AudioManager.FLAG_SHOW_UI);
        } catch (Exception e) {
            // Do not disturb refuses the mute
        }
    }

    // An app of the phone: "settings", "search", or a category of app (Intent.CATEGORY_APP_BROWSER, ..._EMAIL...)
    @Override
    public void launch(String what) {
        Intent intent;
        if (what.equals("settings")) intent = new Intent(android.provider.Settings.ACTION_SETTINGS);
        else if (what.equals("search")) intent = new Intent(Intent.ACTION_WEB_SEARCH);
        else intent = Intent.makeMainSelectorActivity(Intent.ACTION_MAIN, what);
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        try {
            this.startActivity(intent);
        } catch (Exception e) {
            // no app of that kind on the phone
        }
    }

    // ---------------------------------------------------------------- //
    // Keys and text fields

    @Override
    public boolean key(String code, String character, boolean down, int meta) {return this._keys.key(code, character, down, meta);}
    @Override
    public boolean enterKey(boolean newLine) {return this._keys.enter(newLine);}
    @Override
    public boolean editing() {return this._fields.editing();}
    @Override
    public void insert(String text) {this._fields.insert(text);}
    @Override
    public void backspace(boolean word) {this._fields.backspace(word);}
    @Override
    public void deleteForward(boolean word) {this._fields.deleteForward(word);}
    @Override
    public void paste() {this._fields.paste();}
    @Override
    public void cut() {this._fields.cut();}
    @Override
    public void copy() {this._fields.copy();}
    @Override
    public void selectAll() {this._fields.selectAll();}
    // No text field: the d-pad center (Android 13+) clicks what has the focus
    @Override
    public void enter(boolean newLine) {if (!this._fields.enter()) this.global("center");}
    @Override
    public void nextField(boolean back) {this._fields.nextField(back);}
    // No text field: the d-pad (Android 13+)
    @Override
    public void caret(int unit, int delta, boolean select) {if (!this._fields.caret(unit, delta, select)) this.global(unit == BY_LINE ? (delta < 0 ? "up" : "down") : (delta < 0 ? "left" : "right"));}
    @Override
    public void caretEdge(boolean end, boolean whole, boolean select) {this._fields.caretEdge(end, whole, select);}
    @Override
    public void undo() {this._fields.undo();}
    @Override
    public void redo() {this._fields.redo();}
}
