/* The second screen's window (second_window.h). */
#include "platform/second_window.h"
#include "platform/config.h"
#include "platform/video.h"
#include "gfx/companion.h"
#include "gfx/world_map.h"
#include "engine/nmi.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#ifndef __ANDROID__
static SDL_Window *s_win;
static SDL_Renderer *s_ren;
static SDL_Texture *s_tex;
static int s_tex_w, s_tex_h;
/* The picture at a whole multiple, for the smoothing's last step. */
static SDL_Texture *s_pre;
static int s_pre_w, s_pre_h;
/* The finger being followed: the first one down; others are ignored
 * until it lifts. */
static SDL_FingerID s_finger;
static int s_finger_on;
#endif
static uint32_t *s_px;
/* Its picture's size and the whole-number scale it is shown at, and
 * where in the window. */
static int s_w, s_h, s_ox, s_oy, s_dw, s_dh;
static float s_k = 1.0f;
static uint32_t s_last_frame;
static int s_test_w = 427, s_test_h = 240;

static uint32_t *pixels(void) {
    if (!s_px) s_px = malloc(sizeof(uint32_t) * COMPANION_MAX * COMPANION_MAX);
    return s_px;
}

/* The picture's size for a window pw x ph pixels: the shorter side is 240
 * pixels, as the game's picture is, shown at the same (fractional) scale
 * the game's window would use and smoothed the same way ("sharp
 * bilinear": present_picture), so it is as fine as the first screen. */
static void layout(int pw, int ph) {
    const int shorter = pw < ph ? pw : ph;
    s_k = shorter / 240.0f;
    if (s_k < 1.0f) s_k = 1.0f;
    s_w = (int)(pw / s_k);
    s_h = (int)(ph / s_k);
    if (s_w > COMPANION_MAX) s_w = COMPANION_MAX;
    if (s_h > COMPANION_MAX) s_h = COMPANION_MAX;
    if (s_w < 160) s_w = 160;
    if (s_h < 160) s_h = 160;
    s_dw = (int)(s_w * s_k + 0.5f);
    s_dh = (int)(s_h * s_k + 0.5f);
    if (s_dw > pw) s_dw = pw;
    if (s_dh > ph) s_dh = ph;
    s_ox = (pw - s_dw) / 2;
    s_oy = (ph - s_dh) / 2;
    s_k = s_dw / (float)s_w; /* (for the touches) */
}

