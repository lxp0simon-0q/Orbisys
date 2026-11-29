/*
 * orbisys-menu — Orbisys native console-style shell.
 *
 * This is NOT an emulator. It draws an original, PS2-OSDSYS-inspired menu
 * directly into the Linux framebuffer (/dev/fb0) and reads the keyboard via
 * evdev (/dev/input/event*). No Xorg, no Mesa, no Sony firmware, no Sony
 * assets: everything here is drawn from scratch with circles and gradients.
 *
 * Keys:      Up/Down  move        Enter  open        Esc/Backspace  back
 *            Alt+F2   drop to a real Linux terminal on tty2
 *            Ctrl+Alt+F2 does the same thing from the kernel VT layer.
 *
 * Build:     cc -std=c99 -O2 -Wall -Wextra -static -o orbisys-menu \
 *               src/orbisys-menu.c -lm
 *
 * Debug:     orbisys-menu --selftest          validate the built-in font
 *            orbisys-menu --render out.ppm    render one frame to a PPM
 */

#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <linux/kd.h>
#include <linux/vt.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#define CW 640
#define CH 448
#define MAX_LIST 64

/* ------------------------------------------------------------------ */
/* built-in 5x7 font                                                   */
/* Each glyph is 7 rows of 5 characters, '#' = lit, '.' = dark.        */
/* ------------------------------------------------------------------ */
static const char *GLYPHS[128] = {
    [' ']  = "..... ..... ..... ..... ..... ..... .....",
    ['!']  = "..#.. ..#.. ..#.. ..#.. ..#.. ..... ..#..",
    ['"']  = ".#.#. .#.#. ..... ..... ..... ..... .....",
    ['#']  = ".#.#. .#.#. ##### .#.#. ##### .#.#. .#.#.",
    ['%']  = "##..# ##.#. ..#.. .#... #..## ..##. .....",
    ['&']  = ".##.. #..#. #.#.. .#... #.#.# #..#. .##.#",
    ['\''] = "..#.. ..#.. ..... ..... ..... ..... .....",
    ['(']  = "...#. ..#.. .#... .#... .#... ..#.. ...#.",
    [')']  = ".#... ..#.. ...#. ...#. ...#. ..#.. .#...",
    ['*']  = "..... #.#.# .###. ##### .###. #.#.# .....",
    ['+']  = "..... ..#.. ..#.. ##### ..#.. ..#.. .....",
    [',']  = "..... ..... ..... ..... .##.. .##.. .#...",
    ['-']  = "..... ..... ..... ##### ..... ..... .....",
    ['.']  = "..... ..... ..... ..... ..... .##.. .##..",
    ['/']  = "....# ...#. ...#. ..#.. .#... .#... #....",
    ['0']  = ".###. #...# #..## #.#.# ##..# #...# .###.",
    ['1']  = "..#.. .##.. ..#.. ..#.. ..#.. ..#.. .###.",
    ['2']  = ".###. #...# ....# ...#. ..#.. .#... #####",
    ['3']  = "####. ....# ....# .###. ....# ....# ####.",
    ['4']  = "...#. ..##. .#.#. #..#. ##### ...#. ...#.",
    ['5']  = "##### #.... ####. ....# ....# #...# .###.",
    ['6']  = "..##. .#... #.... ####. #...# #...# .###.",
    ['7']  = "##### ....# ...#. ..#.. .#... .#... .#...",
    ['8']  = ".###. #...# #...# .###. #...# #...# .###.",
    ['9']  = ".###. #...# #...# .#### ....# ...#. .##..",
    [':']  = "..... .##.. .##.. ..... .##.. .##.. .....",
    [';']  = "..... .##.. .##.. ..... .##.. .##.. .#...",
    ['<']  = "...#. ..#.. .#... #.... .#... ..#.. ...#.",
    ['=']  = "..... ..... ##### ..... ##### ..... .....",
    ['>']  = ".#... ..#.. ...#. ....# ...#. ..#.. .#...",
    ['?']  = ".###. #...# ....# ...#. ..#.. ..... ..#..",
    ['@']  = ".###. #...# #.### #.#.# #.### #.... .###.",
    ['A']  = ".###. #...# #...# ##### #...# #...# #...#",
    ['B']  = "####. #...# #...# ####. #...# #...# ####.",
    ['C']  = ".###. #...# #.... #.... #.... #...# .###.",
    ['D']  = "####. #...# #...# #...# #...# #...# ####.",
    ['E']  = "##### #.... #.... ####. #.... #.... #####",
    ['F']  = "##### #.... #.... ####. #.... #.... #....",
    ['G']  = ".###. #...# #.... #.### #...# #...# .###.",
    ['H']  = "#...# #...# #...# ##### #...# #...# #...#",
    ['I']  = ".###. ..#.. ..#.. ..#.. ..#.. ..#.. .###.",
    ['J']  = "..### ...#. ...#. ...#. ...#. #..#. .##..",
    ['K']  = "#...# #..#. #.#.. ##... #.#.. #..#. #...#",
    ['L']  = "#.... #.... #.... #.... #.... #.... #####",
    ['M']  = "#...# ##.## #.#.# #...# #...# #...# #...#",
    ['N']  = "#...# ##..# #.#.# #..## #...# #...# #...#",
    ['O']  = ".###. #...# #...# #...# #...# #...# .###.",
    ['P']  = "####. #...# #...# ####. #.... #.... #....",
    ['Q']  = ".###. #...# #...# #...# #.#.# #..#. .##.#",
    ['R']  = "####. #...# #...# ####. #.#.. #..#. #...#",
    ['S']  = ".#### #.... #.... .###. ....# ....# ####.",
    ['T']  = "##### ..#.. ..#.. ..#.. ..#.. ..#.. ..#..",
    ['U']  = "#...# #...# #...# #...# #...# #...# .###.",
    ['V']  = "#...# #...# #...# #...# #...# .#.#. ..#..",
    ['W']  = "#...# #...# #...# #.#.# #.#.# ##.## #...#",
    ['X']  = "#...# #...# .#.#. ..#.. .#.#. #...# #...#",
    ['Y']  = "#...# #...# .#.#. ..#.. ..#.. ..#.. ..#..",
    ['Z']  = "##### ....# ...#. ..#.. .#... #.... #####",
    ['[']  = ".###. .#... .#... .#... .#... .#... .###.",
    [']']  = ".###. ...#. ...#. ...#. ...#. ...#. .###.",
    ['_']  = "..... ..... ..... ..... ..... ..... #####",
    ['a']  = "..... ..... .###. ....# .#### #...# .####",
    ['b']  = "#.... #.... ####. #...# #...# #...# ####.",
    ['c']  = "..... ..... .###. #.... #.... #.... .###.",
    ['d']  = "....# ....# .#### #...# #...# #...# .####",
    ['e']  = "..... ..... .###. #...# ##### #.... .###.",
    ['f']  = "..##. .#... .#... ###.. .#... .#... .#...",
    ['g']  = "..... ..... .#### #...# #...# .#### ....#",
    ['h']  = "#.... #.... ####. #...# #...# #...# #...#",
    ['i']  = "..#.. ..... .##.. ..#.. ..#.. ..#.. .###.",
    ['j']  = "...#. ..... ..##. ...#. ...#. #..#. .##..",
    ['k']  = "#.... #.... #..#. #.#.. ##... #.#.. #..#.",
    ['l']  = ".##.. ..#.. ..#.. ..#.. ..#.. ..#.. .###.",
    ['m']  = "..... ..... ##.#. #.#.# #.#.# #.#.# #.#.#",
    ['n']  = "..... ..... ####. #...# #...# #...# #...#",
    ['o']  = "..... ..... .###. #...# #...# #...# .###.",
    ['p']  = "..... ..... ####. #...# #...# ####. #....",
    ['q']  = "..... ..... .#### #...# #...# .#### ....#",
    ['r']  = "..... ..... #.##. ##... #.... #.... #....",
    ['s']  = "..... ..... .#### #.... .###. ....# ####.",
    ['t']  = ".#... .#... ###.. .#... .#... .#..# ..##.",
    ['u']  = "..... ..... #...# #...# #...# #..## .##.#",
    ['v']  = "..... ..... #...# #...# #...# .#.#. ..#..",
    ['w']  = "..... ..... #...# #...# #.#.# #.#.# .#.#.",
    ['x']  = "..... ..... #...# .#.#. ..#.. .#.#. #...#",
    ['y']  = "..... ..... #...# #...# #...# .#### ....#",
    ['z']  = "..... ..... ##### ...#. ..#.. .#... #####",
    ['|']  = "..#.. ..#.. ..#.. ..#.. ..#.. ..#.. ..#..",
};

