/*
 * The screen of the phone in the layout of the network, shared by the two services that lend it:
 *  - OverlayService (phantom): the cursors of the members drawn over the apps with their name, nothing touched
 *    ("Display over other apps" only: no Accessibility, nothing blocked by Play Protect)
 *  - ScreenService (Accessibility): the same, and their clicks / drags / scrolls / text become touches (Actions)
 * It links to the device of the pad (role "screen"), or takes the events of the node of the phone when the phone is a
 * member itself (NodeService), tells the size of the screen, keeps the cursors and draws them.
*/
package io.github.tsukini22.xmouse.screen;

import android.graphics.Path;

// What the Accessibility service does with the input of the cursors (null: phantom, nothing touched)
public interface Actions {
    int TOUCH_DOWN = TouchGestures.TOUCH_DOWN; // a finger put on the screen
    int TOUCH_MOVE = TouchGestures.TOUCH_MOVE; // it moved (sent as it comes, never replayed at the end)
    int TOUCH_UP = TouchGestures.TOUCH_UP; // lifted
    int TOUCH_STEP = TouchGestures.TOUCH_STEP; // it moved, in a piece of its own (never merged with the moves after it)
    int BY_CHARACTER = TextFields.BY_CHARACTER; // units of the moves of the caret
    int BY_WORD = TextFields.BY_WORD;
    int BY_LINE = TextFields.BY_LINE;

    void gesture(Path path, long duration);
    void touch(int kind, float x, float y); // a live finger: a tap, a drag, a long press of their real length
    void swipe(float x, float y, float dx, float dy, long duration); // still at its end: the content moves that much, never flung
    void longPress(float x, float y); // the context menu of Android
    void pinch(float x, float y, float from, float to, long duration); // two fingers on a line through (x, y), their half distance from -> to
    void scroll(float x, float y, int direction, boolean toEdge); // the list under (x, y): a page, or up to its top / bottom
    void refresh(float x, float y); // reload: a pull down at the cursor
    boolean key(String code, String character, boolean down, int meta); // the real key event in a focused text field (Android 13+), false: none
    boolean enterKey(boolean newLine); // Enter in a field of several lines as the keyboard of the phone (Android 13+), false: another field
    boolean ownTouchpadAt(float x, float y); // the touchpad of this app is under (x, y): a cursor never clicks it
    boolean editing(); // a text field has the focus
    void back();
    void home();
    void insert(String text);
    void backspace(boolean word); // Ctrl: the word before
    void deleteForward(boolean word); // Ctrl: the word after
    void paste(); // the clipboard of the phone (the one of the computer, sent when its cursor comes) in the focused field
    void copy();
    void cut();
    void selectAll();
    void undo(); // the edits made from the computers
    void redo();
    void enter(boolean newLine); // as the keyboard of the phone: a new line in a field of several lines, else its action (send, search, next)
    void nextField(boolean back); // Tab, Shift + Tab
    void caret(int unit, int delta, boolean select); // the arrows: a character, a word (Ctrl), a line (Up / Down); Shift selects
    void caretEdge(boolean end, boolean whole, boolean select); // Home / End: the line, Ctrl: the text; Shift selects
    void global(String name); // home, back, recents, notifications, quickSettings, power, lock, screenshot, allApps, split, the d-pad
    void media(int keyCode); // KeyEvent.KEYCODE_MEDIA_*: to the player of the phone
    void volume(int direction); // 1 up, -1 down, 0 mute / unmute
    void launch(String what); // "settings", "search", a category of app (Intent.CATEGORY_APP_*)
}
