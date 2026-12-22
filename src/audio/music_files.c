/* Music files in mods (music_files.h): streamed with dr_wav, dr_mp3 and
 * stb_vorbis, resampled to the output rate and looped. */
#include "audio/music_files.h"
#include "mods/moddata.h"
#include "platform/files.h"
#include <SDL3/SDL.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dr_wav.h"
#include "dr_mp3.h"
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

enum { SONGS = 64, BUF = 4096 };

typedef struct Song {
    char path[1024];
    double loop_start, loop_end; /* seconds; loop_end 0: the file's end */
    float volume;                /* music.txt's volume (1 by default) */
} Song;
static Song s_song[SONGS];
static int s_any;

/* The file playing. */
typedef enum { NONE, WAV, MP3, OGG } Kind;
static struct {
    Kind kind;
    int song;
    drwav wav;
    drmp3 mp3;
    stb_vorbis *ogg;
    unsigned ch, rate;
    unsigned long long pos;        /* frames read so far */
    unsigned long long loop_start, loop_end;
    float volume;
    float buf[BUF * 2];            /* decoded, stereo */
    int have, at;                  /* frames in buf, the next one */
    double frac;                   /* how far from prev to cur */
    float prev[2], cur[2];
} P;

void music_files_clear(void) {
    memset(s_song, 0, sizeof(s_song));
    s_any = 0;
}

/* A file name's song: "1F", "Level_Up" or "1F Level_Up" (spaces and
 * underscores alike, any case), extension left out. -1 if none. */
static int song_of(const char *name) {
    if (isxdigit((unsigned char)name[0]) && isxdigit((unsigned char)name[1]) &&
        (!name[2] || name[2] == ' ' || name[2] == '_' || name[2] == '-')) {
        const int n = (int)strtol((char[3]){ name[0], name[1], 0 }, NULL, 16);
        if (n > 0 && n < SONGS && g_song_name[n]) return n;
    }
    for (int n = 1; n < SONGS; n++) {
        const char *a = g_song_name[n], *b = name;
        if (!a) continue;
        while (*a && *b && (tolower((unsigned char)*a) == tolower((unsigned char)*b) ||
                            ((*a == '_' || *a == ' ') && (*b == '_' || *b == ' '))))
            a++, b++;
        if (!*a && !*b) return n;
    }
    return -1;
}

static int music_ext(const char *f, char *base, size_t n) {
    const char *dot = strrchr(f, '.');
    if (!dot || (SDL_strcasecmp(dot, ".ogg") && SDL_strcasecmp(dot, ".mp3") && SDL_strcasecmp(dot, ".wav"))) return 0;
    snprintf(base, n, "%.*s", (int)(dot - f), f);
    return 1;
}

typedef struct { const char *dir; Song found[SONGS]; } Scan;

static SDL_EnumerationResult SDLCALL scan_file(void *ud, const char *dir, const char *fname) {
    Scan *sc = ud;
    char base[256];
    if (!music_ext(fname, base, sizeof(base))) return SDL_ENUM_CONTINUE;
    const int n = song_of(base);
    if (n < 0) {
        fprintf(stderr, "[mods] music/%s: not a song's name (see docs/MODDING.md)\n", fname);
        return SDL_ENUM_CONTINUE;
    }
    snprintf(sc->found[n].path, sizeof(sc->found[n].path), "%s%s", dir, fname);
    return SDL_ENUM_CONTINUE;
}

/* The numbers on a music.txt line, up to a comment (# or ;, or in
 * brackets, as the list the port writes had them). Returns how many (at
 * most max), or -1 when there is anything else (a comma, a word). */
static int numbers(const char *s, double *v, int max) {
    int n = 0;
    for (;;) {
        while (*s == ' ' || *s == '\t' || *s == '\r') s++;
        if (!*s || strchr("#;(", *s)) return n;
        char *end;
        const double d = strtod(s, &end);
        if (end == s || n >= max || (*end && !strchr(" \t\r#;(", *end)) || !(d > -1e6 && d < 1e6)) return -1; /* (nor inf, nan) */
        v[n++] = d;
        s = end;
    }
}

/* music.txt: "song = loop start [loop end]" in seconds, and
 * "volume = n" for all of the mod's songs. */