/* Decode the readable strings above into 35 cells (7 rows x 5 columns). */
static unsigned char fontbits[128][35];

static int font_init(void)
{
    int c, bad = 0;
    memset(fontbits, 0, sizeof fontbits);
    for (c = 0; c < 128; c++) {
        const char *g = GLYPHS[c];
        int n = 0;
        if (!g)
            continue;
        for (; *g; g++) {
            if (*g == ' ' || *g == '\t' || *g == '\n')
                continue;
            if (*g != '#' && *g != '.')
                break;
            if (n >= 35)
                break;
            fontbits[c][n++] = (unsigned char)*g;
        }
        if (*g || n != 35)
            bad++;
    }
    return bad;
}

/* ------------------------------------------------------------------ */
/* canvas + primitives                                                 */
/* ------------------------------------------------------------------ */
static uint32_t cv[CW * CH];
static uint32_t bg[CW * CH];

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static uint32_t argb(int r, int g, int b)
{
    return ((uint32_t)clampi(r, 0, 255) << 16) | ((uint32_t)clampi(g, 0, 255) << 8) |
           (uint32_t)clampi(b, 0, 255);
}

static void px(int x, int y, uint32_t c, double a)
{
    uint32_t d;
    int dr, dg, db, sr, sg, sb;
    if (x < 0 || y < 0 || x >= CW || y >= CH || a <= 0.0)
        return;
    if (a > 1.0)
        a = 1.0;
    d = cv[y * CW + x];
    dr = (int)((d >> 16) & 255);
    dg = (int)((d >> 8) & 255);
    db = (int)(d & 255);
    sr = (int)((c >> 16) & 255);
    sg = (int)((c >> 8) & 255);
    sb = (int)(c & 255);
    cv[y * CW + x] = argb((int)(dr + (sr - dr) * a + 0.5), (int)(dg + (sg - dg) * a + 0.5),
                          (int)(db + (sb - db) * a + 0.5));
}

