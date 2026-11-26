package org.j2mekit.host;

import android.app.AlertDialog;
import android.app.NativeActivity;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.media.AudioAttributes;
import android.media.AudioManager;
import android.media.MediaPlayer;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.view.HapticFeedbackConstants;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;

/**
 * The Java half of the kit's Android host (kit/host/android/host_android.cpp, a NativeActivity):
 * what native code cannot do on its own. Fonts are rasterized with Paint (no anti-aliasing for the
 * game's text, like the phone's bitmap fonts), music and sounds play through MediaPlayer, the user's
 * JAR is picked with the system file picker and copied to files/game.jar, and dialogs, orientation,
 * haptics and the immersive full screen are set here. Native code calls these methods from its own
 * threads and polls the answers (jarState, askResult); nothing here knows the game.
 */
public class J2meActivity extends NativeActivity {
    private static final int PICK_JAR = 4242;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setVolumeControlStream(AudioManager.STREAM_MUSIC);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (Build.VERSION.SDK_INT >= 28) {
            WindowManager.LayoutParams lp = getWindow().getAttributes();
            lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            getWindow().setAttributes(lp);
        }
        immersive();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) immersive();
    }

    @SuppressWarnings("deprecation")
    private void immersive() {
        View decor = getWindow().getDecorView();
        if (Build.VERSION.SDK_INT >= 30) {
            WindowInsetsController c = decor.getWindowInsetsController();
            if (c != null) {
                c.hide(WindowInsets.Type.systemBars());
                c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            decor.setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                    | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        }
    }

    // ------------------------------------------------------------------ display

    /** 0 follows the device (the user's rotation lock too), 1 landscape, 2 portrait. */
    public void setOrientation(final int mode) {
        runOnUiThread(() -> setRequestedOrientation(mode == 1 ? ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE
                : mode == 2 ? ActivityInfo.SCREEN_ORIENTATION_SENSOR_PORTRAIT : ActivityInfo.SCREEN_ORIENTATION_FULL_USER));
    }

    @SuppressWarnings("deprecation")
    public int displayRefresh() {
        return Math.round(getWindowManager().getDefaultDisplay().getRefreshRate());
    }

    public void vibrate() {
        runOnUiThread(() -> getWindow().getDecorView().performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP));
    }

    // ------------------------------------------------------------------ fonts

    private Paint paint(String face, int px, int style, boolean smooth) {
        Paint p = new Paint();
        p.setAntiAlias(smooth);
        p.setSubpixelText(false);
        p.setTypeface(Typeface.create(face, style & 3)); // MIDP STYLE_BOLD 1, STYLE_ITALIC 2 = Typeface's
        p.setTextSize(px);
        p.setUnderlineText(false);
        p.setColor(Color.WHITE);
        return p;
    }

    /** [height, ascent] in pixels. */
    public synchronized int[] fontMetrics(String face, int px, int style) {
        Paint.FontMetricsInt fm = paint(face, px, style, false).getFontMetricsInt();
        return new int[]{fm.descent - fm.ascent, -fm.ascent};
    }

    /** [advance, width, coverage (0/1) for width x height pixels]: one character on a cell of the font's height. */
    public synchronized int[] glyph(String face, int px, int style, int ch, int height) {
        Paint p = paint(face, px, style, false);
        Paint.FontMetricsInt fm = p.getFontMetricsInt();
        String s = String.valueOf((char) ch);
        int advance = Math.round(p.measureText(s));
        int w = Math.max(1, Math.min(px * 3, advance + height / 2 + 1)); // italics overhang their advance
        int h = Math.max(1, height);
        Bitmap b = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
        new Canvas(b).drawText(s, 0, -fm.ascent, p);
        int[] pixels = new int[w * h];
        b.getPixels(pixels, 0, w, 0, 0, w, h);
        b.recycle();
        int[] out = new int[2 + w * h];
        out[0] = advance;
        out[1] = w;
        for (int i = 0; i < pixels.length; i++) out[2 + i] = (pixels[i] >>> 24) > 127 ? 1 : 0;
        return out;
    }

    /** [width, height, ARGB pixels]: white anti-aliased text for the host's own labels. */
    public synchronized int[] textBitmap(String text, int px) {
        Paint p = paint("sans-serif", px, 1, true);
        Paint.FontMetricsInt fm = p.getFontMetricsInt();
        int w = Math.max(1, (int) Math.ceil(p.measureText(text)) + 2), h = Math.max(1, fm.descent - fm.ascent);
        Bitmap b = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
        new Canvas(b).drawText(text, 1, -fm.ascent, p);
        int[] out = new int[2 + w * h];
        out[0] = w;
        out[1] = h;
        b.getPixels(out, 2, w, 0, 0, w, h);
        b.recycle();
        return out;
    }

    /** The touch controls' labels: the system's medium sans (Roboto Medium), anti-aliased, 8% tracking. */
    public synchronized int[] uiTextBitmap(String text, int px) {
        Paint p = new Paint();
        p.setAntiAlias(true);
        p.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL));
        p.setTextSize(px);
        p.setLetterSpacing(0.08f);
        p.setColor(Color.WHITE);
        Paint.FontMetricsInt fm = p.getFontMetricsInt();
        int w = Math.max(1, (int) Math.ceil(p.measureText(text)) + 2), h = Math.max(1, fm.descent - fm.ascent);
        Bitmap b = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
        new Canvas(b).drawText(text, 1, -fm.ascent, p);
        int[] out = new int[2 + w * h];
        out[0] = w;
        out[1] = h;
        b.getPixels(out, 2, w, 0, 0, w, h);
        b.recycle();
        return out;
    }

    // ------------------------------------------------------------------ sound

    private MediaPlayer player;
    private volatile boolean playing;
    private int loopsLeft;
    private float volume = 1f;
    private boolean pausedByLifecycle;

    /** loops: -1 forever, otherwise the number of plays. A MIDI or WAV file in the app's files. */
    public synchronized void playSound(String path, int loops, float vol) {
        stopLocked();
        volume = vol;
        MediaPlayer mp = new MediaPlayer();
        try {
            mp.setAudioAttributes(new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME)
                    .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build());
            mp.setDataSource(path);
            mp.setLooping(loops < 0);
            loopsLeft = loops < 0 ? -1 : Math.max(1, loops) - 1;
            mp.setVolume(vol, vol);
            mp.setOnCompletionListener(this::completed);
            mp.prepare();
            mp.start();
            player = mp;
            playing = true;
        } catch (Exception e) {
            mp.release();
            playing = false;
        }
    }

    private synchronized void completed(MediaPlayer mp) {
        if (mp != player) return;
        if (loopsLeft > 0) {
            loopsLeft--;
            mp.seekTo(0);
            mp.start();
        } else {
            playing = false;
        }
    }

    private void stopLocked() {
        if (player != null) {
            try {
                player.stop();
            } catch (IllegalStateException ignored) {
            }
            player.release();
            player = null;
        }
        playing = false;
    }

    public synchronized void stopSound() {
        stopLocked();
    }

    public int soundPlaying() {
        return playing ? 1 : 0;
    }

    public synchronized void setSoundVolume(float vol) {
        volume = vol;
        if (player != null) player.setVolume(vol, vol);
    }

    @Override
    protected void onPause() {
        synchronized (this) {
            pausedByLifecycle = player != null && playing && player.isPlaying();
            if (pausedByLifecycle) player.pause();
        }
        super.onPause();
    }

    @Override
    protected void onResume() {
        super.onResume();
        synchronized (this) {
            if (pausedByLifecycle && player != null) player.start();
            pausedByLifecycle = false;
        }
    }

    // ------------------------------------------------------------------ the JAR and dialogs

    private volatile int jarState = 0;      // -1 waiting, 1 a file was copied, 2 the user quit
    private volatile int askResult = 0;     // -1 waiting, 0 no, 1 yes
    private String jarMessage = "";

    /** Explains what is needed and opens the system file picker; the copy lands in files/game.jar. */
    public void requestJar(final String message) {
        jarState = -1;
        jarMessage = message;
        runOnUiThread(() -> new AlertDialog.Builder(this)
                .setTitle(getTitle())
                .setMessage(message)
                .setCancelable(false)
                .setPositiveButton("Choose file", (d, w) -> pick())
                .setNegativeButton("Quit", (d, w) -> jarState = 2)
                .show());
    }

    public int jarState() {
        return jarState;
    }

    private void pick() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        try {
            startActivityForResult(intent, PICK_JAR);
        } catch (Exception e) {
            jarState = 2;
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != PICK_JAR) return;
        final Uri uri = resultCode == RESULT_OK && data != null ? data.getData() : null;
        if (uri == null) {
            requestJar(jarMessage); // cancelled: ask again (Quit ends)
            return;
        }
        new Thread(() -> {
            File dest = new File(getFilesDir(), "game.jar"), tmp = new File(getFilesDir(), "game.jar.tmp");
            try (InputStream in = getContentResolver().openInputStream(uri); OutputStream out = new FileOutputStream(tmp)) {
                byte[] buf = new byte[65536];
                int n;
                while (in != null && (n = in.read(buf)) > 0) out.write(buf, 0, n);
            } catch (Exception e) {
                tmp.delete();
            }
            if (tmp.exists() && !tmp.renameTo(dest)) tmp.delete();
            jarState = 1; // native code checks the file and asks again if it is not the game
        }).start();
    }

    public void ask(final String title, final String message, final String yes, final String no) {
        askResult = -1;
        runOnUiThread(() -> new AlertDialog.Builder(this)
                .setTitle(title)
                .setMessage(message)
                .setCancelable(false)
                .setPositiveButton(yes, (d, w) -> askResult = 1)
                .setNegativeButton(no, (d, w) -> askResult = 0)
                .show());
    }

    public int askResult() {
        return askResult;
    }
}
