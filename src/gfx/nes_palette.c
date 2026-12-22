/* The 64 NES colours as RGB (g_nes_rgb), chosen in Settings > Graphics:
 * - Original: the FCEUX table the port has always used;
 * - NTSC TV, Sony TV, Monitor, Soft: generated from the NES video signal,
 *   as Bisqwit's NES palette generator does (nesdev forums, 2011; ported
 *   to RetroArch as slang-shaders nes_raw_palette/nes-color-decoder):
 *   each colour is a square wave between two voltages over the 12 phases
 *   of the colour clock, decoded by a TV into YIQ and then RGB, each with
 *   its own decoder: the FCC matrix (NTSC TV); a Sony CXA2025AS US chip's,
 *   with the colour turned up as those sets came (Sony TV); the FCC matrix
 *   with the deeper contrast of a studio monitor (Monitor); the colour
 *   turned down (Soft).
 * - RGB: the RGB PPU (2C03) of the PlayChoice-10 and Sharp's C1 Famicom
 *   TV, which outputs each colour as 3-bit red, green and blue levels.
 * Then the colour filter for colour blindness (Settings > Accessibility). */
#include "gfx/render.h"
#include "platform/config.h"
#include <math.h>
#include <string.h>

static const uint32_t k_fceux[64] = {
    0xFF747474, 0xFF24188C, 0xFF0000A8, 0xFF44009C, 0xFF8C0074, 0xFFA80010, 0xFFA40000, 0xFF7C0800,
    0xFF402C00, 0xFF004400, 0xFF005000, 0xFF003C14, 0xFF183C5C, 0xFF000000, 0xFF000000, 0xFF000000,
    0xFFBCBCBC, 0xFF0070EC, 0xFF2038EC, 0xFF8000F0, 0xFFBC00BC, 0xFFE40058, 0xFFD82800, 0xFFC84C0C,
    0xFF887000, 0xFF009400, 0xFF00A800, 0xFF009038, 0xFF008088, 0xFF000000, 0xFF000000, 0xFF000000,
    0xFFFCFCFC, 0xFF3CBCFC, 0xFF5C94FC, 0xFFCC88FC, 0xFFF478FC, 0xFFFC74B4, 0xFFFC7460, 0xFFFC9838,
    0xFFF0BC3C, 0xFF80D010, 0xFF4CDC48, 0xFF58F898, 0xFF00E8D8, 0xFF787878, 0xFF000000, 0xFF000000,
    0xFFFCFCFC, 0xFFA8E4FC, 0xFFC4D4FC, 0xFFD4C8FC, 0xFFFCC4FC, 0xFFFCC4D8, 0xFFFCBCB0, 0xFFFCD8A8,
    0xFFFCE4A0, 0xFFE0FCA0, 0xFFA8F0BC, 0xFFB0FCCC, 0xFF9CFCF0, 0xFFC4C4C4, 0xFF000000, 0xFF000000,
};

uint32_t g_nes_rgb[64];

/* Signal voltages relative to sync: the low and high level of each of the
 * four brightness rows; black and white for normalising. */
static const float k_levels[8] = { 0.350f, 0.518f, 0.962f, 1.550f, 1.094f, 1.506f, 1.962f, 1.962f };
#define V_BLACK 0.518f
#define V_WHITE 1.962f
#define DISPLAY_GAMMA 1.8f  /* the decoder's default: TV 2.2 shown at 1.8 */

typedef struct {
    const float *m;  /* YIQ to RGB */
    float sat, hue;  /* colour gain; hue turn, degrees */
    float gamma;     /* shown at this gamma (the signal is 2.2) */
} Decoder;

static uint8_t channel_at(float f, float gamma) {
    f = f < 0.0f ? 0.0f : powf(f, 2.2f / gamma);
    return (uint8_t)lroundf((f > 1.0f ? 1.0f : f) * 255.0f);
}

static uint32_t signal_rgb(int index, const Decoder *d) {
    const int hue = index & 15;
    const int row = hue < 14 ? (index >> 4) & 3 : 1; /* hues $E/$F are black */
    const float low = k_levels[row + (hue == 0 ? 4 : 0)];
    const float high = k_levels[row + (hue < 13 ? 4 : 0)];
    float y = 0, i = 0, q = 0;
    for (int p = 0; p < 12; p++) {
        /* The colour's square wave: high for six of the 12 phases. */
        const float v = (((hue + p + 8) % 12 < 6 ? high : low) - V_BLACK) / (V_WHITE - V_BLACK) / 12.0f;
        y += v;
        i += v * cosf(3.14159265f / 6.0f * (float)p);
        q += v * sinf(3.14159265f / 6.0f * (float)p);
    }
    const float h = d->hue * 3.14159265f / 180.0f;
    const float i2 = d->sat * (i * cosf(h) - q * sinf(h)), q2 = d->sat * (i * sinf(h) + q * cosf(h));
    const float *m = d->m;
    const uint8_t r = channel_at(y + m[0] * i2 + m[1] * q2, d->gamma);
    const uint8_t g = channel_at(y + m[2] * i2 + m[3] * q2, d->gamma);
    const uint8_t b = channel_at(y + m[4] * i2 + m[5] * q2, d->gamma);
    return 0xff000000u | (uint32_t)r << 16 | (uint32_t)g << 8 | b;
}

