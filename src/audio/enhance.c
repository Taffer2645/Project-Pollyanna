/* The Enhanced tone (port option): RetroArch's ChipTune Enhance audio
 * filter preset (libretro-common/audio/dsp_filters/ChipTuneEnhance.dsp,
 * MIT), rebuilt from its filters' designs with the preset's values:
 * 1. eq.c: a linear-phase FIR from the preset's EQ points (gains in dB
 *    at 32 Hz .. 20 kHz, linear between them over frequency, 0 dB at
 *    0 Hz and at the top), 256 taps (block_size_log2 8) with a Kaiser
 *    window (window_beta 4), the first tap dropped.
 * 2. reverb.c: Freeverb (8 combs, 4 allpasses per side) with drytime
 *    0.5, wettime 0.15, damping 0.8, roomwidth 0.25, roomsize 0.25.
 * 3. iir.c RIAA_CD: a high shelf of -9.477 dB at 5283 Hz.
 * 4. panning.c: both sides x 0.75. */
#include "audio/enhance.h"
#include <math.h>
#include <string.h>

#define PI 3.14159265358979323846
#define TAPS 255 /* the 256-tap filter without its first tap */

static int s_rate;

/* ---- 1. EQ ---------------------------------------------------------- */

static float s_fir[TAPS];
static float s_hist[2][2 * TAPS]; /* each input twice, so a window reads in one run */
static int s_pos;

static double bessel_i0(double x) {
    double sum = 1, term = 1;
    for (int k = 1; k < 50; k++) {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
        if (term < sum * 1e-12) break;
    }
    return sum;
}

static double kaiser(double phase, double beta) {
    if (phase < -1 || phase > 1) return 0;
    return bessel_i0(beta * sqrt(1 - phase * phase));
}

static void eq_design(void) {
    static const float freq[] = { 32, 64, 125, 250, 500, 1000, 2000, 4000, 8000, 16000, 20000 };
    static const float db[] = { 6, 9, 12, 7, 6, 5, 7, 9, 11, 6, 0 };
    enum { N = 256, HALF = N / 2 };
    /* The wanted gain at each of the N/2 + 1 bins from 0 Hz to half the
     * rate, as eq.c's generate_response interpolates it. */
    double resp[HALF + 1];
    for (int i = 0; i <= HALF; i++) {
        const double f = (double)i / HALF * (s_rate / 2.0);
        double f0 = 0, g0 = 1, f1 = s_rate / 2.0, g1 = 1;
        for (int k = 0; k < 11; k++) {
            const double g = pow(10.0, db[k] / 20.0);
            if (freq[k] <= f) { f0 = freq[k]; g0 = g; }
            else { f1 = freq[k]; g1 = g; break; }
        }
        if (f >= freq[10]) { f0 = freq[10]; g0 = pow(10.0, db[10] / 20.0); f1 = s_rate / 2.0; g1 = 1; }
        const double t = f1 > f0 ? (f - f0) / (f1 - f0) : 0.5;
        resp[i] = (1 - t) * g0 + t * g1;
    }
    /* Its zero-phase impulse response, centred (the ifftshift) and
     * windowed; tap n is time n - HALF. */
    const double beta = 4.0, wmod = 1.0 / kaiser(0, beta);
    for (int n = 1; n < N; n++) {
        const int m = n - HALF;
        double h = resp[0] + resp[HALF] * cos(PI * m);
        for (int k = 1; k < HALF; k++) h += 2 * resp[k] * cos(2 * PI * k * m / N);
        h /= N;
        s_fir[n - 1] = (float)(h * wmod * kaiser((double)m / HALF, beta));
    }
}

static float eq_run(int side, float x) {
    float *h = s_hist[side];
    h[s_pos] = h[s_pos + TAPS] = x;
    const float *w = h + s_pos + 1; /* oldest .. newest */
    float y = 0;
    for (int i = 0; i < TAPS; i++) y += s_fir[i] * w[i];
    return y;
}

/* ---- 2. Reverb ------------------------------------------------------ */

#define COMBS 8
#define ALLPASSES 4
static const int k_comb_len[COMBS] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
static const int k_allpass_len[ALLPASSES] = { 225, 341, 441, 556 };
#define MAX_LINE 1617 * 2 /* lengths are for 44.1 kHz; enough up to 88.2 kHz */

