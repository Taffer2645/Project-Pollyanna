#pragma once
#include <stdint.h>

/* Video signal: Composite. Softens an ARGB picture (w at most 1024) the
 * way an NTSC composite signal does: colour bleeds sideways. */
void composite_apply(uint32_t *px, int w, int h);
