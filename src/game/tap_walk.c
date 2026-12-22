/* Tap (or click) to walk (tap_walk.h). Runs on the host's side between
 * game frames, reading the game's RAM; it only ever presses buttons. */
#include "game/tap_walk.h"
#include "game/visible_enemies.h"
#include "game/overworld.h"
#include "game/port.h"
#include "gfx/render.h"
#include "engine/nmi.h"
#include "platform/input.h"
#include "game/menu.h"
#include "gfx/options_menu.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int g_walk_ready;

/* The search covers the map this many cells each way round the party
 * (more than a screen, 16 x 15 cells). */
enum { R = 24, W = 2 * R + 1, FAR = 0xffff, MAX_PATH = 256 };

static int s_on;                 /* walking somewhere */
static int s_path[MAX_PATH][2];  /* cells (field pixels / 16) */
static int s_path_n, s_path_i;
static int s_npc = -1;           /* the object to talk to at the end */
static int s_door_x, s_door_y, s_door_on; /* a door to walk into at the end */
static int s_push;               /* frames left walking into it */
static int s_face;               /* frames left until asking to talk */

/* Turns the leader to face the cell dx, dy (-1..1) away: its direction
 * (OBJM_DIRECTION, 0 north, then clockwise in eighths: xy_unknown), which
 * OBJECT_INTERACTION reads for what is in front. */
static void face(int dx, int dy) {
    static const int8_t k_dir[3][3] = { { 7, 0, 1 }, { 6, -1, 2 }, { 5, 4, 3 } }; /* [dy+1][dx+1] */
    const int d = k_dir[dy + 1][dx + 1];
    if (d >= 0) g_wram[RAM_object_memory - 0x6000 + OBJM_DIRECTION] = (uint8_t)d;
}
static int s_held;               /* the pointer is down: follow it */
static float s_hold_x, s_hold_y;
static uint32_t s_replan_at;
static double s_last_x, s_last_y;
static int s_stuck, s_replans;
static int s_npc_cx, s_npc_cy;   /* where the person was when planned */
static int s_debug = -1;

static void party(double *x, double *y) {
    /* (The world is 16384 pixels each way: past its edge, round again.) */
    *x = fmod((g_ram[RAM_player_x] | (g_ram[RAM_player_x + 1] << 8)) / 4.0 + 136, 16384.0);
    *y = fmod((g_ram[RAM_player_y] | (g_ram[RAM_player_y + 1] << 8)) / 4.0 + 120, 16384.0);
}

static const uint8_t *object(int i) { return &g_wram[RAM_object_memory - 0x6000 + i * OBJM_SIZEOF]; }

/* An object's feet, in field pixels. */
static void object_at(int i, double *x, double *y) {
    const uint8_t *o = object(i);
    *x = (o[OBJM_XPOS] | (o[OBJM_XPOS + 1] << 8)) / 4.0 + 8;
    *y = (o[OBJM_YPOS] | (o[OBJM_YPOS + 1] << 8)) / 4.0 + 8;
}

static int object_here(int i) {
    const uint8_t *o = object(i);
    return (o[OBJM_TYPE] & 0x3f) && !(o[OBJM_TYPE] & 0x80) && o[OBJM_AREA] == g_ram[RAM_map_area];
}

/* Someone or something to talk to or check: drawn (it has sprite tiles);
 * not a door, stairs, a hole or a trigger (types 1-6, walked into). */
static int object_tappable(int i) {
    const uint8_t *o = object(i), t = o[OBJM_TYPE] & 0x3f;
    return object_here(i) && (t < 1 || t > 6) && (o[OBJM_TILES] & 0x3f);
}

/* The person or thing drawn at field pixel x, y (its sprite, 16 wide and
 * up to 24 above its feet), or -1. */
static int object_hit(double x, double y) {
    int best = -1;
    double best_d = 1e9;
    for (int i = 4; i < 44; i++) {
        if (!object_tappable(i)) continue;
        double ox, oy;
        object_at(i, &ox, &oy);
        if (x < ox - 10 || x > ox + 10 || y < oy - 30 || y > oy + 2) continue;
        const double d = fabs(x - ox) + fabs(y - (oy - 14));
        if (d < best_d) { best_d = d; best = i; }
    }
    return best;
}