#ifndef __ANDROID__
static int prescale(int kx, int ky) {
    const int w = s_w * kx, h = s_h * ky;
    if (!s_pre || s_pre_w != w || s_pre_h != h) {
        if (s_pre) SDL_DestroyTexture(s_pre);
        s_pre = SDL_CreateTexture(s_ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
        if (s_pre) SDL_SetTextureScaleMode(s_pre, SDL_SCALEMODE_LINEAR);
        s_pre_w = w;
        s_pre_h = h;
    }
    return s_pre != NULL;
}

static void drop_textures(void) {
    if (s_pre) SDL_DestroyTexture(s_pre);
    if (s_tex) SDL_DestroyTexture(s_tex);
    s_pre = s_tex = NULL;
}

static void close_window(void) {
    drop_textures();
    if (s_ren) SDL_DestroyRenderer(s_ren);
    if (s_win) SDL_DestroyWindow(s_win);
    s_ren = NULL;
    s_win = NULL;
    s_finger_on = 0;
}

static int make_renderer(void) {
    s_ren = SDL_CreateRenderer(s_win, NULL);
    if (!s_ren) {
        fprintf(stderr, "Second screen: no renderer (%s)\n", SDL_GetError());
        close_window();
        g_config.second_screen = 0;
        return 0;
    }
    /* The game's window keeps VSync; this one must not wait for it too. */
    SDL_SetRenderVSync(s_ren, 0);
    return 1;
}

static void open_window(void) {
    /* Another display than the game's, if there is one. */
    int n = 0;
    SDL_DisplayID *ids = SDL_GetDisplays(&n);
    const SDL_DisplayID game = video_window() ? SDL_GetDisplayForWindow(video_window()) : 0;
    SDL_DisplayID other = 0;
    for (int i = 0; i < n && !other; i++)
        if (ids[i] != game) other = ids[i];
    SDL_free(ids);
    int w = 854, h = 480;
    int x = SDL_WINDOWPOS_CENTERED, y = SDL_WINDOWPOS_CENTERED;
    if (other) {
        x = (int)SDL_WINDOWPOS_CENTERED_DISPLAY(other);
        y = (int)SDL_WINDOWPOS_CENTERED_DISPLAY(other);
    }
    SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetStringProperty(p, SDL_PROP_WINDOW_CREATE_TITLE_STRING, "Project Pollyanna - Second screen");
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_X_NUMBER, x);
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_Y_NUMBER, y);
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, w);
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, h);
    SDL_SetBooleanProperty(p, SDL_PROP_WINDOW_CREATE_RESIZABLE_BOOLEAN, true);
    SDL_SetBooleanProperty(p, SDL_PROP_WINDOW_CREATE_HIGH_PIXEL_DENSITY_BOOLEAN, true);
    s_win = SDL_CreateWindowWithProperties(p);
    SDL_DestroyProperties(p);
    if (!s_win) {
        fprintf(stderr, "Second screen: no window (%s)\n", SDL_GetError());
        g_config.second_screen = 0;
        return;
    }
    SDL_SetWindowMinimumSize(s_win, 160, 160);
    if (!make_renderer()) return;
    if (g_config.second_fullscreen) SDL_SetWindowFullscreen(s_win, true);
    if (getenv("M1_DEBUG")) {
        int wx, wy, ww, wh;
        SDL_GetWindowPosition(s_win, &wx, &wy);
        SDL_GetWindowSize(s_win, &ww, &wh);
        fprintf(stderr, "[second] window at %d,%d %dx%d (%d displays)\n", wx, wy, ww, wh, n);
    }
    /* The game's window raised again: keys go on playing the game. */
    if (video_window()) SDL_RaiseWindow(video_window());
}
#endif

#ifdef __ANDROID__
/* ------------------------------------------------------------------ */
/* Android: SDL has one window there, so the picture goes to a          */
/* Presentation on the other display (android/.../SecondScreen.java).   */
#include <jni.h>

static jclass s_cls;
static jmethodID s_m_available, s_m_size, s_m_show, s_m_frame;
static jintArray s_arr;
static int s_arr_n;
static int s_shown;

/* Touches, from the UI thread, taken on the game's. */
static SDL_Mutex *s_touch_lock;
static struct { int what; float x, y; } s_touch[64];
static int s_touch_n;

JNIEXPORT void JNICALL Java_org_libsdl_app_SecondScreen_nativeTouch(JNIEnv *env, jclass cls, jint what, jfloat x, jfloat y) {
    (void)env;
    (void)cls;
    if (!s_touch_lock) return;
    SDL_LockMutex(s_touch_lock);
    /* A full queue keeps its last place for the latest move or the up. */
    if (s_touch_n == SDL_arraysize(s_touch)) s_touch_n--;
    s_touch[s_touch_n].what = what;
    s_touch[s_touch_n].x = x;
    s_touch[s_touch_n].y = y;
    s_touch_n++;
    SDL_UnlockMutex(s_touch_lock);
}

