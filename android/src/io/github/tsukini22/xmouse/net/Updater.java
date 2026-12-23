/*
 * xmouse android application:
 *  - home: this phone in a network like a computer (NodeService: a member and a server itself, it creates a network
 *    shown as a QR code / code, joins one, disconnects, leaves; its touchpad drives its own cursor across the devices,
 *    its screen is lent to the layout; its settings)
 *  - the touchpad of one computer (paired, without the phone in its network): the /pad page of the device in a WebView, with
 *  - the device taken from its QR code / link (https://host:port/pad?code=..&fp=..): the fp pins its certificate, every
 *    TLS error is accepted ONLY for that exact certificate
 *  - a bridge for the page (XmouseAndroid): the token of the pad shared with the screen service, the screen lent
 *  - updates: the xmouse website (gh-pages app/version.json, its sha256) and the device of the network, the newest one,
 *    installed with the PackageInstaller
 *  - a QR code scanner (assets/scan.html on a local https origin, the camera given to it only)
*/
package io.github.tsukini22.xmouse.net;

import android.app.Activity;
import android.app.AlertDialog;
import android.app.PendingIntent;
import android.content.Intent;
import android.content.pm.PackageInstaller;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.widget.Toast;

import io.github.tsukini22.xmouse.InstallReceiver;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.URL;
import java.security.MessageDigest;
import java.util.Locale;
import java.util.function.BinaryOperator;
import java.util.function.Supplier;

import javax.net.ssl.HttpsURLConnection;

// The newest app, from the xmouse website or a computer of the network, downloaded and installed over this one
public final class Updater {
    private static final String PAGES = "https://tsukini22.github.io/xmouse/app/"; // the app on the xmouse website (version.json, xmouse.apk)

    private final Activity _activity;
    private final Handler _ui = new Handler(Looper.getMainLooper());
    private final String _version; // of this app
    private final Supplier<String[]> _device; // {url, pin} of the computer that carries the app, null: none
    private final BinaryOperator<String> _tr; // (english, french) -> the one of the phone

    public Updater(Activity activity, String version, Supplier<String[]> device, BinaryOperator<String> tr) {
        this._activity = activity;
        this._version = version;
        this._device = device;
        this._tr = tr;
    }

    // x.y.z.n compared number by number
    private static int compareVersions(String a, String b) {
        String[] x = a.split("\\.");
        String[] y = b.split("\\.");
        for (int i = 0; i < Math.max(x.length, y.length); ++i) {
            long p = 0;
            long q = 0;
            try {p = i < x.length ? Long.parseLong(x[i].replaceAll("[^0-9]", "")) : 0;} catch (Exception e) { /* 0 */ }
            try {q = i < y.length ? Long.parseLong(y[i].replaceAll("[^0-9]", "")) : 0;} catch (Exception e) { /* 0 */ }
            if (p != q) return p < q ? -1 : 1;
        }
        return 0;
    }

    public static byte[] readAll(InputStream in, int max) throws Exception {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        byte[] buffer = new byte[65536];
        for (int n; (n = in.read(buffer)) > 0;) {
            out.write(buffer, 0, n);
            if (out.size() > max) throw new Exception("too big");
        }
        return out.toByteArray();
    }

