/*
 * The screen of the phone in the layout of the network, shared by the two services that lend it:
 *  - OverlayService (phantom): the cursors of the members drawn over the apps with their name, nothing touched
 *    ("Display over other apps" only: no Accessibility, nothing blocked by Play Protect)
 *  - ScreenService (Accessibility): the same, and their clicks / drags / scrolls / text become touches (Actions)
 * It links to the device of the pad (role "screen"), or takes the events of the node of the phone when the phone is a
 * member itself (NodeService), tells the size of the screen, keeps the cursors and draws them.
*/
package io.github.tsukini22.xmouse;

import io.github.tsukini22.xmouse.net.WsClient;

import io.github.tsukini22.xmouse.screen.Actions;
import io.github.tsukini22.xmouse.screen.KeyTranslator;
import io.github.tsukini22.xmouse.screen.WheelFinger;

import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PixelFormat;
import android.graphics.RectF;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.util.DisplayMetrics;
import android.view.View;
import android.view.WindowManager;
import android.widget.Toast;

import io.github.tsukini22.xmouse.core.Json;
import io.github.tsukini22.xmouse.core.Node;

import org.json.JSONObject;

import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.Set;

final class ScreenLink {
    private static final long[] RECONNECT = {1000, 2000, 4000, 8000, 15000}; // ms
    private static final long IDLE_HIDE = 3000; // ms a cursor stays drawn without moving
    private static final long IDLE_FADE = 600; // ms of its fade out (a click alone never brings it back)
    private static final long KEEP_ON = 300000; // ms the screen stays on after the last input of a cursor (else Android turns it off and locks it under the cursor)

    private final Context _context;
    private final Actions _actions;
    private final int _windowType;
    private final Handler _ui = new Handler(Looper.getMainLooper());
    private final Map<String, Cursor> _cursors = new LinkedHashMap<>();
    private final Set<String> _told = new HashSet<>(); // members told that this phone only shows their cursor
    private WsClient _ws;
    private CursorView _view;
    private WindowManager.LayoutParams _params; // of the overlay (keep the screen on)
    private boolean _keepOn = false;
    private float _density = 1;
    private int _tries = 0;
    private String _linkKey = ""; // the device and the token the link was opened with (a new pairing opens it again)
    private final Runnable _reconnect = this::connect;
    private boolean _stopped = false;
    private boolean _local = false; // the phone is a member: the events come from its node
    private final WheelFinger _wheel;
    private final KeyTranslator _keys;
    private static volatile ScreenLink _active; // the screen lent now (the node gives it its events)

    // A foreign cursor on this screen
    private static final class Cursor {
        String name = "";
        int color = Color.rgb(61, 220, 151);
        float x;
        float y;
        boolean down = false; // its left button held: a finger on the screen
        long moved = SystemClock.uptimeMillis(); // last move: a still cursor fades out
    }

    ScreenLink(Context context, Actions actions, int windowType) {
        this._context = context;
        this._actions = actions;
        this._wheel = new WheelFinger(context, actions, id -> {
            Cursor c = this._cursors.get(id);
            return c == null ? null : new float[]{c.x, c.y};
        });
        this._keys = new KeyTranslator(context, actions, this::actions);
        this._windowType = windowType;
    }

    // ---------------------------------------------------------------- //
    // Life cycle

    static ScreenLink active() {return _active;}

    // The pairing changed (another device paired, a token given back by the pad page): the screen goes to that device now,
    // never left on the device before nor given up (a link that had no token waited for the service to start again)
    static void pairingChanged() {
        ScreenLink link = _active;
        if (link != null) link._ui.post(link::relink);
    }

    private void relink() {
        String token = this.prefs().getString("token", "");
        WsClient old = this._ws;

        if (this._stopped || this._local || token.isEmpty() || (this.prefs().getString("host", "") + "|" + token).equals(this._linkKey)) return;
        this._ui.removeCallbacks(this._reconnect);
        this._ws = null;
        if (old != null) old.close();
        this._tries = 0;
        this.connect();
    }