static void read_loops(const char *dir, Song *found) {
    for (int n = 0; n < SONGS; n++) found[n].volume = 1.0f;
    char path[1200];
    snprintf(path, sizeof(path), "%s/music.txt", dir);
    char *buf = load_text_file(path);
    if (!buf) return;
    int line = 0;
    for (char *ln = buf, *next; ln && *ln; ln = next) {
        next = strchr(ln, '\n');
        if (next) *next++ = 0;
        line++;
        char *eq = strchr(ln, '=');
        if (ln[0] == '#' || !eq) continue;
        *eq = 0;
        char *k = ln, *e = eq;
        while (*k == ' ' || *k == '\t') k++;
        while (e > k && (e[-1] == ' ' || e[-1] == '\t')) *--e = 0;
        if (!SDL_strcasecmp(k, "volume")) {
            double v = 0;
            if (numbers(eq + 1, &v, 1) != 1 || !(v >= 0 && v <= 4)) fprintf(stderr, "[mods] music/music.txt line %d: volume is a number, 0-4 (such as 0.8)\n", line);
            else for (int m = 0; m < SONGS; m++) found[m].volume = (float)v;
            continue;
        }
        const int n = song_of(k);
        double at[2] = { 0, 0 };
        const int got = numbers(eq + 1, at, 2);
        if (n < 0 || got < 1 || !(at[0] >= 0) || (got == 2 && !(at[1] > at[0]))) {
            fprintf(stderr, "[mods] music/music.txt line %d: expected song = loop start [loop end] (seconds, such as 12.5)\n", line);
            continue;
        }
        found[n].loop_start = at[0];
        found[n].loop_end = got == 2 ? at[1] : 0;
    }
    SDL_free(buf);
}

void music_files_scan(const char *mod_dir) {
    static Scan sc;
    memset(&sc, 0, sizeof(sc));
    char dir[1100];
    snprintf(dir, sizeof(dir), "%s/music", mod_dir);
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(dir, &info) || info.type != SDL_PATHTYPE_DIRECTORY) return;
    SDL_EnumerateDirectory(dir, scan_file, &sc);
    read_loops(dir, sc.found);
    for (int n = 0; n < SONGS; n++)
        if (sc.found[n].path[0]) {
            s_song[n] = sc.found[n];
            s_any = 1;
        }
}

static void close_file(void) {
    if (P.kind == WAV) drwav_uninit(&P.wav);
    else if (P.kind == MP3) drmp3_uninit(&P.mp3);
    else if (P.kind == OGG) stb_vorbis_close(P.ogg);
    P.kind = NONE;
    P.song = 0;
}

/* The decoders' own fopen reads a path in the PC's code page on Windows:
 * their wide versions there (platform/files.h). */
static int open_wav(const char *path) {
#ifdef _WIN32
    wchar_t *w = path_wide(path);
    const int ok = w && drwav_init_file_w(&P.wav, w, NULL);
    SDL_free(w);
    return ok;
#else
    return drwav_init_file(&P.wav, path, NULL);
#endif
}
static int open_mp3(const char *path) {
#ifdef _WIN32
    wchar_t *w = path_wide(path);
    const int ok = w && drmp3_init_file_w(&P.mp3, w, NULL);
    SDL_free(w);
    return ok;
#else
    return drmp3_init_file(&P.mp3, path, NULL);
#endif
}

static int open_file(int song) {
    const Song *s = &s_song[song];
    const char *dot = strrchr(s->path, '.');
    unsigned long long total = 0;
    if (!SDL_strcasecmp(dot, ".wav") && open_wav(s->path)) {
        P.kind = WAV;
        P.ch = P.wav.channels;
        P.rate = P.wav.sampleRate;
        total = P.wav.totalPCMFrameCount;
    } else if (!SDL_strcasecmp(dot, ".mp3") && open_mp3(s->path)) {
        P.kind = MP3;
        P.ch = P.mp3.channels;
        P.rate = P.mp3.sampleRate;
        total = drmp3_get_pcm_frame_count(&P.mp3);
    } else if (!SDL_strcasecmp(dot, ".ogg")) {
        int err = 0;
        FILE *f = fopen_utf8(s->path, "rb");
        P.ogg = f ? stb_vorbis_open_file(f, 1, &err, NULL) : NULL;
        if (P.ogg) {
            const stb_vorbis_info vi = stb_vorbis_get_info(P.ogg);
            P.kind = OGG;
            P.ch = (unsigned)vi.channels;
            P.rate = vi.sample_rate;
            total = stb_vorbis_stream_length_in_samples(P.ogg);
        }
    }
    if (P.kind == NONE || !P.ch || !P.rate) {
        fprintf(stderr, "[mods] can't play %s\n", s->path);
        close_file();
        return 0;
    }
    P.song = song;
    P.volume = s->volume;
    P.pos = 0;
    P.loop_start = (unsigned long long)(s->loop_start * P.rate);
    P.loop_end = s->loop_end > 0 ? (unsigned long long)(s->loop_end * P.rate) : total;
    if (P.loop_start >= P.loop_end) P.loop_start = 0;
    P.have = P.at = 0;
    P.frac = 0;
    P.prev[0] = P.prev[1] = P.cur[0] = P.cur[1] = 0;
    return 1;
}

