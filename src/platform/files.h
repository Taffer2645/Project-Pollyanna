#pragma once
#include <stdio.h>

/* Files by UTF-8 path, and where the port keeps its own. */

/* fopen, with the path in UTF-8 on every system (SDL's paths, the ini and
 * the command line are). Windows' own fopen reads it in the PC's code
 * page, so a folder or file named with other letters would not open. */
FILE *fopen_utf8(const char *path, const char *mode);
#ifdef _WIN32
/* The same path for the W functions; SDL_free it. NULL if not UTF-8. */
wchar_t *path_wide(const char *path);
#endif

/* Windows: the release build is a windowed program, so what it prints goes
 * nowhere. Started from a terminal, it prints there. */
void console_attach(void);

/* A text file someone wrote, whole (SDL_free it), as UTF-8 without the
 * mark some editors put at the start; one saved as UTF-16 ("Unicode") is
 * converted. NULL if it can't be read. */
char *load_text_file(const char *path);

/* The path of the settings or save file (its plain name given): next to
 * the program, whatever folder it was started from. Decided at the first
 * call: a folder it was started from before, with a save or settings of
 * its own and none next to the program, stays in use, and so does the
 * starting folder when the program's can't be written to. */
const char *config_path(void); /* pollyanna.ini */
const char *save_path(void);   /* pollyanna.srm */
/* `name` in that folder, into out (an absolute name stays as it is). */
void data_file(const char *name, char *out, size_t n);