static void fill_rect(int x, int y, int w, int h, uint32_t c, double a)
{
    int i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            px(x + i, y + j, c, a);
}

static void fill_vgrad(int x, int y, int w, int h, uint32_t top, uint32_t bot, double a)
{
    int j, i;
    for (j = 0; j < h; j++) {
        double t = h > 1 ? (double)j / (double)(h - 1) : 0.0;
        int r = (int)(((top >> 16) & 255) + (((int)((bot >> 16) & 255) - (int)((top >> 16) & 255)) * t));
        int g = (int)(((top >> 8) & 255) + (((int)((bot >> 8) & 255) - (int)((top >> 8) & 255)) * t));
        int b = (int)((top & 255) + (((int)(bot & 255) - (int)(top & 255)) * t));
        uint32_t c = argb(r, g, b);
        for (i = 0; i < w; i++)
            px(x + i, y + j, c, a);
    }
}

static void fill_rrect(int x, int y, int w, int h, int rad, uint32_t top, uint32_t bot, double a)
{
    int j, i;
    if (rad * 2 > h) rad = h / 2;
    if (rad * 2 > w) rad = w / 2;
    if (rad < 1) rad = 1;
    for (j = 0; j < h; j++) {
        int inset = 0;
        double t = h > 1 ? (double)j / (double)(h - 1) : 0.0;
        if (j < rad) {
            double dy = rad - j - 0.5;
            inset = (int)(rad - sqrt(rad * rad - dy * dy) + 0.5);
        } else if (j >= h - rad) {
            double dy = j - (h - rad) + 0.5;
            inset = (int)(rad - sqrt(rad * rad - dy * dy) + 0.5);
        }
        {
            int r = (int)(((top >> 16) & 255) + (((int)((bot >> 16) & 255) - (int)((top >> 16) & 255)) * t));
            int g = (int)(((top >> 8) & 255) + (((int)((bot >> 8) & 255) - (int)((top >> 8) & 255)) * t));
            int b = (int)((top & 255) + (((int)(bot & 255) - (int)(top & 255)) * t));
            uint32_t c = argb(r, g, b);
            for (i = 0; i < w - inset * 2; i++)
                px(x + inset + i, y + j, c, a);
        }
    }
}

static void ring(double cx, double cy, double rad, double thick, uint32_t c, double a)
{
    int x0 = (int)(cx - rad - 2), x1 = (int)(cx + rad + 2);
    int y0 = (int)(cy - rad - 2), y1 = (int)(cy + rad + 2);
    int x, y;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++) {
            double dx = x + 0.5 - cx, dy = y + 0.5 - cy;
            double d = sqrt(dx * dx + dy * dy);
            double e = fabs(d - rad);
            if (e < thick)
                px(x, y, c, a * (1.0 - e / thick));
        }
}

static void disc(double cx, double cy, double rad, uint32_t c, double a)
{
    int x0 = (int)(cx - rad - 2), x1 = (int)(cx + rad + 2);
    int y0 = (int)(cy - rad - 2), y1 = (int)(cy + rad + 2);
    int x, y;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++) {
            double dx = x + 0.5 - cx, dy = y + 0.5 - cy;
            double d = sqrt(dx * dx + dy * dy);
            if (d < rad)
                px(x, y, c, a * (1.0 - pow(d / rad, 3.0)));
        }
}

/* translucent sphere with a bright rim, like the drifting OSDSYS orbs */
static void orb(double cx, double cy, double rad, double alpha)
{
    int x0 = (int)(cx - rad), x1 = (int)(cx + rad);
    int y0 = (int)(cy - rad), y1 = (int)(cy + rad);
    int x, y;
    if (x1 < 0 || y1 < 0 || x0 > CW || y0 > CH)
        return;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++) {
            double dx = (x + 0.5 - cx) / rad, dy = (y + 0.5 - cy) / rad;
            double d2 = dx * dx + dy * dy;
            double d, inner, rim, a2;
            if (d2 > 1.0)
                continue;
            d = sqrt(d2);
            inner = 1.0 - d;
            a2 = alpha * 1.55 * pow(inner, 0.62);
            rim = exp(-((d - 0.90) * (d - 0.90)) / 0.020);
            px(x, y, argb((int)(138 + 95 * rim + 40 * a2), (int)(190 + 55 * rim), 255),
               a2 * 0.72 + rim * alpha * 0.55);
        }
}