    void start() {
        this._stopped = false;
        this._density = this._context.getResources().getDisplayMetrics().density;
        this.addOverlay();
        _active = this;
        Node node = NodeService.node();
        this._local = node != null && node.joined(); // a member: its own network; else the computer its touchpad is paired with
        if (this._local) this.sendScreen(); // a member: its node publishes the screen
        else this.connect();
    }

    // An event of the node of the phone (a member itself): the same json as the screen of a pad
    void onLocalEvent(Map<String, Object> event) {
        if (this._local && !this._stopped) this.onMessage(Json.write(event));
    }

    void stop() {
        Node node = NodeService.node();
        if (this._local && node != null) node.setScreen(0, 0, 1);
        this._wheel.up();
        if (this._actions != null) for (Cursor c: this._cursors.values()) if (c.down) this._actions.touch(Actions.TOUCH_UP, c.x, c.y);
        if (_active == this) _active = null;
        this._stopped = true;
        this._ui.removeCallbacks(this._keepOff);
        if (this._ws != null) this._ws.close();
        this._ws = null;
        if (this._view != null) {
            try {
                ((WindowManager) this._context.getSystemService(Context.WINDOW_SERVICE)).removeView(this._view);
            } catch (Exception e) {
                // already gone
            }
        }
        this._view = null;
    }

    // Rotated / resized: the layout gets the new size
    void screenChanged() {
        this._density = this._context.getResources().getDisplayMetrics().density;
        this.sendScreen();
    }

    // ---------------------------------------------------------------- //
    // Link

    private SharedPreferences prefs() {return this._context.getSharedPreferences(MainActivity.PREFS, Context.MODE_PRIVATE);}

    // Private mode (setting of the app): the cursors of the others pass over this screen, nothing is touched
    private boolean privateMode() {return this.prefs().getBoolean("private", false);}

    private Actions actions() {return this.privateMode() ? null : this._actions;}

    private void connect() {
        final String origin = this.prefs().getString("host", "");
        final String fp = this.prefs().getString("fp", "");
        final String token = this.prefs().getString("token", "");
        if (this._stopped || this._local) return;
        if (origin.isEmpty() || token.isEmpty()) {
            this._ui.post(() -> Toast.makeText(this._context, "xmouse: pair the app with a device first", Toast.LENGTH_LONG).show());
            return;
        }
        android.net.Uri uri = android.net.Uri.parse(origin);
        final WsClient[] self = new WsClient[1]; // a link replaced by a new pairing: its last events and its close ignored
        this._linkKey = origin + "|" + token;
        self[0] = new WsClient(uri.getHost(), uri.getPort() > 0 ? uri.getPort() : 47900, "/padws", fp, new WsClient.Listener() {
            @Override public void onOpen() {
                ScreenLink.this._tries = 0;
                if (self[0] == ScreenLink.this._ws) ScreenLink.this.send(json("t", "hello", "token", token, "role", "screen"));
            }

            @Override public void onText(String text) {
                ScreenLink.this._ui.post(() -> {if (self[0] == ScreenLink.this._ws) ScreenLink.this.onMessage(text);});
            }

            @Override public void onClose(String reason) {
                ScreenLink.this._ui.post(() -> {
                    if (self[0] != ScreenLink.this._ws) return;
                    ScreenLink.this._cursors.clear();
                    if (ScreenLink.this._view != null) ScreenLink.this._view.postInvalidateOnAnimation();
                    if (ScreenLink.this._stopped) return;
                    // The touch link of this phone took the screen: the phantom one gives way (never two links taking turns)
                    if ("replaced".equals(reason) && ScreenLink.this._actions == null && ScreenLink.this._context instanceof android.app.Service) {
                        ((android.app.Service) ScreenLink.this._context).stopSelf();
                        return;
                    }
                    long wait = RECONNECT[Math.min(ScreenLink.this._tries++, RECONNECT.length - 1)];
                    ScreenLink.this._ui.postDelayed(ScreenLink.this._reconnect, wait);
                });
            }
        });
        this._ws = self[0];
        this._ws.start();
    }

