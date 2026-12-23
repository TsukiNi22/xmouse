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
import android.os.Bundle;
import android.os.SystemClock;
import android.view.accessibility.AccessibilityNodeInfo;

import java.util.ArrayDeque;

// Text fields without key events (Android 12-, a field the input method does not reach): the actions on the field
public final class TextFields {
    public static final int BY_CHARACTER = 0; // units of the moves of the caret
    public static final int BY_WORD = 1;
    public static final int BY_LINE = 2;
    private static final int UNDO_DEPTH = 100; // edits kept to undo
    private static final long TYPING_GROUP = 1500; // ms: the characters typed within it are undone together

    private final AccessibilityService _service;
    private final KeyInput _keys;
    private final ArrayDeque<Edit> _undo = new ArrayDeque<>(); // the edits made from the computers (fields without key events)
    private final ArrayDeque<Edit> _redo = new ArrayDeque<>();
    private int _anchor = -1; // the fixed end of the selection made here (an app may give the ends sorted)
    private int _focus = -1; // its moving end

    // An edit of a field made from a computer: its text before and after (undone / done again by Ctrl + Z / Y)
    private static final class Edit {
        AccessibilityNodeInfo field;
        String before = "";
        int beforeAt = 0;
        String after = "";
        int afterAt = 0;
        long at = 0;
        boolean typing = false; // characters typed: grouped with the next ones
    }

    public TextFields(AccessibilityService service, KeyInput keys) {
        this._service = service;
        this._keys = keys;
    }

    // The focused text field (null: none, or not editable)
    private AccessibilityNodeInfo field() {
        AccessibilityNodeInfo node = this._service.findFocus(AccessibilityNodeInfo.FOCUS_INPUT);
        return node != null && node.isEditable() ? node : null;
    }

    public boolean editing() {return this.field() != null;}

    private static String textOf(AccessibilityNodeInfo node) {
        return node.getText() == null || node.isShowingHintText() ? "" : node.getText().toString();
    }

    // The ends of the selection {anchor, focus}: the ones set here while the field still has them (sorted by some apps)
    private int[] selection(AccessibilityNodeInfo node, int length) {
        int start = node.getTextSelectionStart();
        int end = node.getTextSelectionEnd();
        if (start < 0 || end < 0) {start = length; end = length;}
        start = Math.max(0, Math.min(start, length));
        end = Math.max(0, Math.min(end, length));
        if (this._anchor >= 0 && Math.min(this._anchor, this._focus) == Math.min(start, end) && Math.max(this._anchor, this._focus) == Math.max(start, end)) return new int[]{this._anchor, this._focus};
        return new int[]{start, end};
    }

    // The selection sorted {start, end}
    private int[] range(AccessibilityNodeInfo node, int length) {
        int[] s = this.selection(node, length);
        return new int[]{Math.min(s[0], s[1]), Math.max(s[0], s[1])};
    }

    private void select(AccessibilityNodeInfo node, int anchor, int focus) {
        Bundle selection = new Bundle();
        selection.putInt(AccessibilityNodeInfo.ACTION_ARGUMENT_SELECTION_START_INT, anchor);
        selection.putInt(AccessibilityNodeInfo.ACTION_ARGUMENT_SELECTION_END_INT, focus);
        node.performAction(AccessibilityNodeInfo.ACTION_SET_SELECTION, selection);
        this._anchor = anchor;
        this._focus = focus;
    }

    private void setText(AccessibilityNodeInfo node, String text, int cursor) {
        Bundle args = new Bundle();
        args.putCharSequence(AccessibilityNodeInfo.ACTION_ARGUMENT_SET_TEXT_CHARSEQUENCE, text);
        node.performAction(AccessibilityNodeInfo.ACTION_SET_TEXT, args);
        this.select(node, cursor, cursor);
    }

    // Text typed by a member: the real input of the field (Android 13+), else inserted at its cursor
    public void insert(String text) {
        AccessibilityNodeInfo node;
        String current;
        int[] s;

        if (this._keys.commit(text)) return;
        if ((node = this.field()) == null) return;
        current = textOf(node);
        s = this.range(node, current.length());
        this.edit(node, current.substring(0, s[0]) + text + current.substring(s[1]), s[0] + text.length(), text.length() == 1 && !text.equals("\n"));
    }

