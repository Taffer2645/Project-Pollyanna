#include "gfx/composite.h"
#include <math.h>
#include <stdlib.h>

/* Composite video (Video signal: Composite). An NES drew its picture as
 * one NTSC signal: brightness (Y) at full detail, the two colour signals
 * squeezed into the band above it, I to about 1.3 MHz and Q to about
 * 0.4 MHz, against the NES's 5.37 MHz pixel clock. A TV decoding it shows
 * slightly soft edges and colour that bleeds sideways, Q the furthest.
 * Each line is turned into YIQ, each signal blurred sideways by a
 * Gaussian of about that width (in NES pixels) and turned back into RGB. */

#define MAX_W 1024
#define RY 2
#define RI 3
#define RQ 4

static float s_ky[RY + 1], s_ki[RI + 1], s_kq[RQ + 1];
static int s_ready;

static void kernel(float *k, int r, float sigma) {
    float sum = 0;
    for (int i = 0; i <= r; i++) {
        k[i] = expf(-(float)(i * i) / (2.0f * sigma * sigma));
        sum += i ? 2 * k[i] : k[i];
    }
    for (int i = 0; i <= r; i++) k[i] /= sum;
}

static void blur(const float *in, float *out, int w, const float *k, int r) {
    for (int x = 0; x < w; x++) {
        float v = in[x] * k[0];
        for (int i = 1; i <= r; i++) {
            const int a = x - i < 0 ? 0 : x - i, b = x + i >= w ? w - 1 : x + i;
            v += (in[a] + in[b]) * k[i];
        }
        out[x] = v;
    }
}

static uint8_t clamp8(float v) { return v <= 0 ? 0 : v >= 255 ? 255 : (uint8_t)(v + 0.5f); }

void composite_apply(uint32_t *px, int w, int h) {
    if (w > MAX_W) return;
    if (!s_ready) {
        kernel(s_ky, RY, 0.45f);
        kernel(s_ki, RI, 0.8f);
        kernel(s_kq, RQ, 1.4f);
        s_ready = 1;
    }
    static float y[MAX_W], i_[MAX_W], q[MAX_W], y2[MAX_W], i2[MAX_W], q2[MAX_W];
    for (int row = 0; row < h; row++) {
        uint32_t *p = px + (size_t)row * (size_t)w;
        for (int x = 0; x < w; x++) {
            const float r = (float)((p[x] >> 16) & 0xff), g = (float)((p[x] >> 8) & 0xff), b = (float)(p[x] & 0xff);
            y[x] = 0.299f * r + 0.587f * g + 0.114f * b;
            i_[x] = 0.596f * r - 0.274f * g - 0.322f * b;
            q[x] = 0.211f * r - 0.523f * g + 0.312f * b;
        }
        blur(y, y2, w, s_ky, RY);
        blur(i_, i2, w, s_ki, RI);
        blur(q, q2, w, s_kq, RQ);
        for (int x = 0; x < w; x++) {
            const float Y = y2[x], I = i2[x], Q = q2[x];
            const uint8_t r = clamp8(Y + 0.956f * I + 0.621f * Q);
            const uint8_t g = clamp8(Y - 0.272f * I - 0.647f * Q);
            const uint8_t b = clamp8(Y - 1.106f * I + 1.703f * Q);
            p[x] = (p[x] & 0xff000000u) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
        }
    }
}
