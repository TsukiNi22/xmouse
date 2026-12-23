/*
 * The screen of the phone in the layout, with touches (Accessibility service): the cursors of the members drawn over
 * the apps (ScreenLink) and their clicks, drags, scrolls, keys and text turned into touches, key events and actions.
 * Enabled by the person in the Accessibility settings, off at any time; it replaces the phantom OverlayService.
 * A focused text field (Android 13+) gets the real key events through the input method of the service: every key and
 * shortcut of the app works there (Ctrl + arrows, Ctrl + Z, Ctrl + R, F5...); elsewhere the keys become actions.
*/
package io.github.tsukini22.xmouse.screen;

import android.accessibilityservice.AccessibilityService;
import android.accessibilityservice.AccessibilityService.GestureResultCallback;
import android.accessibilityservice.GestureDescription;
import android.graphics.Path;
import android.graphics.Rect;
import android.os.Handler;
import android.os.Looper;
import android.util.DisplayMetrics;
import android.view.accessibility.AccessibilityNodeInfo;
import android.view.accessibility.AccessibilityWindowInfo;

import java.util.ArrayDeque;

// The fingers drawn on the screen: gestures, the live finger, swipes, scrolls of the list under a point
public final class TouchGestures {
    public static final int TOUCH_DOWN = 0; // a finger put on the screen
    public static final int TOUCH_MOVE = 1; // it moved (sent as it comes, never replayed at the end)
    public static final int TOUCH_UP = 2; // lifted
    public static final int TOUCH_STEP = 3; // it moved, in a piece of its own (never merged with the moves after it)
    private static final long TOUCH_PIECE = 16; // ms of a piece of the path of a live finger (a frame)
    private static final long SWIPE_HOLD = 120; // ms a swipe stays still at its end (the content stops there, never flung)
    private static final long LONG_PRESS = 650; // ms of a long press (the context menu of Android)
    private static final int EDGE_SCROLLS = 40; // pages scrolled at most to reach the top / bottom of a list
    private static final long EDGE_SCROLL_DELAY = 60; // ms between two of them (the list lays out its next page)

    private final AccessibilityService _service;
    private final Handler _ui = new Handler(Looper.getMainLooper());
    private final ArrayDeque<float[]> _touches = new ArrayDeque<>(); // {kind, x, y} of the live finger, not dispatched yet
    private GestureDescription.StrokeDescription _finger; // the live finger down now (null: none)
    private float _fingerX;
    private float _fingerY;
    private boolean _dispatching = false; // a piece of the finger is on its way (the next one waits: it would cancel it)

    public TouchGestures(AccessibilityService service) {this._service = service;}

    // The service stops: the finger is forgotten
    public void clear() {
        this._touches.clear();
        this._finger = null;
    }

    public void gesture(Path path, long duration) {
        try {
            GestureDescription.StrokeDescription stroke = new GestureDescription.StrokeDescription(path, 0, Math.max(1, duration));
            this._service.dispatchGesture(new GestureDescription.Builder().addStroke(stroke).build(), null, null);
        } catch (Exception e) {
            // a stroke out of the screen: ignored
        }
    }

    // A live finger: each piece of its path dispatched as it comes (a continued stroke of a frame), the next one when the
    // last is done (a new gesture would cancel it); the moves queued meanwhile go in one piece (never behind the cursor)
    public void touch(int kind, float x, float y) {
        this._touches.add(new float[]{kind, Math.max(0, x), Math.max(0, y)});
        if (!this._dispatching) this.nextPiece();
    }

