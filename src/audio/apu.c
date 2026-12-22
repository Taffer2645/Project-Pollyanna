#include "audio/apu.h"
#include "engine/hw.h"
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define CPU_HZ 1789773.0
#define FRAME_CYCLES_X2 59561 /* 29780.5 * 2 */

static const uint8_t k_len[32] = {
    10, 254, 20, 2, 40, 4, 80, 6, 160, 8, 60, 10, 14, 12, 26, 14,
    12, 16, 24, 18, 48, 20, 96, 22, 192, 24, 72, 26, 16, 28, 32, 30,
};
static const uint8_t k_duty[4][8] = {
    { 0, 1, 0, 0, 0, 0, 0, 0 }, { 0, 1, 1, 0, 0, 0, 0, 0 },
    { 0, 1, 1, 1, 1, 0, 0, 0 }, { 1, 0, 0, 1, 1, 1, 1, 1 },
};
static const uint16_t k_noise_period[16] = {
    4, 8, 16, 32, 64, 96, 128, 160, 202, 254, 380, 508, 762, 1016, 2034, 4068,
};
static const uint16_t k_dmc_rate[16] = {
    428, 380, 340, 320, 286, 254, 226, 214, 190, 160, 142, 128, 106, 84, 72, 54,
};

typedef struct Envelope {
    uint8_t loop, constant, volume, start, divider, decay;
} Envelope;

static void env_write(Envelope *e, uint8_t v) {
    e->loop = (v >> 5) & 1;
    e->constant = (v >> 4) & 1;
    e->volume = v & 15;
}
static void env_clock(Envelope *e) {
    if (e->start) {
        e->start = 0;
        e->decay = 15;
        e->divider = e->volume;
    } else if (e->divider) {
        e->divider--;
    } else {
        e->divider = e->volume;
        if (e->decay) e->decay--;
        else if (e->loop) e->decay = 15;
    }
}
static uint8_t env_out(const Envelope *e) { return e->constant ? e->volume : e->decay; }

typedef struct Pulse {
    Envelope env;
    uint8_t duty, seq, len, enabled, ones_complement;
    uint8_t sweep_en, sweep_period, sweep_neg, sweep_shift, sweep_reload, sweep_div;
    uint16_t period, timer;
} Pulse;

typedef struct Triangle {
    uint8_t control, linear_load, linear, linear_reload, len, enabled, seq;
    uint16_t period, timer;
} Triangle;

typedef struct Noise {
    Envelope env;
    uint8_t mode, len, enabled;
    uint16_t period, timer, shift;
} Noise;

typedef struct Dmc {
    uint8_t loop, rate_index, level, enabled;
    uint16_t rate, timer;
    uint16_t start_addr, addr, start_len, remaining;
    uint8_t buffer, buffer_full, shift, bits, silence;
} Dmc;

/* The output filters' state, one per side. */
typedef struct { double hp90_prev_in, hp90_prev_out, hp440_prev_in, hp440_prev_out, lp_out; } OutFilter;

static struct {
    Pulse p[2];
    Triangle t;
    Noise n;
    Dmc d;
    int five_step;
    int seq_cycle;
    int half_cycle; /* odd/even CPU cycle for the APU-rate timers */
    int frame_parity;
    double sample_rate, cycles_per_sample, sample_acc;
    double acc, acc_n;
    double acc_r; /* the right side, when panned */
    OutFilter f[2];
    double hp90_k, hp440_k, lp_k;
    float mix_pulse[31], mix_tnd[203];
    float gain[5], pan[5];
} A;

/* ------------------------------------------------------------------ */

static uint16_t sweep_target(const Pulse *p, int ch) {
    const uint16_t change = (uint16_t)(p->period >> p->sweep_shift);
    if (p->sweep_neg) return (uint16_t)(p->period - change - (ch == 0 ? 1 : 0));
    return (uint16_t)(p->period + change);
}
static int pulse_muted(const Pulse *p, int ch) {
    return p->period < 8 || (!p->sweep_neg && sweep_target(p, ch) > 0x7ff);
}

static void quarter_frame(void) {
    env_clock(&A.p[0].env);
    env_clock(&A.p[1].env);
    env_clock(&A.n.env);
    Triangle *t = &A.t;
    if (t->linear_reload) t->linear = t->linear_load;
    else if (t->linear) t->linear--;
    if (!t->control) t->linear_reload = 0;
}

