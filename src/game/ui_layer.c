#include "game/ui_layer.h"
#include "engine/hw.h"
#include <string.h>

int g_field_visible;
int g_swirl_progress = -1;
int g_scene_fill, g_scene_fill_from, g_scene_fill_always;

void ui_layer_clear(void) {
    memset(g_hw.vram_written, 0, sizeof(g_hw.vram_written));
    memset(g_hw.vram2_written, 0, sizeof(g_hw.vram2_written)); /* (the second screen's windows) */
    memset(g_hw.vram2_hidden, 0, sizeof(g_hw.vram2_hidden));
    g_field_visible = 1;
    g_swirl_progress = -1;
    g_scene_fill = 0;
    g_scene_fill_from = 0;
    g_scene_fill_always = 0;
}