    private void nextPiece() {
        float[] op = this._touches.peek();
        Path path = new Path();
        GestureDescription.StrokeDescription stroke;
        boolean held;

        if (op == null) {this._dispatching = false; return;}
        if (op[0] == TOUCH_DOWN && this._finger != null) op = new float[]{TOUCH_UP, this._fingerX, this._fingerY}; // one finger at a time: the last one lifted first
        else this._touches.poll();
        if (op[0] != TOUCH_DOWN && this._finger == null) {this.nextPiece(); return;} // the moves of a finger the screen took back: dropped
        if (op[0] == TOUCH_DOWN) {
            path.moveTo(op[1], op[2]);
            this._fingerX = op[1];
            this._fingerY = op[2];
            held = true;
        } else {
            held = op[0] != TOUCH_UP;
            path.moveTo(this._fingerX, this._fingerY);
            this.lineTo(path, op[1], op[2]);
            while (op[0] != TOUCH_STEP && held && this._touches.peek() != null && this._touches.peek()[0] != TOUCH_DOWN && this._touches.peek()[0] != TOUCH_STEP) {
                float[] next = this._touches.poll();
                this.lineTo(path, next[1], next[2]);
                held = next[0] != TOUCH_UP;
            }
        }
        try {
            stroke = op[0] == TOUCH_DOWN ? new GestureDescription.StrokeDescription(path, 0, TOUCH_PIECE, true) : this._finger.continueStroke(path, 0, TOUCH_PIECE, held);
        } catch (Exception e) {
            this.fingerLost();
            return;
        }
        this.dispatchPiece(stroke, held);
    }

    private void dispatchPiece(GestureDescription.StrokeDescription stroke, boolean held) {
        boolean sent;

        this._finger = stroke;
        this._dispatching = true;
        try {
            sent = this._service.dispatchGesture(new GestureDescription.Builder().addStroke(stroke).build(), new GestureResultCallback() {
                @Override
                public void onCompleted(GestureDescription gesture) {
                    if (!held) TouchGestures.this._finger = null;
                    TouchGestures.this.nextPiece();
                }

                @Override
                public void onCancelled(GestureDescription gesture) {
                    TouchGestures.this.fingerLost();
                }
            }, null);
        } catch (Exception e) {
            sent = false;
        }
        if (!sent) this.fingerLost();
    }

    // Another gesture (a touch of the person, a pinch) took the screen: the finger is up, its next moves are dropped
    private void fingerLost() {
        this._finger = null;
        while (this._touches.peek() != null && this._touches.peek()[0] != TOUCH_DOWN) this._touches.poll();
        this._dispatching = false;
        if (!this._touches.isEmpty()) this.nextPiece();
    }

    private void lineTo(Path path, float x, float y) {
        if (x == this._fingerX && y == this._fingerY) return;
        path.lineTo(x, y);
        this._fingerX = x;
        this._fingerY = y;
    }

    // A finger drawn from (x, y) by (dx, dy), still at its end before it lifts: the content moves by that much, never flung
    public void swipe(float x, float y, float dx, float dy, long duration) {
        Path move = new Path();
        Path still = new Path();
        float tx = Math.max(0, x + dx);
        float ty = Math.max(0, y + dy);

        move.moveTo(Math.max(0, x), Math.max(0, y));
        move.lineTo(tx, ty);
        still.moveTo(tx, ty);
        try {
            GestureDescription.StrokeDescription first = new GestureDescription.StrokeDescription(move, 0, Math.max(1, duration), true);
            GestureDescription.StrokeDescription end = first.continueStroke(still, 0, SWIPE_HOLD, false);
            this._service.dispatchGesture(new GestureDescription.Builder().addStroke(first).build(), new GestureResultCallback() {
                @Override
                public void onCompleted(GestureDescription gesture) {
                    TouchGestures.this._service.dispatchGesture(new GestureDescription.Builder().addStroke(end).build(), null, null);
                }
            }, null);
        } catch (Exception e) {
            // a stroke out of the screen: ignored
        }
    }

    public void longPress(float x, float y) {
        Path path = new Path();
        path.moveTo(Math.max(0, x), Math.max(0, y));
        this.gesture(path, LONG_PRESS);
    }

    public void pinch(float x, float y, float from, float to, long duration) {
        try {
            Path left = new Path();
            Path right = new Path();
            left.moveTo(Math.max(0, x - from), y);
            left.lineTo(Math.max(0, x - to), y);
            right.moveTo(x + from, y);
            right.lineTo(x + to, y);
            this._service.dispatchGesture(new GestureDescription.Builder()
                .addStroke(new GestureDescription.StrokeDescription(left, 0, Math.max(1, duration)))
                .addStroke(new GestureDescription.StrokeDescription(right, 0, Math.max(1, duration)))
                .build(), null, null);
        } catch (Exception e) {
            // a stroke out of the screen: ignored
        }
    }