static int text_w(const char *s, int sc)
{
    size_t n = strlen(s);
    if (n == 0)
        return 0;
    return (int)(n * 6 * sc) - sc;
}

static void draw_text(int x, int y, const char *s, uint32_t c, int sc, double a)
{
    for (; *s; s++) {
        const unsigned char *g = fontbits[(unsigned char)*s & 127];
        int r, q;
        for (r = 0; r < 7; r++)
            for (q = 0; q < 5; q++)
                if (g[r * 5 + q] == '#')
                    fill_rect(x + q * sc, y + r * sc, sc, sc, c, a);
        x += 6 * sc;
    }
}

static void draw_text_shadow(int x, int y, const char *s, uint32_t c, int sc, double a)
{
    draw_text(x + 1, y + 1, s, argb(0, 0, 0), sc, a * 0.55);
    draw_text(x, y, s, c, sc, a);
}

/* ------------------------------------------------------------------ */
/* background                                                          */
/* ------------------------------------------------------------------ */
static void build_bg(void)
{
    int x, y;
    for (y = 0; y < CH; y++) {
        double ty = (double)y / (double)CH;
        for (x = 0; x < CW; x++) {
            double tx = (double)x / (double)CW;
            int r = (int)(4 + 8 * ty), g = (int)(7 + 20 * ty), b = (int)(24 + 42 * ty);
            double dx = (tx - 0.5) * 1.7, dy = ty - 1.05;
            double d = sqrt(dx * dx + dy * dy);
            double glow = exp(-(d * d) / 0.10);
            double streak = 0.5 + 0.5 * sin(tx * 34.0 + ty * 3.0);
            r += (int)(22 * glow);
            g += (int)(62 * glow);
            b += (int)(112 * glow + 5 * streak * (1.0 - ty));
            bg[y * CW + x] = argb(r, g, b);
        }
    }
}

/* ------------------------------------------------------------------ */
/* drifting particles                                                  */
/* ------------------------------------------------------------------ */
#define NORB 7
#define NSPEC 44
static uint32_t rng_state = 0x2545f491u;
static double frand(void)
{
    rng_state = rng_state * 1664525u + 1013904223u;
    return (double)((rng_state >> 8) & 0xffffff) / 16777216.0;
}

static struct {
    double x, y, rad, speed, sway, phase, alpha;
} orbs[NORB];
static struct {
    double x, y, rad, speed;
} specks[NSPEC];

static void init_particles(void)
{
    int i;
    rng_state = 0x2545f491u;
    for (i = 0; i < NORB; i++) {
        orbs[i].x = 46 + (CW - 92) * ((double)i + 0.5) / NORB + (frand() - 0.5) * 78;
        orbs[i].y = frand() * CH;
        orbs[i].rad = 30 + frand() * 44;
        orbs[i].speed = 5.0 + frand() * 9.0;
        orbs[i].sway = 8 + frand() * 22;
        orbs[i].phase = frand() * 6.283;
        orbs[i].alpha = 0.20 + frand() * 0.24;
    }
    for (i = 0; i < NSPEC; i++) {
        specks[i].x = frand() * CW;
        specks[i].y = frand() * CH;
        specks[i].rad = 0.8 + frand() * 1.7;
        specks[i].speed = 6.0 + frand() * 16.0;
    }
}

static void draw_particles(double t)
{
    int i;
    for (i = 0; i < NSPEC; i++) {
        double y = specks[i].y - specks[i].speed * t;
        double x = specks[i].x + 4.0 * sin(t * 0.35 + (double)i);
        y = fmod(y, (double)CH);
        if (y < 0)
            y += CH;
        disc(x, y, specks[i].rad, argb(190, 225, 255), 0.35);
    }
    for (i = 0; i < NORB; i++) {
        double y = orbs[i].y - orbs[i].speed * t;
        double x = orbs[i].x + orbs[i].sway * sin(t * 0.28 + orbs[i].phase);
        y = fmod(y, (double)(CH + 240));
        if (y < 0)
            y += CH + 240;
        y -= 120;
        orb(x, y, orbs[i].rad, orbs[i].alpha);
    }
}

/* ------------------------------------------------------------------ */
/* UI state                                                            */
/* ------------------------------------------------------------------ */
enum { S_MAIN = 0, S_BROWSER, S_SYSCONF };

static int screen = S_MAIN;
static int main_sel = 0;
static int br_sel = 0, br_count = 0;
static char br_items[MAX_LIST][96];
static int cfg_sel = 0, cfg_count = 0;

enum { ROW_INFO = 0, ROW_ACTION };
static struct {
    char label[40];
    char value[96];
    int kind;
    int action; /* 1 = restart, 2 = poweroff */
} cfg_rows[12];

static const char *MAIN_ITEMS[2] = { "Browser", "System Configuration" };

