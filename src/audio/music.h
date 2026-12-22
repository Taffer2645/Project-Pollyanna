#pragma once

/* The sound driver (music.asm). Music_Tick runs every NMI with the music
 * banks mapped; Music_Init at power on (MusicInit). */
void Music_Tick(void);
void Music_Init(void);
/* Rumble (port option) when the next song starts: a battle's. */
void music_rumble_next_song(void);