/* Cells found blocked on the way (a counter, something the map's own
 * collision does not show): walking into one got nowhere. Forgotten at
 * each new tap. */
enum { MAX_LEARNT = 64 };
static int s_learnt[MAX_LEARNT][2], s_learnt_n;

static int learnt(int cx, int cy) {
    for (int i = 0; i < s_learnt_n; i++)
        if (s_learnt[i][0] == cx && s_learnt[i][1] == cy) return 1;
    return 0;
}

static int open_cell(int cx, int cy) { return field_cell_passable(cx * 16 + 8, cy * 16 + 8) && !learnt(cx, cy); }

/* The doors, stairs and holes that are objects (types 1-4, walked
 * into), by cell; gathered when a way is planned. */
enum { MAX_DOORS = 40 };
static int s_door[MAX_DOORS][2], s_doors;
/* Where the people are (they block the way round them). */
static int s_person[MAX_DOORS][2], s_persons;

static int person_cell(int cx, int cy) {
    for (int i = 0; i < s_persons; i++)
        if (s_person[i][0] == cx && s_person[i][1] == cy) return 1;
    return 0;
}

static void gather_doors(void) {
    s_doors = 0;
    s_persons = 0;
    for (int i = 4; i < 44 && s_persons < MAX_DOORS; i++) {
        if (!object_tappable(i)) continue;
        double ox, oy;
        object_at(i, &ox, &oy);
        s_person[s_persons][0] = (int)floor(ox / 16);
        s_person[s_persons][1] = (int)floor(oy / 16);
        s_persons++;
    }
    for (int i = 4; i < 44 && s_doors < MAX_DOORS; i++) {
        const uint8_t t = object(i)[OBJM_TYPE] & 0x3f;
        if (!object_here(i) || t < 1 || t > 4) continue;
        double ox, oy;
        object_at(i, &ox, &oy);
        s_door[s_doors][0] = (int)floor(ox / 16);
        s_door[s_doors][1] = (int)floor(oy / 16);
        s_doors++;
    }
}

static int door_cell(int cx, int cy) {
    if (field_cell_door(cx * 16 + 8, cy * 16 + 8)) return 1;
    for (int i = 0; i < s_doors; i++)
        if (s_door[i][0] == cx && s_door[i][1] == cy) return 1;
    return 0;
}

/* A door near where the field was tapped: its picture is on the wall
 * above the cell that takes the party through, so the cells round the
 * tap and two below it; the nearest. 0 if none. */
static int door_near(double x, double y, int *gx, int *gy) {
    const int tx = (int)floor(x / 16), ty = (int)floor(y / 16);
    double best = 1e9;
    for (int dy = -1; dy <= 2; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            if (!door_cell(tx + dx, ty + dy)) continue;
            const double cx = (tx + dx) * 16 + 8, cy = (ty + dy) * 16 + 8;
            const double d = fabs(cx - x) + fabs(cy - y) * (cy < y ? 1.5 : 0.75);
            if (d < best) { best = d; *gx = tx + dx; *gy = ty + dy; }
        }
    return best < 1e9;
}

/* A path from the party's cell to (gx, gy), or to the reachable cell
 * nearest it (a wall tapped, a person's cell: next to them). A door or
 * stairs may end it. Breadth first, eight ways (a diagonal only past two
 * open sides, as the party can't cut a corner). */