static void add_cfg(const char *label, const char *value, int kind, int action)
{
    if (cfg_count >= 12)
        return;
    snprintf(cfg_rows[cfg_count].label, sizeof cfg_rows[cfg_count].label, "%s", label);
    snprintf(cfg_rows[cfg_count].value, sizeof cfg_rows[cfg_count].value, "%s", value ? value : "");
    cfg_rows[cfg_count].kind = kind;
    cfg_rows[cfg_count].action = action;
    cfg_count++;
}

static void load_media(void)
{
    static const char *dirs[] = { "/media", "/mnt", "/run/media" };
    size_t d;
    br_count = 0;
    for (d = 0; d < sizeof dirs / sizeof dirs[0] && br_count < MAX_LIST; d++) {
        DIR *dp = opendir(dirs[d]);
        struct dirent *de;
        if (!dp)
            continue;
        while ((de = readdir(dp)) != NULL && br_count < MAX_LIST) {
            int i, dup = 0;
            if (de->d_name[0] == '.')
                continue;
            for (i = 0; i < br_count; i++)
                if (strcmp(br_items[i], de->d_name) == 0)
                    dup = 1;
            if (dup)
                continue;
            snprintf(br_items[br_count], sizeof br_items[0], "%.95s", de->d_name);
            br_count++;
        }
        closedir(dp);
    }
}

static void load_sysconf(void)
{
    struct utsname u;
    char buf[96];
    FILE *f;
    unsigned long kb = 0;

    cfg_count = 0;
    cfg_sel = 0;
    add_cfg("Version", "1.00  (Orbisys native shell)", ROW_INFO, 0);
    if (uname(&u) == 0) {
        add_cfg("Kernel", u.release, ROW_INFO, 0);
        add_cfg("Machine", u.machine, ROW_INFO, 0);
    }
    f = fopen("/proc/meminfo", "r");
    if (f) {
        if (fscanf(f, "MemTotal: %lu kB", &kb) == 1) {
            snprintf(buf, sizeof buf, "%lu MB", kb / 1024);
            add_cfg("Memory", buf, ROW_INFO, 0);
        }
        fclose(f);
    }
    add_cfg("Linux shell", "Ctrl + Alt + F2", ROW_INFO, 0);
    add_cfg("Restart", "", ROW_ACTION, 1);
    add_cfg("Shut down", "", ROW_ACTION, 2);
}

/* ------------------------------------------------------------------ */
/* screens                                                             */
/* ------------------------------------------------------------------ */
static void draw_clock(void)
{
    char buf[16];
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    if (!tm)
        return;
    snprintf(buf, sizeof buf, "%02d:%02d", tm->tm_hour, tm->tm_min);
    draw_text_shadow(CW - 34 - text_w(buf, 2), 26, buf, argb(226, 238, 255), 2, 0.92);
}

static void draw_footer(const char *hint)
{
    fill_vgrad(0, CH - 34, CW, 34, argb(3, 6, 18), argb(6, 12, 32), 0.55);
    draw_text(28, CH - 24, "ORBISYS", argb(150, 195, 240), 1, 0.85);
    draw_text(28 + text_w("ORBISYS", 1) + 10, CH - 24, "1.00", argb(110, 150, 200), 1, 0.7);
    draw_text(CW - 28 - text_w(hint, 1), CH - 24, hint, argb(170, 205, 245), 1, 0.8);
}

static void draw_icon(int cx, int cy, int which)
{
    ring(cx, cy, 13, 1.6, argb(160, 205, 250), 0.85);
    if (which == 0) { /* Browser: a small disc */
        disc(cx, cy, 6.5, argb(200, 230, 255), 0.9);
        ring(cx, cy, 8.5, 0.9, argb(150, 195, 245), 0.6);
    } else { /* System Configuration: a cog-ish cross */
        fill_rect(cx - 1, cy - 9, 2, 18, argb(200, 230, 255), 0.9);
        fill_rect(cx - 9, cy - 1, 18, 2, argb(200, 230, 255), 0.9);
        disc(cx, cy, 3.0, argb(120, 170, 225), 0.95);
    }
}

static void draw_main(double t)
{
    int i, y = 164;
    (void)t;
    for (i = 0; i < 2; i++) {
        int sel = (i == main_sel);
        int tw = text_w(MAIN_ITEMS[i], 2);
        int bx = 62, bw = tw + 96;
        if (sel) {
            fill_rrect(bx, y - 9, bw, 36, 8, argb(238, 246, 255), argb(176, 214, 250), 0.92);
            fill_rrect(bx, y - 9, bw, 36, 8, argb(255, 255, 255), argb(255, 255, 255), 0.10);
        }
        draw_icon(bx + 26, y + 8, i);
        if (sel) {
            draw_text(bx + 50, y + 1, MAIN_ITEMS[i], argb(10, 34, 74), 2, 1.0);
            draw_text(bx + bw - 16, y + 1, ">", argb(10, 34, 74), 2, 0.75);
        } else {
            draw_text_shadow(bx + 50, y + 1, MAIN_ITEMS[i], argb(206, 226, 250), 2, 0.92);
        }
        y += 52;
    }
    draw_footer("UP / DOWN  SELECT     ENTER  OPEN");
}

