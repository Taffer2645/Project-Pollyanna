#pragma once

/* The Enhanced tone (port option): RetroArch's ChipTune Enhance filter
 * preset, on interleaved stereo (left, right) in place. */
void enhance_reset(int sample_rate);
void enhance_run(float *lr, int frames);