    private void send(JSONObject o) {
        Node node = NodeService.node();
        if (this._local && node != null) {
            if (o.optString("t").equals("screen")) node.setScreen(o.optInt("w"), o.optInt("h"), o.optDouble("scale", 1));
            else if (o.optString("t").equals("access")) node.tell(o.optString("id"), o.optString("text"));
            return;
        }
        if (this._ws != null) this._ws.send(o.toString());
    }

    static JSONObject json(Object... pairs) {
        JSONObject o = new JSONObject();
        try {
            for (int i = 0; i + 1 < pairs.length; i += 2) o.put((String) pairs[i], pairs[i + 1]);
        } catch (Exception e) {
            // keys are strings
        }
        return o;
    }

    // Logical size of the screen (dp): the cursors of the members move at the same speed as on a desktop
    @SuppressWarnings("deprecation")
    private void sendScreen() {
        DisplayMetrics m = new DisplayMetrics();
        ((WindowManager) this._context.getSystemService(Context.WINDOW_SERVICE)).getDefaultDisplay().getRealMetrics(m);
        this.send(json("t", "screen", "w", Math.round(m.widthPixels / m.density), "h", Math.round(m.heightPixels / m.density), "scale", (double) m.density, "on", true, "touch", this._actions != null));
    }

    private void onMessage(String text) {
        JSONObject o;
        try {
            o = new JSONObject(text);
        } catch (Exception e) {
            return;
        }
        String type = o.optString("t");
        String id = o.optString("id");
        switch (type) {
            case "enter": case "pointer": case "button": case "wheel": case "key": case "text": this.used(); break;
            default: break;
        }
        switch (type) {
            case "welcome":
                this.sendScreen();
                break;
            case "error":
                Toast.makeText(this._context, "xmouse: " + o.optString("text"), Toast.LENGTH_LONG).show();
                break;
            case "enter": {
                Cursor c = new Cursor();
                c.name = o.optString("name");
                try {c.color = Color.parseColor(o.optString("color", "#3ddc97"));} catch (Exception e) { /* default */ }
                c.x = o.optInt("x") * this._density;
                c.y = o.optInt("y") * this._density;
                this._cursors.put(id, c);
                this.wakeFade();
                break;
            }
            case "leave": {
                Cursor gone = this._cursors.remove(id);
                if (gone != null && gone.down && this.actions() != null) this._actions.touch(Actions.TOUCH_UP, gone.x, gone.y); // its finger lifted where it left
                if (id.equals(this._wheel.by())) this._wheel.up();
                if (this._cursors.isEmpty()) {
                    this._ui.removeCallbacks(this._keepOff);
                    this.keepOn(false); // no cursor: the timeout of Android
                    this._keys.release();
                }
                break;
            }
            case "pointer": {
                Cursor c = this._cursors.get(id);
                if (c == null) break;
                c.x = o.optInt("x") * this._density;
                c.y = o.optInt("y") * this._density;
                c.moved = SystemClock.uptimeMillis();
                if (c.down && this.actions() != null) this._actions.touch(Actions.TOUCH_MOVE, c.x, c.y); // the finger follows the cursor as it moves
                this.wakeFade();
                break;
            }
            case "button":
                this.onButton(id, o);
                break;
            case "wheel":
                this.onWheel(id, o.optInt("dx"), o.optInt("dy"));
                break;
            case "key":
                this.onKeyEvent(id, o);
                break;
            case "clip": // the clipboard of the computer, to paste here
                try {
                    android.content.ClipboardManager clipboard = (android.content.ClipboardManager) this._context.getSystemService(Context.CLIPBOARD_SERVICE);
                    if (clipboard != null) clipboard.setPrimaryClip(android.content.ClipData.newPlainText("xmouse", o.optString("text")));
                } catch (Exception e) {
                    // the clipboard refused (a work profile): nothing to paste
                }
                break;
            case "text":
                if (this.actions() != null) this.actions().insert(o.optString("text"));
                break;
            default:
                break;
        }
        if (this._view != null) this._view.postInvalidateOnAnimation();
    }

