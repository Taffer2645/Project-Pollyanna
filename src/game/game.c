#include "game/game.h"
#include "mods/scripting.h"
#include "game/visible_enemies.h"
#include "game/state.h"
#include "game/field.h"
#include "game/title.h"
#include "game/map.h"
#include "engine/hw.h"
#include "engine/nmi.h"
#include "engine/sched.h"
#include "gfx/render.h"
#include "gfx/smooth.h"
#include "gfx/options_menu.h"
#include "gfx/world_map.h"
#include "platform/files.h"
#include "platform/input.h"
#include "platform/video.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <setjmp.h>
#include "game/ui_layer.h"
#include "game/info_bar.h"
#include "game/overworld.h"
#include "game/battle.h"
#include "game/tap_walk.h"
#include "game/port.h"
#include "rom/rom.h"

static char s_shot_path[512];
static int s_boot_slot; /* 0: power on to the title screen */
static int s_running;

static jmp_buf s_reset;

static void game_main(void) {
    /* game_reset() lands here: Reset_Vector boots to the title. */
    if (setjmp(s_reset)) { boot_from_reset(); return; }
    /* --slot N (debug) continues from a save slot straight into the
     * field, as the file select's Continue does. */
    if (s_boot_slot > 0) field_boot_from_save(s_boot_slot);
    else boot_from_reset();
}

/* jmp Reset_Vector (OINST_Reset): drop the game thread's call stack
 * and start again from the reset code, on the game thread. */
void game_reset(void) {
    /* The port's own state of a menu the reset may leave mid-way (Settings
     * > Title screen can come from inside one). */
    g_menu_waiting = 0;
    battle_reset();
    commands_reset();
    port_text_reset();
    world_map_reset();
    tap_walk_cancel();
    hw_divert_windows(0);
    scripting_reset();
    visible_enemies_reset();
    g_hw.ppu_ctrl = 0x08; /* PPUC_SPR_TableF */
    g_hw.ppu_mask = 0;
    g_field_visible = 0;
    g_swirl_progress = -1;
    g_scene_fill = g_scene_fill_from = g_scene_fill_always = 0;
    longjmp(s_reset, 1);
}

/* The three save slots ($7700-$7FFF; B19_1ebb), and the battery file as
 * last read or written: what of it this run changed is only a slot that
 * differs from it (the rest of the RAM is working memory). */
enum { SLOTS = 0x1700, SLOT_SIZE = 0x300 };
static uint8_t s_on_disk[sizeof(g_wram)];

/* The bytes read, up to the file's 8 KB; -1 when there is no file. */
static int read_sram(const char *path, uint8_t *to) {
    FILE *f = fopen_utf8(path, "rb");
    if (!f) return -1;
    const int n = (int)fread(to, 1, sizeof(g_wram), f);
    fclose(f);
    return n;
}

int game_load_sram(const char *path) {
    /* (Of a file cut short, a slot that isn't whole fails the game's own
     * checksum, B19_1ed3, and shows as empty.) */
    const int n = read_sram(path, g_wram);
    memcpy(s_on_disk, g_wram, sizeof(s_on_disk));
    return n < 0 ? 0 : n == (int)sizeof(g_wram) ? 1 : -1;
}

static int slot_changed(int i) { return memcmp(&g_wram[SLOTS + i * SLOT_SIZE], &s_on_disk[SLOTS + i * SLOT_SIZE], SLOT_SIZE) != 0; }
int game_sram_changed(void) { return slot_changed(0) || slot_changed(1) || slot_changed(2); }

int game_save_sram(const char *path) {
    /* Slots this run didn't touch are kept as the file has them now:
     * another copy of the game may have saved there since. */
    static uint8_t now[sizeof(g_wram)];
    if (read_sram(path, now) == (int)sizeof(now))
        for (int i = 0; i < 3; i++)
            if (!slot_changed(i)) memcpy(&g_wram[SLOTS + i * SLOT_SIZE], &now[SLOTS + i * SLOT_SIZE], SLOT_SIZE);
    /* Over the old bytes: emptied first ("wb"), a crash or a power cut just
     * then would leave a file cut short. */
    FILE *f = fopen_utf8(path, "r+b");
    if (!f) f = fopen_utf8(path, "wb");
    if (!f) return 0;
    const size_t n = fwrite(g_wram, 1, sizeof(g_wram), f);
    if (fclose(f) || n != sizeof(g_wram)) return 0;
    memcpy(s_on_disk, g_wram, sizeof(s_on_disk));
    return 1;
}

void game_set_boot_slot(int slot) { s_boot_slot = slot; }

static int s_sram_written;
void game_sram_written(void) { s_sram_written = 1; }
int game_take_sram_written(void) {
    const int w = s_sram_written;
    s_sram_written = 0;
    return w;
}