static void draw_browser(void)
{
    int i;
    fill_vgrad(0, 0, CW, 64, argb(6, 14, 40), argb(6, 14, 40), 0.5);
    draw_text_shadow(62, 26, "Browser", argb(232, 242, 255), 2, 0.95);
    fill_rect(62, 48, 120, 1, argb(120, 175, 230), 0.75);

    if (br_count == 0) {
        draw_text_shadow(62, 120, "No media inserted.", argb(196, 220, 246), 2, 0.9);
        draw_text(62, 148, "Attach a USB drive and reopen Browser.", argb(140, 180, 225), 1, 0.85);
    } else {
        int y = 96;
        for (i = 0; i < br_count && i < 9; i++) {
            int sel = (i == br_sel);
            if (sel) {
                fill_rrect(56, y - 8, 300, 32, 7, argb(238, 246, 255), argb(176, 214, 250), 0.9);
                draw_text(74, y, br_items[i], argb(10, 34, 74), 2, 1.0);
            } else {
                draw_text_shadow(74, y, br_items[i], argb(200, 222, 248), 2, 0.88);
            }
            y += 34;
        }
    }
    draw_footer("UP / DOWN  SELECT     ESC  BACK");
}

static void draw_sysconf(void)
{
    int i, y = 84;
    fill_vgrad(0, 0, CW, 64, argb(6, 14, 40), argb(6, 14, 40), 0.5);
    draw_text_shadow(62, 26, "System Configuration", argb(232, 242, 255), 2, 0.95);
    fill_rect(62, 48, 250, 1, argb(120, 175, 230), 0.75);

    for (i = 0; i < cfg_count; i++) {
        int sel = (i == cfg_sel);
        if (cfg_rows[i].kind == ROW_ACTION) {
            int w = 220;
            if (sel) {
                fill_rrect(56, y - 8, w, 32, 7, argb(238, 246, 255), argb(176, 214, 250), 0.9);
                draw_text(74, y, cfg_rows[i].label, argb(10, 34, 74), 2, 1.0);
            } else {
                draw_text_shadow(74, y, cfg_rows[i].label, argb(200, 222, 248), 2, 0.88);
            }
            y += 38;
        } else {
            draw_text(62, y + 2, cfg_rows[i].label, argb(136, 178, 224), 1, 0.9);
            draw_text_shadow(200, y, cfg_rows[i].value, argb(210, 230, 252), 2, 0.92);
            y += 34;
        }
    }
    draw_footer("UP / DOWN  SELECT     ENTER  ACTIVATE     ESC  BACK");
}

static void render_frame(double t)
{
    memcpy(cv, bg, sizeof cv);
    draw_particles(t);
    switch (screen) {
    case S_MAIN: draw_clock(); draw_main(t); break;
    case S_BROWSER: draw_clock(); draw_browser(); break;
    case S_SYSCONF: draw_clock(); draw_sysconf(); break;
    }
    /* vignette so the edges sink into the dark */
    {
        int x, y;
        for (y = 0; y < CH; y += 1)
            for (x = 0; x < CW; x += 1) {
                double dx = (double)x / CW - 0.5, dy = (double)y / CH - 0.5;
                double d = sqrt(dx * dx * 1.15 + dy * dy) * 1.34;
                if (d > 0.62)
                    px(x, y, argb(0, 0, 4), (d - 0.62) * 0.95);
            }
    }
}

/* ------------------------------------------------------------------ */
/* framebuffer                                                         */
/* ------------------------------------------------------------------ */
static int fb_fd = -1;
static uint8_t *fb_mem = NULL;
static size_t fb_len = 0;
static struct fb_var_screeninfo fb_var;
static struct fb_fix_screeninfo fb_fix;
static int fb_scale = 1;

static int fb_open(void)
{
    fb_fd = open("/dev/fb0", O_RDWR);
    if (fb_fd < 0) {
        fprintf(stderr, "orbisys: cannot open /dev/fb0: %s\n", strerror(errno));
        return -1;
    }
    if (ioctl(fb_fd, FBIOGET_VSCREENINFO, &fb_var) < 0 || ioctl(fb_fd, FBIOGET_FSCREENINFO, &fb_fix) < 0) {
        fprintf(stderr, "orbisys: fb ioctl failed: %s\n", strerror(errno));
        return -1;
    }
    if (fb_var.bits_per_pixel != 16 && fb_var.bits_per_pixel != 24 && fb_var.bits_per_pixel != 32) {
        fprintf(stderr, "orbisys: unsupported fb depth %u\n", fb_var.bits_per_pixel);
        return -1;
    }
    fb_len = (size_t)fb_fix.line_length * fb_var.yres;
    fb_mem = mmap(NULL, fb_len, PROT_READ | PROT_WRITE, MAP_SHARED, fb_fd, 0);
    if (fb_mem == MAP_FAILED) {
        fprintf(stderr, "orbisys: mmap /dev/fb0 failed: %s\n", strerror(errno));
        fb_mem = NULL;
        return -1;
    }
    {
        int sx = (int)fb_var.xres / CW, sy = (int)fb_var.yres / CH;
        fb_scale = sx < sy ? sx : sy;
        if (fb_scale < 1)
            fb_scale = 1;
    }
    return 0;
}