    // ---------------------------------------------------------------- //
    // Input of the foreign cursors

    private void onButton(String id, JSONObject o) {
        Cursor c = this._cursors.get(id);
        int b = o.optInt("b");
        boolean down = o.optBoolean("down");
        if (c == null) return;
        if (o.has("x")) {c.x = o.optInt("x") * this._density; c.y = o.optInt("y") * this._density;}
        if (this.actions() == null) {
            // Phantom / private mode: the click is only shown; the member is told once why nothing happens
            c.down = down;
            if (down && this._told.add(id)) {
                this.send(json("t", "access", "id", id, "text", this.privateMode() ? "private mode: your cursor passes over this phone without acting"
                    : "this phone only shows your cursor (turn on its Accessibility service \"xmouse screen\" to let it touch)"));
                if (!this.privateMode()) Toast.makeText(this._context, "xmouse: " + (java.util.Locale.getDefault().getLanguage().equals("fr")
                    ? "les clics ne font rien ici : xmouse > Cet écran dans la disposition > Les laisser toucher"
                    : "the clicks do nothing here: xmouse > This screen in the layout > Let them touch"), Toast.LENGTH_LONG).show();
            }
            return;
        }
        if (b == 3) {if (down) this._actions.back(); return;} // back button of the mouse
        if (b == 1 || b == 4) return; // middle, forward: Android has none (never a touch by mistake)
        // Never on the touchpad of this app: the cursor may be the one it drives, each tap clicked there again without end
        if (down && (b == 0 || b == 2) && !c.down && this._actions.ownTouchpadAt(c.x, c.y)) return;
        if (b == 2) {if (down) this._actions.longPress(c.x, c.y); return;} // right button: a long press at once (the context menu of Android)
        // Left button: a finger, put and lifted with the button, its moves sent as they come: a drag follows the cursor,
        // a long press lasts what the button is held, a quick click is a tap
        if (down) {
            this._wheel.up(); // the finger of the wheel lifted first: one finger at a time
            c.down = true;
            this._actions.touch(Actions.TOUCH_DOWN, c.x, c.y);
            return;
        }
        if (!c.down) return;
        c.down = false;
        this._actions.touch(Actions.TOUCH_UP, c.x, c.y);
    }

    // The view is drawn again when the next still cursor starts to fade (nothing else would redraw it)
    private final Runnable _fadeWake = () -> {if (this._view != null) this._view.postInvalidateOnAnimation();};

    private void wakeFade() {
        this._ui.removeCallbacks(this._fadeWake);
        this._ui.postDelayed(this._fadeWake, IDLE_HIDE + 16);
    }

    private static float idleAlpha(Cursor c, long now) {
        long idle = now - c.moved;
        if (c.down || idle < IDLE_HIDE) return 1f;
        return Math.max(0f, 1f - (float) (idle - IDLE_HIDE) / IDLE_FADE);
    }

    // Page Up / Down: a swipe of most of the screen at the cursor (or the middle of the screen)
    // The wheel: Ctrl + wheel zooms, else the finger of the wheel scrolls
    private void onWheel(String id, int dx, int dy) {
        Cursor c = this._cursors.get(id);

        if (c == null || this.actions() == null) return;
        if (this._keys.ctrl() && dy != 0) {this._wheel.up(); this._keys.zoom(c.x, c.y, dy > 0 ? 1 : -1, Math.abs(dy)); return;}
        if (c.down) return; // a button holds the finger: never a second one
        this._wheel.turn(id, c.x, c.y, dx, dy);
    }

    // A key of a cursor, at its place (else the middle of the screen)
    private void onKeyEvent(String id, JSONObject o) {
        Cursor c = this._cursors.get(id);
        DisplayMetrics m = this._context.getResources().getDisplayMetrics();
        this._keys.onKeyEvent(c != null ? c.x : m.widthPixels / 2f, c != null ? c.y : m.heightPixels / 2f, o.optString("code"), o.optString("char"), o.optBoolean("down"));
    }