static void half_frame(void) {
    for (int i = 0; i < 2; i++) {
        Pulse *p = &A.p[i];
        if (!p->env.loop && p->len) p->len--;
        if (!p->sweep_div && p->sweep_en && p->sweep_shift && !pulse_muted(p, i))
            p->period = sweep_target(p, i);
        if (!p->sweep_div || p->sweep_reload) {
            p->sweep_div = p->sweep_period;
            p->sweep_reload = 0;
        } else {
            p->sweep_div--;
        }
    }
    if (!A.t.control && A.t.len) A.t.len--;
    if (!A.n.env.loop && A.n.len) A.n.len--;
}

static void sequencer_step(void) {
    A.seq_cycle++;
    if (!A.five_step) {
        switch (A.seq_cycle) {
        case 7457: quarter_frame(); break;
        case 14913: quarter_frame(); half_frame(); break;
        case 22371: quarter_frame(); break;
        case 29829: quarter_frame(); half_frame(); break;
        case 29830: A.seq_cycle = 0; break;
        default: break;
        }
    } else {
        switch (A.seq_cycle) {
        case 7457: quarter_frame(); break;
        case 14913: quarter_frame(); half_frame(); break;
        case 22371: quarter_frame(); break;
        case 37281: quarter_frame(); half_frame(); break;
        case 37282: A.seq_cycle = 0; break;
        default: break;
        }
    }
}

static void dmc_restart(Dmc *d) {
    d->addr = d->start_addr;
    d->remaining = d->start_len;
}

static void dmc_fill(Dmc *d) {
    if (d->buffer_full || !d->remaining) return;
    d->buffer = cpu_read(d->addr);
    d->buffer_full = 1;
    d->addr = (uint16_t)(d->addr == 0xffff ? 0x8000 : d->addr + 1);
    if (!--d->remaining && d->loop) dmc_restart(d);
}

static void dmc_clock(Dmc *d) {
    if (d->timer) { d->timer--; return; }
    d->timer = (uint16_t)(d->rate - 1);
    if (!d->silence) {
        if (d->shift & 1) { if (d->level <= 125) d->level += 2; }
        else { if (d->level >= 2) d->level -= 2; }
        d->shift >>= 1;
    }
    if (!d->bits) {
        d->bits = 8;
        if (d->buffer_full) {
            d->silence = 0;
            d->shift = d->buffer;
            d->buffer_full = 0;
            dmc_fill(d);
        } else {
            d->silence = 1;
        }
    }
    d->bits--;
}

static void cpu_cycle(void) {
    /* Pulse and noise timers run at half the CPU clock. */
    if (A.half_cycle) {
        for (int i = 0; i < 2; i++) {
            Pulse *p = &A.p[i];
            if (p->timer) p->timer--;
            else { p->timer = p->period; p->seq = (uint8_t)((p->seq + 1) & 7); }
        }
    }
    A.half_cycle ^= 1;
    Noise *n = &A.n;
    if (n->timer) {
        n->timer--;
    } else {
        n->timer = (uint16_t)(n->period - 1);
        const uint16_t fb = (uint16_t)((n->shift ^ (n->shift >> (n->mode ? 6 : 1))) & 1);
        n->shift = (uint16_t)((n->shift >> 1) | (fb << 14));
    }
    Triangle *t = &A.t;
    if (t->timer) {
        t->timer--;
    } else {
        t->timer = t->period;
        if (t->len && t->linear && t->period >= 2) t->seq = (uint8_t)((t->seq + 1) & 31);
    }
    dmc_clock(&A.d);
    sequencer_step();
}

static int channel_outputs(int *p0, int *p1, int *tri, int *noi) {
    for (int i = 0; i < 2; i++) {
        const Pulse *p = &A.p[i];
        int v = 0;
        if (p->len && !pulse_muted(p, i) && k_duty[p->duty][p->seq]) v = env_out(&p->env);
        if (i == 0) *p0 = v; else *p1 = v;
    }
    const uint8_t s = A.t.seq;
    *tri = s < 16 ? 15 - s : s - 16;
    *noi = (A.n.len && !(A.n.shift & 1)) ? env_out(&A.n.env) : 0;
    return A.d.level;
}

