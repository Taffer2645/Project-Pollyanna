#ifndef LOLA_H
#define LOLA_H
#include <SDL3/SDL.h>
#include <stdint.h>

/* CRT: Lola Retro (https://github.com/zoran123456/lola-retro). Draws the
 * w x h ARGB frame px through the shader chain into out (a target texture
 * of the renderer, out_w x out_h). params: LOLA_PARAMS values
 * (lola_shaders.h). crt 0: only the cable, the TV's decoded picture into
 * out (out_w 1280: the decoder's samples per line). Returns 0 when the
 * renderer has no GPU device or a shader cannot be made; the caller then
 * draws something else. */
int lola_draw(SDL_Renderer *r, const uint32_t *px, int w, int h, SDL_Texture *out, int out_w, int out_h,
              const float *params, unsigned frame, int crt);
/* Makes the shaders for r's GPU device (it takes a moment); 0 when there
 * is none or they fail. */
int lola_prepare(SDL_Renderer *r);
/* Why Lola Retro could not start ("" if it did, or before trying). */
void lola_set_why(const char *why);
const char *lola_why(void);
/* Frees everything (before the renderer goes). */
void lola_shutdown(void);

#endif