static JNIEnv *java(void) {
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    if (!env) return NULL;
    if (s_cls) return env;
    /* Through the activity's class loader: this thread's FindClass only
     * sees the system's classes. */
    jobject act = (jobject)SDL_GetAndroidActivity();
    if (!act) return NULL;
    jclass act_cls = (*env)->GetObjectClass(env, act);
    jmethodID get_loader = (*env)->GetMethodID(env, act_cls, "getClassLoader", "()Ljava/lang/ClassLoader;");
    jobject loader = (*env)->CallObjectMethod(env, act, get_loader);
    jclass loader_cls = (*env)->FindClass(env, "java/lang/ClassLoader");
    jmethodID load = (*env)->GetMethodID(env, loader_cls, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
    jstring name = (*env)->NewStringUTF(env, "org.libsdl.app.SecondScreen");
    jclass cls = (jclass)(*env)->CallObjectMethod(env, loader, load, name);
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        cls = NULL;
    }
    if (cls) {
        s_cls = (jclass)(*env)->NewGlobalRef(env, cls);
        s_m_available = (*env)->GetStaticMethodID(env, s_cls, "available", "()I");
        s_m_size = (*env)->GetStaticMethodID(env, s_cls, "size", "()[I");
        s_m_show = (*env)->GetStaticMethodID(env, s_cls, "show", "(Z)V");
        s_m_frame = (*env)->GetStaticMethodID(env, s_cls, "frame", "([IIIIIII)V");
        if ((*env)->ExceptionCheck(env) || !s_m_available || !s_m_size || !s_m_show || !s_m_frame) {
            (*env)->ExceptionClear(env);
            (*env)->DeleteGlobalRef(env, s_cls);
            s_cls = NULL;
        }
        (*env)->DeleteLocalRef(env, cls);
    }
    (*env)->DeleteLocalRef(env, name);
    (*env)->DeleteLocalRef(env, loader_cls);
    (*env)->DeleteLocalRef(env, loader);
    (*env)->DeleteLocalRef(env, act_cls);
    (*env)->DeleteLocalRef(env, act);
    if (!s_cls) {
        fprintf(stderr, "Second screen: no SecondScreen class\n");
        return NULL;
    }
    if (!s_touch_lock) s_touch_lock = SDL_CreateMutex();
    return env;
}

int second_window_available(void) {
    JNIEnv *env = java();
    return env ? (*env)->CallStaticIntMethod(env, s_cls, s_m_available) != 0 : 0;
}

static void android_show(JNIEnv *env, int on) {
    if (s_shown == on) return;
    s_shown = on;
    (*env)->CallStaticVoidMethod(env, s_cls, s_m_show, (jboolean)(on ? JNI_TRUE : JNI_FALSE));
}

/* Display pixels to the picture's. */
static void touch_to_picture(float dx, float dy, float *x, float *y) {
    *x = (dx - s_ox) / s_k;
    *y = (dy - s_oy) / s_k;
}

void second_window_frame(void) {
    JNIEnv *env = java();
    if (!env) return;
    const int want = g_config.second_screen && (*env)->CallStaticIntMethod(env, s_cls, s_m_available);
    android_show(env, want);
    /* Touches since the last frame (dropped while it isn't shown). */
    int n = 0;
    struct { int what; float x, y; } t[SDL_arraysize(s_touch)];
    SDL_LockMutex(s_touch_lock);
    n = s_touch_n;
    SDL_memcpy(t, s_touch, sizeof(t[0]) * n);
    s_touch_n = 0;
    SDL_UnlockMutex(s_touch_lock);
    if (!want) return;
    for (int i = 0; i < n; i++) {
        float x, y;
        touch_to_picture(t[i].x, t[i].y, &x, &y);
        companion_pointer(t[i].what == 0 ? COMPANION_DOWN : t[i].what == 1 ? COMPANION_MOVE : COMPANION_UP, x, y);
    }
    const uint32_t f = REAL_FRAMES();
    if (f == s_last_frame || !companion_wants_frame(f)) return; /* (the map glides: every game frame) */
    s_last_frame = f;
    jintArray size = (jintArray)(*env)->CallStaticObjectMethod(env, s_cls, s_m_size);
    jint wh[2] = { 0, 0 };
    if (size) {
        (*env)->GetIntArrayRegion(env, size, 0, 2, wh);
        (*env)->DeleteLocalRef(env, size);
    }
    if (wh[0] <= 0 || wh[1] <= 0) return;
    layout(wh[0], wh[1]);
    uint32_t *px = pixels();
    if (!px) return;
    companion_draw(px, s_w, s_h);
    const int count = s_w * s_h;
    if (!s_arr || s_arr_n < count) {
        if (s_arr) (*env)->DeleteGlobalRef(env, s_arr);
        jintArray a = (*env)->NewIntArray(env, COMPANION_MAX * COMPANION_MAX);
        s_arr = a ? (jintArray)(*env)->NewGlobalRef(env, a) : NULL;
        s_arr_n = a ? COMPANION_MAX * COMPANION_MAX : 0;
        if (a) (*env)->DeleteLocalRef(env, a);
        if (!s_arr) return;
    }
    /* ARGB in a uint32_t is Android's ARGB_8888 int as it is. */
    (*env)->SetIntArrayRegion(env, s_arr, 0, count, (const jint *)px);
    (*env)->CallStaticVoidMethod(env, s_cls, s_m_frame, s_arr, s_w, s_h, s_dw, s_dh, s_ox, s_oy);
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
}

