package org.libsdl.app;

import android.app.Activity;
import android.app.Application;
import android.os.Bundle;
import android.os.Process;

/*
 * The app (AndroidManifest.xml), so that each start is a new process: the
 * game's C code starts once in a process, and SDL's activity closes itself
 * when it is opened in one where the game has run before (SDLActivity.
 * onCreate). Android keeps an app's process after its last screen closes,
 * so the first tap on the icon after Quit game did that first (Android 11
 * then starts the game again by itself).
 */
public class GameApp extends Application implements Application.ActivityLifecycleCallbacks {
    @Override
    public void onCreate() {
        super.onCreate();
        registerActivityLifecycleCallbacks(this);
    }

    /* The game's screen is gone: end the process, once the game's thread
     * has written its files (it has already after Quit game). */
    @Override
    public void onActivityDestroyed(Activity a) {
        if (!(a instanceof SDLActivity)) return;
        final Thread game = SDLActivity.mSDLThread;
        new Thread("GameEnd") {
            @Override
            public void run() {
                try {
                    if (game != null) game.join(5000);
                } catch (InterruptedException e) {
                    /* (end it now) */
                }
                Process.killProcess(Process.myPid());
            }
        }.start();
    }

    @Override public void onActivityCreated(Activity a, Bundle b) {}
    @Override public void onActivityStarted(Activity a) {}
    @Override public void onActivityResumed(Activity a) {}
    @Override public void onActivityPaused(Activity a) {}
    @Override public void onActivityStopped(Activity a) {}
    @Override public void onActivitySaveInstanceState(Activity a, Bundle b) {}
}