/* ------------------------------------------------------------------ */

void apu_reset(int sample_rate) {
    memset(&A, 0, sizeof(A));
    A.n.shift = 1;
    A.n.period = 4;
    A.d.rate = k_dmc_rate[0];
    A.d.bits = 8;
    A.d.silence = 1;
    for (int i = 0; i < 5; i++) A.gain[i] = 1.0f;
    A.sample_rate = sample_rate > 0 ? sample_rate : 48000;
    A.cycles_per_sample = CPU_HZ / A.sample_rate;
    for (int i = 0; i < 31; i++) A.mix_pulse[i] = i ? (float)(95.52 / (8128.0 / i + 100.0)) : 0.0f;
    for (int i = 0; i < 203; i++) A.mix_tnd[i] = i ? (float)(163.67 / (24329.0 / i + 100.0)) : 0.0f;
    const double dt = 1.0 / A.sample_rate;
    A.hp90_k = 1.0 / (1.0 + 2.0 * 3.14159265358979323846 * 90.0 * dt);
    A.hp440_k = 1.0 / (1.0 + 2.0 * 3.14159265358979323846 * 440.0 * dt);
    const double rc = 1.0 / (2.0 * 3.14159265358979323846 * 14000.0);
    A.lp_k = dt / (rc + dt);
}

/* Debug: M1_APU_TRACE=<path> logs every register write as frame,addr,val. */
static FILE *s_trace;
static int s_trace_state = -1;
static unsigned s_trace_frame;

static void trace_close(void) { if (s_trace) fclose(s_trace); }

void apu_trace_frame(void) { s_trace_frame++; }

void apu_write(uint16_t addr, uint8_t v) {
    if (s_trace_state < 0) {
        const char *p = getenv("M1_APU_TRACE");
        s_trace_state = 0;
        if (p && *p && (s_trace = fopen(p, "w")) != NULL) {
            s_trace_state = 1;
            fprintf(s_trace, "frame,addr,val\n");
            atexit(trace_close);
        }
    }
    if (s_trace_state == 1) fprintf(s_trace, "%u,%u,%u\n", s_trace_frame, addr, v);
    if (addr < 0x4008) {
        Pulse *p = &A.p[(addr >> 2) & 1];
        switch (addr & 3) {
        case 0: p->duty = v >> 6; env_write(&p->env, v); break;
        case 1:
            p->sweep_en = v >> 7;
            p->sweep_period = (v >> 4) & 7;
            p->sweep_neg = (v >> 3) & 1;
            p->sweep_shift = v & 7;
            p->sweep_reload = 1;
            break;
        case 2: p->period = (uint16_t)((p->period & 0x700) | v); break;
        case 3:
            p->period = (uint16_t)((p->period & 0xff) | ((v & 7) << 8));
            if (p->enabled) p->len = k_len[v >> 3];
            p->seq = 0;
            p->env.start = 1;
            break;
        }
        return;
    }
    switch (addr) {
    case 0x4008: A.t.control = v >> 7; A.t.linear_load = v & 0x7f; break;
    case 0x400a: A.t.period = (uint16_t)((A.t.period & 0x700) | v); break;
    case 0x400b:
        A.t.period = (uint16_t)((A.t.period & 0xff) | ((v & 7) << 8));
        if (A.t.enabled) A.t.len = k_len[v >> 3];
        A.t.linear_reload = 1;
        break;
    case 0x400c: env_write(&A.n.env, v); break;
    case 0x400e: A.n.mode = v >> 7; A.n.period = k_noise_period[v & 15]; break;
    case 0x400f:
        if (A.n.enabled) A.n.len = k_len[v >> 3];
        A.n.env.start = 1;
        break;
    case 0x4010:
        A.d.loop = (v >> 6) & 1;
        A.d.rate = k_dmc_rate[v & 15];
        break;
    case 0x4011: A.d.level = v & 0x7f; break;
    case 0x4012: A.d.start_addr = (uint16_t)(0xc000 + v * 64); break;
    case 0x4013: A.d.start_len = (uint16_t)(v * 16 + 1); break;
    case 0x4015:
        A.p[0].enabled = v & 1;
        A.p[1].enabled = (v >> 1) & 1;
        A.t.enabled = (v >> 2) & 1;
        A.n.enabled = (v >> 3) & 1;
        if (!A.p[0].enabled) A.p[0].len = 0;
        if (!A.p[1].enabled) A.p[1].len = 0;
        if (!A.t.enabled) A.t.len = 0;
        if (!A.n.enabled) A.n.len = 0;
        if (v & 0x10) {
            if (!A.d.remaining) dmc_restart(&A.d);
            dmc_fill(&A.d);
        } else {
            A.d.remaining = 0;
        }
        break;
    case 0x4017:
        A.five_step = v >> 7;
        A.seq_cycle = 0;
        if (A.five_step) {
            quarter_frame();
            half_frame();
        }
        break;
    default: break;
    }
}