    // ---------------------------------------------------------------- //
    // Overlay

    private void addOverlay() {
        WindowManager.LayoutParams params = new WindowManager.LayoutParams(
            WindowManager.LayoutParams.MATCH_PARENT, WindowManager.LayoutParams.MATCH_PARENT,
            this._windowType,
            WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE | WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
            PixelFormat.TRANSLUCENT);
        this._view = new CursorView(this._context);
        this._params = params;
        ((WindowManager) this._context.getSystemService(Context.WINDOW_SERVICE)).addView(this._view, params);
    }

    // A cursor drives this screen from a computer: the screen stays on (no touch on the phone resets its timeout),
    // until KEEP_ON after its last input or its leave, then the timeout of Android again
    private final Runnable _keepOff = () -> this.keepOn(false);

    private void used() {
        this._ui.removeCallbacks(this._keepOff);
        this._ui.postDelayed(this._keepOff, KEEP_ON);
        this.keepOn(true);
    }

    private void keepOn(boolean on) {
        if (on == this._keepOn || this._view == null || this._params == null) return;
        if (on) this._params.flags |= WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON;
        else this._params.flags &= ~WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON;
        try {
            ((WindowManager) this._context.getSystemService(Context.WINDOW_SERVICE)).updateViewLayout(this._view, this._params);
            this._keepOn = on;
        } catch (Exception e) {
            // the overlay is gone
        }
    }

    // The cursors of the members: an arrow in their color and their name
    private final class CursorView extends View {
        private final Paint _fill = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint _border = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint _text = new Paint(Paint.ANTI_ALIAS_FLAG);

        CursorView(Context context) {
            super(context);
            this._border.setStyle(Paint.Style.STROKE);
            this._border.setColor(Color.WHITE);
            this._text.setColor(Color.WHITE);
            this._text.setFakeBoldText(true);
        }

        @Override
        protected void onDraw(Canvas canvas) {
            float s = ScreenLink.this._density;
            int[] location = new int[2];
            this.getLocationOnScreen(location); // the overlay may start below the status bar: cursors are in screen pixels
            this._border.setStrokeWidth(1.5f * s);
            this._text.setTextSize(12 * s);
            long now = SystemClock.uptimeMillis();
            boolean fading = false;
            for (Cursor c: ScreenLink.this._cursors.values()) {
                float alpha = idleAlpha(c, now);
                float x = c.x - location[0];
                float y = c.y - location[1];
                if (alpha <= 0f) continue;
                fading = fading || alpha < 1f;
                Path arrow = new Path();
                arrow.moveTo(x, y);
                arrow.lineTo(x, y + 17 * s);
                arrow.lineTo(x + 4.4f * s, y + 13 * s);
                arrow.lineTo(x + 7.6f * s, y + 19.4f * s);
                arrow.lineTo(x + 10.2f * s, y + 18.2f * s);
                arrow.lineTo(x + 7.1f * s, y + 12 * s);
                arrow.lineTo(x + 12.6f * s, y + 12 * s);
                arrow.close();
                this._fill.setColor(c.color);
                this._fill.setAlpha(Math.round(255 * alpha));
                this._border.setAlpha(Math.round(255 * alpha));
                this._text.setAlpha(Math.round(255 * alpha));
                canvas.drawPath(arrow, this._fill);
                canvas.drawPath(arrow, this._border);
                if (c.down) canvas.drawCircle(x, y, 10 * s, this._border);
                float w = this._text.measureText(c.name) + 14 * s;
                RectF pill = new RectF(x + 14 * s, y + 20 * s, x + 14 * s + w, y + 38 * s);
                canvas.drawRoundRect(pill, 9 * s, 9 * s, this._fill);
                canvas.drawText(c.name, pill.left + 7 * s, pill.bottom - 5 * s, this._text);
            }
            if (fading) this.postInvalidateOnAnimation(); // the next frame of the fade
        }
    }
}
