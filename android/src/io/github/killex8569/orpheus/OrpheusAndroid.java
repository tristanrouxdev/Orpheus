package io.github.killex8569.orpheus;

import android.Manifest;
import android.app.Activity;
import android.app.ActivityManager;
import android.app.Dialog;
import android.content.ContentResolver;
import android.content.ContentUris;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.database.Cursor;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.media.AudioDeviceInfo;
import android.media.AudioManager;
import android.media.MediaMetadataRetriever;
import android.net.Uri;
import android.net.wifi.WifiManager;
import android.os.Build;
import android.os.Environment;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.provider.MediaStore;
import android.provider.Settings;
import android.security.keystore.KeyGenParameterSpec;
import android.security.keystore.KeyProperties;
import android.util.Base64;
import android.util.Size;
import androidx.core.content.FileProvider;
import android.view.WindowManager;
import android.webkit.CookieManager;
import android.webkit.WebResourceRequest;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.FrameLayout;
import android.widget.Toast;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.lang.ref.WeakReference;
import java.net.HttpURLConnection;
import java.net.URL;
import java.net.URLConnection;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.security.KeyStore;
import java.security.MessageDigest;
import javax.crypto.Cipher;
import javax.crypto.KeyGenerator;
import javax.crypto.SecretKey;
import javax.crypto.spec.GCMParameterSpec;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.atomic.AtomicBoolean;

import org.json.JSONArray;
import org.json.JSONObject;

import com.yausername.ffmpeg.FFmpeg;
import com.yausername.youtubedl_android.YoutubeDL;

// Fonctions Android appelées depuis le C++ (src/AndroidBridge.cpp, src/AndroidMedia.cpp).
public class OrpheusAndroid {
    private static final Handler main = new Handler(Looper.getMainLooper());
    private static WifiManager.MulticastLock multicastLock;

    // Commande de lecture venue du système (notification, écran verrouillé, casque) :
    // play | pause | toggle | next | prev | shuffle | repeat | seek:<secondes>.
    // Enregistrée par setupAndroidMedia().
    public static native void nativeCommand(String command);

    static void command(String command) {
        try {
            nativeCommand(command);
        } catch (UnsatisfiedLinkError e) {
            // Orpheus n'est pas (encore) chargé dans ce processus : rien à commander.
        }
    }

    // Cookie « sp_dc » obtenu par showSpotifyLogin(). Enregistrée par setupAndroidMedia().
    public static native void nativeSpotifyCookie(String value);

    // Lien profond orpheus://collab reçu par OrpheusActivity. Enregistrée par setupAndroidMedia().
    public static native void nativeDeepLink(String uri);

    private static volatile String pendingDeepLink = "";

    public static void setPendingDeepLink(String uri) {
        if (uri == null || uri.isEmpty())
            return;
        pendingDeepLink = uri;
        try {
            nativeDeepLink(uri);
        } catch (UnsatisfiedLinkError e) {
            // Conservé jusqu'à consumePendingDeepLink() après le démarrage Qt.
        }
    }

    public static String consumePendingDeepLink() {
        String value = pendingDeepLink;
        pendingDeepLink = "";
        return value != null ? value : "";
    }

    public static void shareText(final Context ctx, final String title, final String text) {
        if (text == null || text.isEmpty())
            return;
        final Context app = appContext(ctx);
        main.post(() -> {
            Intent send = new Intent(Intent.ACTION_SEND);
            send.setType("text/plain");
            send.putExtra(Intent.EXTRA_TEXT, text);
            Intent chooser = Intent.createChooser(send, title != null ? title : "Partager");
            chooser.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            app.startActivity(chooser);
        });
    }

    private static Context appContext(Context ctx) {
        Context app = ctx.getApplicationContext();
        return app != null ? app : ctx;
    }

    // ---------- yt-dlp (youtubedl-android) : appels bloquants, hors du thread principal ----------

    // "" si tout est prêt, sinon le message d'erreur.
    public static String initYtDlp(Context ctx) {
        try {
            Context app = appContext(ctx);
            YoutubeDL.getInstance().init(app);
            FFmpeg.getInstance().init(app);
            return "";
        } catch (Throwable e) {
            return String.valueOf(e);
        }
    }

    private static final String RELEASES = "https://github.com/yt-dlp/yt-dlp/releases";