static void fb_close(void)
{
    if (fb_mem && fb_mem != MAP_FAILED)
        munmap(fb_mem, fb_len);
    fb_mem = NULL;
    if (fb_fd >= 0)
        close(fb_fd);
    fb_fd = -1;
}

static void fb_blit(void)
{
    int offx, offy, bytes, y, x;
    if (!fb_mem)
        return;
    bytes = (int)(fb_var.bits_per_pixel / 8);
    offx = ((int)fb_var.xres - CW * fb_scale) / 2;
    offy = ((int)fb_var.yres - CH * fb_scale) / 2;
    for (y = 0; y < CH * fb_scale; y++) {
        int cy = y / fb_scale;
        uint8_t *row = fb_mem + (size_t)(offy + y) * fb_fix.line_length;
        for (x = 0; x < CW * fb_scale; x++) {
            uint32_t c = cv[cy * CW + x / fb_scale];
            uint32_t p = 0;
            p |= (uint32_t)(((c >> 16) & 255) >> (8 - fb_var.red.length)) << fb_var.red.offset;
            p |= (uint32_t)(((c >> 8) & 255) >> (8 - fb_var.green.length)) << fb_var.green.offset;
            p |= (uint32_t)((c & 255) >> (8 - fb_var.blue.length)) << fb_var.blue.offset;
            memcpy(row + (size_t)(offx + x) * bytes, &p, (size_t)bytes);
        }
    }
}

/* ------------------------------------------------------------------ */
/* terminal / VT handling                                              */
/* ------------------------------------------------------------------ */
static int tty_fd = -1;
static int tty_ok = 0;

static void tty_graphics(int enable)
{
    if (tty_fd < 0)
        return;
    ioctl(tty_fd, KDSETMODE, enable ? KD_GRAPHICS : KD_TEXT);
}

static int vt_active_is_us(void)
{
    struct vt_stat vts;
    if (!tty_ok)
        return 1;
    if (ioctl(tty_fd, VT_GETSTATE, &vts) < 0)
        return 1;
    return vts.v_active == 1;
}

static void vt_goto(int num)
{
    if (tty_ok)
        ioctl(tty_fd, VT_ACTIVATE, num);
}

/* ------------------------------------------------------------------ */
/* input                                                               */
/* ------------------------------------------------------------------ */
#define MAXKBD 8
static int kbdfd[MAXKBD];
static int kbdn = 0;
static int alt_down = 0;

static void kbd_open(void)
{
    int i;
    for (i = 0; i < 16 && kbdn < MAXKBD; i++) {
        char path[64];
        int fd;
        snprintf(path, sizeof path, "/dev/input/event%d", i);
        fd = open(path, O_RDONLY | O_NONBLOCK);
        if (fd < 0)
            continue;
        kbdfd[kbdn++] = fd;
    }
}

static void kbd_close(void)
{
    int i;
    for (i = 0; i < kbdn; i++)
        close(kbdfd[i]);
    kbdn = 0;
}

static void do_action(int action)
{
    if (action == 1) {
        sync();
        reboot(RB_AUTOBOOT);
    } else if (action == 2) {
        sync();
        reboot(RB_POWER_OFF);
    }
}

static void handle_key(int code, int value)
{
    if (code == KEY_LEFTALT || code == KEY_RIGHTALT) {
        alt_down = (value != 0);
        return;
    }
    if (value != 1)
        return; /* ignore release and autorepeat */

    if (code == KEY_F2 && alt_down) {
        vt_goto(2);
        return;
    }

    /* the kernel takes Ctrl+Alt+F1..F8 itself; when we come back, redraw */
    if (screen == S_MAIN) {
        if (code == KEY_UP || code == KEY_KP8)
            main_sel = (main_sel + 1) % 2;
        else if (code == KEY_DOWN || code == KEY_KP2)
            main_sel = (main_sel + 1) % 2;
        else if (code == KEY_ENTER || code == KEY_KPENTER) {
            if (main_sel == 0) {
                load_media();
                br_sel = 0;
                screen = S_BROWSER;
            } else {
                load_sysconf();
                screen = S_SYSCONF;
            }
        }
    } else if (screen == S_BROWSER) {
        if (code == KEY_UP || code == KEY_KP8)
            if (br_count)
                br_sel = (br_sel + br_count - 1) % br_count;
        if (code == KEY_DOWN || code == KEY_KP2)
            if (br_count)
                br_sel = (br_sel + 1) % br_count;
        if (code == KEY_ESC || code == KEY_BACKSPACE)
            screen = S_MAIN;
    } else if (screen == S_SYSCONF) {
        if (code == KEY_UP || code == KEY_KP8)
            cfg_sel = (cfg_sel + cfg_count - 1) % cfg_count;
        if (code == KEY_DOWN || code == KEY_KP2)
            cfg_sel = (cfg_sel + 1) % cfg_count;
        if (code == KEY_ESC || code == KEY_BACKSPACE)
            screen = S_MAIN;
        if (code == KEY_ENTER || code == KEY_KPENTER)
            if (cfg_rows[cfg_sel].kind == ROW_ACTION)
                do_action(cfg_rows[cfg_sel].action);
    }
}

