#include "platform/audio.h"
#include "platform/config.h"
#include "audio/apu.h"
#include "audio/enhance.h"
#include "audio/music_files.h"
#include "game/state.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

#define RATE 48000
/* A mod's music file against the driver's music, at the same Music
 * volume: a song mastered at a usual loudness (about -12 dB RMS) comes
 * out near the NES's own (Home measured at -26 dB RMS here); music.txt's
 * volume changes it per mod. */
#define MUSIC_FILE_LEVEL 0.25f

static SDL_AudioStream *s_stream;
/* The device plays only once this much is queued, and pauses to refill
 * when the queue runs dry (boot, a stalled frame), so it never plays the
 * gaps that sound like crackling. */
#define FRAME_BYTES (2 * (int)sizeof(float)) /* left, right */
#ifdef SDL_PLATFORM_ANDROID
/* Phones: a longer queue, as their frames are less even. */
#define QUEUE_MS 90
#else
#define QUEUE_MS 50
#endif
#define PREBUFFER_BYTES (RATE * FRAME_BYTES * QUEUE_MS / 1000)
static int s_playing;
static int s_unfocused;     /* the window is not in front */
static float s_out_gain = -1; /* the output level, moving toward the wanted one */
static float s_soft[2][2];  /* the soft tone's two low-passes, per side */
static FILE *s_dump;
static unsigned s_dump_samples;

static void put32(FILE *f, unsigned v) { for (int i = 0; i < 4; i++) fputc((v >> (8 * i)) & 0xff, f); }
static void put16(FILE *f, unsigned v) { fputc(v & 0xff, f); fputc((v >> 8) & 0xff, f); }

static void wav_header(FILE *f, unsigned samples) {
    fseek(f, 0, SEEK_SET);
    fwrite("RIFF", 1, 4, f); put32(f, 36 + samples * 4);
    fwrite("WAVEfmt ", 1, 8, f); put32(f, 16); put16(f, 1); put16(f, 2);
    put32(f, RATE); put32(f, RATE * 4); put16(f, 4); put16(f, 16);
    fwrite("data", 1, 4, f); put32(f, samples * 4);
}

int audio_dump_open(const char *path) {
    apu_reset(RATE);
    enhance_reset(RATE);
    s_dump = fopen(path, "wb");
    if (!s_dump) return 0;
    wav_header(s_dump, 0);
    return 1;
}

void audio_dump_close(void) {
    if (!s_dump) return;
    wav_header(s_dump, s_dump_samples);
    fclose(s_dump);
    s_dump = NULL;
}

int audio_init(void) {
    apu_reset(RATE);
    enhance_reset(RATE);
    const SDL_AudioSpec spec = { SDL_AUDIO_F32, 2, RATE };
#ifdef SDL_PLATFORM_ANDROID
    /* Bigger device buffers than the default: fewer underruns there. */
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "1024");
#endif
    s_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
    if (!s_stream) {
        SDL_Log("No audio: %s", SDL_GetError());
        return 0;
    }
    s_playing = 0; /* opened paused; resumed once prebuffered */
    return 1;
}

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

static int s_file_music; /* a mod's music file plays this frame */

/* Music and sound effects share the channels; the driver marks the ones
 * an effect owns this frame ($07C8.. for the pulses and triangle, the
 * active noise effect), and those use the effects volume. */
static void set_gains(void) {
    /* A mod's music file plays the song instead: the music is muted and
     * the effects play as ever. */
    const float m = s_file_music ? 0.0f : clamp01(g_config.music_volume), s = clamp01(g_config.sfx_volume);
    const float g[5] = {
        g_ram[0x7c8] ? s : m,
        g_ram[0x7c9] ? s : m,
        g_ram[0x7ca] ? s : m,
        g_ram[0x7f8] ? s : m,
        m,
    };
    apu_set_gains(g);
}

void audio_handle_event(const SDL_Event *e) {
    if (e->type == SDL_EVENT_WINDOW_FOCUS_LOST) s_unfocused = 1;
    else if (e->type == SDL_EVENT_WINDOW_FOCUS_GAINED) s_unfocused = 0;
}

/* Stereo (port option): the two pulse channels, which carry the tunes'
 * lead parts, a little to each side; triangle, noise and DMC centred. */
static void set_pan(void) {
    const float p = g_config.stereo ? 0.4f : 0.0f;
    const float pan[5] = { -p, p, 0, 0, 0 };
    apu_set_pan(pan);
}

/* Soft tone (port option): two low-passes at ~4 kHz on top of the NES's
 * own filters, so the pulses' edges are rounded off as a TV speaker
 * does. */
static float soften(int side, float x) {
    static const float k = 0.41f; /* 1 - exp(-2 pi 4000 / 48000) */
    s_soft[side][0] += k * (x - s_soft[side][0]);
    s_soft[side][1] += k * (s_soft[side][0] - s_soft[side][1]);
    return s_soft[side][1];
}

/* Peaks above 0.8 bent smoothly under 1 instead of clipped (a phone's
 * speaker turns clipping into a harsh crackle). */
static float limit(float x) {
    const float a = x < 0 ? -x : x;
    if (a <= 0.8f) return x;
    const float k = (a - 0.8f) / 0.2f, y = 0.8f + 0.2f * (k / (1.0f + k)); /* never above 1 */
    return x < 0 ? -y : y;
}