static int plan(int gx, int gy, int beside) {
    double px, py;
    party(&px, &py);
    const int qx = (int)floor(px / 16), qy = (int)floor(py / 16);
    static uint16_t dist[W * W];
    static int from[W * W], queue[W * W];
    for (int i = 0; i < W * W; i++) dist[i] = FAR;
    int head = 0, tail = 0;
    dist[R * W + R] = 0;
    from[R * W + R] = -1;
    queue[tail++] = R * W + R;
    static const int dirs[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } };
    int best = R * W + R;
    /* A counter in front of the person (below, as the game's are). */
    const int counter = beside && !open_cell(gx, gy + 1) && open_cell(gx, gy + 2);
    long best_score = labs((long)(qx - gx)) * 100 + labs((long)(qy - gy)) * 100;
    while (head < tail) {
        const int i = queue[head++], cx = i % W, cy = i / W, wx = cx + qx - R, wy = cy + qy - R;
        /* How good an end this cell is: next to the person (beside), or
         * as near the goal as the map lets, then the shortest way. */
        long score;
        if (beside) {
            const int ax = abs(wx - gx), ay = abs(wy - gy);
            /* Next to them; across a counter (two away in a line, the cell
             * between not walkable: shopkeepers, the hotel) is as good,
             * and better than round its side when there is one. */
            const int dx = wx - gx, dy = wy - gy;
            const int across = ((ax == 0 && ay == 2) || (ay == 0 && ax == 2)) && !open_cell(gx + dx / 2, gy + dy / 2);
            score = across ? 0 : (ax + ay == 1) ? (counter ? 30 : 0) : (long)(ax + ay) * 100;
        } else {
            score = (long)(abs(wx - gx) + abs(wy - gy)) * 100;
        }
        score += dist[i];
        if (score < best_score) { best_score = score; best = i; }
        if (door_cell(wx, wy) && i != R * W + R) continue; /* a door ends a way */
        for (int d = 0; d < 8; d++) {
            const int nx = cx + dirs[d][0], ny = cy + dirs[d][1];
            if (nx < 0 || ny < 0 || nx >= W || ny >= W || dist[ny * W + nx] != FAR) continue;
            const int ax = nx + qx - R, ay = ny + qy - R;
            const int door = door_cell(ax, ay);
            if (!open_cell(ax, ay) && !door) continue;
            if (person_cell(ax, ay) && !(ax == gx && ay == gy && !beside)) continue; /* someone there */
            if (beside && ax == gx && ay == gy) continue; /* (the person stands there) */
            if (d >= 4 && (!open_cell(wx + dirs[d][0], wy) || !open_cell(wx, wy + dirs[d][1]))) continue;
            dist[ny * W + nx] = (uint16_t)(dist[i] + 1);
            from[ny * W + nx] = i;
            queue[tail++] = ny * W + nx;
        }
    }
    /* Back from the end to the party. */
    int n = 0, rev[MAX_PATH];
    for (int i = best; i >= 0 && from[i] >= 0 && n < MAX_PATH; i = from[i]) rev[n++] = i;
    s_path_n = n;
    s_path_i = 0;
    for (int k = 0; k < n; k++) {
        const int i = rev[n - 1 - k];
        s_path[k][0] = i % W + qx - R;
        s_path[k][1] = i / W + qy - R;
    }
    if (s_debug) fprintf(stderr, "[walk] from %d,%d to %d,%d%s: %d cells\n", qx, qy, gx, gy, beside ? " (beside)" : "", n);
    if (s_debug > 2 && beside)
        for (int yy = gy - 1; yy <= gy + 3; yy++) {
            fprintf(stderr, "[walk] row %d:", yy);
            for (int xx = gx - 3; xx <= gx + 3; xx++) fprintf(stderr, "%c", xx == gx && yy == gy ? '@' : open_cell(xx, yy) ? '.' : '#');
            fprintf(stderr, "\n");
        }
    return n > 0 || beside;
}

static void stop(void) {
    s_on = 0;
    s_door_on = 0;
    s_push = 0;
    s_path_n = s_path_i = 0;
    s_npc = -1;
    s_face = 0;
}

void tap_walk_cancel(void) {
    stop();
    s_held = 0;
}