void apu_set_gains(const float g[5]) {
    for (int i = 0; i < 5; i++) A.gain[i] = g[i];
}

void apu_set_pan(const float pan[5]) {
    for (int i = 0; i < 5; i++) A.pan[i] = pan[i] < -1 ? -1 : pan[i] > 1 ? 1 : pan[i];
}

/* The NES's non-linear mix of the channel levels, each scaled. */
static double mix_scaled(const float g[5], int p0, int p1, int t, int no, int d) {
    const double ps = g[0] * p0 + g[1] * p1;
    const double ts = 3.0 * g[2] * t + 2.0 * g[3] * no + g[4] * d;
    return (ps > 0 ? 95.52 / (8128.0 / ps + 100.0) : 0.0) + (ts > 0 ? 163.67 / (24329.0 / ts + 100.0) : 0.0);
}

/* The NES's output stage: two high-passes and a low-pass. */
static float output_stage(int side, double x) {
    OutFilter *f = &A.f[side];
    const double h1 = A.hp90_k * (f->hp90_prev_out + x - f->hp90_prev_in);
    f->hp90_prev_in = x;
    f->hp90_prev_out = h1;
    const double h2 = A.hp440_k * (f->hp440_prev_out + h1 - f->hp440_prev_in);
    f->hp440_prev_in = h1;
    f->hp440_prev_out = h2;
    f->lp_out += A.lp_k * (h2 - f->lp_out);
    return (float)f->lp_out;
}

int apu_run_frame(float *out, int max) {
    int unity = 1, panned = 0;
    for (int i = 0; i < 5; i++) {
        if (A.gain[i] != 1.0f) unity = 0;
        if (A.pan[i] != 0.0f) panned = 1;
    }
    /* Panned (port option): each side is the same mix with the channels
     * away from it turned down. */
    float gl[5], gr[5];
    for (int i = 0; i < 5; i++) {
        gl[i] = A.gain[i] * (A.pan[i] > 0 ? 1.0f - A.pan[i] : 1.0f);
        gr[i] = A.gain[i] * (A.pan[i] < 0 ? 1.0f + A.pan[i] : 1.0f);
    }
    const int cycles = (A.frame_parity ^= 1) ? 29780 : 29781;
    int n = 0;
    for (int c = 0; c < cycles; c++) {
        cpu_cycle();
        int p0, p1, t, no;
        const int d = channel_outputs(&p0, &p1, &t, &no);
        if (panned) {
            A.acc += mix_scaled(gl, p0, p1, t, no, d);
            A.acc_r += mix_scaled(gr, p0, p1, t, no, d);
        } else if (unity) {
            A.acc += A.mix_pulse[p0 + p1] + A.mix_tnd[3 * t + 2 * no + d];
        } else {
            A.acc += mix_scaled(A.gain, p0, p1, t, no, d);
        }
        A.acc_n += 1.0;
        A.sample_acc += 1.0;
        if (A.sample_acc >= A.cycles_per_sample) {
            A.sample_acc -= A.cycles_per_sample;
            const double l = A.acc / A.acc_n, r = panned ? A.acc_r / A.acc_n : l;
            A.acc = A.acc_r = 0;
            A.acc_n = 0;
            if (n < max) {
                out[2 * n] = output_stage(0, l);
                out[2 * n + 1] = output_stage(1, r);
                n++;
            }
        }
    }
    return n;
}