    // « ok:message » ou « error:message ». Comme sur ordinateur : la dernière version est lue
    // dans la redirection de releases/latest, pas par l'API GitHub (limitée à 60 appels par
    // heure, ce que updateYoutubeDL() de youtubedl-android ne supporte pas), et yt-dlp n'est
    // téléchargé que s'il a changé. Le fichier remplacé est celui qu'utilise la bibliothèque.
    public static String updateYtDlp(Context ctx) {
        try {
            File dir = new File(appContext(ctx).getNoBackupFilesDir(), "youtubedl-android/yt-dlp");
            File target = new File(dir, "yt-dlp");
            File tagFile = new File(dir, "orpheus-version");
            HttpURLConnection c = (HttpURLConnection) new URL(RELEASES + "/latest").openConnection();
            c.setInstanceFollowRedirects(false);
            c.setConnectTimeout(20000);
            c.setReadTimeout(20000);
            int code = c.getResponseCode();
            String location = c.getHeaderField("Location");
            c.disconnect();
            if (location == null || !location.contains("/tag/"))
                return "error:dernière version de yt-dlp introuvable (HTTP " + code + ")";
            String tag = location.substring(location.lastIndexOf('/') + 1);
            if (target.exists() && tagFile.exists()
                && tag.equals(new String(Files.readAllBytes(tagFile.toPath()), StandardCharsets.UTF_8).trim()))
                return "ok:yt-dlp est déjà à jour";
            File part = new File(dir, "yt-dlp.part");
            try (InputStream in = new URL(RELEASES + "/download/" + tag + "/yt-dlp").openStream()) {
                Files.copy(in, part.toPath(), StandardCopyOption.REPLACE_EXISTING);
            }
            // Archive Python exécutable : commence par « #! » ; sinon (page d'erreur…), on garde l'ancienne.
            byte[] head = new byte[2];
            try (InputStream in = new FileInputStream(part)) {
                if (in.read(head) != 2 || head[0] != '#' || head[1] != '!' || part.length() < 1000000) {
                    part.delete();
                    return "error:téléchargement de yt-dlp incomplet";
                }
            }
            if (!part.renameTo(target)) {
                part.delete();
                return "error:impossible de remplacer yt-dlp";
            }
            Files.write(tagFile.toPath(), tag.getBytes(StandardCharsets.UTF_8));
            return "ok:yt-dlp " + tag + " installé";
        } catch (Throwable e) {
            return "error:mise à jour de yt-dlp impossible : " + e;
        }
    }

    public static String nativeLibDir(Context ctx) {
        return appContext(ctx).getApplicationInfo().nativeLibraryDir;
    }

    public static String noBackupDir(Context ctx) {
        return appContext(ctx).getNoBackupFilesDir().getAbsolutePath();
    }

    public static String cacheDir(Context ctx) {
        return appContext(ctx).getCacheDir().getAbsolutePath();
    }

    // ---------- Jam ----------

    public static synchronized void setMulticastLock(Context ctx, boolean on) {
        if (multicastLock == null) {
            WifiManager wifi = (WifiManager) appContext(ctx).getSystemService(Context.WIFI_SERVICE);
            if (wifi == null)
                return;
            multicastLock = wifi.createMulticastLock("orpheus-jam");
            multicastLock.setReferenceCounted(false);
        }
        if (on)
            multicastLock.acquire();
        else if (multicastLock.isHeld())
            multicastLock.release();
    }

    // ---------- Lecture en arrière-plan ----------

    // Titre vide : plus rien à lire, le service et sa notification s'arrêtent. Pochette :
    // URL file:// ou https://. Position et durée en ms ; repeat : Player::Repeat.
    public static void updateMedia(final Context ctx, final String title, final String artist, final String cover,
                                   final boolean playing, final long position, final long duration,
                                   final boolean shuffle, final int repeat) {
        if (shuttingDown.get())
            return;
        final Context app = appContext(ctx);
        main.post(() -> {
            if (shuttingDown.get())
                return;
            OrpheusService.title = title;
            OrpheusService.artist = artist;
            OrpheusService.playing = playing;
            OrpheusService.position = position;
            OrpheusService.positionTime = SystemClock.elapsedRealtime();
            OrpheusService.duration = duration;
            OrpheusService.shuffle = shuffle;
            OrpheusService.repeat = repeat;
            if (!cover.equals(OrpheusService.coverUrl)) {
                OrpheusService.coverUrl = cover;
                OrpheusService.cover = null;
                if (!cover.isEmpty())
                    loadCover(cover);
            }
            OrpheusService service = OrpheusService.instance;
            if (title.isEmpty()) {
                if (service != null)
                    service.finish();
            } else if (service != null) {
                service.refresh();
            } else if (playing) {
                try {
                    app.startForegroundService(new Intent(app, OrpheusService.class));
                } catch (Exception e) {
                    // Démarrage refusé en arrière-plan (Android 12+) : réessayé au prochain changement.
                }
            }
        });
    }