/* Always drain the queue, but only act on keys while our VT is on screen:
 * otherwise typing in the tty2 shell would also drive the menu. */
static void kbd_poll(int apply)
{
    int i;
    for (i = 0; i < kbdn; i++) {
        struct input_event ev;
        while (read(kbdfd[i], &ev, sizeof ev) == (ssize_t)sizeof ev) {
            if (!apply)
                continue;
            if (ev.type == EV_KEY)
                handle_key(ev.code, ev.value);
        }
    }
}

/* ------------------------------------------------------------------ */
/* signals                                                             */
/* ------------------------------------------------------------------ */
static volatile sig_atomic_t quit = 0;
static void on_signal(int sig)
{
    (void)sig;
    quit = 1;
}

/* ------------------------------------------------------------------ */
/* debug: selftest and offline render                                  */
/* ------------------------------------------------------------------ */
static int selftest(void)
{
    int i, bad = font_init(), have = 0;
    for (i = 0; i < 128; i++) {
        if (!GLYPHS[i])
            continue;
        if (i < 32) {
            fprintf(stderr, "selftest: glyph 0x%02x is below the printable range\n", i);
            bad++;
        }
        have++;
    }
    if (bad)
        fprintf(stderr, "selftest: %d malformed glyph(s)\n", bad);
    else
        printf("selftest: %d glyphs ok\n", have);
    return bad ? 1 : 0;
}

static int write_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    int x, y;
    if (!f) {
        fprintf(stderr, "render: cannot write %s: %s\n", path, strerror(errno));
        return 1;
    }
    fprintf(f, "P6\n%d %d\n255\n", CW, CH);
    for (y = 0; y < CH; y++)
        for (x = 0; x < CW; x++) {
            uint32_t c = cv[y * CW + x];
            unsigned char rgb[3];
            rgb[0] = (unsigned char)((c >> 16) & 255);
            rgb[1] = (unsigned char)((c >> 8) & 255);
            rgb[2] = (unsigned char)(c & 255);
            fwrite(rgb, 1, 3, f);
        }
    fclose(f);
    printf("render: wrote %s (%dx%d)\n", path, CW, CH);
    return 0;
}

static void render_screen_named(const char *name)
{
    if (strcmp(name, "browser") == 0) {
        load_media();
        screen = S_BROWSER;
    } else if (strcmp(name, "sysconf") == 0) {
        load_sysconf();
        screen = S_SYSCONF;
    } else {
        screen = S_MAIN;
    }
}

/* ------------------------------------------------------------------ */
/* main                                                                */
/* ------------------------------------------------------------------ */
int main(int argc, char **argv)
{
    int i;
    double t0, t = 0.0;

    if (argc > 1 && strcmp(argv[1], "--selftest") == 0)
        return selftest();

    if (font_init() != 0) {
        fprintf(stderr, "orbisys: built-in font is malformed; run --selftest\n");
        return 1;
    }
    init_particles();
    build_bg();

    if (argc > 2 && strcmp(argv[1], "--render") == 0) {
        render_screen_named(argc > 3 ? argv[3] : "main");
        render_frame(2.0);
        return write_ppm(argv[2]);
    }

    if (fb_open() != 0) {
        fb_close();
        fprintf(stderr, "orbisys: no usable framebuffer; try Alt+F2 for a shell\n");
        return 1;
    }

    tty_fd = open("/dev/tty1", O_RDWR);
    tty_ok = (tty_fd >= 0);
    if (tty_ok)
        tty_graphics(1);

    kbd_open();
    if (kbdn == 0)
        fprintf(stderr, "orbisys: no /dev/input/event* keyboards; menu is read-only\n");

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    signal(SIGHUP, on_signal);

    t0 = (double)clock() / (double)CLOCKS_PER_SEC;
    (void)t0;
    {
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        t = (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
    }

    while (!quit) {
        struct timespec ts;
        double now, tcur;
        struct pollfd pfds[MAXKBD];
        int n = 0;
        for (i = 0; i < kbdn; i++) {
            pfds[n].fd = kbdfd[i];
            pfds[n].events = POLLIN;
            pfds[n].revents = 0;
            n++;
        }
        poll(pfds, (nfds_t)n, 33);
        kbd_poll(vt_active_is_us());
        clock_gettime(CLOCK_MONOTONIC, &ts);
        now = (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
        tcur = now - t;
        if (!vt_active_is_us())
            continue;
        render_frame(tcur);
        fb_blit();
    }

    tty_graphics(0);
    if (tty_fd >= 0)
        close(tty_fd);
    kbd_close();
    fb_close();
    return 0;
}