static void seek(unsigned long long frame) {
    if (P.kind == WAV) drwav_seek_to_pcm_frame(&P.wav, frame);
    else if (P.kind == MP3) drmp3_seek_to_pcm_frame(&P.mp3, frame);
    else if (P.kind == OGG) stb_vorbis_seek(P.ogg, (unsigned)frame);
    P.pos = frame;
}

/* Up to n frames from the file as stereo into P.buf; 0 at its end. */
static int read_frames(int n) {
    static float tmp[BUF * 8];
    const unsigned ch = P.ch > 8 ? 8 : P.ch;
    if (n * P.ch > (int)(sizeof(tmp) / sizeof(tmp[0]))) n = (int)(sizeof(tmp) / sizeof(tmp[0]) / P.ch);
    long long got = 0;
    if (P.kind == WAV) got = (long long)drwav_read_pcm_frames_f32(&P.wav, (drwav_uint64)n, tmp);
    else if (P.kind == MP3) got = (long long)drmp3_read_pcm_frames_f32(&P.mp3, (drmp3_uint64)n, tmp);
    else if (P.kind == OGG) got = stb_vorbis_get_samples_float_interleaved(P.ogg, (int)P.ch, tmp, n * (int)P.ch);
    for (long long i = 0; i < got; i++) {
        const float *f = tmp + i * P.ch;
        P.buf[i * 2] = f[0];
        P.buf[i * 2 + 1] = ch > 1 ? f[1] : f[0];
    }
    return (int)got;
}

/* The next source frame, looping at the loop points. */
static int next_frame(float out[2]) {
    if (P.at >= P.have) {
        int want = BUF;
        if (P.loop_end && P.pos + (unsigned long long)want > P.loop_end) want = (int)(P.loop_end - P.pos);
        int got = want > 0 ? read_frames(want) : 0;
        if (got <= 0) {
            seek(P.loop_start);
            got = read_frames(BUF);
            if (got <= 0) return 0;
        }
        P.pos += (unsigned long long)got;
        P.have = got;
        P.at = 0;
    }
    out[0] = P.buf[P.at * 2];
    out[1] = P.buf[P.at * 2 + 1];
    P.at++;
    return 1;
}

int music_files_update(int song) {
    if (!s_any || song <= 0 || song >= SONGS || !s_song[song].path[0]) {
        if (P.kind != NONE) close_file();
        return 0;
    }
    if (P.song != song) {
        close_file();
        if (!open_file(song)) {
            s_song[song].path[0] = 0; /* not again */
            return 0;
        }
    }
    return 1;
}

void music_files_mix(float *lr, int frames, int rate, float gain) {
    if (P.kind == NONE || rate <= 0) return;
    const double step = (double)P.rate / rate;
    gain *= P.volume;
    for (int i = 0; i < frames; i++) {
        /* Linear between the two source frames either side. */
        const float f = (float)P.frac;
        lr[i * 2] += gain * (P.prev[0] + (P.cur[0] - P.prev[0]) * f);
        lr[i * 2 + 1] += gain * (P.prev[1] + (P.cur[1] - P.prev[1]) * f);
        P.frac += step;
        while (P.frac >= 1.0) {
            P.frac -= 1.0;
            P.prev[0] = P.cur[0];
            P.prev[1] = P.cur[1];
            if (!next_frame(P.cur)) { close_file(); return; }
        }
    }
}
