#include "platform/lola.h"
#include "platform/lola_shaders.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Lola Retro's lite NES preset (third_party/lola-retro, nes-*.slangp) run
 * on the renderer's GPU device. The frame is uploaded, the seven passes
 * run in a command buffer of their own (submitted before the renderer's,
 * which then draws the result), each into a float texture sized as the
 * preset says, the last into the caller's target. Without the CRT only
 * the cable runs (native, encode, decode), and the port's signal-out pass
 * copies the decoded picture into the target. */

enum { P_NATIVE, P_ENCODE, P_DECODE, P_GLOW_H, P_GLOW_V, P_BEAM, P_CRT, P_SIGNAL };

typedef struct Tex { SDL_GPUTexture *t; int w, h; } Tex;

static SDL_GPUDevice *s_dev;
static SDL_GPUTextureFormat s_out_fmt;
static SDL_GPUGraphicsPipeline *s_pipe[LOLA_PASSES];
static SDL_GPUSampler *s_nearest, *s_linear;
static Tex s_src, s_tex[P_CRT];
static SDL_GPUTransferBuffer *s_upload;
static int s_upload_n;
static int s_failed;

/* The uniform blocks: UBO (MVP, then the parameters) and RetroArch's
 * push constants, both std140. */
typedef struct Ubo { float mvp[16]; float p[LOLA_PARAMS]; float pad[4]; } Ubo;
typedef struct Push { float source[4], original[4], output[4]; uint32_t frame, pad[3]; } Push;

static SDL_GPUShader *shader(const LolaPassCode *c, SDL_GPUShaderFormat fmt, int frag) {
    const LolaCode *code = fmt == SDL_GPU_SHADERFORMAT_SPIRV ? &c->spirv
                           : fmt == SDL_GPU_SHADERFORMAT_MSL ? &c->msl : &c->dxil;
    SDL_GPUShaderCreateInfo ci;
    memset(&ci, 0, sizeof(ci));
    ci.code = frag ? code->frag : code->vert;
    ci.code_size = frag ? code->frag_n : code->vert_n;
    ci.entrypoint = fmt == SDL_GPU_SHADERFORMAT_MSL ? "main0" : "main";
    ci.format = fmt;
    ci.stage = frag ? SDL_GPU_SHADERSTAGE_FRAGMENT : SDL_GPU_SHADERSTAGE_VERTEX;
    ci.num_samplers = frag ? (Uint32)c->samplers : 0;
    ci.num_uniform_buffers = 2;
    return SDL_CreateGPUShader(s_dev, &ci);
}

/* Why Lola Retro could not start (for Settings' CRT hint and the log). */
static char s_why[96];
void lola_set_why(const char *w) { SDL_strlcpy(s_why, w ? w : "", sizeof(s_why)); if (w && *w) SDL_Log("Lola Retro unavailable: %s", w); }
const char *lola_why(void) { return s_why; }

