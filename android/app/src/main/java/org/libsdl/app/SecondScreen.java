package org.libsdl.app;

import android.app.Activity;
import android.app.Presentation;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Rect;
import android.hardware.display.DisplayManager;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.Display;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowManager;

/*
 * The port's second screen on Android (src/platform/second_window.c): a
 * Presentation on a display other than the game's, such as a dual-screen
 * handheld's other screen or a monitor plugged in by USB-C or HDMI. The
 * C code draws the picture (gfx/companion.c) and hands it over here
 * every game frame; touches on it go back to the C code.
 *
 * Called from the game's own thread through JNI, so everything touching
 * views goes to the UI thread.
 */
public class SecondScreen {
    private static final String TAG = "Pollyanna";
    private static final Handler sUi = new Handler(Looper.getMainLooper());

    private static volatile boolean sListening;
    private static volatile int sAvailable; /* 1: a display to show it on */
    private static volatile int sDisplayW, sDisplayH;

    private static Shown sShown; /* UI thread only */
    private static volatile boolean sWanted;
    /* The game out of sight (home, another app): off the other screen too.
     * (The game's thread is stopped then, so it can't say so itself.) */
    private static boolean sStopped;

    /* The picture handed over (copied on the game's thread). */
    private static final Object sLock = new Object();
    private static Bitmap sBack;
    private static int sDw, sDh, sOx, sOy;

    static native void nativeTouch(int what, float x, float y);

    private static DisplayManager manager() {
        Context c = SDL.getContext();
        return c == null ? null : (DisplayManager) c.getSystemService(Context.DISPLAY_SERVICE);
    }