    // Réseau ou disque : hors du thread principal, une pochette à la fois.
    private static final ExecutorService coverLoader = Executors.newSingleThreadExecutor();

    private static void loadCover(final String url) {
        coverLoader.execute(() -> {
            Bitmap bitmap = null;
            try {
                URLConnection c = new URL(url).openConnection();
                c.setConnectTimeout(10000);
                c.setReadTimeout(10000);
                try (InputStream in = c.getInputStream()) {
                    bitmap = BitmapFactory.decodeStream(in);
                }
                // Pochette en 1280×720 : trop lourde pour passer au système (limite d'environ 1 Mo).
                int side = bitmap == null ? 0 : Math.max(bitmap.getWidth(), bitmap.getHeight());
                if (side > 512)
                    bitmap = Bitmap.createScaledBitmap(bitmap, bitmap.getWidth() * 512 / side, bitmap.getHeight() * 512 / side, true);
            } catch (Throwable e) {
                // Pas de pochette (hors ligne…) : la notification s'en passe.
            }
            final Bitmap loaded = bitmap;
            main.post(() -> {
                if (!url.equals(OrpheusService.coverUrl))
                    return;  // morceau suivant déjà là
                OrpheusService.cover = loaded;
                if (OrpheusService.instance != null)
                    OrpheusService.instance.refresh();
            });
        });
    }