static int init(SDL_GPUDevice *dev, SDL_GPUTextureFormat out_fmt) {
    if (s_dev == dev && s_out_fmt == out_fmt) return 1;
    lola_shutdown();
    s_dev = dev;
    s_out_fmt = out_fmt;
    const SDL_GPUShaderFormat have = SDL_GetGPUShaderFormats(dev);
    const SDL_GPUShaderFormat fmt = (have & SDL_GPU_SHADERFORMAT_SPIRV) ? SDL_GPU_SHADERFORMAT_SPIRV
                                    : (have & SDL_GPU_SHADERFORMAT_DXIL) ? SDL_GPU_SHADERFORMAT_DXIL
                                    : (have & SDL_GPU_SHADERFORMAT_MSL) ? SDL_GPU_SHADERFORMAT_MSL : 0;
    if (!fmt) { lola_set_why("no shader format"); return 0; }
    for (int i = 0; i < LOLA_PASSES; i++) {
        SDL_GPUShader *vs = shader(&g_lola_passes[i], fmt, 0), *fs = shader(&g_lola_passes[i], fmt, 1);
        SDL_GPUColorTargetDescription target;
        memset(&target, 0, sizeof(target));
        target.format = (i == P_CRT || i == P_SIGNAL) ? out_fmt : SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        SDL_GPUGraphicsPipelineCreateInfo pi;
        memset(&pi, 0, sizeof(pi));
        pi.vertex_shader = vs;
        pi.fragment_shader = fs;
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.target_info.num_color_targets = 1;
        pi.target_info.color_target_descriptions = &target;
        if (vs && fs) s_pipe[i] = SDL_CreateGPUGraphicsPipeline(dev, &pi);
        if (vs) SDL_ReleaseGPUShader(dev, vs);
        if (fs) SDL_ReleaseGPUShader(dev, fs);
        if (!s_pipe[i]) {
            char w[96];
            SDL_snprintf(w, sizeof(w), "%s: %s", g_lola_passes[i].name, SDL_GetError());
            lola_set_why(w);
            return 0;
        }
    }
    SDL_GPUSamplerCreateInfo si;
    memset(&si, 0, sizeof(si));
    si.address_mode_u = si.address_mode_v = si.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    si.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    si.min_filter = si.mag_filter = SDL_GPU_FILTER_NEAREST;
    s_nearest = SDL_CreateGPUSampler(dev, &si);
    si.min_filter = si.mag_filter = SDL_GPU_FILTER_LINEAR;
    s_linear = SDL_CreateGPUSampler(dev, &si);
    return s_nearest && s_linear;
}

static SDL_GPUTexture *texture(Tex *t, int w, int h, SDL_GPUTextureFormat fmt) {
    if (t->t && t->w == w && t->h == h) return t->t;
    if (t->t) SDL_ReleaseGPUTexture(s_dev, t->t);
    SDL_GPUTextureCreateInfo ci;
    memset(&ci, 0, sizeof(ci));
    ci.type = SDL_GPU_TEXTURETYPE_2D;
    ci.format = fmt;
    ci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    ci.width = (Uint32)w;
    ci.height = (Uint32)h;
    ci.layer_count_or_depth = 1;
    ci.num_levels = 1;
    t->t = SDL_CreateGPUTexture(s_dev, &ci);
    t->w = w;
    t->h = h;
    return t->t;
}

static void size4(float v[4], int w, int h) {
    v[0] = (float)w;
    v[1] = (float)h;
    v[2] = 1.0f / (float)w;
    v[3] = 1.0f / (float)h;
}

int lola_prepare(SDL_Renderer *r) {
    SDL_GPUDevice *dev = SDL_GetPointerProperty(SDL_GetRendererProperties(r), SDL_PROP_RENDERER_GPU_DEVICE_POINTER, NULL);
    if (!dev) lola_set_why("no GPU device");
    if (dev && init(dev, SDL_GetGPUTextureFormatFromPixelFormat(SDL_PIXELFORMAT_ARGB8888))) { s_failed = 0; return 1; }
    lola_shutdown();
    s_failed = 1;
    return 0;
}