int second_window_event(const SDL_Event *e) {
    (void)e; /* (Touches come from Java; it also hides it while the app is away.) */
    return 0;
}

int second_window_toggle_fullscreen(void) { return 0; } /* (always the whole display) */

void second_window_shutdown(void) {
    world_map_track_stop();
    JNIEnv *env = java();
    if (env) {
        android_show(env, 0);
        if (s_arr) (*env)->DeleteGlobalRef(env, s_arr);
        s_arr = NULL;
    }
    free(s_px);
    s_px = NULL;
}

#else
/* ------------------------------------------------------------------ */
/* Desktop: a window of its own.                                        */

int second_window_available(void) {
    int n = 0;
    SDL_DisplayID *ids = SDL_GetDisplays(&n);
    SDL_free(ids);
    return n >= 2;
}

void second_window_frame(void) {
    /* Only with a second display: unplugging it closes the window (the
     * setting stays, and it opens again when the display is back). */
    const int want = g_config.second_screen && second_window_available();
    if (want && !s_win) open_window();
    if (!want && s_win) close_window();
    if (!s_win) return;
    const uint32_t f = REAL_FRAMES();
    if (f == s_last_frame || !companion_wants_frame(f)) return; /* (the map glides: every game frame) */
    s_last_frame = f;
    int pw, ph;
    SDL_GetWindowSizeInPixels(s_win, &pw, &ph);
    layout(pw, ph);
    uint32_t *px = pixels();
    if (!px) return;
    companion_draw(px, s_w, s_h);
    if (!s_tex || s_tex_w != s_w || s_tex_h != s_h) {
        if (s_tex) SDL_DestroyTexture(s_tex);
        s_tex = SDL_CreateTexture(s_ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, s_w, s_h);
        if (!s_tex) return;
        SDL_SetTextureScaleMode(s_tex, SDL_SCALEMODE_NEAREST);
        s_tex_w = s_w;
        s_tex_h = s_h;
    }
    SDL_UpdateTexture(s_tex, NULL, px, s_w * 4);
    SDL_SetRenderTarget(s_ren, NULL);
    SDL_SetRenderDrawColor(s_ren, 0, 0, 0, 255);
    SDL_RenderClear(s_ren);
    /* Sharp bilinear, as the game's Fit: first by whole numbers (nearest),
     * then the last fraction smoothed. */
    const SDL_FRect dst = { (float)s_ox, (float)s_oy, (float)s_dw, (float)s_dh };
    const int kx = (int)ceilf((float)s_dw / s_w), ky = (int)ceilf((float)s_dh / s_h);
    const int whole = s_dw == s_w * kx && s_dh == s_h * ky;
    if (!whole && !prescale(kx, ky)) {
        SDL_RenderTexture(s_ren, s_tex, NULL, &dst);
    } else if (!whole) {
        SDL_SetRenderTarget(s_ren, s_pre);
        SDL_RenderTexture(s_ren, s_tex, NULL, NULL);
        SDL_SetRenderTarget(s_ren, NULL);
        SDL_RenderTexture(s_ren, s_pre, NULL, &dst);
    } else {
        SDL_RenderTexture(s_ren, s_tex, NULL, &dst);
    }
    SDL_RenderPresent(s_ren);
}

/* Window coordinates (points) to the picture's pixels. */
static void to_picture(float wx, float wy, float *x, float *y) {
    int w, h, pw, ph;
    SDL_GetWindowSize(s_win, &w, &h);
    SDL_GetWindowSizeInPixels(s_win, &pw, &ph);
    const float dx = w > 0 ? (float)pw / w : 1.0f, dy = h > 0 ? (float)ph / h : 1.0f;
    *x = (wx * dx - s_ox) / s_k;
    *y = (wy * dy - s_oy) / s_k;
}