    // Backspace (Ctrl: the word before), the selection when there is one
    public void backspace(boolean word) {
        AccessibilityNodeInfo node = this.field();
        String current;
        int[] s;
        int start;

        if (node == null) return;
        current = textOf(node);
        s = this.range(node, current.length());
        start = s[0];
        if (s[0] == s[1]) start = word ? wordBefore(current, s[0]) : (s[0] > 0 ? current.offsetByCodePoints(s[0], -1) : 0);
        if (start == s[1]) return;
        this.edit(node, current.substring(0, start) + current.substring(s[1]), start, false);
    }

    // Delete (Ctrl: the word after), the selection when there is one
    public void deleteForward(boolean word) {
        AccessibilityNodeInfo node = this.field();
        String current;
        int[] s;
        int end;

        if (node == null) return;
        current = textOf(node);
        s = this.range(node, current.length());
        end = s[1];
        if (s[0] == s[1]) end = word ? wordAfter(current, s[1]) : (s[1] < current.length() ? current.offsetByCodePoints(s[1], 1) : s[1]);
        if (end == s[0]) return;
        this.edit(node, current.substring(0, s[0]) + current.substring(end), s[0], false);
    }

    public void paste() {this.recorded(AccessibilityNodeInfo.ACTION_PASTE);}

    public void cut() {this.recorded(AccessibilityNodeInfo.ACTION_CUT);}

    public void copy() {
        AccessibilityNodeInfo node = this._service.findFocus(AccessibilityNodeInfo.FOCUS_INPUT);
        if (node != null) node.performAction(AccessibilityNodeInfo.ACTION_COPY);
    }

    public void selectAll() {
        AccessibilityNodeInfo node = this.field();
        if (node != null) this.select(node, 0, textOf(node).length());
    }