int lola_draw(SDL_Renderer *r, const uint32_t *px, int w, int h, SDL_Texture *out, int out_w, int out_h,
              const float *params, unsigned frame, int crt) {
    if (s_failed) return 0;
    SDL_GPUDevice *dev = SDL_GetPointerProperty(SDL_GetRendererProperties(r), SDL_PROP_RENDERER_GPU_DEVICE_POINTER, NULL);
    SDL_GPUTexture *dst = SDL_GetPointerProperty(SDL_GetTextureProperties(out), SDL_PROP_TEXTURE_GPU_TEXTURE_POINTER, NULL);
    if (!dev || !dst) return 0;
    if (!init(dev, SDL_GetGPUTextureFormatFromPixelFormat(out->format))) {
        lola_shutdown();
        s_failed = 1;
        return 0;
    }
    /* Pass sizes from the preset: source, encoder 1280 samples per line,
     * glow at 1/8 x 1/2, beam the screen's width x 2.05 lines, screen. */
    const int pw[LOLA_PASSES] = { w, 1280, 1280, 160, 160, out_w, out_w, out_w };
    const int ph[LOLA_PASSES] = { h, h, h, h / 2, h / 2, (int)(h * 2.05f), out_h, out_h };
    static const int k_crt[] = { P_NATIVE, P_ENCODE, P_DECODE, P_GLOW_H, P_GLOW_V, P_BEAM, P_CRT };
    static const int k_cable[] = { P_NATIVE, P_ENCODE, P_DECODE, P_SIGNAL };
    const int *list = crt ? k_crt : k_cable;
    const int count = crt ? (int)(sizeof(k_crt) / sizeof(k_crt[0])) : (int)(sizeof(k_cable) / sizeof(k_cable[0]));
    SDL_GPUTexture *src = texture(&s_src, w, h, SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM);
    SDL_GPUTexture *tex[LOLA_PASSES];
    for (int j = 0; j < count - 1; j++) {
        const int i = list[j];
        if (!(tex[i] = texture(&s_tex[i], pw[i], ph[i], SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT))) return 0;
    }
    tex[list[count - 1]] = dst;
    if (!src) return 0;

    const int bytes = w * h * 4;
    if (s_upload_n < bytes) {
        if (s_upload) SDL_ReleaseGPUTransferBuffer(dev, s_upload);
        SDL_GPUTransferBufferCreateInfo ti = { SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, (Uint32)bytes, 0 };
        s_upload = SDL_CreateGPUTransferBuffer(dev, &ti);
        s_upload_n = s_upload ? bytes : 0;
        if (!s_upload) return 0;
    }
    void *map = SDL_MapGPUTransferBuffer(dev, s_upload, true);
    if (!map) return 0;
    memcpy(map, px, (size_t)bytes);
    SDL_UnmapGPUTransferBuffer(dev, s_upload);

    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(dev);
    if (!cmd) return 0;
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(cmd);
    const SDL_GPUTextureTransferInfo from = { s_upload, 0, (Uint32)w, (Uint32)h };
    SDL_GPUTextureRegion to;
    memset(&to, 0, sizeof(to));
    to.texture = src;
    to.w = (Uint32)w;
    to.h = (Uint32)h;
    to.d = 1;
    SDL_UploadToGPUTexture(copy, &from, &to, true);
    SDL_EndGPUCopyPass(copy);

    static Ubo ubo;
    memset(&ubo, 0, sizeof(ubo));
    ubo.mvp[0] = ubo.mvp[5] = ubo.mvp[10] = ubo.mvp[15] = 1.0f;
    memcpy(ubo.p, params, sizeof(ubo.p));
    Push push;
    memset(&push, 0, sizeof(push));
    size4(push.original, w, h);
    push.frame = frame;
    for (int j = 0; j < count; j++) {
        const int i = list[j];
        /* What each pass reads: its Source is the pass before (Original:
         * the frame), the others by name. The first two passes read
         * texels as they are; the rest filtered. */
        SDL_GPUTextureSamplerBinding b[LOLA_MAX_SAMPLERS];
        const int in = j == 0 ? -1 : list[j - 1];
        for (int k = 0; k < g_lola_passes[i].samplers; k++) {
            const char *n = g_lola_passes[i].sampler[k];
            const int from_pass = !strcmp(n, "Original") ? -1 : !strcmp(n, "LR_Decoded") ? P_DECODE
                                  : !strcmp(n, "LR_Beam") ? P_BEAM : !strcmp(n, "LR_Glow") ? P_GLOW_V : in;
            b[k].texture = from_pass < 0 ? src : tex[from_pass];
            b[k].sampler = (from_pass < 0 || i <= P_ENCODE) ? s_nearest : s_linear;
        }
        if (in < 0) size4(push.source, w, h);
        else size4(push.source, pw[in], ph[in]);
        size4(push.output, pw[i], ph[i]);
        SDL_GPUColorTargetInfo ct;
        memset(&ct, 0, sizeof(ct));
        ct.texture = tex[i];
        ct.load_op = SDL_GPU_LOADOP_CLEAR;
        ct.store_op = SDL_GPU_STOREOP_STORE;
        ct.clear_color.a = 1.0f;
        ct.cycle = j != count - 1;
        SDL_GPURenderPass *rp = SDL_BeginGPURenderPass(cmd, &ct, 1, NULL);
        SDL_BindGPUGraphicsPipeline(rp, s_pipe[i]);
        if (g_lola_passes[i].samplers) SDL_BindGPUFragmentSamplers(rp, 0, b, (Uint32)g_lola_passes[i].samplers);
        SDL_PushGPUVertexUniformData(cmd, 0, &ubo, sizeof(ubo));
        SDL_PushGPUVertexUniformData(cmd, 1, &push, sizeof(push));
        SDL_PushGPUFragmentUniformData(cmd, 0, &ubo, sizeof(ubo));
        SDL_PushGPUFragmentUniformData(cmd, 1, &push, sizeof(push));
        SDL_DrawGPUPrimitives(rp, 3, 1, 0, 0);
        SDL_EndGPURenderPass(rp);
    }
    /* Debug: M1_LOLA_DUMP=n saves pass n's output (half floats) to
     * lola_pass<n>.raw once, at frame M1_PRESENT_FRAME. */
    static int dumped;
    const char *dump = getenv("M1_LOLA_DUMP");
    const unsigned at = getenv("M1_PRESENT_FRAME") ? (unsigned)atoi(getenv("M1_PRESENT_FRAME")) : 300;
    if (dump && !dumped && frame >= at) {
        const int n = atoi(dump);
        if (n >= 0 && n < P_CRT && (crt || n <= P_DECODE)) {
            dumped = 1;
            const Uint32 size = (Uint32)(pw[n] * ph[n] * 8);
            SDL_GPUTransferBufferCreateInfo ti = { SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, size, 0 };
            SDL_GPUTransferBuffer *tb = SDL_CreateGPUTransferBuffer(dev, &ti);
            SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd);
            SDL_GPUTextureRegion reg;
            memset(&reg, 0, sizeof(reg));
            reg.texture = tex[n];
            reg.w = (Uint32)pw[n];
            reg.h = (Uint32)ph[n];
            reg.d = 1;
            const SDL_GPUTextureTransferInfo into = { tb, 0, 0, 0 };
            SDL_DownloadFromGPUTexture(cp, &reg, &into);
            SDL_EndGPUCopyPass(cp);
            SDL_GPUFence *f = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
            SDL_WaitForGPUFences(dev, true, &f, 1);
            SDL_ReleaseGPUFence(dev, f);
            char name[32];
            snprintf(name, sizeof(name), "lola_pass%d.raw", n);
            FILE *fp = fopen(name, "wb");
            void *m = SDL_MapGPUTransferBuffer(dev, tb, false);
            if (fp && m) {
                fprintf(fp, "%d %d\n", pw[n], ph[n]);
                fwrite(m, 1, size, fp);
            }
            if (m) SDL_UnmapGPUTransferBuffer(dev, tb);
            if (fp) fclose(fp);
            SDL_ReleaseGPUTransferBuffer(dev, tb);
            return 1;
        }
    }
    return SDL_SubmitGPUCommandBuffer(cmd) ? 1 : 0;
}

void lola_shutdown(void) {
    if (!s_dev) return;
    SDL_WaitForGPUIdle(s_dev);
    for (int i = 0; i < LOLA_PASSES; i++) {
        if (s_pipe[i]) SDL_ReleaseGPUGraphicsPipeline(s_dev, s_pipe[i]);
        s_pipe[i] = NULL;
    }
    for (int i = 0; i < P_CRT; i++) {
        if (s_tex[i].t) SDL_ReleaseGPUTexture(s_dev, s_tex[i].t);
        s_tex[i].t = NULL;
    }
    if (s_src.t) SDL_ReleaseGPUTexture(s_dev, s_src.t);
    s_src.t = NULL;
    if (s_upload) SDL_ReleaseGPUTransferBuffer(s_dev, s_upload);
    s_upload = NULL;
    s_upload_n = 0;
    if (s_nearest) SDL_ReleaseGPUSampler(s_dev, s_nearest);
    if (s_linear) SDL_ReleaseGPUSampler(s_dev, s_linear);
    s_nearest = s_linear = NULL;
    s_dev = NULL;
}