    // The newest of the xmouse website (independent of any device) and the device; the same version: the device (LAN)
    public void checkUpdate(boolean asked) {
        final String[] device = this._device.get();
        new Thread(() -> {
            String fromDevice = "";
            String fromPages = "";
            String sha256 = "";
            if (device != null) {
                try {
                    HttpsURLConnection c = Pinned.open(device[0] + "/app/version", device[1]);
                    if (c.getResponseCode() == 200) {
                        try (InputStream in = c.getInputStream()) {fromDevice = new String(readAll(in, 64), "UTF-8").trim();}
                    }
                    c.disconnect();
                } catch (Exception e) {
                    fromDevice = "";
                }
            }
            try {
                HttpsURLConnection c = (HttpsURLConnection) new URL(PAGES + "version.json").openConnection();
                c.setConnectTimeout(Pinned.TIMEOUT);
                c.setReadTimeout(Pinned.TIMEOUT);
                c.setUseCaches(false);
                if (c.getResponseCode() == 200) {
                    try (InputStream in = c.getInputStream()) {
                        org.json.JSONObject o = new org.json.JSONObject(new String(readAll(in, 4096), "UTF-8"));
                        fromPages = o.optString("version", "");
                        sha256 = o.optString("sha256", "").toLowerCase(Locale.ROOT);
                    }
                }
                c.disconnect();
            } catch (Exception e) {
                fromPages = "";
            }
            final boolean pages = !fromPages.isEmpty() && sha256.length() == 64 && (fromDevice.isEmpty() || compareVersions(fromPages, fromDevice) > 0);
            final String latest = pages ? fromPages : fromDevice;
            final String hash = sha256;
            this._ui.post(() -> {
                if (latest.isEmpty() || compareVersions(latest, this._version) <= 0) {
                    if (asked) Toast.makeText(this._activity, latest.isEmpty() && device == null ? this._tr.apply("No update source reachable (website, device)", "Aucune source de mise à jour joignable (site, appareil)")
                        : this._tr.apply("xmouse is up to date (", "xmouse est à jour (") + this._version + ")", Toast.LENGTH_SHORT).show();
                    return;
                }
                new AlertDialog.Builder(this._activity)
                    .setTitle(this._tr.apply("Update available", "Mise à jour disponible"))
                    .setMessage(this._version + " -> " + latest + "\n\n" + (pages
                        ? this._tr.apply("From the xmouse website (its sha256 checked, the same signature as this app).", "Depuis le site xmouse (son sha256 vérifié, la même signature que cette appli).")
                        : this._tr.apply("From the device (its pinned certificate).", "Depuis l'appareil (son certificat épinglé).")))
                    .setPositiveButton(this._tr.apply("Update", "Mettre à jour"), (d, w) -> {
                        if (pages) this.downloadAndInstall(PAGES + "xmouse.apk", "", hash);
                        else this.downloadAndInstall(device[0] + "/app/xmouse.apk", device[1], "");
                    })
                    .setNegativeButton(this._tr.apply("Later", "Plus tard"), null)
                    .show();
            });
        }).start();
    }

    // From the device (pinned TLS) or the website (system TLS, then its sha256)
    private void downloadAndInstall(String url, String fp, String sha256) {
        Toast.makeText(this._activity, this._tr.apply("Downloading the update...", "Téléchargement de la mise à jour..."), Toast.LENGTH_SHORT).show();
        new Thread(() -> {
            try {
                File apk = new File(this._activity.getCacheDir(), "xmouse.apk");
                HttpsURLConnection c = fp.isEmpty() ? (HttpsURLConnection) new URL(url).openConnection() : Pinned.open(url, fp);
                c.setConnectTimeout(Pinned.TIMEOUT);
                c.setReadTimeout(60000);
                c.setUseCaches(false);
                try (InputStream in = c.getInputStream(); OutputStream out = new FileOutputStream(apk)) {
                    byte[] buffer = new byte[65536];
                    for (int n; (n = in.read(buffer)) > 0;) out.write(buffer, 0, n);
                }
                c.disconnect();
                if (!sha256.isEmpty()) {
                    try (InputStream in = new FileInputStream(apk)) {
                        MessageDigest digest = MessageDigest.getInstance("SHA-256");
                        byte[] buffer = new byte[65536];
                        for (int n; (n = in.read(buffer)) > 0;) digest.update(buffer, 0, n);
                        StringBuilder hex = new StringBuilder();
                        for (byte b: digest.digest()) hex.append(String.format("%02x", b & 0xff));
                        if (!hex.toString().equals(sha256)) throw new Exception("the downloaded app does not match its sha256");
                    }
                }
                this.install(apk);
            } catch (Exception e) {
                this._ui.post(() -> Toast.makeText(this._activity, this._tr.apply("Update failed: ", "Échec de la mise à jour : ") + e.getMessage(), Toast.LENGTH_LONG).show());
            }
        }).start();
    }

    private void install(File apk) throws Exception {
        PackageInstaller installer = this._activity.getPackageManager().getPackageInstaller();
        PackageInstaller.SessionParams params = new PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL);
        params.setAppPackageName(this._activity.getPackageName());
        int id = installer.createSession(params);
        try (PackageInstaller.Session session = installer.openSession(id)) {
            try (InputStream in = new FileInputStream(apk); OutputStream out = session.openWrite("xmouse.apk", 0, apk.length())) {
                byte[] buffer = new byte[65536];
                for (int n; (n = in.read(buffer)) > 0;) out.write(buffer, 0, n);
                session.fsync(out);
            }
            Intent intent = new Intent(this._activity, InstallReceiver.class);
            int flags = PendingIntent.FLAG_UPDATE_CURRENT | (Build.VERSION.SDK_INT >= 31 ? PendingIntent.FLAG_MUTABLE : 0);
            PendingIntent pending = PendingIntent.getBroadcast(this._activity, id, intent, flags);
            session.commit(pending.getIntentSender());
        }
    }
}