    public boolean enter() {
        AccessibilityNodeInfo node = this._service.findFocus(AccessibilityNodeInfo.FOCUS_INPUT);
        if (node == null || !node.isEditable()) return false; // no text field
        // As the keyboard of the phone: a new line in a field of several lines (Shift / Ctrl + Enter too, never the send of
        // a chat), the action of a field of one line (Android 11+): send, search, go, next
        if (node.isMultiLine()) {this.insert("\n"); return true;}
        if (Build.VERSION.SDK_INT >= 30) node.performAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_IME_ENTER.getId());
        return true;
    }

    public void nextField(boolean back) {
        AccessibilityNodeInfo node = this._service.findFocus(AccessibilityNodeInfo.FOCUS_INPUT);
        AccessibilityNodeInfo next = node == null ? null : node.focusSearch(back ? android.view.View.FOCUS_BACKWARD : android.view.View.FOCUS_FORWARD);
        if (next != null) next.performAction(AccessibilityNodeInfo.ACTION_FOCUS);
    }

    // The arrows: a character, a word (Ctrl), a line (Up / Down); Shift selects; no text field: the d-pad (Android 13+)
    public boolean caret(int unit, int delta, boolean select) {
        AccessibilityNodeInfo node = this.field();
        String text;
        int[] s;
        int at;
        int to;

        if (node == null) return false;
        text = textOf(node);
        s = this.selection(node, text.length());
        at = s[1];
        if (!select && s[0] != s[1] && unit != BY_LINE) to = delta < 0 ? Math.min(s[0], s[1]) : Math.max(s[0], s[1]); // a selection: the caret to its side
        else if (unit == BY_WORD) to = delta < 0 ? wordBefore(text, at) : wordAfter(text, at);
        else if (unit == BY_LINE) to = lineMove(text, at, delta);
        else if (delta < 0) to = at > 0 ? text.offsetByCodePoints(at, -1) : 0;
        else to = at < text.length() ? text.offsetByCodePoints(at, 1) : at;
        this.select(node, select ? s[0] : to, to);
        return true;
    }

    // Home / End: the line, Ctrl: the whole text; Shift selects
    public void caretEdge(boolean end, boolean whole, boolean select) {
        AccessibilityNodeInfo node = this.field();
        String text;
        int[] s;
        int to;

        if (node == null) return;
        text = textOf(node);
        s = this.selection(node, text.length());
        if (whole) to = end ? text.length() : 0;
        else if (end) to = text.indexOf('\n', s[1]) < 0 ? text.length() : text.indexOf('\n', s[1]);
        else to = text.lastIndexOf('\n', s[1] - 1) + 1;
        this.select(node, select ? s[0] : to, to);
    }

    // Ctrl + Z: the last edit made from a computer, while the field still holds what it wrote (a change made on the phone
    // since ends the history: nothing undone blindly)
    public void undo() {
        AccessibilityNodeInfo node = this.field();
        Edit e = this._undo.peekLast();

        if (node == null || e == null) return;
        if (!sameField(e.field, node) || !textOf(node).equals(e.after)) {this._undo.clear(); this._redo.clear(); return;}
        this._undo.removeLast();
        this.setText(node, e.before, e.beforeAt);
        this._redo.addLast(e);
    }

    // Ctrl + Y, Ctrl + Shift + Z: the edit undone, done again
    public void redo() {
        AccessibilityNodeInfo node = this.field();
        Edit e = this._redo.peekLast();

        if (node == null || e == null) return;
        if (!sameField(e.field, node) || !textOf(node).equals(e.before)) {this._redo.clear(); return;}
        this._redo.removeLast();
        this.setText(node, e.after, e.afterAt);
        this._undo.addLast(e);
    }

    // The text of the field set, the edit kept to be undone
    private void edit(AccessibilityNodeInfo node, String next, int cursor, boolean typing) {
        String before = textOf(node);
        this.remember(node, before, this.range(node, before.length())[0], next, cursor, typing);
        this.setText(node, next, cursor);
    }

    // An action of the app on the field (paste, cut): its text read again after it, the edit kept to be undone
    private void recorded(int action) {
        AccessibilityNodeInfo node = this._service.findFocus(AccessibilityNodeInfo.FOCUS_INPUT);
        String before;
        String after;
        int at;

        if (node == null) return;
        before = textOf(node);
        at = this.range(node, before.length())[0];
        if (!node.performAction(action) || !node.isEditable() || !node.refresh()) return;
        after = textOf(node);
        if (!after.equals(before)) this.remember(node, before, at, after, this.range(node, after.length())[1], false);
    }

    private void remember(AccessibilityNodeInfo node, String before, int beforeAt, String after, int afterAt, boolean typing) {
        long now = SystemClock.uptimeMillis();
        Edit top = this._undo.peekLast();
        Edit e = new Edit();

        this._redo.clear();
        if (typing && top != null && top.typing && sameField(top.field, node) && now - top.at < TYPING_GROUP && before.equals(top.after)) {
            top.after = after;
            top.afterAt = afterAt;
            top.at = now;
            return;
        }
        e.field = node;
        e.before = before;
        e.beforeAt = beforeAt;
        e.after = after;
        e.afterAt = afterAt;
        e.at = now;
        e.typing = typing;
        this._undo.addLast(e);
        while (this._undo.size() > UNDO_DEPTH) this._undo.removeFirst();
    }

    private static boolean sameField(AccessibilityNodeInfo a, AccessibilityNodeInfo b) {
        if (a.equals(b)) return true;
        return a.getWindowId() == b.getWindowId() && a.getViewIdResourceName() != null && a.getViewIdResourceName().equals(b.getViewIdResourceName());
    }

    // ---------------------------------------------------------------- //
    // Words and lines of a text

    private static boolean wordCharacter(char c) {return Character.isLetterOrDigit(c) || c == '_';}

    // The start of the word before at (Ctrl + Left / Backspace): the spaces, then the letters or the other signs
    private static int wordBefore(String s, int at) {
        int i = at;
        boolean word;

        while (i > 0 && Character.isWhitespace(s.charAt(i - 1))) i--;
        word = i > 0 && wordCharacter(s.charAt(i - 1));
        while (i > 0 && !Character.isWhitespace(s.charAt(i - 1)) && wordCharacter(s.charAt(i - 1)) == word) i--;
        return i;
    }

    // The end of the word after at (Ctrl + Right / Delete)
    private static int wordAfter(String s, int at) {
        int i = at;
        boolean word;

        while (i < s.length() && Character.isWhitespace(s.charAt(i))) i++;
        word = i < s.length() && wordCharacter(s.charAt(i));
        while (i < s.length() && !Character.isWhitespace(s.charAt(i)) && wordCharacter(s.charAt(i)) == word) i++;
        return i;
    }

    // The same column on the line before / after (the lines of the text: a long one wrapped on the screen is one line)
    private static int lineMove(String text, int at, int delta) {
        int start = text.lastIndexOf('\n', at - 1) + 1;
        int column = at - start;
        int end;
        int nextEnd;

        if (delta < 0) {
            if (start == 0) return 0;
            return Math.min(text.lastIndexOf('\n', start - 2) + 1 + column, start - 1);
        }
        end = text.indexOf('\n', at);
        if (end < 0) return text.length();
        nextEnd = text.indexOf('\n', end + 1);
        return Math.min(end + 1 + column, nextEnd < 0 ? text.length() : nextEnd);
    }
}