int second_window_event(const SDL_Event *e) {
    if (!s_win) return 0;
    const SDL_WindowID id = SDL_GetWindowID(s_win);
    float x, y;
    switch (e->type) {
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        if (e->window.windowID != id) return 0;
        g_config.second_screen = 0;
        close_window();
        return 1;
    case SDL_EVENT_WINDOW_MOUSE_ENTER:
        /* The game hides the pointer; this window needs it. */
        if (e->window.windowID == id) SDL_ShowCursor();
        else SDL_HideCursor();
        return e->window.windowID == id;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        if (e->window.windowID == id) SDL_HideCursor();
        return e->window.windowID == id;
    case SDL_EVENT_RENDER_TARGETS_RESET:
    case SDL_EVENT_RENDER_DEVICE_RESET:
    case SDL_EVENT_RENDER_DEVICE_LOST:
        /* The graphics driver restarted (video.c's renew_renderer). */
        if (e->render.windowID != id) return 0;
        drop_textures();
        if (e->type != SDL_EVENT_RENDER_TARGETS_RESET) {
            SDL_DestroyRenderer(s_ren);
            make_renderer();
        }
        return 1;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (e->button.windowID != id) return 0;
        if (e->button.which == SDL_TOUCH_MOUSEID || e->button.button != SDL_BUTTON_LEFT) return 1;
        to_picture(e->button.x, e->button.y, &x, &y);
        companion_pointer(e->type == SDL_EVENT_MOUSE_BUTTON_DOWN ? COMPANION_DOWN : COMPANION_UP, x, y);
        return 1;
    case SDL_EVENT_MOUSE_MOTION:
        if (e->motion.windowID != id) return 0;
        if (e->motion.which == SDL_TOUCH_MOUSEID) return 1;
        SDL_ShowCursor(); /* (a key hides it) */
        to_picture(e->motion.x, e->motion.y, &x, &y);
        companion_pointer(COMPANION_MOVE, x, y);
        return 1;
    case SDL_EVENT_MOUSE_WHEEL:
        if (e->wheel.windowID != id) return 0;
        to_picture(e->wheel.mouse_x, e->wheel.mouse_y, &x, &y);
        companion_wheel(x, y, e->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e->wheel.y : e->wheel.y);
        return 1;
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED: {
        if (e->tfinger.windowID != id) return 0;
        const int down = e->type == SDL_EVENT_FINGER_DOWN;
        if (down ? s_finger_on : !s_finger_on || e->tfinger.fingerID != s_finger) return 1;
        s_finger = e->tfinger.fingerID;
        s_finger_on = down || e->type == SDL_EVENT_FINGER_MOTION;
        int pw, ph;
        SDL_GetWindowSizeInPixels(s_win, &pw, &ph);
        x = (e->tfinger.x * pw - s_ox) / s_k;
        y = (e->tfinger.y * ph - s_oy) / s_k;
        companion_pointer(down ? COMPANION_DOWN : s_finger_on ? COMPANION_MOVE : COMPANION_UP, x, y);
        return 1;
    }
    default:
        return 0;
    }
}

int second_window_toggle_fullscreen(void) {
    if (!s_win || SDL_GetKeyboardFocus() != s_win) return 0;
    g_config.second_fullscreen = !g_config.second_fullscreen;
    SDL_SetWindowFullscreen(s_win, g_config.second_fullscreen);
    return 1;
}

void second_window_shutdown(void) {
    world_map_track_stop();
    close_window();
    free(s_px);
    s_px = NULL;
}

#endif

void second_window_test_size(int w, int h) {
    s_test_w = w < 160 ? 160 : w > COMPANION_MAX ? COMPANION_MAX : w;
    s_test_h = h < 160 ? 160 : h > COMPANION_MAX ? COMPANION_MAX : h;
}

const uint32_t *second_window_test_draw(int *w, int *h) {
    uint32_t *px = pixels();
    if (!px) return NULL;
    companion_draw(px, s_test_w, s_test_h);
    *w = s_test_w;
    *h = s_test_h;
    return px;
}