    public static void requestNotificationPermission(final Context ctx) {
        if (Build.VERSION.SDK_INT < 33 || !(ctx instanceof Activity))
            return;
        final Activity activity = (Activity) ctx;
        if (activity.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) == PackageManager.PERMISSION_GRANTED)
            return;
        main.post(() -> activity.requestPermissions(new String[] {Manifest.permission.POST_NOTIFICATIONS}, 1));
    }

    // Android 9 et 10 : écrire dans le stockage partagé demande une permission (ensuite, chaque
    // application peut écrire ses fichiers dans Music). true si elle manquait : elle est demandée.
    public static boolean requestStoragePermission(Context ctx) {
        if (Build.VERSION.SDK_INT >= 30 || !(ctx instanceof Activity))
            return false;
        final Activity activity = (Activity) ctx;
        if (activity.checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED)
            return false;
        main.post(() -> activity.requestPermissions(new String[] {Manifest.permission.WRITE_EXTERNAL_STORAGE}, 2));
        return true;
    }

    // ---------- Détection des fichiers audio locaux (Download & Music) ----------

    private static String audioPermissionName() {
        return Build.VERSION.SDK_INT >= 33
            ? Manifest.permission.READ_MEDIA_AUDIO
            : Manifest.permission.READ_EXTERNAL_STORAGE;
    }

    public static boolean hasAudioPermission(Context ctx) {
        return appContext(ctx).checkSelfPermission(audioPermissionName()) == PackageManager.PERMISSION_GRANTED;
    }

    public static boolean requestAudioPermission(Context ctx) {
        if (hasAudioPermission(ctx))
            return true;
        if (!(ctx instanceof Activity))
            return false;
        final Activity activity = (Activity) ctx;
        final String perm = audioPermissionName();
        main.post(() -> activity.requestPermissions(new String[] {perm}, 3));
        return false;
    }

    private static boolean hasHiddenSegment(String path) {
        for (String seg : path.split("/")) {
            if (!seg.isEmpty() && seg.charAt(0) == '.')
                return true;
        }
        return false;
    }

    private static String sha1Hex16(String input) throws Exception {
        MessageDigest md = MessageDigest.getInstance("SHA-1");
        byte[] digest = md.digest(input.getBytes(StandardCharsets.UTF_8));
        StringBuilder sb = new StringBuilder(16);
        for (int i = 0; i < 8 && i < digest.length; ++i)
            sb.append(String.format("%02x", digest[i] & 0xff));
        return sb.toString();
    }

    private static byte[] extractCoverBytes(ContentResolver resolver, Uri contentUri, String filePath) {
        Bitmap bmp = null;
        if (Build.VERSION.SDK_INT >= 29) {
            try {
                bmp = resolver.loadThumbnail(contentUri, new Size(512, 512), null);
            } catch (Throwable ignore) {
                bmp = null;
            }
        }
        if (bmp == null) {
            MediaMetadataRetriever mmr = new MediaMetadataRetriever();
            try {
                mmr.setDataSource(filePath);
                byte[] art = mmr.getEmbeddedPicture();
                if (art != null && art.length > 0)
                    bmp = BitmapFactory.decodeByteArray(art, 0, art.length);
            } catch (Throwable ignore) {
                bmp = null;
            } finally {
                try {
                    mmr.release();
                } catch (Throwable ignore) {
                }
            }
        }
        if (bmp == null)
            return null;
        try {
            int side = Math.max(bmp.getWidth(), bmp.getHeight());
            if (side > 512) {
                int nw = Math.max(1, bmp.getWidth() * 512 / side);
                int nh = Math.max(1, bmp.getHeight() * 512 / side);
                bmp = Bitmap.createScaledBitmap(bmp, nw, nh, true);
            }
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            bmp.compress(Bitmap.CompressFormat.JPEG, 85, out);
            return out.toByteArray();
        } catch (Throwable ignore) {
            return null;
        }
    }

    public static String scanLocalAudio(Context ctx, String coversDir) {
        JSONArray result = new JSONArray();
        try {
            Context app = appContext(ctx);
            ContentResolver resolver = app.getContentResolver();
            String root = Environment.getExternalStorageDirectory().getAbsolutePath();
            File coversFolder = (coversDir != null && !coversDir.isEmpty()) ? new File(coversDir) : null;
            if (coversFolder != null)
                coversFolder.mkdirs();

            List<String> cols = new ArrayList<>();
            cols.add(MediaStore.Audio.Media._ID);
            cols.add(MediaStore.Audio.Media.DATA);
            cols.add(MediaStore.Audio.Media.TITLE);
            cols.add(MediaStore.Audio.Media.ARTIST);
            cols.add(MediaStore.Audio.Media.ALBUM);
            cols.add(MediaStore.Audio.Media.DURATION);
            cols.add(MediaStore.Audio.Media.SIZE);
            cols.add(MediaStore.Audio.Media.MIME_TYPE);
            cols.add(MediaStore.Audio.Media.ALBUM_ID);
            boolean hasRelPath = Build.VERSION.SDK_INT >= 29;
            if (hasRelPath)
                cols.add(MediaStore.Audio.Media.RELATIVE_PATH);

            HashMap<Long, byte[]> albumArtCache = new HashMap<>();
            try (Cursor c = resolver.query(
                    MediaStore.Audio.Media.EXTERNAL_CONTENT_URI,
                    cols.toArray(new String[0]),
                    null, null,
                    MediaStore.Audio.Media.DATE_ADDED + " DESC")) {
                if (c == null)
                    return "[]";
                int idxId = c.getColumnIndexOrThrow(MediaStore.Audio.Media._ID);
                int idxData = c.getColumnIndexOrThrow(MediaStore.Audio.Media.DATA);
                int idxTitle = c.getColumnIndexOrThrow(MediaStore.Audio.Media.TITLE);
                int idxArtist = c.getColumnIndexOrThrow(MediaStore.Audio.Media.ARTIST);
                int idxAlbum = c.getColumnIndexOrThrow(MediaStore.Audio.Media.ALBUM);
                int idxDur = c.getColumnIndexOrThrow(MediaStore.Audio.Media.DURATION);
                int idxSize = c.getColumnIndexOrThrow(MediaStore.Audio.Media.SIZE);
                int idxMime = c.getColumnIndexOrThrow(MediaStore.Audio.Media.MIME_TYPE);
                int idxAlbumId = c.getColumnIndexOrThrow(MediaStore.Audio.Media.ALBUM_ID);
                int idxRel = hasRelPath ? c.getColumnIndex(MediaStore.Audio.Media.RELATIVE_PATH) : -1;

                while (c.moveToNext()) {
                    String rawData = c.getString(idxData);
                    if (rawData == null || rawData.isEmpty())
                        continue;
                    String data = new File(rawData).getPath();
                    long size = c.getLong(idxSize);
                    if (size < 16384)
                        continue;
                    File f = new File(data);
                    if (!f.isFile())
                        continue;

                    String rel = (idxRel >= 0) ? c.getString(idxRel) : null;
                    boolean inAllowedFolder =
                        (rel != null && (rel.startsWith("Download/") || rel.equals("Download")
                                         || rel.startsWith("Music/") || rel.equals("Music")))
                        || data.startsWith(root + "/Download/")
                        || data.startsWith(root + "/Music/");
                    if (!inAllowedFolder)
                        continue;
                    if (hasHiddenSegment(rel != null && !rel.isEmpty() ? rel + f.getName() : data))
                        continue;

                    long durationMs = c.getLong(idxDur);
                    if (durationMs > 0 && durationMs < 5000)
                        continue;

                    long mediaId = c.getLong(idxId);
                    long albumId = c.getLong(idxAlbumId);
                    if (coversFolder != null) {
                        try {
                            String localId = "local_" + sha1Hex16(data);
                            File outFile = new File(coversFolder, localId + ".jpg");
                            if (!outFile.exists()) {
                                byte[] jpg;
                                if (albumId > 0 && albumArtCache.containsKey(albumId)) {
                                    jpg = albumArtCache.get(albumId);
                                } else {
                                    Uri uri = ContentUris.withAppendedId(MediaStore.Audio.Media.EXTERNAL_CONTENT_URI, mediaId);
                                    jpg = extractCoverBytes(resolver, uri, data);
                                    if (albumId > 0)
                                        albumArtCache.put(albumId, jpg);
                                }
                                if (jpg != null && jpg.length > 0) {
                                    try (FileOutputStream fos = new FileOutputStream(outFile)) {
                                        fos.write(jpg);
                                    }
                                }
                            }
                        } catch (Throwable ignore) {
                        }
                    }

                    JSONObject obj = new JSONObject();
                    obj.put("path", data);
                    obj.put("title", c.isNull(idxTitle) ? "" : c.getString(idxTitle));
                    obj.put("artist", c.isNull(idxArtist) ? "" : c.getString(idxArtist));
                    obj.put("album", c.isNull(idxAlbum) ? "" : c.getString(idxAlbum));
                    obj.put("duration", durationMs / 1000.0);
                    obj.put("size", size);
                    obj.put("mime", c.isNull(idxMime) ? "" : c.getString(idxMime));
                    result.put(obj);
                }
            }
        } catch (Throwable ignore) {
            return "[]";
        }
        return result.toString();
    }

    // ---------- Mise à jour intégrée (APK signé) ----------

    public static String updatesCacheDir(Context ctx) {
        File dir = new File(appContext(ctx).getCacheDir(), "updates");
        dir.mkdirs();
        return dir.getAbsolutePath();
    }

    public static boolean canInstallPackages(Context ctx) {
        return Build.VERSION.SDK_INT < 26 || appContext(ctx).getPackageManager().canRequestPackageInstalls();
    }

    public static String installApk(Context ctx, String apkPath) {
        try {
            final Context app = appContext(ctx);
            File f = new File(apkPath);
            if (!f.isFile() || f.length() < 1000000L)
                return "error:fichier APK invalide";
            if (Build.VERSION.SDK_INT >= 26 && !app.getPackageManager().canRequestPackageInstalls()) {
                final Intent perm = new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                                               Uri.parse("package:" + app.getPackageName()));
                perm.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                main.post(() -> app.startActivity(perm));
                return "permission:Autorisez l'installation depuis Orpheus dans les paramètres puis revenez";
            }
            final Uri uri = FileProvider.getUriForFile(app, app.getPackageName() + ".updates", f);
            final Intent install = new Intent(Intent.ACTION_VIEW);
            install.setDataAndType(uri, "application/vnd.android.package-archive");
            install.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK);
            main.post(() -> app.startActivity(install));
            return "ok";
        } catch (Throwable e) {
            return "error:" + String.valueOf(e.getMessage());
        }
    }

    // ---------- Connexion Spotify ----------

    // Page de connexion de Spotify dans l'application (Android interdit de lire les cookies du
    // navigateur). Elle se ferme dès que Spotify a ouvert la session (cookie « sp_dc »).
    public static void showSpotifyLogin(Context ctx) {
        if (!(ctx instanceof Activity))
            return;
        final Activity activity = (Activity) ctx;
        main.post(() -> {
            final WebView web;
            try {
                web = new WebView(activity);
            } catch (RuntimeException e) {  // composant WebView désactivé ou en cours de mise à jour
                Toast.makeText(activity, "Android System WebView est indisponible", Toast.LENGTH_LONG).show();
                return;
            }
            final Dialog dialog = new Dialog(activity, android.R.style.Theme_DeviceDefault_NoActionBar);
            WebSettings settings = web.getSettings();
            settings.setJavaScriptEnabled(true);
            settings.setDomStorageEnabled(true);
            settings.setAllowFileAccess(false);
            settings.setAllowContentAccess(false);
            settings.setGeolocationEnabled(false);
            settings.setSaveFormData(false);
            web.setWebViewClient(new WebViewClient() {
                @Override
                public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
                    Uri uri = request != null ? request.getUrl() : null;
                    String scheme = (uri != null && uri.getScheme() != null) ? uri.getScheme().toLowerCase() : "";
                    return !("https".equals(scheme) || "http".equals(scheme));
                }

                @Override
                public void onPageStarted(WebView view, String url, Bitmap favicon) {
                    checkSession();
                }

                @Override
                public void onPageFinished(WebView view, String url) {
                    checkSession();
                }

                private void checkSession() {
                    String cookies = CookieManager.getInstance().getCookie("https://open.spotify.com");
                    if (cookies == null || !dialog.isShowing())
                        return;
                    for (String cookie : cookies.split("; *")) {
                        if (!cookie.startsWith("sp_dc="))
                            continue;
                        // Orpheus garde la session : la page l'oublie, pour pouvoir changer de compte.
                        CookieManager.getInstance().removeAllCookies(null);
                        dialog.dismiss();
                        nativeSpotifyCookie(cookie);
                        return;
                    }
                }
            });
            // Marges : barres du système (plein écran imposé par Android 15) et clavier.
            FrameLayout root = new FrameLayout(activity);
            root.setFitsSystemWindows(true);
            root.addView(web);
            dialog.setContentView(root);
            dialog.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE);
            dialog.setOnDismissListener(d -> {
                CookieManager.getInstance().removeAllCookies(null);
                web.clearCache(true);
                web.clearHistory();
                web.destroy();
            });
            dialog.show();
            web.loadUrl("https://accounts.spotify.com/login");
        });
    }

    @SuppressWarnings("deprecation")
    public static void ensureMediaAudioRoute(Context ctx) {
        try {
            AudioManager am = (AudioManager) appContext(ctx).getSystemService(Context.AUDIO_SERVICE);
            if (am == null)
                return;
            if (am.getMode() != AudioManager.MODE_NORMAL)
                am.setMode(AudioManager.MODE_NORMAL);
            if (Build.VERSION.SDK_INT >= 31) {
                if (am.getCommunicationDevice() != null)
                    am.clearCommunicationDevice();
            } else {
                boolean hasExternal = false;
                for (AudioDeviceInfo info : am.getDevices(AudioManager.GET_DEVICES_OUTPUTS)) {
                    int type = info.getType();
                    if (type == AudioDeviceInfo.TYPE_WIRED_HEADSET
                        || type == AudioDeviceInfo.TYPE_WIRED_HEADPHONES
                        || type == AudioDeviceInfo.TYPE_USB_HEADSET
                        || type == AudioDeviceInfo.TYPE_USB_DEVICE
                        || type == AudioDeviceInfo.TYPE_BLUETOOTH_A2DP
                        || type == AudioDeviceInfo.TYPE_BLUETOOTH_SCO
                        || type == AudioDeviceInfo.TYPE_HEARING_AID) {
                        hasExternal = true;
                        break;
                    }
                }
                if (hasExternal && am.isSpeakerphoneOn())
                    am.setSpeakerphoneOn(false);
            }
        } catch (Throwable ignore) {
        }
    }

    // ---------- Stockage persistant chiffré des sessions (AndroidKeyStore + SharedPreferences) ----------

    private static final String SESSION_PREFS = "orpheus_session";
    private static final String SESSION_KEY_ALIAS = "orpheus_session_aes";

    private static SecretKey getOrCreateSessionKey() {
        try {
            KeyStore ks = KeyStore.getInstance("AndroidKeyStore");
            ks.load(null);
            if (ks.containsAlias(SESSION_KEY_ALIAS)) {
                KeyStore.Entry entry = ks.getEntry(SESSION_KEY_ALIAS, null);
                if (entry instanceof KeyStore.SecretKeyEntry)
                    return ((KeyStore.SecretKeyEntry) entry).getSecretKey();
            }
            KeyGenerator kg = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore");
            kg.init(new KeyGenParameterSpec.Builder(
                        SESSION_KEY_ALIAS,
                        KeyProperties.PURPOSE_ENCRYPT | KeyProperties.PURPOSE_DECRYPT)
                        .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
                        .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
                        .setKeySize(256)
                        .build());
            return kg.generateKey();
        } catch (Throwable ignore) {
            return null;
        }
    }

    public static void saveSessionSetting(Context ctx, String key, String value) {
        if (key == null || key.isEmpty())
            return;
        try {
            SharedPreferences prefs = appContext(ctx).getSharedPreferences(SESSION_PREFS, Context.MODE_PRIVATE);
            if (value == null || value.isEmpty()) {
                prefs.edit().remove(key).commit();
                return;
            }
            String stored = null;
            SecretKey secret = getOrCreateSessionKey();
            if (secret != null) {
                try {
                    Cipher c = Cipher.getInstance("AES/GCM/NoPadding");
                    c.init(Cipher.ENCRYPT_MODE, secret);
                    byte[] iv = c.getIV();
                    byte[] ct = c.doFinal(value.getBytes(StandardCharsets.UTF_8));
                    byte[] combined = new byte[iv.length + ct.length];
                    System.arraycopy(iv, 0, combined, 0, iv.length);
                    System.arraycopy(ct, 0, combined, iv.length, ct.length);
                    stored = "enc:" + Base64.encodeToString(combined, Base64.NO_WRAP);
                } catch (Throwable ignore) {
                    stored = null;
                }
            }
            if (stored == null)
                stored = "raw:" + Base64.encodeToString(value.getBytes(StandardCharsets.UTF_8), Base64.NO_WRAP);
            prefs.edit().putString(key, stored).commit();
        } catch (Throwable ignore) {
        }
    }

    public static String loadSessionSetting(Context ctx, String key) {
        if (key == null || key.isEmpty())
            return "";
        try {
            SharedPreferences prefs = appContext(ctx).getSharedPreferences(SESSION_PREFS, Context.MODE_PRIVATE);
            String stored = prefs.getString(key, "");
            if (stored == null || stored.isEmpty())
                return "";
            if (stored.startsWith("enc:")) {
                SecretKey secret = getOrCreateSessionKey();
                if (secret == null)
                    return "";
                byte[] combined = Base64.decode(stored.substring(4), Base64.NO_WRAP);
                if (combined.length <= 12)
                    return "";
                byte[] iv = new byte[12];
                byte[] ct = new byte[combined.length - 12];
                System.arraycopy(combined, 0, iv, 0, 12);
                System.arraycopy(combined, 12, ct, 0, ct.length);
                Cipher c = Cipher.getInstance("AES/GCM/NoPadding");
                c.init(Cipher.DECRYPT_MODE, secret, new GCMParameterSpec(128, iv));
                return new String(c.doFinal(ct), StandardCharsets.UTF_8);
            }
            if (stored.startsWith("raw:"))
                return new String(Base64.decode(stored.substring(4), Base64.NO_WRAP), StandardCharsets.UTF_8);
            return "";
        } catch (Throwable ignore) {
            return "";
        }
    }

    public static void removeSessionSetting(Context ctx, String key) {
        if (key == null || key.isEmpty())
            return;
        try {
            SharedPreferences prefs = appContext(ctx).getSharedPreferences(SESSION_PREFS, Context.MODE_PRIVATE);
            prefs.edit().remove(key).commit();
        } catch (Throwable ignore) {
        }
    }

    private static final AtomicBoolean shuttingDown = new AtomicBoolean(false);
    private static WeakReference<Activity> currentActivity = new WeakReference<>(null);
    private static volatile Context appCtxRef = null;
    private static volatile boolean activityInForeground = false;
    private static volatile boolean sawAppTask = false;
    private static volatile int activeTaskId = -1;
    private static int missingTaskPolls = 0;
    private static boolean taskWatchRunning = false;

    public static boolean isShuttingDown() {
        return shuttingDown.get();
    }

    @SuppressWarnings("deprecation")
    private static boolean hasLiveAppTask(Context ctx) {
        try {
            ActivityManager am = (ActivityManager) appContext(ctx).getSystemService(Context.ACTIVITY_SERVICE);
            if (am == null)
                return true;
            List<ActivityManager.AppTask> tasks = am.getAppTasks();
            if (tasks == null || tasks.isEmpty())
                return false;
            for (ActivityManager.AppTask task : tasks) {
                if (task == null)
                    continue;
                ActivityManager.RecentTaskInfo info = task.getTaskInfo();
                if (info == null)
                    continue;
                int tid = Build.VERSION.SDK_INT >= 29 ? info.taskId : info.id;
                if (tid == activeTaskId || tid != -1 || info.numActivities > 0 || info.topActivity != null)
                    return true;
            }
            return false;
        } catch (Throwable ignore) {
            return true;
        }
    }

    private static final Runnable taskWatchRunnable = new Runnable() {
        @Override
        public void run() {
            Context ctx = appCtxRef;
            if (shuttingDown.get() || activityInForeground || !sawAppTask || ctx == null) {
                taskWatchRunning = false;
                missingTaskPolls = 0;
                return;
            }
            if (hasLiveAppTask(ctx)) {
                missingTaskPolls = 0;
                main.postDelayed(this, 1000);
                return;
            }
            missingTaskPolls++;
            if (missingTaskPolls >= 2) {
                taskWatchRunning = false;
                shutdownCompletely(ctx);
                return;
            }
            main.postDelayed(this, 400);
        }
    };

    static void onActivityCreated(Activity act) {
        currentActivity = new WeakReference<>(act);
        appCtxRef = appContext(act);
        activeTaskId = act.getTaskId();
    }

    static void onActivityResumed(Activity act) {
        currentActivity = new WeakReference<>(act);
        appCtxRef = appContext(act);
        activeTaskId = act.getTaskId();
        activityInForeground = true;
        missingTaskPolls = 0;
        main.removeCallbacks(taskWatchRunnable);
        taskWatchRunning = false;
        if (hasLiveAppTask(act))
            sawAppTask = true;
    }

    static void onActivityPaused(Activity act) {
        activityInForeground = false;
        if (hasLiveAppTask(act))
            sawAppTask = true;
        if (sawAppTask && !shuttingDown.get() && !taskWatchRunning) {
            taskWatchRunning = true;
            main.postDelayed(taskWatchRunnable, 800);
        }
    }

    public static void shutdownCompletely(final Context ctx) {
        if (!shuttingDown.compareAndSet(false, true))
            return;
        final Context app = appContext(ctx);
        main.removeCallbacks(taskWatchRunnable);
        taskWatchRunning = false;
        Runnable cleanup = () -> {
            try {
                if (OrpheusService.instance != null)
                    OrpheusService.instance.shutdownNow();
            } catch (Throwable ignore) {
            }
            OrpheusService.title = "";
            OrpheusService.artist = "";
            OrpheusService.playing = false;
            OrpheusService.coverUrl = "";
            OrpheusService.cover = null;
            OrpheusService.position = 0;
            OrpheusService.duration = 0;
            try {
                android.app.NotificationManager nm = app.getSystemService(android.app.NotificationManager.class);
                if (nm != null)
                    nm.cancelAll();
            } catch (Throwable ignore) {
            }
            try {
                setMulticastLock(app, false);
            } catch (Throwable ignore) {
            }
            command("quit");
            try {
                Activity act = currentActivity.get();
                if (act != null && !act.isFinishing() && !act.isDestroyed())
                    act.finishAndRemoveTask();
            } catch (Throwable ignore) {
            }
        };
        if (Looper.myLooper() == Looper.getMainLooper())
            cleanup.run();
        else
            main.post(cleanup);
        new Thread(() -> {
            try {
                Thread.sleep(250);
            } catch (InterruptedException ignore) {
            }
            android.os.Process.killProcess(android.os.Process.myPid());
            Runtime.getRuntime().halt(0);
        }, "orpheus-shutdown").start();
    }

    public static void shutdownFromTaskRemoved(final Context ctx) {
        shutdownCompletely(ctx);
    }

    public static void moveTaskToBack(Context ctx) {
        if (ctx instanceof Activity) {
            final Activity activity = (Activity) ctx;
            main.post(() -> activity.moveTaskToBack(true));
        }
    }
}
