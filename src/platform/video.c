#include "engine/nmi.h"
#include "platform/video.h"
#include "gfx/composite.h"
#include "platform/touch.h"
#include "platform/config.h"
#include "gfx/render.h"
#include "gfx/smooth.h"
#include "engine/sched.h"
#include "mods/mods.h"
#include "platform/lola.h"
#include "platform/lola_shaders.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

static SDL_Window *s_window;
static SDL_Renderer *s_renderer;
static SDL_Texture *s_texture;
/* Video signal: Composite: the frame as shown (smooth motion included),
 * filtered on the CPU; then drawn as the plain picture. */
static uint32_t *s_comp_px;
static size_t s_comp_n;
static int s_flat_only;
/* What draw_picture draws: s_texture, or the cable's picture (signal_frame);
 * s_sprites_in: the sprites are already in it. */
static SDL_Texture *s_picture;
static int s_sprites_in;
static int s_tex_w;
static int s_resized; /* video_apply_resize */
static int s_headless;
/* Fit: the picture is first scaled up by whole numbers (nearest), then
 * the last fraction is smoothed ("sharp bilinear"): even, crisp pixels at
 * any window size. */
static SDL_Texture *s_prescaled;
static int s_pre_w, s_pre_h;
/* Scanlines and CRT (crt_*): the picture is drawn into s_scene, then
 * built up from passes (see video_present). */
typedef struct Target { SDL_Texture *t; int w, h; } Target;
static Target s_scene, s_soft, s_glow1, s_glow2, s_glow3, s_curved;
static void destroy_target(Target *t);
static SDL_Texture *s_scan, *s_mask;  /* one column of line shading; one mask triad */
static int s_scan_h, s_scan_strength;
static float s_scan_sy, s_scan_mean;
/* Smooth motion: the recorded field layer and sprite pieces. */
static SDL_Texture *s_field_tex, *s_atlas_tex;
static unsigned s_uploaded_gen;
static uint32_t s_atlas_px[SM_MAX_PIECES * 8 * 8];
static unsigned s_presents, s_layered; /* M1_SMOOTH_STATS */
/* This present drew smooth motion's layers (present_layers), t back
 * from the latest frame, the camera shifted by sx, sy pixels. */
static int s_layers_now;
static float s_layers_t, s_layers_sx, s_layers_sy;

static float pixel_aspect(void) {
    return g_config.pixel_aspect_8_7 ? 8.0f / 7.0f : 1.0f;
}

/* Internal width for the requested aspect, rounded to even pixels. */
static int width_for_aspect(float aspect) {
    int w = (int)lroundf((float)FB_H * aspect / pixel_aspect());
    w &= ~1;
    if (w < 256) w = 256;
    if (w > g_config.max_width) w = g_config.max_width & ~1;
    if (w > FB_MAX_W) w = FB_MAX_W;
    return w;
}

/* The frame's texture, for the current width. */
static void frame_texture(void) {
    if (!s_renderer || (s_texture && s_tex_w == g_fb.w)) return;
    if (s_texture) SDL_DestroyTexture(s_texture);
    s_texture = SDL_CreateTexture(s_renderer, SDL_PIXELFORMAT_ARGB8888,
                                  SDL_TEXTUREACCESS_STREAMING, g_fb.w, g_fb.h);
    SDL_SetTextureScaleMode(s_texture, SDL_SCALEMODE_NEAREST);
    s_tex_w = g_fb.w;
}

void video_update_layout(void) {
    float aspect;
    s_resized = 0;
    switch (g_config.aspect) {
    case ASPECT_4_3:   aspect = 256.0f / 240.0f * pixel_aspect(); break;
    case ASPECT_16_9:  aspect = 16.0f / 9.0f; break;
    case ASPECT_16_10: aspect = 16.0f / 10.0f; break;
    case ASPECT_21_9:  aspect = 21.0f / 9.0f; break;
    default: {
        int ww = 16, wh = 9;
        if (s_window) SDL_GetWindowSizeInPixels(s_window, &ww, &wh);
        aspect = wh > 0 ? (float)ww / (float)wh : 16.0f / 9.0f;
    } break;
    }
    g_fb.w = width_for_aspect(aspect);
    g_fb.h = FB_H;
    frame_texture();
}

void video_apply_resize(void) {
    if (s_resized) video_update_layout();
}

/* The window icon: the Earth from MOTHER's 1989 box art (assets/icon,
 * built in as a PNG by CMakeLists.txt). */
extern const unsigned char g_icon_png[];
extern const unsigned long g_icon_png_size;

static void set_window_icon(void) {
    SDL_IOStream *io = SDL_IOFromConstMem(g_icon_png, (size_t)g_icon_png_size);
    SDL_Surface *icon = io ? SDL_LoadPNG_IO(io, true) : NULL;
    if (icon) {
        SDL_SetWindowIcon(s_window, icon);
        SDL_DestroySurface(icon);
    }
}

static void drop_textures(void);

/* CRT draws through Lola Retro, which needs SDL's GPU renderer, so that
 * is the renderer for every filter, with Lola's shaders made once here
 * (switching to CRT is then instant). Without a GPU renderer, or if the
 * shaders fail, CRT is drawn from SDL's own drawing (present_crt). */
static int s_lola;
int video_lola_ok(void) { return s_lola; }

static int make_renderer(int only_gpu) {
    s_renderer = SDL_CreateRenderer(s_window, "gpu");
    if (!s_renderer) {
        char w[96];
        SDL_snprintf(w, sizeof(w), "GPU: %s", SDL_GetError());
        lola_set_why(w);
    }
    s_lola = s_renderer && lola_prepare(s_renderer);
    if (!s_renderer && !only_gpu) s_renderer = SDL_CreateRenderer(s_window, NULL);
    if (!s_renderer) return 0;
    video_apply_vsync();
    return 1;
}

int video_init(const char *title, int headless) {
    s_headless = headless;
    if (headless) {
        video_update_layout();
        return 1;
    }
    const int w = (int)(width_for_aspect(16.0f / 9.0f) * pixel_aspect()) * g_config.window_scale;
    const int h = FB_H * g_config.window_scale;
    s_window = SDL_CreateWindow(title, w, h, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!s_window) return 0;
    set_window_icon();
    if (!make_renderer(0)) return 0;
    if (g_config.fullscreen) SDL_SetWindowFullscreen(s_window, true);
    /* Nothing in the game uses the mouse: no pointer over the window. */
    SDL_HideCursor();
    video_update_layout();
    return 1;
}

SDL_Window *video_window(void) { return s_window; }

void video_shutdown(void) {
    if (getenv("M1_SMOOTH_STATS"))
    {
        fprintf(stderr, "[smooth] %u presents, %u drawn as layers\n", s_presents, s_layered);
        fprintf(stderr, "[smooth] frames %u: no field %u, window %u, swirl %u, off %u, overlay %u, pieces %u\n",
                g_sm_stats[0], g_sm_stats[1], g_sm_stats[2], g_sm_stats[3], g_sm_stats[4], g_sm_stats[5], g_sm_stats[6]);
    }
    drop_textures();
    lola_shutdown();
    if (s_renderer) SDL_DestroyRenderer(s_renderer);
    if (s_window) SDL_DestroyWindow(s_window);
    s_texture = NULL; s_renderer = NULL; s_window = NULL;
}

void video_toggle_fullscreen(void) {
    if (!s_window) return;
    g_config.fullscreen = !g_config.fullscreen;
    SDL_SetWindowFullscreen(s_window, g_config.fullscreen);
}

void video_set_fullscreen(int on) {
    g_config.fullscreen = on ? 1 : 0;
    if (s_window) SDL_SetWindowFullscreen(s_window, g_config.fullscreen);
}

