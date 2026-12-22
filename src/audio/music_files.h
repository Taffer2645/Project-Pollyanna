#pragma once

/* Music files in mods (docs/MODDING.md): a mod's `music` folder holds
 * .ogg, .mp3 or .wav files, each named after one of the game's songs
 * ("1F.ogg", "Level_Up.mp3" or "1F Level_Up.wav"). While the game plays
 * that song, the file plays instead (looped, from music.txt's loop
 * points) and the sound driver's music channels are muted; its sound
 * effects play as before. */

/* Forgets the songs found (before the mods are applied again). */
void music_files_clear(void);
/* Adds the songs in <mod_dir>/music; a later mod's file wins. */
void music_files_scan(const char *mod_dir);
/* Per game frame: `song` is the song the driver plays (0 for none).
 * Returns 1 when a file plays it instead (the driver's music is to be
 * muted). */
int music_files_update(int song);
/* Adds the file's next `frames` stereo frames at `rate` Hz into lr,
 * scaled by gain. */
void music_files_mix(float *lr, int frames, int rate, float gain);
