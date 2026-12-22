#pragma once
#include <stdint.h>

/* The 2A03 sound hardware the driver writes to: two pulse channels,
 * triangle, noise and DMC, the frame sequencer, and the analog mixer
 * and filters. It is clocked a CPU cycle at a time and resampled. */

void apu_reset(int sample_rate);
/* $4000-$4017 */
void apu_write(uint16_t addr, uint8_t v);
/* Run one NTSC frame (29780.5 CPU cycles) and write its samples to out,
 * stereo (left, right; -1..1; the same unless panned). Returns the number
 * of sample frames written (at most max; out holds 2 x max floats). */
int apu_run_frame(float *out, int max);
/* Per-channel levels (pulse 1, pulse 2, triangle, noise, DMC), 0..1. */
void apu_set_gains(const float g[5]);
/* Per-channel stereo position, -1 (left) .. 1 (right); 0 is the NES's
 * mono (port option). */
void apu_set_pan(const float pan[5]);
/* Debug trace: count frames for M1_APU_TRACE. */
void apu_trace_frame(void);
