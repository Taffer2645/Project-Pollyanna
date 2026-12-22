#pragma once

/* Sound output: one APU frame per game frame, pushed to an SDL3 audio
 * stream. Latency is kept to a few frames by dropping when it backs up
 * (fast-forward). */
int audio_init(void);
void audio_frame(void);
/* Window focus, for muting in the background (port option). */
union SDL_Event;
void audio_handle_event(const union SDL_Event *e);
void audio_shutdown(void);

/* Debug: write the APU output to a 16-bit WAV file instead (headless). */
int audio_dump_open(const char *path);
void audio_dump_close(void);