/* Goes to field pixel x, y (or the person there). */
static void go(double x, double y, int talk) {
    gather_doors();
    if (talk) s_learnt_n = 0; /* (a new tap; a held finger keeps them) */
    if (s_debug > 2) {
        fprintf(stderr, "[walk] tap %.0f,%.0f cell %d,%d; door objects:", x, y, (int)floor(x / 16), (int)floor(y / 16));
        for (int i = 0; i < s_doors; i++) fprintf(stderr, " %d,%d", s_door[i][0], s_door[i][1]);
        for (int i = 4; i < 44; i++) if (object_here(i)) { double ox, oy; object_at(i, &ox, &oy); fprintf(stderr, " [obj%d t%02x %.0f,%.0f]", i, object(i)[OBJM_TYPE], ox, oy); }
        fprintf(stderr, "\n[walk] map doors:");
        for (int cy = (int)floor(y / 16) - 4; cy <= (int)floor(y / 16) + 6; cy++)
            for (int cx = (int)floor(x / 16) - 4; cx <= (int)floor(x / 16) + 4; cx++)
                if (field_cell_door(cx * 16 + 8, cy * 16 + 8)) fprintf(stderr, " %d,%d", cx, cy);
        fprintf(stderr, "\n");
    }
    const int npc = talk ? object_hit(x, y) : -1;
    int ok;
    if (npc >= 0) {
        double ox, oy;
        object_at(npc, &ox, &oy);
        s_npc_cx = (int)floor(ox / 16);
        s_npc_cy = (int)floor(oy / 16);
        ok = plan(s_npc_cx, s_npc_cy, 1);
    } else {
        int gx = (int)floor(x / 16), gy = (int)floor(y / 16);
        s_door_on = talk && door_near(x, y, &gx, &gy); /* (a tap, not the finger held) */
        s_door_x = gx;
        s_door_y = gy;
        ok = plan(gx, gy, 0);
    }
    s_npc = npc;
    s_on = ok;
    s_stuck = 0;
    s_replans = 0;
    party(&s_last_x, &s_last_y);
}

void tap_walk_pointer(int what, float x, float y) {
    if (s_debug < 0) s_debug = getenv("M1_WALK") ? atoi(getenv("M1_WALK")) : 0;
    if (what == TAP_UP) { s_held = 0; return; }
    double x0, y0;
    const int field = render_field_view(&x0, &y0);
    if (what == TAP_DOWN) {
        /* Settings: its rows. A menu waiting: the choice tapped. A
         * message waiting: A. */
        if (options_is_open()) { options_tap(x, y); return; }
        if (!g_walk_ready || !field) {
            /* (The title screen waits for Start.) */
            if (!menu_tap((int)x - (g_fb.w - 256) / 2, (int)y)) {
                if (g_main_menu == 1) input_tap(PAD_START);
                else input_tap_a();
            }
            return;
        }
        s_held = 1;
        s_hold_x = x;
        s_hold_y = y;
        s_replan_at = REAL_FRAMES() + 12;
        go(x0 + x, y0 + y, 1);
        if (s_npc >= 0) s_held = 0; /* to them, not after the finger */
        return;
    }
    /* Held and moved: follow the pointer. */
    if (s_held && field) {
        s_hold_x = x;
        s_hold_y = y;
    }
}

static uint8_t toward(double dx, double dy) {
    uint8_t p = 0;
    if (dx > 1) p |= PAD_RIGHT;
    if (dx < -1) p |= PAD_LEFT;
    if (dy > 1) p |= PAD_DOWN;
    if (dy < -1) p |= PAD_UP;
    return p;
}