void video_apply_vsync(void) {
    if (s_renderer) SDL_SetRenderVSync(s_renderer, g_config.vsync ? 1 : 0);
}

void video_set_vsync(int on) {
    g_config.vsync = on ? 1 : 0;
    video_apply_vsync();
}

void video_set_window_scale(int scale) {
    g_config.window_scale = scale < 1 ? 1 : scale;
    if (!s_window || g_config.fullscreen) return;
    const int w = (int)(width_for_aspect(16.0f / 9.0f) * pixel_aspect()) * g_config.window_scale;
    SDL_RestoreWindow(s_window); /* a maximized window keeps its size */
    SDL_SetWindowSize(s_window, w, FB_H * g_config.window_scale);
    SDL_SetWindowPosition(s_window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
}

/* The graphics driver restarted (an update, a crash it recovered from, a
 * laptop changing GPU) and what was on the GPU is gone: start again with a
 * new renderer. A driver can be away for some seconds, and SDL would then
 * draw without the graphics card from there on: after "gpu", only "gpu" is
 * tried, once a second, and any other after 10 tries. */
static int s_lost, s_gpu_tries;
static Uint64 s_lost_try;
static void renew_renderer(void) {
    if (s_lost_try && SDL_GetTicks() - s_lost_try < 1000) return;
    s_lost_try = SDL_GetTicks();
    if (s_renderer) s_gpu_tries = SDL_HasProperty(SDL_GetRendererProperties(s_renderer), SDL_PROP_RENDERER_GPU_DEVICE_POINTER) ? 10 : 0;
    drop_textures();
    lola_shutdown();
    if (s_renderer) SDL_DestroyRenderer(s_renderer);
    s_lost = !make_renderer(s_gpu_tries > 0);
    if (s_gpu_tries) s_gpu_tries--;
    frame_texture();
    if (!s_lost) SDL_Log("The graphics device was lost; drawing again with a new one");
}

/* SDL says so (video_handle_event) for its other renderers, but not for
 * "gpu": there, after an error while presenting, a command buffer of our
 * own shows whether the device still takes any. */
static int device_lost(void) {
    SDL_GPUDevice *dev = SDL_GetPointerProperty(SDL_GetRendererProperties(s_renderer), SDL_PROP_RENDERER_GPU_DEVICE_POINTER, NULL);
    if (!dev) return 0;
    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(dev);
    return !cmd || !SDL_SubmitGPUCommandBuffer(cmd);
}

void video_handle_event(const SDL_Event *e) {
    switch (e->type) {
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        if (s_window && e->window.windowID == SDL_GetWindowID(s_window)) s_resized = 1;
        break;
    case SDL_EVENT_RENDER_TARGETS_RESET: /* Direct3D 9: only what was drawn into textures */
        if (!s_window || e->render.windowID != SDL_GetWindowID(s_window)) break;
        drop_textures();
        frame_texture();
        break;
    case SDL_EVENT_RENDER_DEVICE_RESET:
    case SDL_EVENT_RENDER_DEVICE_LOST:
        if (s_window && e->render.windowID == SDL_GetWindowID(s_window)) s_lost = 1;
        break;
    default:
        break;
    }
}

static SDL_Texture *prescaled(int w, int h) {
    if (s_prescaled && s_pre_w == w && s_pre_h == h) return s_prescaled;
    if (s_prescaled) SDL_DestroyTexture(s_prescaled);
    s_prescaled = SDL_CreateTexture(s_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
    if (s_prescaled) SDL_SetTextureScaleMode(s_prescaled, SDL_SCALEMODE_LINEAR);
    s_pre_w = w;
    s_pre_h = h;
    return s_prescaled;
}

static SDL_Texture *target(Target *t, int w, int h) {
    if (t->t && t->w == w && t->h == h) return t->t;
    if (t->t) SDL_DestroyTexture(t->t);
    t->t = SDL_CreateTexture(s_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
    t->w = w;
    t->h = h;
    return t->t;
}

static void destroy_target(Target *t) {
    if (t->t) SDL_DestroyTexture(t->t);
    t->t = NULL;
}

/* Scanlines: one column, one texel per output row, multiplied over the
 * picture. Each of the 240 lines is a beam, brightest in its middle and
 * falling off as exp2(-k d^2) with d the distance from its centre in lines
 * (Timothy Lottes' public-domain CRT shader, hardScan = -k; strength 5 is
 * its default of 8). s_scan_mean is the column's average brightness. */
static SDL_Texture *scan_column(int h, float sy) {
    const int strength = g_config.scanline_strength;
    if (s_scan && s_scan_h == h && s_scan_sy == sy && s_scan_strength == strength) return s_scan;
    if (s_scan) SDL_DestroyTexture(s_scan);
    s_scan = SDL_CreateTexture(s_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 1, h);
    if (!s_scan) return NULL;
    SDL_SetTextureBlendMode(s_scan, SDL_BLENDMODE_MOD);
    SDL_SetTextureScaleMode(s_scan, SDL_SCALEMODE_NEAREST);
    uint32_t *px = malloc((size_t)h * 4);
    double sum = 0;
    if (px) {
        const float k = 1.6f * (float)strength;
        for (int y = 0; y < h; y++) {
            const float d = fmodf(((float)y + 0.5f) / sy, 1.0f) - 0.5f;
            const float v = exp2f(-k * d * d);
            sum += v;
            const uint32_t c = (uint32_t)lroundf(v * 255.0f);
            px[y] = 0xff000000u | c << 16 | c << 8 | c;
        }
        SDL_UpdateTexture(s_scan, NULL, px, 4);
        free(px);
    }
    s_scan_mean = h ? (float)(sum / h) : 1.0f;
    s_scan_h = h;
    s_scan_sy = sy;
    s_scan_strength = strength;
    return s_scan;
}

/* CRT: an aperture grille, one red, green and blue stripe per three
 * output pixels, tiled over the screen (so it stays even on a curved
 * picture). Each stripe keeps its own colour and dims the other two. */
#define MASK_DARK 0.55f
static SDL_Texture *mask_triad(void) {
    if (s_mask) return s_mask;
    s_mask = SDL_CreateTexture(s_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 3, 1);
    if (!s_mask) return NULL;
    SDL_SetTextureBlendMode(s_mask, SDL_BLENDMODE_MOD);
    SDL_SetTextureScaleMode(s_mask, SDL_SCALEMODE_NEAREST);
    const uint32_t d = (uint32_t)lroundf(MASK_DARK * 255.0f);
    const uint32_t px[3] = { 0xff000000u | 0xffu << 16 | d << 8 | d, 0xff000000u | d << 16 | 0xffu << 8 | d,
                             0xff000000u | d << 16 | d << 8 | 0xffu };
    SDL_UpdateTexture(s_mask, NULL, px, 12);
    return s_mask;
}

/* CRT with a Screen curve: the picture drawn through a grid bent like a
 * tube's glass (Lottes' warp: a screen point p shows the picture at
 * p * (1 + y^2 wx, 1 + x^2 wy), in -1..1, scaled by the setting), darker
 * towards the rim. The grid points are picture positions, placed on screen
 * by inverting that warp. The vertex colours carry the gain (geometry
 * ignores the texture's colour mod). */
#define WARP_X 0.031f
#define WARP_Y 0.041f
#define GRID_X 32
#define GRID_Y 24
static void draw_curved(SDL_Texture *tex, const SDL_FRect *dst, float gain) {
    static SDL_Vertex v[(GRID_X + 1) * (GRID_Y + 1)];
    static int idx[GRID_X * GRID_Y * 6];
    /* Screen curve 1-10: 5 is Lottes' default, 10 twice as curved. */
    const float curve = (float)g_config.crt_curve / 5.0f;
    const float wx = WARP_X * curve, wy = WARP_Y * curve;
    for (int j = 0; j <= GRID_Y; j++)
        for (int i = 0; i <= GRID_X; i++) {
            const float u = (float)i / GRID_X, t = (float)j / GRID_Y;
            const float qx = u * 2.0f - 1.0f, qy = t * 2.0f - 1.0f;
            float px = qx, py = qy;
            for (int it = 0; it < 8; it++) {
                px = qx / (1.0f + py * py * wx);
                py = qy / (1.0f + px * px * wy);
            }
            /* Rim: 1 in the middle, falling to 0 at the picture's edge. */
            const float rim = gain * powf(16.0f * u * (1.0f - u) * t * (1.0f - t), 0.15f);
            SDL_Vertex *e = &v[j * (GRID_X + 1) + i];
            e->position.x = dst->x + (px * 0.5f + 0.5f) * dst->w;
            e->position.y = dst->y + (py * 0.5f + 0.5f) * dst->h;
            e->tex_coord.x = u;
            e->tex_coord.y = t;
            e->color = (SDL_FColor){ rim, rim, rim, 1.0f };
        }
    int n = 0;
    for (int j = 0; j < GRID_Y; j++)
        for (int i = 0; i < GRID_X; i++) {
            const int a = j * (GRID_X + 1) + i, b = a + 1, c = a + GRID_X + 1, d = c + 1;
            idx[n++] = a; idx[n++] = b; idx[n++] = c;
            idx[n++] = b; idx[n++] = d; idx[n++] = c;
        }
    SDL_RenderGeometry(s_renderer, tex, v, (GRID_X + 1) * (GRID_Y + 1), idx, n);
}

/* Debug: M1_PRESENT_SHOT=path saves the window's picture (filters
 * included) at presented frame M1_PRESENT_FRAME (default 300). */
static void present_shot(void) {
    static int done;
    const char *path = getenv("M1_PRESENT_SHOT");
    if (!path || done) return;
    const unsigned at = getenv("M1_PRESENT_FRAME") ? (unsigned)atoi(getenv("M1_PRESENT_FRAME")) : 300;
    if (g_game_frames < at) return;
    done = 1;
    SDL_Surface *s = SDL_RenderReadPixels(s_renderer, NULL);
    if (s) {
        SDL_SaveBMP(s, path);
        SDL_DestroySurface(s);
    }
}

static SDL_Texture *stream_texture(SDL_Texture **t, int w, int h) {
    if (!*t) {
        *t = SDL_CreateTexture(s_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        if (*t) SDL_SetTextureBlendMode(*t, SDL_BLENDMODE_BLEND);
    }
    return *t;
}

/* An object's sprite in one frame: the top-left of its pieces and how
 * many there are. Objects move as a whole: the game reorders its sprite
 * entries every frame (flicker), so pieces cannot be paired one by one. */
typedef struct ObjBox { int16_t x, y; uint8_t n; } ObjBox;

static void obj_boxes(const SmFrame *f, ObjBox box[256]) {
    memset(box, 0, sizeof(ObjBox) * 256);
    for (int i = 0; i < f->n; i++) {
        const SmPiece *q = &f->p[i];
        if (!q->id) continue;
        ObjBox *b = &box[q->id];
        if (!b->n || q->x < b->x) b->x = q->x;
        if (!b->n || q->y < b->y) b->y = q->y;
        if (b->n < 255) b->n++;
    }
}

/* Smooth motion: the field layer and the sprite pieces at positions
 * between the last two game frames (alpha 0 = the previous, 1 = the
 * latest). Returns 0 when the frame cannot be drawn this way. */
static int present_layers(const SDL_FRect *dst, float alpha) {
    const SmFrame *c = smooth_cur(), *p = smooth_prev();
    if (s_flat_only || !g_smooth_capture || !c->ok || c->w != g_fb.w) return 0;
    SDL_Texture *field = stream_texture(&s_field_tex, SM_FIELD_W, SM_FIELD_H);
    SDL_Texture *atlas = stream_texture(&s_atlas_tex, SM_MAX_PIECES * 8, 8);
    if (!field || !atlas) return 0;
    if (s_uploaded_gen != c->gen) {
        SDL_UpdateTexture(field, NULL, c->field, SM_FIELD_W * 4);
        for (int i = 0; i < c->n; i++)
            for (int r = 0; r < 8; r++)
                memcpy(&s_atlas_px[r * SM_MAX_PIECES * 8 + i * 8], &c->p[i].px[r * 8], 8 * 4);
        if (c->n) {
            const SDL_Rect rect = { 0, 0, c->n * 8, 8 };
            SDL_UpdateTexture(atlas, &rect, s_atlas_px, SM_MAX_PIECES * 8 * 4);
        }
        s_uploaded_gen = c->gen;
    }
    /* Always sharp: filtering the 8x8 pieces one by one would blend each
     * with its neighbours in the atlas and leave seams through sprites. A
     * smoothed picture is filtered whole afterwards (draw_picture). */
    SDL_SetTextureScaleMode(field, SDL_SCALEMODE_NEAREST);
    SDL_SetTextureScaleMode(atlas, SDL_SCALEMODE_NEAREST);
    if (alpha < 0) alpha = 0;
    if (alpha > 1) alpha = 1;
    /* The camera between the two frames; a cut (door, warp) is not blended. */
    const int dvx = (int16_t)(uint16_t)(c->vx - p->vx), dvy = (int16_t)(uint16_t)(c->vy - p->vy);
    const int blend = p->ok && p->w == c->w && abs(dvx) <= 64 * 4 && abs(dvy) <= 64 * 4;
    const float t = blend ? 1.0f - alpha : 0.0f;
    const float sx = dst->w / (float)g_fb.w, sy = dst->h / (float)g_fb.h;
    const float shift_x = t * (float)dvx / 4.0f, shift_y = t * (float)dvy / 4.0f;
    s_layers_now = 1;
    s_layers_t = t;
    s_layers_sx = shift_x;
    s_layers_sy = shift_y;

    /* Debug: M1_SMOOTH_TRACE=path logs every present: the game frame, the
     * blend, the camera and each object piece's world position. */
    static FILE *s_trace;
    static int s_trace_open;
    if (!s_trace_open) {
        s_trace_open = 1;
        if (getenv("M1_SMOOTH_TRACE")) s_trace = fopen(getenv("M1_SMOOTH_TRACE"), "w");
    }
    if (s_trace) fprintf(s_trace, "P %u %.3f %d %.2f %.2f |", c->gen, alpha, blend,
                         (float)c->vx / 4.0f - shift_x, (float)c->vy / 4.0f - shift_y);
    static ObjBox cb[256], pb[256];
    obj_boxes(c, cb);
    if (blend) obj_boxes(p, pb);
    else memset(pb, 0, sizeof(pb));
    /* Each object's move since the previous frame: from the same object,
     * or (when the game handed its sprite slot to another object for a
     * frame) the nearest object of the same shape there. */
    static uint8_t moved[256];
    static int16_t mdx[256], mdy[256];
    memset(moved, 0, sizeof(moved));
    for (int id = 1; id < 256 && blend; id++) {
        if (!cb[id].n) continue;
        /* By the object's own sprite position (any number of pieces). */
        if (c->has_anchor[id] && p->has_anchor[id]) {
            const int dx = (((c->ax[id] - p->ax[id]) % 512) + 768) % 512 - 256;
            const int dy = (((c->ay[id] - p->ay[id]) % 512) + 768) % 512 - 256;
            if (abs(dx) <= 24 && abs(dy) <= 24) {
                moved[id] = 1;
                mdx[id] = (int16_t)dx;
                mdy[id] = (int16_t)dy;
            }
            continue;
        }
        int best = -1, bd = 25;
        if (pb[id].n == cb[id].n && abs(cb[id].x - pb[id].x) <= 24 && abs(cb[id].y - pb[id].y) <= 24)
            best = id;
        else
            for (int j = 1; j < 256; j++) {
                if (pb[j].n != cb[id].n) continue;
                const int d = abs(cb[id].x - pb[j].x) > abs(cb[id].y - pb[j].y) ? abs(cb[id].x - pb[j].x)
                                                                                 : abs(cb[id].y - pb[j].y);
                if (d < bd) { bd = d; best = j; }
            }
        if (best < 0) continue;
        moved[id] = 1;
        mdx[id] = (int16_t)(cb[id].x - pb[best].x);
        mdy[id] = (int16_t)(cb[id].y - pb[best].y);
    }
    const SDL_Rect clip = { (int)dst->x, (int)dst->y, (int)dst->w, (int)dst->h };
    SDL_SetRenderClipRect(s_renderer, &clip);
    const uint32_t bd = c->backdrop;
    SDL_SetRenderDrawColor(s_renderer, (bd >> 16) & 0xff, (bd >> 8) & 0xff, bd & 0xff, 255);
    SDL_RenderFillRect(s_renderer, dst);
    for (int pass = 0; pass < 3; pass++) {
        if (pass == 1) {
            const SDL_FRect src = { 0, 0, (float)(c->w + 2 * SM_MARGIN), (float)SM_FIELD_H };
            const SDL_FRect at = { dst->x + (shift_x - SM_MARGIN) * sx, dst->y + (shift_y - SM_MARGIN) * sy,
                                   src.w * sx, src.h * sy };
            SDL_RenderTexture(s_renderer, field, &src, &at);
            continue;
        }
        for (int i = 0; i < c->n; i++) {
            const SmPiece *q = &c->p[i];
            if ((pass == 0) != (q->behind != 0)) continue;
            /* On screen, an object moves from where it was to where it is
             * (the camera's own move cancels out). Anything that cannot be
             * followed (no object, or its sprite changed shape) is taken
             * to stand still in the world and moves with the field. */
            /* Only the party is followed between frames: it moves with the
             * camera, smoothly. Others (NPCs, enemies) step a pixel some
             * frames and none on others, or in bursts, and blended they
             * lurch; they stay where the game put them, moving with the
             * field. */
            float x = (float)q->x + shift_x, y = (float)q->y + shift_y;
            if (q->id && moved[q->id] && c->party[q->id]) {
                x = (float)q->x - t * (float)mdx[q->id];
                y = (float)q->y - t * (float)mdy[q->id];
            }
            if (s_trace) {
                /* World position (pixels): the picture's interpolated origin
                 * plus the piece's place in it. */
                const float wx = (float)c->vx / 4.0f - shift_x + x, wy = (float)c->vy / 4.0f - shift_y + y;
                fprintf(s_trace, " %u:%.2f,%.2f", q->id, wx, wy);
            }
            const SDL_FRect src = { (float)(i * 8), 0, 8, 8 };
            const SDL_FRect at = { dst->x + x * sx, dst->y + y * sy, 8 * sx, 8 * sy };
            SDL_RenderTexture(s_renderer, atlas, &src, &at);
        }
    }
    SDL_SetRenderClipRect(s_renderer, NULL);
    if (s_trace) fputc('\n', s_trace);
    return 1;
}

/* The game's sprites over the picture (video_set_sprites): copied when
 * set, uploaded to a texture each when drawn, filtered to their place. */
static struct { uint32_t *px; int w, h, cap; float x, y, dw, dh; int flip; SDL_Texture *t; int tw, th, dirty; int key, has_prev; float px0, py0; } s_spr[VIDEO_MAX_SPRITES];
static int s_spr_n;
/* Smooth motion: where each keyed sprite was one game frame before (its
 * place in the picture), and, for this present, whether the layers were
 * drawn and how far back between the two frames they are (t, 0 = the
 * latest) with the camera's shift (pixels) at that point. */
static struct { int key; float x, y; } s_spr_last[VIDEO_MAX_SPRITES];
static int s_spr_last_n;
static void compose(uint32_t *img, int k);

void video_set_sprites(const VideoSprite *v, int n) {
    if (n > VIDEO_MAX_SPRITES) n = VIDEO_MAX_SPRITES;
    /* The places they had, for the in-between positions. */
    s_spr_last_n = 0;
    for (int i = 0; i < s_spr_n; i++)
        if (s_spr[i].key) {
            s_spr_last[s_spr_last_n].key = s_spr[i].key;
            s_spr_last[s_spr_last_n].x = s_spr[i].x;
            s_spr_last[s_spr_last_n].y = s_spr[i].y;
            s_spr_last_n++;
        }
    int k = 0;
    for (int i = 0; i < n; i++) {
        const int sz = v[i].w * v[i].h;
        if (sz <= 0) continue;
        if (s_spr[k].cap < sz) {
            uint32_t *p = realloc(s_spr[k].px, (size_t)sz * 4);
            if (!p) continue;
            s_spr[k].px = p;
            s_spr[k].cap = sz;
        }
        memcpy(s_spr[k].px, v[i].px, (size_t)sz * 4);
        s_spr[k].w = v[i].w;
        s_spr[k].h = v[i].h;
        s_spr[k].x = v[i].x;
        s_spr[k].y = v[i].y;
        s_spr[k].dw = v[i].dw;
        s_spr[k].dh = v[i].dh;
        s_spr[k].flip = v[i].flip;
        s_spr[k].key = v[i].key;
        s_spr[k].has_prev = 0;
        for (int j = 0; j < s_spr_last_n && v[i].key; j++)
            if (s_spr_last[j].key == v[i].key) {
                s_spr[k].has_prev = 1;
                s_spr[k].px0 = s_spr_last[j].x;
                s_spr[k].py0 = s_spr_last[j].y;
            }
        s_spr[k].dirty = 1;
        k++;
    }
    s_spr_n = k;
}

static void draw_sprites(const SDL_FRect *dst) {
    if (!s_spr_n || !s_renderer || s_sprites_in) return;
    const float sx = dst->w / (float)g_fb.w, sy = dst->h / (float)g_fb.h;
    /* Only on the picture, never in the border round it. */
    const SDL_Rect clip = { (int)ceilf(dst->x), (int)ceilf(dst->y), (int)floorf(dst->w), (int)floorf(dst->h) };
    SDL_SetRenderClipRect(s_renderer, &clip);
    for (int i = 0; i < s_spr_n; i++) {
        if (!s_spr[i].t || s_spr[i].tw != s_spr[i].w || s_spr[i].th != s_spr[i].h) {
            if (s_spr[i].t) SDL_DestroyTexture(s_spr[i].t);
            s_spr[i].t = SDL_CreateTexture(s_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, s_spr[i].w, s_spr[i].h);
            if (!s_spr[i].t) continue;
            s_spr[i].tw = s_spr[i].w;
            s_spr[i].th = s_spr[i].h;
            s_spr[i].dirty = 1;
        }
        if (s_spr[i].dirty) {
            SDL_UpdateTexture(s_spr[i].t, NULL, s_spr[i].px, s_spr[i].w * 4);
            s_spr[i].dirty = 0;
        }
        SDL_SetTextureBlendMode(s_spr[i].t, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(s_spr[i].t, SDL_SCALEMODE_LINEAR);
        /* Smooth motion: between where it was and where it is (a jump, or
         * nothing to go by: it moves with the field). */
        float x = s_spr[i].x, y = s_spr[i].y;
        if (s_layers_now) {
            const float ddx = s_spr[i].x - s_spr[i].px0, ddy = s_spr[i].y - s_spr[i].py0;
            if (s_spr[i].has_prev && fabsf(ddx) <= 24 && fabsf(ddy) <= 24) {
                x -= s_layers_t * ddx;
                y -= s_layers_t * ddy;
            } else {
                x += s_layers_sx;
                y += s_layers_sy;
            }
        }
        const SDL_FRect at = { dst->x + x * sx, dst->y + y * sy, s_spr[i].dw * sx, s_spr[i].dh * sy };
        SDL_RenderTextureRotated(s_renderer, s_spr[i].t, NULL, &at, 0.0, NULL,
                                 s_spr[i].flip ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
    }
    SDL_SetRenderClipRect(s_renderer, NULL);
}

/* The game picture at dst on the current render target (back: that
 * target, restored after drawing into s_prescaled). Smooth, and Fit at a
 * fractional size, first draw the picture sharp at whole multiples
 * (Smooth: 2x; Fit: rounded up) and then filter it to dst in one go
 * ("sharp bilinear"), whether it is the plain frame or the layers. */
static int draw_rounded(const SDL_FRect *dst);
static void draw_lcd_grid(const SDL_FRect *dst);
static int s_lcd_done; /* this frame's grid is in the picture already */
static const uint32_t *frame_for_filter(int *sprites_in);

static void draw_picture(const SDL_FRect *dst, SDL_Texture *back, float alpha) {
    const float sx = dst->w / (float)g_fb.w, sy = dst->h / (float)g_fb.h;
    if (g_config.filter == FILTER_ROUNDED && sx >= 2.0f && sy >= 2.0f && draw_rounded(dst)) {
        s_presents++;
        draw_sprites(dst);
        return;
    }
    const int whole = fabsf(sx - roundf(sx)) < 0.001f && fabsf(sy - roundf(sy)) < 0.001f;
    int kx = 0, ky = 0; /* 0: straight to dst */
    if (g_config.filter == FILTER_SMOOTH) {
        kx = sx >= 2.0f ? 2 : 1;
        ky = sy >= 2.0f ? 2 : 1;
    } else if (!whole && sx >= 1.0f && sy >= 1.0f) {
        kx = (int)ceilf(sx);
        ky = (int)ceilf(sy);
    }
    s_presents++;
    SDL_Texture *pic = s_picture ? s_picture : s_texture;
    if (pic == s_texture) SDL_SetTextureScaleMode(s_texture, SDL_SCALEMODE_NEAREST);
    SDL_Texture *pre = kx ? prescaled(g_fb.w * kx, g_fb.h * ky) : NULL;
    if (!pre || !SDL_SetRenderTarget(s_renderer, pre)) {
        if (present_layers(dst, alpha)) s_layered++;
        else SDL_RenderTexture(s_renderer, pic, NULL, dst);
        draw_sprites(dst);
        return;
    }
    const SDL_FRect at = { 0, 0, (float)(g_fb.w * kx), (float)(g_fb.h * ky) };
    if (present_layers(&at, alpha)) s_layered++;
    else SDL_RenderTexture(s_renderer, pic, NULL, &at);
    /* LCD at a fractional size: the grid goes on at the whole multiple,
     * where every cell is the same, and is scaled with the picture. */
    if (g_config.filter == FILTER_LCD && kx >= 3 && ky >= 3) {
        draw_sprites(&at);
        s_sprites_in = 1;
        draw_lcd_grid(&at);
        s_lcd_done = 1;
    }
    SDL_SetRenderTarget(s_renderer, back);
    SDL_SetTextureBlendMode(pre, SDL_BLENDMODE_NONE);
    SDL_RenderTexture(s_renderer, pre, NULL, dst);
    draw_sprites(dst);
}

/* Rounded: Scale2x (Andrea Mazzoleni's EPX-style rule, written here from
 * its published description) applied twice, the frame at 4x, then drawn
 * to dst with bilinear filtering. Each pixel E with neighbours B (above),
 * D (left), F (right), H (below) becomes four: a corner takes the colour of
 * the two neighbours beside it when they match each other and the other
 * pair differs, which rounds staircases into diagonals. */
static void scale2x(const uint32_t *in, int w, int h, uint32_t *out) {
    for (int y = 0; y < h; y++) {
        const uint32_t *r = in + (size_t)y * w;
        const uint32_t *up = y > 0 ? r - w : r, *dn = y < h - 1 ? r + w : r;
        uint32_t *o0 = out + (size_t)(2 * y) * (2 * w), *o1 = o0 + 2 * w;
        for (int x = 0; x < w; x++) {
            const uint32_t E = r[x], B = up[x], H = dn[x];
            const uint32_t D = x > 0 ? r[x - 1] : E, F = x < w - 1 ? r[x + 1] : E;
            if (B != H && D != F) {
                o0[2 * x] = D == B ? D : E;
                o0[2 * x + 1] = B == F ? F : E;
                o1[2 * x] = D == H ? D : E;
                o1[2 * x + 1] = H == F ? F : E;
            } else {
                o0[2 * x] = o0[2 * x + 1] = o1[2 * x] = o1[2 * x + 1] = E;
            }
        }
    }
}

static SDL_Texture *s_round_tex;
static int s_round_w, s_round_h;
static uint32_t *s_round_px;
static size_t s_round_n;

static int draw_rounded(const SDL_FRect *dst) {
    const int w = g_fb.w, h = g_fb.h;
    const size_t need = (size_t)w * h * 20; /* 2x (4) + 4x (16) */
    if (s_round_n < need) {
        free(s_round_px);
        s_round_px = malloc(need * 4);
        s_round_n = s_round_px ? need : 0;
        if (!s_round_px) return 0;
    }
    if (!s_round_tex || s_round_w != w * 4 || s_round_h != h * 4) {
        if (s_round_tex) SDL_DestroyTexture(s_round_tex);
        s_round_tex = SDL_CreateTexture(s_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w * 4, h * 4);
        s_round_w = w * 4;
        s_round_h = h * 4;
        if (!s_round_tex) return 0;
    }
    uint32_t *x2 = s_round_px, *x4 = s_round_px + (size_t)w * h * 4;
    int spr_in_;
    scale2x(frame_for_filter(&spr_in_), w, h, x2);
    scale2x(x2, w * 2, h * 2, x4);
    SDL_UpdateTexture(s_round_tex, NULL, x4, w * 16);
    SDL_SetTextureScaleMode(s_round_tex, SDL_SCALEMODE_LINEAR);
    SDL_SetTextureBlendMode(s_round_tex, SDL_BLENDMODE_NONE);
    return SDL_RenderTexture(s_renderer, s_round_tex, NULL, dst);
}

/* LCD: thin dark lines between the game's pixels, multiplied over the
 * picture, as on a handheld's screen. Only from 3x, where a line can be
 * thinner than a pixel. The grid is drawn once into a texture the size of
 * the picture (again when that changes) and laid over it in one pass. */
static SDL_Texture *s_lcd;
static SDL_FRect s_lcd_at;
static int s_lcd_fbw, s_lcd_fbh;

static void draw_lcd_grid(const SDL_FRect *dst) {
    const float sx = dst->w / (float)g_fb.w, sy = dst->h / (float)g_fb.h;
    if (sx < 3.0f || sy < 3.0f) return;
    const int w = (int)dst->w, h = (int)dst->h;
    if (!s_lcd || s_lcd_at.w != dst->w || s_lcd_at.h != dst->h || s_lcd_fbw != g_fb.w || s_lcd_fbh != g_fb.h) {
        if (s_lcd) SDL_DestroyTexture(s_lcd);
        s_lcd = SDL_CreateTexture(s_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
        uint32_t *px = s_lcd ? malloc((size_t)w * h * 4) : NULL;
        if (!px) {
            if (s_lcd) SDL_DestroyTexture(s_lcd);
            s_lcd = NULL;
            return;
        }
        const int lw = (int)fmaxf(1.0f, floorf(sx / 5.0f)), lh = (int)fmaxf(1.0f, floorf(sy / 5.0f));
        const uint32_t on = 0xffffffffu, off = 0xff969696u;
        for (int y = 0; y < h; y++) {
            /* the last lh rows of each game line */
            const int ly = (int)floorf((y + 0.5f) / sy), ny = (int)floorf((ly + 1) * sy);
            const int dark_row = ly < g_fb.h - 1 && y >= ny - lh;
            uint32_t *r = px + (size_t)y * w;
            for (int x = 0; x < w; x++) {
                const int lx = (int)floorf((x + 0.5f) / sx), nx = (int)floorf((lx + 1) * sx);
                r[x] = dark_row || (lx < g_fb.w - 1 && x >= nx - lw) ? off : on;
            }
        }
        SDL_UpdateTexture(s_lcd, NULL, px, w * 4);
        free(px);
        SDL_SetTextureBlendMode(s_lcd, SDL_BLENDMODE_MOD);
        SDL_SetTextureScaleMode(s_lcd, SDL_SCALEMODE_NEAREST);
        s_lcd_at = *dst;
        s_lcd_fbw = g_fb.w;
        s_lcd_fbh = g_fb.h;
    }
    SDL_RenderTexture(s_renderer, s_lcd, NULL, dst);
}

/* Draws src (scaled with mode, blended with blend) over to on the current
 * target, or through the curved grid when curved. */
static void pass(SDL_Texture *src, SDL_ScaleMode mode, SDL_BlendMode blend, float gain, const SDL_FRect *to,
                 int curved) {
    const uint8_t g = (uint8_t)lroundf(fminf(gain, 1.0f) * 255.0f);
    SDL_SetTextureScaleMode(src, mode);
    SDL_SetTextureBlendMode(src, blend);
    SDL_SetTextureColorMod(src, g, g, g);
    if (curved) draw_curved(src, to, fminf(gain, 1.0f));
    else SDL_RenderTexture(s_renderer, src, NULL, to);
    SDL_SetTextureColorMod(src, 255, 255, 255);
}

/* Scanlines and CRT, built from passes (RetroArch's CRT shaders do this in
 * one; the ideas are from Lottes' public-domain shader):
 * - the picture is drawn into s_scene at the output size;
 * - CRT: it is narrowed to three texels per game pixel and widened back
 *   with bilinear filtering, softening it slightly sideways like an
 *   electron beam while the lines stay sharp;
 * - the line shading is multiplied over it, and part of the light it takes
 *   away is added back evenly (lift), so the picture does not go dim
 *   (curved CRT: all into s_curved, then drawn through the curved grid);
 * - CRT: the aperture grille is multiplied over the screen;
 * - glow: the picture, blurred by halving it twice, is added faintly
 *   (about Lottes' bloom amount), a soft light around bright pixels.
 * Returns 0 if a render target is missing. */
static int present_crt(const SDL_FRect *dst, float sy, float alpha) {
    const FilterMode filter = g_config.filter;
    const int crt = filter == FILTER_CRT, curved = crt && g_config.crt_curve > 0;
    const int w = (int)dst->w, h = (int)dst->h;
    SDL_Texture *scene = target(&s_scene, w, h);
    SDL_Texture *soft = crt ? target(&s_soft, g_fb.w * 3, h) : NULL;
    SDL_Texture *g1 = target(&s_glow1, g_fb.w, g_fb.h);
    SDL_Texture *g2 = target(&s_glow2, g_fb.w / 2, g_fb.h / 2);
    SDL_Texture *g3 = target(&s_glow3, g_fb.w / 4, g_fb.h / 4);
    SDL_Texture *flat = curved ? target(&s_curved, w, h) : NULL;
    SDL_Texture *scan = scan_column(h, sy);
    SDL_Texture *mask = crt ? mask_triad() : NULL;
    if (!scene || (crt && (!soft || !mask)) || !g1 || !g2 || !g3 || (curved && !flat) || !scan) return 0;

    const SDL_FRect full = { 0, 0, (float)w, (float)h };
    SDL_SetRenderTarget(s_renderer, scene);
    SDL_SetRenderDrawColor(s_renderer, 0, 0, 0, 255);
    SDL_RenderClear(s_renderer);
    draw_picture(&full, scene, alpha);

    if (crt) {
        SDL_SetRenderTarget(s_renderer, soft);
        pass(scene, SDL_SCALEMODE_LINEAR, SDL_BLENDMODE_NONE, 1.0f, NULL, 0);
    }
    SDL_SetRenderTarget(s_renderer, g1);
    pass(scene, SDL_SCALEMODE_LINEAR, SDL_BLENDMODE_NONE, 1.0f, NULL, 0);
    SDL_SetRenderTarget(s_renderer, g2);
    pass(g1, SDL_SCALEMODE_LINEAR, SDL_BLENDMODE_NONE, 1.0f, NULL, 0);
    SDL_SetRenderTarget(s_renderer, g3);
    pass(g2, SDL_SCALEMODE_LINEAR, SDL_BLENDMODE_NONE, 1.0f, NULL, 0);

    /* The shaded picture: straight onto the screen, or into s_curved. */
    SDL_SetRenderTarget(s_renderer, flat);
    if (flat) {
        SDL_SetRenderDrawColor(s_renderer, 0, 0, 0, 255);
        SDL_RenderClear(s_renderer);
    }
    /* Flat colours end up at keep of their brightness: all but a quarter
     * of what the lines and grille take away comes back (glow included). */
    const float mask_mean = crt ? (1.0f + 2.0f * MASK_DARK) / 3.0f : 1.0f;
    const float glow_tight = 0.10f, glow_wide = 0.05f;
    const float keep = 1.0f - 0.25f * (1.0f - s_scan_mean * mask_mean);
    const float lift = fmaxf(0.0f, (keep - glow_tight - glow_wide) / mask_mean - s_scan_mean);
    SDL_Texture *base = crt ? soft : scene;
    const SDL_ScaleMode base_mode = crt ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST;
    const SDL_FRect *at = flat ? &full : dst;
    pass(base, base_mode, SDL_BLENDMODE_NONE, 1.0f, at, 0);
    SDL_RenderTexture(s_renderer, scan, NULL, at);
    if (lift > 0.0f) pass(base, base_mode, SDL_BLENDMODE_ADD, lift, at, 0);
    SDL_SetRenderTarget(s_renderer, NULL);
    if (flat) pass(flat, SDL_SCALEMODE_LINEAR, SDL_BLENDMODE_NONE, 1.0f, dst, 1);

    if (mask) SDL_RenderTextureTiled(s_renderer, mask, NULL, 1.0f, dst);
    pass(g2, SDL_SCALEMODE_LINEAR, SDL_BLENDMODE_ADD, glow_tight, dst, curved);
    pass(g3, SDL_SCALEMODE_LINEAR, SDL_BLENDMODE_ADD, glow_wide, dst, curved);
    return 1;
}

static Target s_native_t;

static Target s_signal;
static void lola_params(float *p);

/* Video signal other than RGB, without the CRT filter: the frame (smooth
 * motion's in-between one when there is one, drawn at the NES size and read
 * back; otherwise with the sprites drawn into it) through Lola Retro's cable
 * into s_signal, 1280 samples a line; without a GPU, Composite and RF
 * through composite_apply into s_texture. The layers are then not drawn
 * again. */
static void signal_frame(float alpha) {
    const size_t n = (size_t)g_fb.w * (size_t)g_fb.h;
    if (s_comp_n < n) {
        free(s_comp_px);
        s_comp_px = malloc(n * 4);
        s_comp_n = s_comp_px ? n : 0;
        if (!s_comp_px) return;
    }
    int done = 0;
    SDL_Texture *nt = g_smooth_capture ? target(&s_native_t, g_fb.w, g_fb.h) : NULL;
    if (nt && SDL_SetRenderTarget(s_renderer, nt)) {
        SDL_SetRenderDrawColor(s_renderer, 0, 0, 0, 255);
        SDL_RenderClear(s_renderer);
        const SDL_FRect full = { 0, 0, (float)g_fb.w, (float)g_fb.h };
        if (present_layers(&full, alpha)) {
            SDL_Surface *s = SDL_RenderReadPixels(s_renderer, NULL);
            SDL_Surface *a = s ? SDL_ConvertSurface(s, SDL_PIXELFORMAT_ARGB8888) : NULL;
            if (a && a->w == g_fb.w && a->h == g_fb.h) {
                for (int y = 0; y < a->h; y++)
                    memcpy(s_comp_px + (size_t)y * g_fb.w, (const uint8_t *)a->pixels + (size_t)y * a->pitch,
                           (size_t)g_fb.w * 4);
                done = 1;
            }
            SDL_DestroySurface(a);
            SDL_DestroySurface(s);
        }
        SDL_SetRenderTarget(s_renderer, NULL);
    }
    if (!done) compose(s_comp_px, 1);
    s_flat_only = 1;
    s_sprites_in = !done;
    if (s_lola) {
        float p[LOLA_PARAMS];
        lola_params(p);
        SDL_Texture *out = target(&s_signal, 1280, g_fb.h);
        if (out && lola_draw(s_renderer, s_comp_px, g_fb.w, g_fb.h, out, 1280, g_fb.h, p, REAL_FRAMES(), 0)) {
            SDL_SetTextureBlendMode(out, SDL_BLENDMODE_NONE);
            SDL_SetTextureScaleMode(out, SDL_SCALEMODE_LINEAR);
            s_picture = out;
            return;
        }
    }
    if (signal_composite(g_config.signal)) composite_apply(s_comp_px, g_fb.w, g_fb.h);
    SDL_UpdateTexture(s_texture, NULL, s_comp_px, g_fb.w * 4);
}

static Target s_lola_out;
static uint32_t *s_lola_px;
static size_t s_lola_n;

static void drop_textures(void) {
    if (s_field_tex) SDL_DestroyTexture(s_field_tex);
    if (s_atlas_tex) SDL_DestroyTexture(s_atlas_tex);
    s_field_tex = s_atlas_tex = NULL;
    s_uploaded_gen = 0;
    Target *const targets[] = { &s_scene, &s_soft, &s_glow1, &s_glow2, &s_glow3, &s_curved, &s_native_t, &s_lola_out, &s_signal };
    for (size_t i = 0; i < sizeof(targets) / sizeof(targets[0]); i++) destroy_target(targets[i]);
    if (s_scan) SDL_DestroyTexture(s_scan);
    if (s_mask) SDL_DestroyTexture(s_mask);
    if (s_prescaled) SDL_DestroyTexture(s_prescaled);
    if (s_round_tex) SDL_DestroyTexture(s_round_tex);
    if (s_lcd) SDL_DestroyTexture(s_lcd);
    s_scan = s_mask = s_prescaled = s_round_tex = s_lcd = NULL;
    for (int i = 0; i < VIDEO_MAX_SPRITES; i++) {
        if (s_spr[i].t) SDL_DestroyTexture(s_spr[i].t);
        s_spr[i].t = NULL;
    }
    if (s_texture) SDL_DestroyTexture(s_texture);
    s_texture = NULL;
}

/* Lola Retro's parameters: the NES preset (curved, or flat at Screen curve
 * 0, the curve scaled by the setting: 5 is the preset's) on the Video
 * signal's cable, with the whole frame on the tube. */
static void lola_params(float *p) {
    static const int k_cable[SIGNAL_COUNT] = { 3, 1, 2, 0 }; /* Lola's Cable: 0 RF ... 3 RGB */
    const float curve = (float)g_config.crt_curve / 5.0f;
    memcpy(p, curve > 0.0f ? g_lola_curved : g_lola_flat, sizeof(float) * LOLA_PARAMS);
    for (int i = 0; i < LOLA_PARAMS; i++) {
        const char *k = g_lola_param_names[i];
        if (!strcmp(k, "LR_CURV_X") || !strcmp(k, "LR_CURV_Y") || !strcmp(k, "LR_CORNER")) p[i] *= curve;
        else if (!strcmp(k, "LR_CABLE")) p[i] = (float)k_cable[g_config.signal];
        /* RF: Lola Retro's Old TV (RF) preset's noise. */
        else if (!strcmp(k, "LR_NOISE") && g_config.signal == SIGNAL_RF) p[i] = 0.09f;
        /* No overscan: the game's menus reach the frame's edges. */
        else if (!strcmp(k, "LR_OVERSCAN")) p[i] = 0.0f;
    }
}

/* CRT through Lola Retro (lola_params). The frame goes in at the NES's
 * size, the sprites drawn into it. */
static int present_lola(const SDL_FRect *dst) {
    if (!s_lola) return 0;
    const size_t n = (size_t)g_fb.w * (size_t)g_fb.h;
    const uint32_t *px = g_fb.px;
    if (s_spr_n) {
        if (s_lola_n < n) {
            free(s_lola_px);
            s_lola_px = malloc(n * 4);
            s_lola_n = s_lola_px ? n : 0;
        }
        if (s_lola_px) {
            compose(s_lola_px, 1);
            px = s_lola_px;
        }
    }
    float p[LOLA_PARAMS];
    lola_params(p);
    const int w = (int)dst->w, h = (int)dst->h;
    SDL_Texture *out = target(&s_lola_out, w, h);
    if (!out || !lola_draw(s_renderer, px, g_fb.w, g_fb.h, out, w, h, p, REAL_FRAMES(), 1)) return 0;
    SDL_SetTextureBlendMode(out, SDL_BLENDMODE_NONE);
    SDL_SetTextureScaleMode(out, SDL_SCALEMODE_NEAREST);
    SDL_RenderTexture(s_renderer, out, NULL, dst);
    return 1;
}

/* Where the picture was last shown, in output pixels (tap to walk). */
static SDL_FRect s_shown_at;

int video_point_to_fb(float wx, float wy, float *fx, float *fy) {
    if (!s_window || s_shown_at.w <= 0 || s_shown_at.h <= 0) return 0;
    int w, h, pw, ph;
    SDL_GetWindowSize(s_window, &w, &h);
    SDL_GetWindowSizeInPixels(s_window, &pw, &ph);
    const float ox = w > 0 ? wx * pw / w : wx, oy = h > 0 ? wy * ph / h : wy;
    *fx = (ox - s_shown_at.x) / s_shown_at.w * (float)g_fb.w;
    *fy = (oy - s_shown_at.y) / s_shown_at.h * (float)g_fb.h;
    return *fx >= 0 && *fy >= 0 && *fx < g_fb.w && *fy < g_fb.h;
}

static void compose(uint32_t *img, int K);

/* The frame the filters start from: with Scanlines, LCD, Rounded and CRT the
 * sprites (the visible enemies) are put into it at the NES's resolution
 * first, so the filter treats them as the rest of the picture; so with CRT,
 * for its simpler version without the GPU (Android, older PCs). Without them, the frame itself. */
static uint32_t *s_with_spr;
static size_t s_with_spr_n;
static const uint32_t *frame_for_filter(int *sprites_in) {
    *sprites_in = 0;
    const FilterMode f = g_config.filter;
    if (!s_spr_n || (f != FILTER_SCANLINES && f != FILTER_LCD && f != FILTER_ROUNDED && f != FILTER_CRT)) return g_fb.px;
    /* Smooth motion: Scanlines, LCD and the simpler CRT are drawn from its
     * layers, with the sprites over them in between positions; baked in,
     * they would turn smooth motion off. (Rounded and Lola Retro start
     * from the NES-size picture: they keep it baked, and plain motion.) */
    if (g_smooth_capture && smooth_cur()->ok && f != FILTER_ROUNDED && !(f == FILTER_CRT && s_lola)) return g_fb.px;
    const size_t n = (size_t)g_fb.w * g_fb.h;
    if (s_with_spr_n < n) {
        uint32_t *p = realloc(s_with_spr, n * 4);
        if (!p) return g_fb.px;
        s_with_spr = p;
        s_with_spr_n = n;
    }
    compose(s_with_spr, 1);
    *sprites_in = 1;
    return s_with_spr;
}

void video_present(float alpha) {
    if (s_headless) return;
    if (s_lost) renew_renderer();
    if (!s_renderer) { SDL_Delay(1); return; }
    SDL_ClearError();
    int spr_in;
    s_layers_now = 0;
    const uint32_t *frame = frame_for_filter(&spr_in);
    SDL_UpdateTexture(s_texture, NULL, frame, g_fb.w * 4);
    s_flat_only = spr_in; /* (smooth motion's layers would leave them out) */
    s_lcd_done = 0;
    s_picture = NULL;
    s_sprites_in = spr_in;
    if (g_config.signal != SIGNAL_RGB && !(g_config.filter == FILTER_CRT && s_lola) &&
        (s_lola || signal_composite(g_config.signal)))
        signal_frame(alpha);
    int ww, wh;
    SDL_GetCurrentRenderOutputSize(s_renderer, &ww, &wh);
    const float src_w = (float)g_fb.w * pixel_aspect(), src_h = (float)g_fb.h;
    SDL_FRect dst;
    if (g_config.scale_mode == SCALE_STRETCH) {
        dst = (SDL_FRect){ 0, 0, (float)ww, (float)wh };
    } else {
        float s = fminf((float)ww / src_w, (float)wh / src_h);
        if (s >= 1.0f) s = floorf(s); /* pixel perfect: whole multiples */
        dst.w = floorf(src_w * s);
        dst.h = floorf(src_h * s);
        dst.x = floorf(((float)ww - dst.w) * 0.5f);
        dst.y = floorf(((float)wh - dst.h) * 0.5f);
    }
    s_shown_at = dst;
    SDL_SetRenderDrawColor(s_renderer, 0, 0, 0, 255);
    SDL_RenderClear(s_renderer);
    const float sy = dst.h / (float)g_fb.h;
    /* Scanlines need at least two output rows per line to read as lines. */
    const int lines = filter_has_scanlines(g_config.filter) && sy >= 2.0f;
    const int lola = g_config.filter == FILTER_CRT && sy >= 2.0f && present_lola(&dst);
    if (!lola && (!lines || !present_crt(&dst, sy, alpha))) {
        SDL_SetRenderTarget(s_renderer, NULL);
        draw_picture(&dst, NULL, alpha);
        if (g_config.filter == FILTER_LCD && !s_lcd_done) draw_lcd_grid(&dst);
    }
    touch_draw(s_renderer, ww, wh);
    present_shot();
    SDL_RenderPresent(s_renderer);
    if (*SDL_GetError() && device_lost()) s_lost = 1;
}

/* The frame with the sprites over it (video_set_sprites) at k times its
 * size, into img (w*k x h*k). */
static void compose(uint32_t *img, int K) {
    const int w = g_fb.w * K, h = g_fb.h * K;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) img[(size_t)y * w + x] = g_fb.px[(y / K) * g_fb.w + x / K];
    for (int i = 0; i < s_spr_n; i++) {
        const float x0 = s_spr[i].x * K, y0 = s_spr[i].y * K, dw = s_spr[i].dw * K, dh = s_spr[i].dh * K;
        for (int y = (int)floorf(y0); y < (int)ceilf(y0 + dh); y++)
            for (int x = (int)floorf(x0); x < (int)ceilf(x0 + dw); x++) {
                if (x < 0 || y < 0 || x >= w || y >= h) continue;
                /* bilinear, as the GPU's linear filter */
                float u = (x + 0.5f - x0) / dw * s_spr[i].w - 0.5f, v = (y + 0.5f - y0) / dh * s_spr[i].h - 0.5f;
                if (s_spr[i].flip) u = s_spr[i].w - 1 - u;
                const int u0 = (int)floorf(u), v0 = (int)floorf(v);
                const float fu = u - u0, fv = v - v0;
                float acc[4] = { 0 };
                for (int k = 0; k < 4; k++) {
                    const int uu = u0 + (k & 1), vv = v0 + (k >> 1);
                    if (uu < 0 || vv < 0 || uu >= s_spr[i].w || vv >= s_spr[i].h) continue;
                    const float wgt = ((k & 1) ? fu : 1 - fu) * ((k >> 1) ? fv : 1 - fv);
                    const uint32_t c = s_spr[i].px[vv * s_spr[i].w + uu];
                    const float a = (float)(c >> 24) / 255.0f * wgt;
                    acc[0] += a;
                    acc[1] += a * ((c >> 16) & 255);
                    acc[2] += a * ((c >> 8) & 255);
                    acc[3] += a * (c & 255);
                }
                if (acc[0] <= 0.0f) continue;
                const uint32_t d = img[(size_t)y * w + x];
                const float a = fminf(acc[0], 1.0f);
                const int r = (int)(acc[1] + ((d >> 16) & 255) * (1 - a)), g = (int)(acc[2] + ((d >> 8) & 255) * (1 - a)),
                          b = (int)(acc[3] + (d & 255) * (1 - a));
                img[(size_t)y * w + x] = 0xff000000u | (uint32_t)(r > 255 ? 255 : r) << 16 | (uint32_t)(g > 255 ? 255 : g) << 8 |
                                         (uint32_t)(b > 255 ? 255 : b);
            }
    }
}

int video_screenshot(const char *path) {
    if (s_spr_n) { /* with the sprites: the frame at 3x, them over it */
        enum { K = 3 };
        const int w = g_fb.w * K, h = g_fb.h * K;
        uint32_t *img = malloc((size_t)w * h * 4);
        if (!img) return 0;
        compose(img, K);
        SDL_Surface *s = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_ARGB8888, img, w * 4);
        const bool ok = s && SDL_SaveBMP(s, path);
        SDL_DestroySurface(s);
        free(img);
        return ok ? 1 : 0;
    }
    SDL_Surface *s = SDL_CreateSurfaceFrom(g_fb.w, g_fb.h, SDL_PIXELFORMAT_ARGB8888,
                                           g_fb.px, g_fb.w * 4);
    if (!s) return 0;
    const bool ok = SDL_SaveBMP(s, path);
    SDL_DestroySurface(s);
    return ok ? 1 : 0;
}