/* Colour filter (Accessibility): daltonisation. The colour, in linear
 * light, is run through a simulation of the colour blindness (Machado,
 * Oliveira and Fernandes, "A Physiologically-based Model for Simulation
 * of Color Vision Deficiency", 2009, severity 1.0), and what was lost is
 * shifted into channels the viewer can see (as Fidaner et al.'s
 * daltonize does: a red-green loss into green and blue, a blue loss into
 * red and green). */
static const float k_cvd_sim[4][9] = {
    { 0 },
    { 0.152286f, 1.052583f, -0.204868f, 0.114503f, 0.786281f, 0.099216f, -0.003882f, -0.048116f, 1.051998f },
    { 0.367322f, 0.860646f, -0.227968f, 0.280085f, 0.672501f, 0.047413f, -0.011820f, 0.042940f, 0.968881f },
    { 1.255528f, -0.076749f, -0.178779f, -0.078411f, 0.930809f, 0.147602f, 0.004733f, 0.691367f, 0.303900f },
};
static const float k_cvd_shift[4][9] = {
    { 0 },
    { 0, 0, 0, 0.7f, 1, 0, 0.7f, 0, 1 },
    { 0, 0, 0, 0.7f, 1, 0, 0.7f, 0, 1 },
    { 1, 0, 0.7f, 0, 1, 0.7f, 0, 0, 0 },
};

static float to_linear(float c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
static float to_srgb(float c) {
    c = c < 0 ? 0 : c > 1 ? 1 : c;
    return c <= 0.0031308f ? c * 12.92f : 1.055f * powf(c, 1 / 2.4f) - 0.055f;
}

static void cvd_simulate(const float in[3], int type, float out[3]) {
    const float *m = k_cvd_sim[type];
    for (int i = 0; i < 3; i++) out[i] = m[3 * i] * in[0] + m[3 * i + 1] * in[1] + m[3 * i + 2] * in[2];
}

static uint32_t daltonize(uint32_t argb, int type) {
    float c[3], sim[3], err[3];
    for (int i = 0; i < 3; i++) c[i] = to_linear((float)((argb >> (16 - 8 * i)) & 0xff) / 255.0f);
    cvd_simulate(c, type, sim);
    for (int i = 0; i < 3; i++) err[i] = c[i] - sim[i];
    const float *m = k_cvd_shift[type];
    uint32_t v = 0xff000000u;
    for (int i = 0; i < 3; i++) {
        const float o = c[i] + m[3 * i] * err[0] + m[3 * i + 1] * err[1] + m[3 * i + 2] * err[2];
        v |= (uint32_t)(to_srgb(o) * 255.0f + 0.5f) << (16 - 8 * i);
    }
    return v;
}

/* The RGB PPU's levels (red, green, blue, 0-7 each), as listed on the
 * nesdev wiki's PPU palettes page. */
static const uint16_t k_2c03[64] = {
    0333, 0014, 0006, 0326, 0403, 0503, 0510, 0420, 0320, 0120, 0031, 0040, 0022, 0000, 0000, 0000,
    0555, 0036, 0027, 0407, 0507, 0704, 0700, 0630, 0430, 0140, 0040, 0053, 0044, 0000, 0000, 0000,
    0777, 0357, 0447, 0637, 0707, 0737, 0740, 0750, 0660, 0360, 0070, 0276, 0077, 0000, 0000, 0000,
    0777, 0567, 0657, 0757, 0747, 0755, 0764, 0772, 0773, 0572, 0473, 0276, 0467, 0000, 0000, 0000,
};

static const float k_fcc[6] = { 0.946882f, 0.623557f, -0.274788f, -0.635691f, -1.108545f, 1.709007f };
static const float k_sony[6] = { 1.630f, 0.317f, -0.378f, -0.466f, -1.089f, 1.677f };
static const Decoder k_decoders[NES_PALETTE_COUNT] = {
    [NES_PALETTE_NTSC] = { k_fcc, 1.0f, 0.0f, DISPLAY_GAMMA },
    [NES_PALETTE_SONY] = { k_sony, 1.25f, -5.0f, DISPLAY_GAMMA },
    [NES_PALETTE_MONITOR] = { k_fcc, 1.1f, 0.0f, 1.5f },
    [NES_PALETTE_SOFT] = { k_fcc, 0.7f, 0.0f, 1.9f },
};

void nes_palette_apply(int palette) {
    if (palette == NES_PALETTE_ORIGINAL) memcpy(g_nes_rgb, k_fceux, sizeof(g_nes_rgb));
    else if (palette == NES_PALETTE_RGB)
        for (int c = 0; c < 64; c++) {
            const unsigned v = k_2c03[c];
            g_nes_rgb[c] = 0xff000000u | (((v >> 6) & 7) * 255 / 7) << 16 | (((v >> 3) & 7) * 255 / 7) << 8 | (v & 7) * 255 / 7;
        }
    else for (int c = 0; c < 64; c++) g_nes_rgb[c] = signal_rgb(c, &k_decoders[palette]);
    const int f = g_config.colour_filter;
    if (f > COLOUR_FILTER_OFF && f < COLOUR_FILTER_COUNT)
        for (int c = 0; c < 64; c++) g_nes_rgb[c] = daltonize(g_nes_rgb[c], f);
}