    // PageUp / PageDown: the list under (x, y) by a page (its own scroll), else a finger that pushes most of a screen;
    // to its edge (Home / End outside a field): page after page up to its top / bottom
    public void scroll(float x, float y, int direction, boolean toEdge) {
        AccessibilityNodeInfo list = this.scrollableAt(Math.round(x), Math.round(y));
        int action = direction < 0 ? AccessibilityNodeInfo.ACTION_SCROLL_BACKWARD : AccessibilityNodeInfo.ACTION_SCROLL_FORWARD;
        DisplayMetrics m = this._service.getResources().getDisplayMetrics();
        float span = m.heightPixels * 0.6f;

        if (list != null && list.performAction(action)) {
            if (toEdge) this.scrollOn(list, action, EDGE_SCROLLS - 1);
            return;
        }
        this.swipe(x, m.heightPixels / 2f + direction * span / 2f, 0, -direction * span, 300);
    }

    private void scrollOn(AccessibilityNodeInfo list, int action, int left) {
        if (left <= 0) return;
        this._ui.postDelayed(() -> {if (list.refresh() && list.performAction(action)) this.scrollOn(list, action, left - 1);}, EDGE_SCROLL_DELAY);
    }

    // The root of the window a touch at (x, y) goes to: the top one there (the overlays of the cursors let it through)
    // The touchpad of this app (its page in a WebView) is the top window under (x, y)
    public boolean ownTouchpadAt(float x, float y) {
        AccessibilityNodeInfo root = this.windowAt(Math.round(x), Math.round(y));

        return root != null && this._service.getPackageName().contentEquals(root.getPackageName() == null ? "" : root.getPackageName()) && hasWebView(root, 0);
    }

    private static boolean hasWebView(AccessibilityNodeInfo node, int depth) {
        AccessibilityNodeInfo child;

        if (node == null || depth > 6) return false;
        if ("android.webkit.WebView".contentEquals(node.getClassName() == null ? "" : node.getClassName())) return true;
        for (int i = 0; i < node.getChildCount(); i++) {
            child = node.getChild(i);
            if (hasWebView(child, depth + 1)) return true;
        }
        return false;
    }

    private AccessibilityNodeInfo windowAt(int x, int y) {
        Rect bounds = new Rect();

        try {
            for (AccessibilityWindowInfo window: this._service.getWindows()) {
                window.getBoundsInScreen(bounds);
                if (window.getType() == AccessibilityWindowInfo.TYPE_ACCESSIBILITY_OVERLAY || !bounds.contains(x, y)) continue;
                return window.getRoot();
            }
            return this._service.getRootInActiveWindow();
        } catch (Exception e) {
            return null; // a window gone meanwhile
        }
    }

    // The deepest list that scrolls under (x, y)
    private AccessibilityNodeInfo scrollableAt(int x, int y) {return scrollableIn(this.windowAt(x, y), x, y, 0);}

    private static AccessibilityNodeInfo scrollableIn(AccessibilityNodeInfo node, int x, int y, int depth) {
        Rect bounds = new Rect();
        AccessibilityNodeInfo found;

        if (node == null || depth > 48) return null;
        node.getBoundsInScreen(bounds);
        if (!bounds.contains(x, y)) return null;
        for (int i = node.getChildCount() - 1; i >= 0; i--) { // the last child is drawn on top
            found = scrollableIn(node.getChild(i), x, y, depth + 1);
            if (found != null) return found;
        }
        return node.isScrollable() ? node : null;
    }

    // Reload (F5, Ctrl + R outside a text field): the pull down of a finger at the cursor from the upper part of the
    // screen (the apps that reload by a pull, at the top of their content)
    public void refresh(float x, float y) {
        DisplayMetrics m = this._service.getResources().getDisplayMetrics();
        this.swipe(x, m.heightPixels * 0.25f, 0, m.heightPixels * 0.4f, 350);
    }
}