    /* The display the game is not on, suited to a Presentation; null if none. */
    private static Display other() {
        DisplayManager dm = manager();
        Activity a = (Activity) SDL.getContext();
        if (dm == null || a == null) return null;
        int game = a.getWindowManager().getDefaultDisplay().getDisplayId();
        for (Display d : dm.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION))
            if (d.getDisplayId() != game) return d;
        return null;
    }

    private static void refresh() {
        Display d = other();
        if (d != null) {
            android.graphics.Point p = new android.graphics.Point();
            d.getRealSize(p);
            sDisplayW = p.x;
            sDisplayH = p.y;
        }
        sAvailable = d != null ? 1 : 0;
        /* A display unplugged takes its Presentation with it; one plugged
         * in (back) gets it when the setting is on. */
        if (sShown != null && (d == null || sShown.getDisplay().getDisplayId() != d.getDisplayId())) {
            sShown.dismiss();
            sShown = null;
        }
        if (sShown != null && sStopped) {
            sShown.dismiss();
            sShown = null;
        }
        if (sWanted && !sStopped && sShown == null && d != null) open(d);
    }

    private static void listen() {
        if (sListening) return;
        sListening = true;
        sUi.post(new Runnable() {
            public void run() {
                DisplayManager dm = manager();
                if (dm == null) { sListening = false; return; }
                dm.registerDisplayListener(new DisplayManager.DisplayListener() {
                    public void onDisplayAdded(int id) { refresh(); }
                    public void onDisplayRemoved(int id) { refresh(); }
                    public void onDisplayChanged(int id) { refresh(); }
                }, sUi);
                final Activity game = (Activity) SDL.getContext();
                game.getApplication().registerActivityLifecycleCallbacks(new android.app.Application.ActivityLifecycleCallbacks() {
                    public void onActivityStarted(Activity a) { if (a == game) { sStopped = false; refresh(); } }
                    public void onActivityStopped(Activity a) { if (a == game) { sStopped = true; refresh(); } }
                    public void onActivityCreated(Activity a, Bundle b) {}
                    public void onActivityResumed(Activity a) {}
                    public void onActivityPaused(Activity a) {}
                    public void onActivitySaveInstanceState(Activity a, Bundle b) {}
                    public void onActivityDestroyed(Activity a) {}
                });
                refresh();
            }
        });
    }

    /* 1 when there is a display for it (the first call starts watching
     * displays come and go, so it reads 0 until then). */
    public static int available() {
        listen();
        return sAvailable;
    }

    /* The display's size in pixels, [w, h] (0, 0 with none). */
    public static int[] size() {
        return new int[] { sDisplayW, sDisplayH };
    }

    private static void open(Display d) {
        try {
            Shown s = new Shown((Activity) SDL.getContext(), d);
            s.show();
            sShown = s;
        } catch (Exception e) {
            /* (WindowManager.InvalidDisplayException: it went away.) */
            Log.w(TAG, "Second screen: can't show on display " + d.getDisplayId() + ": " + e);
            sShown = null;
        }
    }

    /* Shows it (on) or takes it away (off). */
    public static void show(final boolean on) {
        if (sWanted == on) return;
        sWanted = on;
        sUi.post(new Runnable() {
            public void run() {
                if (!sWanted) {
                    if (sShown != null) sShown.dismiss();
                    sShown = null;
                } else {
                    refresh();
                }
            }
        });
    }

    /* A new picture: w x h ARGB pixels, shown dw x dh with its top left at
     * ox, oy on the display. */
    public static void frame(int[] px, int w, int h, int dw, int dh, int ox, int oy) {
        synchronized (sLock) {
            if (sBack == null || sBack.getWidth() != w || sBack.getHeight() != h)
                sBack = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
            sBack.setPixels(px, 0, w, 0, 0, w, h);
            sDw = dw;
            sDh = dh;
            sOx = ox;
            sOy = oy;
        }
        sUi.post(new Runnable() {
            public void run() { if (sShown != null) sShown.view.invalidate(); }
        });
    }

    private static class Shown extends Presentation {
        final Picture view;

        Shown(Activity a, Display d) {
            super(a, d);
            view = new Picture(a);
        }

        /* Android cancels a Presentation when its display's size or density
         * changes (turned, another resolution), and a new one too while it
         * remembers the old measures. This one stays: its window follows
         * the display, and the picture is laid out from size(). refresh()
         * takes it away with its display. */
        @Override
        public void cancel() {}

        @Override
        protected void onCreate(Bundle b) {
            super.onCreate(b);
            setContentView(view);
            /* Not focusable: touching it leaves the keys and the controller
             * with the game (touches still come here). */
            getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON
                    | WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE);
            View decor = getWindow().getDecorView();
            decor.setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                    | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
        }
    }

    private static class Picture extends View {
        /* Sharp bilinear, as the game's picture: blown up by whole numbers
         * without filtering (sBig), then the last fraction filtered. */
        private final Paint paint = new Paint(Paint.FILTER_BITMAP_FLAG);
        private Bitmap big;
        private final Rect src = new Rect(), dst = new Rect();

        Picture(Context c) {
            super(c);
            setBackgroundColor(Color.BLACK);
        }

        @Override
        protected void onDraw(Canvas c) {
            synchronized (sLock) {
                if (sBack == null) return;
                final int w = sBack.getWidth(), h = sBack.getHeight();
                final int kx = (sDw + w - 1) / w, ky = (sDh + h - 1) / h;
                Bitmap pic = sBack;
                if (kx > 1 || ky > 1) {
                    if (big == null || big.getWidth() != w * kx || big.getHeight() != h * ky)
                        big = Bitmap.createBitmap(w * kx, h * ky, Bitmap.Config.ARGB_8888);
                    new Canvas(big).drawBitmap(sBack, new Rect(0, 0, w, h), new Rect(0, 0, w * kx, h * ky), null);
                    pic = big;
                }
                src.set(0, 0, pic.getWidth(), pic.getHeight());
                dst.set(sOx, sOy, sOx + sDw, sOy + sDh);
                c.drawBitmap(pic, src, dst, paint);
            }
        }

        /* The finger being followed: the first one down (-1: none); others
         * are ignored until it lifts. */
        private int finger = -1;

        @Override
        public boolean onTouchEvent(MotionEvent e) {
            final int action = e.getActionMasked(), changed = e.getActionIndex();
            int what = 1, at;
            switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN:
                if (action == MotionEvent.ACTION_POINTER_DOWN && finger != -1) return true;
                finger = e.getPointerId(changed);
                what = 0;
                break;
            case MotionEvent.ACTION_MOVE:
                break;
            case MotionEvent.ACTION_POINTER_UP:
            case MotionEvent.ACTION_UP:
                if (e.getPointerId(changed) != finger) return true;
                what = 2;
                break;
            case MotionEvent.ACTION_CANCEL:
                what = 2;
                break;
            default:
                return true;
            }
            at = finger == -1 ? -1 : e.findPointerIndex(finger);
            if (what == 2) finger = -1;
            if (at >= 0) nativeTouch(what, e.getX(at), e.getY(at));
            return true;
        }
    }
}