uint8_t tap_walk_pad(uint8_t real_pad) {
    menu_tap_frame();
    if (real_pad) { tap_walk_cancel(); return 0; }
    if (s_face) {
        /* Turned towards the person: ask to talk (or check). */
        if (--s_face == 0) g_talk_request = REAL_FRAMES() + 1;
        return 0;
    }
    /* Held down: a new way to the pointer now and then. */
    if (s_held && g_walk_ready && REAL_FRAMES() >= s_replan_at) {
        double x0, y0;
        if (render_field_view(&x0, &y0)) go(x0 + s_hold_x, y0 + s_hold_y, 0);
        s_replan_at = REAL_FRAMES() + 12;
    }
    if (!s_on) return 0;
    /* A menu, a message, a battle or another area: done. (Mid-step the
     * loop is still free to walk.) */
    if (!g_walk_ready) {
        if (g_ram[RAM_fade_flag] || g_ram[RAM_enemy_group]) tap_walk_cancel();
        return 0;
    }
    double px, py;
    party(&px, &py);
    const int still = fabs(px - s_last_x) < 0.5 && fabs(py - s_last_y) < 0.5;
    s_last_x = px;
    s_last_y = py;
    const int qx = (int)floor(px / 16), qy = (int)floor(py / 16);
    /* Going to someone: next to them (and between steps), talk; if they
     * walked off, after them. */
    if (s_npc >= 0) {
        if (!object_here(s_npc)) { stop(); return 0; }
        double ox, oy;
        object_at(s_npc, &ox, &oy);
        const int nx = (int)floor(ox / 16), ny = (int)floor(oy / 16);
        const int on_cell = fabs(px - (qx * 16 + 8)) < 0.5 && fabs(py - (qy * 16 + 8)) < 0.5;
        /* Next to them, in a straight line (a diagonal would look past a
         * shop's counter at the till). */
        if (on_cell && abs(nx - qx) + abs(ny - qy) == 1) {
            face(nx - qx, ny - qy);
            stop();
            s_held = 0;
            s_face = 2;
            return 0;
        }
        if ((nx != s_npc_cx || ny != s_npc_cy) && on_cell) {
            const int keep = s_npc, n = s_replans;
            s_npc_cx = nx;
            s_npc_cy = ny;
            plan(nx, ny, 1);
            s_npc = keep;
            s_replans = n;
        }
    }
    /* Stuck (someone in the way): a new way round, a few times, then
     * give up. */
    if (still) {
        if (++s_stuck > 20) {
            s_stuck = 0;
            if (++s_replans > 8 || s_path_n == 0) { if (s_debug) fprintf(stderr, "[walk] stuck\n"); stop(); return 0; }
            /* The cell it was walking into: blocked, in fact. */
            if (s_path_i < s_path_n && s_learnt_n < MAX_LEARNT) {
                s_learnt[s_learnt_n][0] = s_path[s_path_i][0];
                s_learnt[s_learnt_n][1] = s_path[s_path_i][1];
                s_learnt_n++;
                if (s_debug) fprintf(stderr, "[walk] %d,%d is blocked\n", s_path[s_path_i][0], s_path[s_path_i][1]);
            }
            gather_doors(); /* (where the people are now) */
            const int gx = s_path[s_path_n - 1][0], gy = s_path[s_path_n - 1][1];
            if (s_npc >= 0) plan(s_npc_cx, s_npc_cy, 1);
            else plan(gx, gy, 0);
        }
    } else {
        s_stuck = 0;
    }
    while (s_path_i < s_path_n) {
        const double tx = s_path[s_path_i][0] * 16 + 8, ty = s_path[s_path_i][1] * 16 + 8;
        const uint8_t p = toward(tx - px, ty - py);
        if (s_debug > 1) fprintf(stderr, "[walk] at %.2f,%.2f to %.0f,%.0f pad %02x\n", px, py, tx, ty, p);
        if (p) return p;
        s_path_i++;
    }
    /* There. With a person: face them, then talk. */
    if (s_npc >= 0 && object_here(s_npc)) {
        double ox, oy;
        object_at(s_npc, &ox, &oy);
        /* (Not next to them: across a counter, say.) */
        const double dx = ox - px, dy = oy - py;
        if (fabs(dx) > fabs(dy)) face(dx > 0 ? 1 : -1, 0);
        else face(0, dy > 0 ? 1 : -1);
        stop();
        s_held = 0;
        s_face = 2;
        return 0;
    }
    /* A door the way did not reach (a wall's edge in the way): walk on
     * into it a moment; the game's own collision decides. */
    if (s_door_on && (qx != s_door_x || qy != s_door_y)) {
        if (!s_push) s_push = 45;
        if (--s_push > 0 && !still) return toward(s_door_x * 16 + 8 - px, s_door_y * 16 + 8 - py) | 0;
        if (s_push > 0) return toward(s_door_x * 16 + 8 - px, s_door_y * 16 + 8 - py);
    }
    s_push = 0;
    stop();
    return 0;
}