void audio_frame(void) {
    float buf[2 * 1024];
    /* The song the driver plays (its active music slot, $07FD). */
    s_file_music = music_files_update(g_ram[0x7fd]);
    set_gains();
    set_pan();
    const int n = apu_run_frame(buf, 1024);
    /* Master volume, and silence in the background if asked; the level
     * moves there over ~10 ms so a change doesn't click. */
    float want = clamp01(g_config.master_volume);
    if (g_config.background_mute && s_unfocused && !s_dump) want = 0;
    if (s_out_gain < 0) s_out_gain = want;
    for (int i = 0; i < 2 * n; i++) buf[i] *= 1.6f;
    if (g_config.tone == TONE_SOFT)
        for (int i = 0; i < 2 * n; i++) buf[i] = soften(i & 1, buf[i]);
    else if (g_config.tone == TONE_ENHANCED)
        enhance_run(buf, n);
    /* After the tone filters, which are for the NES's sound. */
    if (s_file_music) music_files_mix(buf, n, RATE, MUSIC_FILE_LEVEL * clamp01(g_config.music_volume));
    for (int i = 0; i < n; i++) {
        s_out_gain += (want - s_out_gain) * 0.01f;
        if (s_out_gain - want < 1e-4f && want - s_out_gain < 1e-4f) s_out_gain = want;
        buf[2 * i] = limit(buf[2 * i] * s_out_gain);
        buf[2 * i + 1] = limit(buf[2 * i + 1] * s_out_gain);
    }
    if (s_dump) {
        for (int i = 0; i < 2 * n; i++) {
            float v = buf[i];
            if (v > 1) v = 1;
            if (v < -1) v = -1;
            put16(s_dump, (unsigned)(int16_t)(v * 32767));
        }
        s_dump_samples += (unsigned)n;
        fseek(s_dump, 0, SEEK_END);
    }
    if (!s_stream || n <= 0) return;
    const int queued = SDL_GetAudioStreamQueued(s_stream);
    /* The sound running dry, or a frame dropped, is logged (logcat on
     * Android: "Pollyanna sound"); M1_AUDIOLOG=1 logs the queue each
     * second too. */
    static int s_log = -1, s_log_k, s_underruns, s_drops;
    if (s_log < 0) s_log = getenv("M1_AUDIOLOG") != NULL;
    if (s_playing && queued == 0) SDL_Log("Pollyanna sound: ran dry (%d so far)", ++s_underruns);
    if (queued >= PREBUFFER_BYTES * 3) SDL_Log("Pollyanna sound: frame dropped, %.0f ms queued (%d so far)", queued / (float)FRAME_BYTES / RATE * 1000, ++s_drops);
    if (s_log && ++s_log_k % 60 == 0) fprintf(stderr, "[audio] queued %.1f ms, underruns %d\n", queued / (float)FRAME_BYTES / RATE * 1000, s_underruns);
    if (s_playing && queued == 0) {
        SDL_PauseAudioStreamDevice(s_stream);
        s_playing = 0;
    }
    /* The queue held near its mark: each frame stretched or squeezed a
     * fraction of a percent (too little to hear), so a game a little ahead
     * of or behind the sound card neither runs dry (a gap) nor overflows
     * (a frame dropped, a click). Only far past it is a frame dropped. */
    if (queued < PREBUFFER_BYTES * 3) {
        float d = s_playing ? (float)(PREBUFFER_BYTES - queued) / (float)PREBUFFER_BYTES : 0.0f;
        if (d > 1) d = 1;
        if (d < -1) d = -1;
        static float out[2 * 1100];
        /* The steady difference between the two clocks is learnt slowly
         * (at most 2%), the wobble on top answered at once. */
        static float rate = 1.0f, carry = 0.0f;
        rate += 0.00003f * d;
        if (rate > 1.02f) rate = 1.02f;
        if (rate < 0.98f) rate = 0.98f;
        const float want = (float)n * (rate + 0.003f * d) + carry;
        int m = (int)want;
        carry = want - (float)m;
        if (m > 1100) m = 1100;
        if (m == n) {
            SDL_PutAudioStreamData(s_stream, buf, n * FRAME_BYTES);
        } else {
            for (int i = 0; i < m; i++) {
                const float t = (float)i * (float)(n - 1) / (float)(m - 1);
                const int k = (int)t;
                const float f = t - (float)k;
                const int k1 = k + 1 < n ? k + 1 : k;
                out[2 * i] = buf[2 * k] + (buf[2 * k1] - buf[2 * k]) * f;
                out[2 * i + 1] = buf[2 * k + 1] + (buf[2 * k1 + 1] - buf[2 * k + 1]) * f;
            }
            SDL_PutAudioStreamData(s_stream, out, m * FRAME_BYTES);
        }
    }
    if (!s_playing && SDL_GetAudioStreamQueued(s_stream) >= PREBUFFER_BYTES) {
        SDL_ResumeAudioStreamDevice(s_stream);
        s_playing = 1;
    }
}

void audio_shutdown(void) {
    if (s_stream) SDL_DestroyAudioStream(s_stream);
    s_stream = NULL;
}