typedef struct { float buf[MAX_LINE]; int len, idx; float store; } Comb;
typedef struct { float buf[MAX_LINE]; int len, idx; } Allpass;
static struct { Comb c[COMBS]; Allpass a[ALLPASSES]; } s_rev[2];
static float s_rev_feedback, s_rev_damp, s_rev_dry, s_rev_wet;

static void reverb_init(void) {
    /* reverb.c's settings: wet x 3, dry x 2, damp x 0.4, room x 0.28 + 0.7,
     * and the wet level x (width / 2 + 0.5). */
    const float drytime = 0.5f, wettime = 0.15f, damping = 0.8f, roomwidth = 0.25f, roomsize = 0.25f;
    s_rev_dry = drytime * 2;
    s_rev_wet = wettime * 3 * (roomwidth / 2 + 0.5f);
    s_rev_damp = damping * 0.4f;
    s_rev_feedback = roomsize * 0.28f + 0.7f;
    const double r = s_rate / 44100.0;
    for (int s = 0; s < 2; s++) {
        for (int i = 0; i < COMBS; i++) {
            int len = (int)(r * k_comb_len[i]);
            s_rev[s].c[i].len = len < 1 ? 1 : len > MAX_LINE ? MAX_LINE : len;
        }
        for (int i = 0; i < ALLPASSES; i++) {
            int len = (int)(r * k_allpass_len[i]);
            s_rev[s].a[i].len = len < 1 ? 1 : len > MAX_LINE ? MAX_LINE : len;
        }
    }
}

static float reverb_run(int side, float x) {
    const float in = x * 0.015f; /* fixedgain */
    float out = 0;
    for (int i = 0; i < COMBS; i++) {
        Comb *c = &s_rev[side].c[i];
        const float o = c->buf[c->idx];
        c->store = o * (1 - s_rev_damp) + c->store * s_rev_damp;
        c->buf[c->idx] = in + c->store * s_rev_feedback;
        if (++c->idx >= c->len) c->idx = 0;
        out += o;
    }
    for (int i = 0; i < ALLPASSES; i++) {
        Allpass *a = &s_rev[side].a[i];
        const float b = a->buf[a->idx];
        a->buf[a->idx] = out + b * 0.5f;
        if (++a->idx >= a->len) a->idx = 0;
        out = b - out;
    }
    return x * s_rev_dry + out * s_rev_wet;
}

/* ---- 3. High shelf (RIAA_CD) ---------------------------------------- */

static float s_b0, s_b1, s_b2, s_a1, s_a2;
static float s_iir[2][4]; /* x1, x2, y1, y2 */

static void shelf_init(void) {
    const double w = 2 * PI * 5283.0 / s_rate, cs = cos(w), sn = sin(w);
    const double A = exp(log(10.0) * -9.477 / 40.0), beta = sqrt(A + A);
    const double a0 = (A + 1) - (A - 1) * cs + beta * sn;
    s_b0 = (float)(A * ((A + 1) + (A - 1) * cs + beta * sn) / a0);
    s_b1 = (float)(-2 * A * ((A - 1) + (A + 1) * cs) / a0);
    s_b2 = (float)(A * ((A + 1) + (A - 1) * cs - beta * sn) / a0);
    s_a1 = (float)(2 * ((A - 1) - (A + 1) * cs) / a0);
    s_a2 = (float)(((A + 1) - (A - 1) * cs - beta * sn) / a0);
}

static float shelf_run(int side, float x) {
    float *z = s_iir[side];
    const float y = s_b0 * x + s_b1 * z[0] + s_b2 * z[1] - s_a1 * z[2] - s_a2 * z[3];
    z[1] = z[0]; z[0] = x;
    z[3] = z[2]; z[2] = y;
    return y;
}

/* --------------------------------------------------------------------- */

void enhance_reset(int sample_rate) {
    s_rate = sample_rate > 0 ? sample_rate : 48000;
    memset(s_hist, 0, sizeof(s_hist));
    memset(s_rev, 0, sizeof(s_rev));
    memset(s_iir, 0, sizeof(s_iir));
    s_pos = 0;
    eq_design();
    reverb_init();
    shelf_init();
}

void enhance_run(float *lr, int frames) {
    if (!s_rate) enhance_reset(48000);
    for (int i = 0; i < frames; i++) {
        for (int side = 0; side < 2; side++) {
            float v = eq_run(side, lr[2 * i + side]);
            v = reverb_run(side, v);
            v = shelf_run(side, v);
            lr[2 * i + side] = v * 0.75f;
        }
        if (++s_pos >= TAPS) s_pos = 0;
    }
}