void game_init(void) {
    memset(g_ram, 0, sizeof(g_ram));
    hw_reset();
    s_running = sched_start(game_main);
}

void game_shutdown(void) {
    sched_stop();
}

void game_request_screenshot(const char *path) {
    strncpy(s_shot_path, path, sizeof(s_shot_path) - 1);
}

static unsigned s_frame;

void game_tick(void) {
    if (!s_running) return;
    /* Live margin cells for the current width (applied at the next map). */
    {
        const int extra_px = (g_fb.w - 256) / 2;
        g_ws_requested_cells = (uint8_t)(extra_px <= 0 ? 0 : (extra_px + 15) / 16);
    }
    g_nmi_pad1 = g_input.pad;
    if (!sched_run_until_frame()) { s_running = 0; return; }
    nmi_handler();
    scripting_frame();
    visible_enemies_frame();
    s_frame++;
    static int trace = -1;
    if (trace < 0) trace = getenv("M1_TRACE") ? atoi(getenv("M1_TRACE")) : 0;
    if (trace && s_frame % (unsigned)trace == 0)
        fprintf(stderr, "f%u px=%04X py=%04X pal=%02X area=%02X fade=%02X nat=%02X cat=%02X a0=%02X q0=%02X "
                "scroll=%02X,%02X ctrl=%02X mask=%02X hwpal0=%02X,%02X,%02X type0=%02X scr=%02X auto=%02X u24=%02X,%02X\n",
                s_frame, rd16(RAM_player_x), rd16(RAM_player_y), g_ram[RAM_map_current_palette],
                g_ram[RAM_map_area], g_ram[RAM_fade_flag], g_ram[RAM_new_animation_timer],
                g_ram[RAM_current_animation_timer], g_ram[RAM_UNK_A0], g_ram[RAM_nmi_queue],
                g_hw.scroll_x, g_hw.scroll_y, g_hw.ppu_ctrl, g_hw.ppu_mask, g_hw.palette[0],
                g_hw.palette[1], g_hw.palette[2], g_wram[RAM_object_memory - 0x6000],
                g_ram[RAM_is_scripted], g_ram[RAM_autowalk_direction], g_ram[RAM_UNK_24], g_ram[RAM_UNK_24 + 1]);
}

/* Debug: list object records. */
static void object_dump(void) {
    for (int i = 0; i < 44; i++) {
        const uint8_t *o = &g_wram[RAM_object_memory - 0x6000 + i * 32];
        if (!o[0]) continue;
        const uint16_t col = (uint16_t)(o[0x12] | (o[0x13] << 8));
        fprintf(stderr, "obj%02d type=%02X area=%02X x=%04X y=%04X tiles=%02X bf=%02X dir=%02X col=%02X/%04X occ=%02X touch=%02X\n",
                i, o[0], o[1], o[4] | (o[5] << 8), o[6] | (o[7] << 8), o[8], o[0x14], o[0x15],
                o[0x11], col, col >= 0x6000 ? g_wram[col - 0x6000 + o[0x11]] : 0, o[0x1b]);
    }
}

/* Debug: compare the native map decoder with the game's ring cache. */
static void ring_check(void) {
    const uint16_t px = rd16(RAM_player_x) & 0xffc0, py = rd16(RAM_player_y) & 0xffc0;
    int bad = 0, total = 0;
    for (int cy = 0; cy < 15; cy++) for (int cx = 0; cx < 17; cx++) {
        const uint16_t wx = (uint16_t)(px + cx * 0x40), wy = (uint16_t)(py + cy * 0x40);
        const unsigned idx = (((wx >> 6) & 0x10) << 4) | (((wy >> 6) & 0xf) << 4) | ((wx >> 6) & 0xf);
        const uint8_t ring = g_wram[idx];
        const MapTile t = map_tile_at(wx, wy);
        total++;
        if (t.metatile != ring) {
            if (bad < 6) fprintf(stderr, "ring mismatch cell(%d,%d) w=%04X,%04X ring=%02X map=%02X\n", cx, cy, wx, wy, ring, t.metatile);
            bad++;
        }
    }
    fprintf(stderr, "ring check: %d/%d mismatches\n", bad, total);
}

void game_render(void) {
    if (getenv("M1_RINGCHECK") && s_shot_path[0]) ring_check();
    if (getenv("M1_OBJDUMP") && s_shot_path[0]) object_dump();
    render_game_frame();
    draw_to_frame();
    const int map = world_map_draw(), menu = options_draw();
    if (map || menu) smooth_invalidate();
    /* The enemies' art goes over the picture: not over the map or the
     * settings, which cover the field. */
    visible_enemies_finish();
    if (map || options_is_open()) video_set_sprites(NULL, 0);
    if (s_shot_path[0]) {
        if (!video_screenshot(s_shot_path)) fprintf(stderr, "screenshot failed: %s\n", s_shot_path);
        s_shot_path[0] = 0;
    }
}
