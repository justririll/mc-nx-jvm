// Switch-native SDL2 Launcher UI for mc-nx-jvm:
// Fetches Mojang version_manifest_v2.json, lets the user pick any Minecraft version
// (Releases / Snapshots / Old / Installed), downloads client + Java libs + assets
// to sdmc:/mc/, configures username / RAM / Gyroscope aim assist, and launches in-process.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <sys/stat.h>
#include <unistd.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <curl/curl.h>
#include <jansson.h>
#include <mbedtls/md5.h>
#include "lx.h"
#include "font_bin.h"
#include "legacy152_bin.h"
#include "preload_bin.h"
#include "lx_modules.h"
#include "lx_resolve.h"
#include "lx_sha1.h"

extern int lx_padkbm_enabled;
extern int lx_gyro_enabled;
extern float lx_gyro_sens;
extern int lx_glthread_enabled;
extern int lx_gyro_invert_y;
extern int lx_padkbm_mode;
extern int lx_padpos_enabled;
extern int lx_audio_enabled;

#define MANIFEST_URL "https://piston-meta.mojang.com/mc/game/version_manifest_v2.json"
#define MANIFEST_CACHE LX_ROOT "/versions/version_manifest_v2.json"
#define CONFIG_PATH LX_ROOT "/launcher.json"
#define OPTIONS_PATH LX_ROOT "/options.txt"
#define OPTIONS_STAGE OPTIONS_PATH ".nx-profile.tmp"
#define OPTIONS_BACKUP OPTIONS_PATH ".nx-profile.bak"
#define LEGACY_DIRECTORY "/legacy/1.5.2"
#define LEGACY_BRIDGE LEGACY_DIRECTORY "/mc-nx-152.jar"
#define LEGACY_BRIDGE_GENERAL "/legacy/mc-nx-legacy.jar"
#define LEGACY_UTIL "/libraries/org/lwjgl/lwjgl/lwjgl_util/2.9.0/lwjgl_util-2.9.0.jar"

static const int game_heights[] = {0, 720, 540, 360};
static const int ram_steps[] = { 768, 896, 1024, 1280, 1408, 1536 };
static const float sens_steps[] = { 0.5f, 1.0f, 1.5f, 2.0f, 2.5f, 3.0f, 4.0f };
static const char *const filter_names[] = { "Releases", "Snapshots", "All Versions", "Installed Only", "Classic 1.5.2" };
enum { FILTER_COUNT = sizeof filter_names / sizeof filter_names[0] };

typedef struct {
    char id[64];
    char type[24];
    char url[256];
    char sha1[48];
    int installed;
} McVer;

typedef struct {
    char username[32];
    char selected_ver[64];
    int ram_mb;
    int gyro_enabled;
    float gyro_sens;
    int filter;
    int video_mode;
    int mesa_glthread;
    int gyro_invert_y;
    int padkbm_mode;
    int padpos;
    int perf_log;
    int audio_enabled;
    int gc_mode;
    int vsync_mode;
    int dxt_mode;
    int gl_driver;
} LauncherCfg;

static McVer *all_vers = NULL;
static int n_all_vers = 0, cap_all_vers = 0;
static int *vis_idx = NULL;
static int n_vis = 0;
static LauncherCfg cfg;

static SDL_Window *sdl_win;
static SDL_Renderer *sdl_ren;
static TTF_Font *f_big, *f_med, *f_sm;
static PadState pad;

static void mkdirs_parent(const char *path) {
    char tmp[2048];
    snprintf(tmp, sizeof tmp, "%.2000s", path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = 0;
            mkdir(tmp, 0777);
            *p = '/';
        }
    }
}

static int file_exists_nonempty(const char *path, long long expected_size) {
    struct stat st;
    if (stat(path, &st) != 0) return 0;
    if (expected_size > 0 && st.st_size != expected_size) return 0;
    return st.st_size > 0;
}

static int file_matches_sha1(const char *path, long long expected_size, const char *expected_sha1) {
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0) return 0;
    if (expected_size > 0 && (long long)st.st_size != expected_size) return 0;
    if (expected_sha1 && strlen(expected_sha1) == 40 && strspn(expected_sha1, "0123456789abcdefABCDEF") == 40) {
        char got[41];
        if (lx_sha1_file(path, expected_size > 0 ? expected_size : -1, got) != 0) return 0;
        if (strcasecmp(got, expected_sha1) != 0) return 0;
    }
    return 1;
}

static void save_cfg(void) {
    mkdirs_parent(CONFIG_PATH);
    json_t *j = json_object();
    json_object_set_new(j, "username", json_string(cfg.username));
    json_object_set_new(j, "selected_ver", json_string(cfg.selected_ver));
    json_object_set_new(j, "ram_mb", json_integer(cfg.ram_mb));
    json_object_set_new(j, "gyro_enabled", json_integer(cfg.gyro_enabled));
    json_object_set_new(j, "gyro_sens", json_real((double)cfg.gyro_sens));
    json_object_set_new(j, "filter", json_integer(cfg.filter));
    json_object_set_new(j, "game_height", json_integer(game_heights[cfg.video_mode]));
    json_object_set_new(j, "mesa_glthread", json_integer(cfg.mesa_glthread));
    json_object_set_new(j, "gyro_invert_y", json_integer(cfg.gyro_invert_y));
    json_object_set_new(j, "padkbm_mode", json_integer(cfg.padkbm_mode));
    json_object_set_new(j, "padpos", json_integer(cfg.padpos));
    json_object_set_new(j, "perf_log", json_integer(cfg.perf_log));
    json_object_set_new(j, "audio_enabled", json_integer(cfg.audio_enabled));
    json_object_set_new(j, "gc_mode", json_integer(cfg.gc_mode));
    json_object_set_new(j, "vsync_mode", json_integer(cfg.vsync_mode));
    json_object_set_new(j, "dxt_mode", json_integer(cfg.dxt_mode));
    json_object_set_new(j, "gl_driver", json_integer(cfg.gl_driver));
    json_dump_file(j, CONFIG_PATH, JSON_INDENT(2));
    json_decref(j);
}

void lx_load_launcher_config(void) {
    snprintf(cfg.username, sizeof cfg.username, "SwitchPlayer");
    snprintf(cfg.selected_ver, sizeof cfg.selected_ver, "26.1.2");
    cfg.ram_mb = 896;
    cfg.gyro_enabled = 1;
    cfg.gyro_sens = 2.0f;
    cfg.filter = 0;
    cfg.video_mode = 1;   // 720p default; 0 selects Auto
    cfg.mesa_glthread = 0;
    cfg.gyro_invert_y = 0;
    cfg.padkbm_mode = 0;
    cfg.padpos = 0;
    cfg.perf_log = 0;
    cfg.audio_enabled = 1;
    cfg.gc_mode = 0;
    cfg.vsync_mode = 0;
    cfg.dxt_mode = 0;
    cfg.gl_driver = 0;
    json_error_t err;
    json_t *j = json_load_file(CONFIG_PATH, 0, &err);
    if (j) {
        const char *u = json_string_value(json_object_get(j, "username"));
        const char *v = json_string_value(json_object_get(j, "selected_ver"));
        if (u && *u) snprintf(cfg.username, sizeof cfg.username, "%s", u);
        if (v && *v) snprintf(cfg.selected_ver, sizeof cfg.selected_ver, "%s", v);
        json_t *jr = json_object_get(j, "ram_mb");
        if (json_is_integer(jr)) cfg.ram_mb = (int)json_integer_value(jr);
        if (cfg.ram_mb > 1536) cfg.ram_mb = 896;
        json_t *jg = json_object_get(j, "gyro_enabled");
        if (json_is_integer(jg)) cfg.gyro_enabled = (int)json_integer_value(jg);
        json_t *js = json_object_get(j, "gyro_sens");
        if (json_is_number(js)) cfg.gyro_sens = (float)json_number_value(js);
        json_t *jf = json_object_get(j, "filter");
        if (json_is_integer(jf)) {
            json_int_t filter = json_integer_value(jf);
            if (filter >= 0 && filter < FILTER_COUNT) cfg.filter = (int)filter;
        }
        json_t *jh = json_object_get(j, "game_height");
        if (json_is_integer(jh)) {
            json_int_t height = json_integer_value(jh);
            for (size_t i = 0; i < sizeof game_heights / sizeof game_heights[0]; i++)
                if (height == game_heights[i]) cfg.video_mode = i;
        }
        json_t *jm = json_object_get(j, "mesa_glthread");
        if (json_is_integer(jm)) cfg.mesa_glthread = json_integer_value(jm) != 0;
        json_t *ji = json_object_get(j, "gyro_invert_y");
        if (json_is_integer(ji)) cfg.gyro_invert_y = json_integer_value(ji) != 0;
        json_t *jb = json_object_get(j, "padkbm_mode");
        if (json_is_integer(jb)) {
            int mode = (int)json_integer_value(jb);
            if (mode >= 0 && mode <= 2) cfg.padkbm_mode = mode;
        }
        json_t *jp = json_object_get(j, "padpos");
        if (json_is_integer(jp)) cfg.padpos = json_integer_value(jp) != 0;
        json_t *jl = json_object_get(j, "perf_log");
        if (json_is_integer(jl)) cfg.perf_log = json_integer_value(jl) != 0;
        json_t *ja = json_object_get(j, "audio_enabled");
        if (json_is_integer(ja)) cfg.audio_enabled = json_integer_value(ja) != 0;
        json_t *jgc = json_object_get(j, "gc_mode");
        if (json_is_integer(jgc)) {
            int mode = (int)json_integer_value(jgc);
            if (mode >= 0 && mode <= 2) cfg.gc_mode = mode;
        }
        json_t *jvs = json_object_get(j, "vsync_mode");
        if (json_is_integer(jvs)) {
            int mode = (int)json_integer_value(jvs);
            if (mode >= 0 && mode <= 3) cfg.vsync_mode = mode;
        }
        json_t *jdx = json_object_get(j, "dxt_mode");
        if (json_is_integer(jdx)) {
            int mode = (int)json_integer_value(jdx);
            if (mode >= 0 && mode <= 2) cfg.dxt_mode = mode;
        }
        json_t *jgd = json_object_get(j, "gl_driver");
        if (json_is_integer(jgd)) {
            int mode = (int)json_integer_value(jgd);
            if (mode >= 0 && mode <= 1) cfg.gl_driver = mode;
        }
        json_decref(j);
    }
    lx_gyro_enabled = cfg.gyro_enabled;
    lx_gyro_sens = cfg.gyro_sens;
    lx_game_height = game_heights[cfg.video_mode];
    lx_glthread_enabled = cfg.mesa_glthread;
    lx_gyro_invert_y = cfg.gyro_invert_y;
    lx_padkbm_mode = cfg.padkbm_mode;
    lx_padpos_enabled = cfg.padpos;
    lx_audio_enabled = cfg.audio_enabled;
    lx_vsync_mode = cfg.vsync_mode;
    lx_dxt_mode = cfg.dxt_mode;
    lx_gl_driver = cfg.gl_driver;
    lx_perf_enabled = cfg.perf_log || access(LX_ROOT "/perf", F_OK) == 0;
}

static int recover_options(void) {
    struct stat st;
    if (stat(OPTIONS_BACKUP, &st) != 0) return errno == ENOENT ? 0 : -1;
    if (stat(OPTIONS_PATH, &st) == 0) return unlink(OPTIONS_BACKUP);
    if (errno != ENOENT) return -1;
    return rename(OPTIONS_BACKUP, OPTIONS_PATH);
}

void lx_recover_options(void) {
    if (recover_options() != 0) lx_logf("launcher: could not recover %s\n", OPTIONS_PATH);
}

static int apply_cpu_profile(void) {
    static const struct { const char *key; int minimum, limit; } settings[] = {
        {"renderDistance:", 2, 8},
        {"simulationDistance:", 5, 5},
    };
    if (recover_options() != 0) return -1;
    FILE *src = fopen(OPTIONS_PATH, "rb");
    if (!src && errno != ENOENT) return -1;
    int had_options = src != NULL;
    FILE *dst = fopen(OPTIONS_STAGE, "wb");
    if (!dst) {
        if (src) fclose(src);
        return -1;
    }

    char *line = NULL;
    size_t capacity = 0;
    ssize_t length;
    unsigned seen = 0;
    int needs_newline = 0, failed = 0;
    // devkitA64's newlib exports getline as __getline.
    while (src && (length = __getline(&line, &capacity, src)) >= 0) {
        int replacement = -1;
        for (size_t i = 0; i < sizeof settings / sizeof settings[0]; i++) {
            size_t key_len = strlen(settings[i].key);
            if (strncmp(line, settings[i].key, key_len) != 0) continue;
            const char *value = line + key_len;
            char *end;
            long distance = strtol(value, &end, 10);
            seen |= 1u << i;
            if (end == value || end[strspn(end, " \t\r\n")] ||
                distance < settings[i].minimum || distance > settings[i].limit) replacement = i;
            break;
        }
        if (replacement >= 0) {
            failed = fprintf(dst, "%s%d\n", settings[replacement].key, settings[replacement].limit) < 0;
            needs_newline = 0;
        } else {
            failed = fwrite(line, 1, length, dst) != (size_t)length;
            needs_newline = line[length - 1] != '\n';
        }
        if (failed) break;
    }
    if (src) {
        failed |= !feof(src) || ferror(src);
        fclose(src);
    }
    free(line);
    for (size_t i = 0; !failed && i < sizeof settings / sizeof settings[0]; i++) {
        if (seen & (1u << i)) continue;
        failed = fprintf(dst, "%s%s%d\n", needs_newline ? "\n" : "", settings[i].key, settings[i].limit) < 0;
        needs_newline = 0;
    }
    failed |= fclose(dst) != 0;

    // Horizon's rename requires a free destination. Keep the original until the replacement is installed.
    if (!failed && (!had_options || rename(OPTIONS_PATH, OPTIONS_BACKUP) == 0)) {
        if (rename(OPTIONS_STAGE, OPTIONS_PATH) == 0) {
            if (had_options) unlink(OPTIONS_BACKUP);
            return 0;
        }
        lx_recover_options();
    }
    unlink(OPTIONS_STAGE);
    return -1;
}

// --- Palette: Midnight Slate + Minecraft Emerald ---
#define RGB_BG            11, 15, 23
#define RGB_CHROME        17, 24, 39
#define RGB_LINE          31, 41, 55
#define RGB_CARD          20, 28, 43
#define RGB_BORDER        36, 48, 71
#define RGB_TILE          28, 39, 59
#define RGB_TILE_PRESSED  38, 53, 80
#define RGB_CTA           22, 163, 74
#define RGB_CTA_PRESSED   21, 128, 61
#define RGB_CTA_BORDER    74, 222, 128
#define RGB_SEL_FILL      25, 50, 40
#define RGB_SEL_ACCENT    52, 211, 153
#define RGB_SEL_BORDER    46, 111, 82
#define RGB_EMERALD_BG    20, 83, 45
#define RGB_EMERALD_FG    74, 222, 128
#define RGB_SKY_BG        12, 74, 110
#define RGB_SKY_FG        56, 189, 248
#define RGB_AMBER_BG      69, 26, 3
#define RGB_AMBER_FG      251, 191, 36
#define RGB_RED_BG        69, 10, 10
#define RGB_RED_FG        248, 113, 113
#define RGB_NEUTRAL_BG    30, 41, 59
#define RGB_NEUTRAL_FG    148, 163, 184

static const SDL_Color UI_WHITE = { 242, 246, 252, 255 };
static const SDL_Color UI_TEXT = { 226, 232, 240, 255 };
static const SDL_Color UI_MUTED = { 148, 163, 184, 255 };
static const SDL_Color UI_EMERALD = { 74, 222, 128, 255 };
static const SDL_Color UI_BRIGHT_EMERALD = { 52, 211, 153, 255 };
static const SDL_Color UI_SKY = { 56, 189, 248, 255 };
static const SDL_Color UI_AMBER = { 251, 191, 36, 255 };
static const SDL_Color UI_RED = { 248, 113, 113, 255 };

// --- Rendering helpers ---
static int text_width(TTF_Font *f, const char *txt) {
    if (!f || !txt || !*txt) return 0;
    int w = 0, h = 0;
    if (TTF_SizeUTF8(f, txt, &w, &h) != 0) return 0;
    return w;
}

static void draw_text(TTF_Font *f, const char *txt, int x, int y, SDL_Color col) {
    if (!f || !txt || !*txt) return;
    SDL_Surface *s = TTF_RenderUTF8_Blended(f, txt, col);
    if (!s) return;
    SDL_Texture *t = SDL_CreateTextureFromSurface(sdl_ren, s);
    SDL_Rect dst = { x, y, s->w, s->h };
    SDL_RenderCopy(sdl_ren, t, NULL, &dst);
    SDL_DestroyTexture(t);
    SDL_FreeSurface(s);
}

static void draw_text_clipped(TTF_Font *f, const char *txt, int x, int y, int max_w, SDL_Color col) {
    if (!f || !txt || !*txt || max_w <= 0) return;
    SDL_Surface *s = TTF_RenderUTF8_Blended(f, txt, col);
    if (!s) return;
    SDL_Texture *t = SDL_CreateTextureFromSurface(sdl_ren, s);
    SDL_Rect clip = { x, y, max_w, s->h };
    SDL_Rect dst = { x, y, s->w, s->h };
    SDL_RenderSetClipRect(sdl_ren, &clip);
    SDL_RenderCopy(sdl_ren, t, NULL, &dst);
    SDL_RenderSetClipRect(sdl_ren, NULL);
    SDL_DestroyTexture(t);
    SDL_FreeSurface(s);
}

static void draw_text_centered(TTF_Font *f, const char *txt, int x, int y, int w, int h, SDL_Color col) {
    if (!f || !txt || !*txt) return;
    int tw = 0, th = 0;
    if (TTF_SizeUTF8(f, txt, &tw, &th) != 0) return;
    draw_text(f, txt, x + (w - tw) / 2, y + (h - th) / 2, col);
}

static void draw_rect(int x, int y, int w, int h, Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
    if (w <= 0 || h <= 0) return;
    SDL_SetRenderDrawColor(sdl_ren, r, g, b, a);
    SDL_Rect rc = { x, y, w, h };
    SDL_RenderFillRect(sdl_ren, &rc);
}

static void draw_outline(int x, int y, int w, int h, Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
    SDL_SetRenderDrawColor(sdl_ren, r, g, b, a);
    SDL_Rect rc = { x, y, w, h };
    SDL_RenderDrawRect(sdl_ren, &rc);
}

static void draw_rrect(int x, int y, int w, int h, int rad, Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
    if (w <= 0 || h <= 0) return;
    if (rad < 0) rad = 0;
    if (rad > w / 2) rad = w / 2;
    if (rad > h / 2) rad = h / 2;
    if (rad == 0) { draw_rect(x, y, w, h, r, g, b, a); return; }
    SDL_SetRenderDrawColor(sdl_ren, r, g, b, a);
    for (int i = 0; i < rad; i++) {
        int dy = rad - 1 - i;
        int inset = rad - (int)floor(sqrt((double)(rad * rad - dy * dy)));
        int rw = w - 2 * inset;
        if (rw <= 0) continue;
        SDL_Rect top = { x + inset, y + i, rw, 1 };
        SDL_Rect bot = { x + inset, y + h - 1 - i, rw, 1 };
        SDL_RenderFillRect(sdl_ren, &top);
        if (bot.y != top.y) SDL_RenderFillRect(sdl_ren, &bot);
    }
    if (h > 2 * rad) {
        SDL_Rect mid = { x, y + rad, w, h - 2 * rad };
        SDL_RenderFillRect(sdl_ren, &mid);
    }
}

static void draw_rrect_outline(int x, int y, int w, int h, int rad, Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
    if (w <= 0 || h <= 0) return;
    if (rad < 0) rad = 0;
    if (rad > w / 2) rad = w / 2;
    if (rad > h / 2) rad = h / 2;
    SDL_SetRenderDrawColor(sdl_ren, r, g, b, a);
    if (rad == 0) {
        SDL_Rect rc = { x, y, w, h };
        SDL_RenderDrawRect(sdl_ren, &rc);
        return;
    }
    if (w - 2 * rad > 0) {
        SDL_RenderDrawLine(sdl_ren, x + rad, y, x + w - 1 - rad, y);
        SDL_RenderDrawLine(sdl_ren, x + rad, y + h - 1, x + w - 1 - rad, y + h - 1);
    }
    if (h - 2 * rad > 0) {
        SDL_RenderDrawLine(sdl_ren, x, y + rad, x, y + h - 1 - rad);
        SDL_RenderDrawLine(sdl_ren, x + w - 1, y + rad, x + w - 1, y + h - 1 - rad);
    }
    for (int c = 0; c < 4; c++) {
        int px = (c & 1) ? x + w - 1 - rad : x + rad;
        int py = (c & 2) ? y + h - 1 : y;
        int ex = (c & 1) ? x + w - 1 : x;
        int ey = (c & 2) ? y + h - 1 - rad : y + rad;
        for (int i = 0; i < rad; i++) {
            int dy = rad - 1 - i;
            int inset = rad - (int)floor(sqrt((double)(rad * rad - dy * dy)));
            int nx = (c & 1) ? x + w - 1 - inset : x + inset;
            int ny = (c & 2) ? y + h - 1 - i : y + i;
            SDL_RenderDrawLine(sdl_ren, px, py, nx, ny);
            px = nx; py = ny;
        }
        SDL_RenderDrawLine(sdl_ren, px, py, ex, ey);
    }
}

static int draw_pill(TTF_Font *f, const char *txt, int x, int y, int h, Uint8 br, Uint8 bg, Uint8 bb, SDL_Color fg) {
    int tw = text_width(f, txt);
    int w = tw + 18;
    draw_rrect(x, y, w, h, h / 2, br, bg, bb, 255);
    draw_text_centered(f, txt, x, y, w, h, fg);
    return w;
}

static void draw_btn(int x, int y, int w, int h, const char *label, int style, int pressed) {
    Uint8 r, g, b, br, bg, bb;
    switch (style) {
    case 1: r = pressed ? 21 : 22; g = pressed ? 128 : 163; b = pressed ? 61 : 74;
            br = 74; bg = 222; bb = 128; break;
    case 2: r = pressed ? 7 : 14; g = pressed ? 89 : 116; b = pressed ? 133 : 144;
            br = 56; bg = 189; bb = 248; break;
    case 3: r = pressed ? 127 : 153; g = pressed ? 29 : 27; b = pressed ? 29 : 27;
            br = 248; bg = 113; bb = 113; break;
    case 4: r = pressed ? 28 : 20; g = pressed ? 39 : 28; b = pressed ? 59 : 43;
            br = 36; bg = 48; bb = 71; break;
    default: r = pressed ? 38 : 28; g = pressed ? 53 : 39; b = pressed ? 80 : 59;
             br = 36; bg = 48; bb = 71; break;
    }
    int rad = h >= 40 ? 12 : 8;
    draw_rrect(x, y, w, h, rad, r, g, b, 255);
    draw_rrect_outline(x, y, w, h, rad, br, bg, bb, 255);
    int inset = rad > 2 ? rad : 2;
    if (w > inset * 2 + 2)
        draw_rect(x + inset, y + 1, w - inset * 2, 1, 255, 255, 255, pressed ? 16 : 34);
    TTF_Font *f = h >= 48 ? f_med : f_sm;
    draw_text_centered(f, label, x, y, w, h, UI_WHITE);
}

static void draw_scrollbar(int x, int y, int h, int scroll, int visible, int total) {
    if (total <= visible || h <= 0) return;
    draw_rrect(x, y, 6, h, 3, RGB_LINE, 255);
    int thumb_h = (int)((long long)h * visible / total);
    if (thumb_h < 24) thumb_h = 24;
    if (thumb_h > h) thumb_h = h;
    int max_sc = total - visible;
    int ty = y;
    if (max_sc > 0) {
        if (scroll < 0) scroll = 0;
        if (scroll > max_sc) scroll = max_sc;
        ty = y + (int)((long long)(h - thumb_h) * scroll / max_sc);
    }
    draw_rrect(x, ty, 6, thumb_h, 3, RGB_CTA_BORDER, 255);
}

static void draw_mc_icon(int x, int y, int sz) {
    int cell = sz / 9;
    if (cell < 1) cell = 1;
    int px = x + (sz - cell * 9) / 2;
    int py = y + (sz - cell * 9) / 2;
    for (int r = 0; r < 9; r++) {
        for (int c = 0; c < 9; c++) {
            Uint8 cr, cg, cb;
            if (r == 0 || c == 0 || r == 8 || c == 8) {
                cr = 17; cg = 24; cb = 39;
            } else if (r <= 2) {
                if ((r == 1 && (c == 2 || c == 5 || c == 7)) || (r == 2 && (c == 4 || c == 6))) {
                    cr = 74; cg = 222; cb = 128;
                } else if (r == 2 && (c == 2 || c == 5)) {
                    cr = 21; cg = 128; cb = 61;
                } else {
                    cr = 34; cg = 197; cb = 94;
                }
            } else if (r == 3) {
                if (c == 2 || c == 5 || c == 7) { cr = 22; cg = 163; cb = 74; }
                else { cr = 125; cg = 79; cb = 50; }
            } else if (r <= 7) {
                int hsh = (r * 7 + c * 11) % 9;
                if (hsh == 0 || hsh == 4) { cr = 94; cg = 58; cb = 36; }
                else if (hsh == 2 || hsh == 7) { cr = 156; cg = 102; cb = 64; }
                else { cr = 125; cg = 79; cb = 50; }
            } else {
                cr = 62; cg = 39; cb = 35;
            }
            draw_rect(px + c * cell, py + r * cell, cell, cell, cr, cg, cb, 255);
        }
    }
    draw_rrect_outline(x - 1, y - 1, sz + 2, sz + 2, 6, RGB_BORDER, 255);
}

static void draw_battery_widget(int x, int y, u32 pct, PsmChargerType chg) {
    if (pct > 100) pct = 100;
    int charging = chg != PsmChargerType_Unconnected;
    Uint8 cr, cg, cb;
    if (charging) { cr = 74; cg = 222; cb = 128; }
    else if (pct <= 20) { cr = 248; cg = 113; cb = 113; }
    else { cr = 226; cg = 232; cb = 240; }
    draw_rrect(x, y, 40, 20, 5, RGB_CARD, 255);
    draw_rrect_outline(x, y, 40, 20, 5, 100, 116, 139, 255);
    draw_rrect(x + 41, y + 6, 3, 8, 1, 100, 116, 139, 255);
    int fill_w = (int)(34 * pct / 100);
    if (fill_w < 1 && pct > 0) fill_w = 1;
    if (fill_w > 0) draw_rrect(x + 3, y + 3, fill_w, 14, 3, cr, cg, cb, 255);
    char buf[32];
    if (charging) snprintf(buf, sizeof buf, "%u%% CHG", (unsigned)pct);
    else snprintf(buf, sizeof buf, "%u%%", (unsigned)pct);
    SDL_Color tc = { cr, cg, cb, 255 };
    draw_text(f_sm, buf, x + 52, y + 1, tc);
}

// --- Touch engine (tap vs drag-scroll + press feedback) ---
typedef struct {
    int active;
    SDL_FingerID fid;
    int down_x, down_y;
    int x, y;
    int dragging;
    int drag_dy;
    int tapped;
    int tap_x, tap_y;
    int changed;
} TouchState;

static void poll_touch(TouchState *ts) {
    ts->drag_dy = 0;
    ts->tapped = 0;
    ts->changed = 0;
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_FINGERDOWN) {
            if (!ts->active) {
                int nx = (int)(ev.tfinger.x * 1280.0f);
                int ny = (int)(ev.tfinger.y * 720.0f);
                ts->active = 1;
                ts->fid = ev.tfinger.fingerId;
                ts->down_x = ts->x = nx;
                ts->down_y = ts->y = ny;
                ts->dragging = 0;
                ts->drag_dy = 0;
                ts->changed = 1;
            }
        } else if (ev.type == SDL_FINGERMOTION) {
            if (ts->active && ev.tfinger.fingerId == ts->fid) {
                int nx = (int)(ev.tfinger.x * 1280.0f);
                int ny = (int)(ev.tfinger.y * 720.0f);
                ts->drag_dy += ny - ts->y;
                ts->x = nx;
                ts->y = ny;
                if (abs(nx - ts->down_x) + abs(ny - ts->down_y) > 16) ts->dragging = 1;
                ts->changed = 1;
            }
        } else if (ev.type == SDL_FINGERUP) {
            if (ts->active && ev.tfinger.fingerId == ts->fid) {
                int nx = (int)(ev.tfinger.x * 1280.0f);
                int ny = (int)(ev.tfinger.y * 720.0f);
                ts->x = nx;
                ts->y = ny;
                if (!ts->dragging) {
                    ts->tapped = 1;
                    ts->tap_x = nx;
                    ts->tap_y = ny;
                }
                ts->active = 0;
                ts->dragging = 0;
                ts->changed = 1;
            }
        }
    }
}

static int pt_in(int px, int py, int x, int y, int w, int h) {
    return px >= x && px < x + w && py >= y && py < y + h;
}

static int touch_pressed(const TouchState *ts, int x, int y, int w, int h) {
    return ts->active && !ts->dragging && pt_in(ts->x, ts->y, x, y, w, h);
}

static int touch_tapped(const TouchState *ts, int x, int y, int w, int h) {
    return ts->tapped && pt_in(ts->tap_x, ts->tap_y, x, y, w, h);
}

static int progress_cancel_touched(void) {
    SDL_Event ev;
    int hit = 0;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_FINGERDOWN) {
            int nx = (int)(ev.tfinger.x * 1280.0f);
            int ny = (int)(ev.tfinger.y * 720.0f);
            if (pt_in(nx, ny, 520, 444, 240, 40)) hit = 1;
        }
    }
    return hit;
}

static void render_progress_screen(const char *title, const char *detail, int cur, int total, curl_off_t dlnow, curl_off_t dltotal) {
    SDL_SetRenderDrawColor(sdl_ren, RGB_BG, 255);
    SDL_RenderClear(sdl_ren);
    draw_rrect(140, 200, 1000, 300, 18, RGB_CARD, 255);
    draw_rrect_outline(140, 200, 1000, 300, 18, RGB_BORDER, 255);
    draw_text_clipped(f_big, title, 180, 228, 920, UI_EMERALD);
    draw_text_clipped(f_med, detail, 180, 286, 920, UI_WHITE);
    double bytes_pct = dltotal > 0 ? (double)dlnow / (double)dltotal : 0.0;
    if (bytes_pct < 0) bytes_pct = 0;
    if (bytes_pct > 1) bytes_pct = 1;
    double frac = total > 0 ? ((double)(cur > 0 ? cur - 1 : 0) + bytes_pct) / (double)total : bytes_pct;
    if (frac < 0) frac = 0;
    if (frac > 1) frac = 1;
    draw_rrect(180, 342, 920, 30, 15, RGB_TILE, 255);
    int fill_w = (int)(920 * frac);
    if (fill_w > 0) draw_rrect(180, 342, fill_w, 30, 15, RGB_CTA_BORDER, 255);
    char sub[128];
    if (total > 0) {
        snprintf(sub, sizeof sub, "%d / %d (%d%%)", cur, total, (int)(frac * 100.0));
    } else if (dltotal > 0) {
        snprintf(sub, sizeof sub, "%.1f / %.1f MB (%d%%)",
                 (double)dlnow / (1024.0 * 1024.0), (double)dltotal / (1024.0 * 1024.0), (int)(frac * 100.0));
    } else if (dlnow > 0) {
        snprintf(sub, sizeof sub, "%.1f MB ...", (double)dlnow / (1024.0 * 1024.0));
    } else {
        snprintf(sub, sizeof sub, "Connecting...");
    }
    draw_text(f_sm, sub, 180, 392, UI_MUTED);
    draw_btn(520, 444, 240, 40, "Cancel [Hold B]", 4, 0);
    SDL_RenderPresent(sdl_ren);
}

typedef struct {
    u64 last_draw;
    int last_pct;
} ModulesUiProgress;

static void modules_ui_progress(void *user, long long done, long long total) {
    ModulesUiProgress *mp = (ModulesUiProgress *)user;
    if (!mp || total <= 0) return;
    u64 now = armGetSystemTick();
    int pct = (int)((done * 100) / total);
    if (done != total && now - mp->last_draw < 80000000ull && pct == mp->last_pct) return;
    mp->last_draw = now;
    mp->last_pct = pct;
    char detail[160];
    snprintf(detail, sizeof detail, "Installing OpenJDK modules (%lld / %lld MiB)...",
             done >> 20, total >> 20);
    render_progress_screen("Preparing Java runtime", detail, 0, 0, (curl_off_t)done, (curl_off_t)total);
}

static int modules_ui_cancel(void *user) {
    (void)user;
    padUpdate(&pad);
    return (padGetButtons(&pad) & HidNpadButton_B) || progress_cancel_touched();
}

// --- Curl download helpers ---
typedef struct {
    char *data;
    size_t len, cap;
} MemBuf;

static size_t write_mem_cb(void *ptr, size_t sz, size_t nmemb, void *userdata) {
    size_t n = sz * nmemb;
    MemBuf *m = (MemBuf *)userdata;
    if (m->len + n + 1 > m->cap) {
        size_t ncap = m->cap ? m->cap * 2 : 65536;
        while (ncap < m->len + n + 1) ncap *= 2;
        char *p = realloc(m->data, ncap);
        if (!p) return 0;
        m->data = p; m->cap = ncap;
    }
    memcpy(m->data + m->len, ptr, n);
    m->len += n;
    m->data[m->len] = 0;
    return n;
}

static size_t write_file_cb(void *ptr, size_t sz, size_t nmemb, void *userdata) {
    return fwrite(ptr, sz, nmemb, (FILE *)userdata);
}

typedef struct {
    const char *title;
    const char *detail;
    int cur, total;
    u64 last_draw;
    int cancelled;
} DlProg;

static int dl_xfer_cb(void *clientp, curl_off_t dltotal, curl_off_t dlnow, curl_off_t ultotal, curl_off_t ulnow) {
    (void)ultotal; (void)ulnow;
    DlProg *dp = (DlProg *)clientp;
    if (progress_cancel_touched()) { dp->cancelled = 1; return 1; }
    u64 now = armGetSystemTick();
    if (armTicksToNs(now - dp->last_draw) > 80000000ull) {
        dp->last_draw = now;
        padUpdate(&pad);
        if (padGetButtons(&pad) & HidNpadButton_B) { dp->cancelled = 1; return 1; }
        render_progress_screen(dp->title, dp->detail, dp->cur, dp->total, dlnow, dltotal);
    }
    return 0;
}

static CURL *g_dl_curl = NULL;

static CURL *make_curl(void) {
    CURL *c = curl_easy_init();
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 0L);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "mc-nx-launcher/1.0");
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 512L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 30L);
    curl_easy_setopt(c, CURLOPT_BUFFERSIZE, 131072L);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    return c;
}

static int download_to_mem(const char *url, MemBuf *out, const char *save_path) {
    memset(out, 0, sizeof *out);
    CURL *c = make_curl();
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, write_mem_cb);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, out);
    CURLcode rc = curl_easy_perform(c);
    long code = 0; curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    curl_easy_cleanup(c);
    if (rc != CURLE_OK || code < 200 || code >= 300 || !out->data) {
        lx_logf("launcher: dl_mem fail rc=%d http=%ld url=%s\n", (int)rc, code, url);
        free(out->data); memset(out, 0, sizeof *out);
        return -1;
    }
    if (save_path) {
        mkdirs_parent(save_path);
        FILE *f = fopen(save_path, "wb");
        if (f) { fwrite(out->data, 1, out->len, f); fclose(f); }
    }
    return 0;
}

static int download_file(const char *url, const char *dst, const char *title, const char *detail, int cur, int total) {
    char tmp[540];
    snprintf(tmp, sizeof tmp, "%s.part", dst);
    mkdirs_parent(dst);
    FILE *f = fopen(tmp, "wb");
    if (!f) { lx_logf("launcher: fopen fail %s\n", tmp); return -1; }
    setvbuf(f, NULL, _IOFBF, 262144);
    DlProg dp = { title, detail, cur, total, armGetSystemTick(), 0 };
    render_progress_screen(title, detail, cur, total, 0, 0);
    if (!g_dl_curl) g_dl_curl = make_curl();
    curl_easy_setopt(g_dl_curl, CURLOPT_URL, url);
    curl_easy_setopt(g_dl_curl, CURLOPT_WRITEFUNCTION, write_file_cb);
    curl_easy_setopt(g_dl_curl, CURLOPT_WRITEDATA, f);
    curl_easy_setopt(g_dl_curl, CURLOPT_XFERINFOFUNCTION, dl_xfer_cb);
    curl_easy_setopt(g_dl_curl, CURLOPT_XFERINFODATA, &dp);
    curl_easy_setopt(g_dl_curl, CURLOPT_NOPROGRESS, 0L);
    CURLcode rc = curl_easy_perform(g_dl_curl);
    long code = 0; curl_easy_getinfo(g_dl_curl, CURLINFO_RESPONSE_CODE, &code);
    fclose(f);
    if (dp.cancelled || rc != CURLE_OK || code < 200 || code >= 300) {
        if (!dp.cancelled) lx_logf("launcher: dl fail rc=%d (%s) http=%ld url=%s\n", (int)rc, curl_easy_strerror(rc), code, url);
        if (rc != CURLE_OK) { curl_easy_cleanup(g_dl_curl); g_dl_curl = NULL; }
        unlink(tmp);
        return dp.cancelled ? -2 : -1;
    }
    unlink(dst);
    rename(tmp, dst);
    return 0;
}

static int is_lwjgl2_library(const LxResolvedLib *lib) {
    return !strncmp(lib->name, "org.lwjgl.lwjgl:", sizeof("org.lwjgl.lwjgl:") - 1);
}

static int prepare_legacy_libs(char *classpath, size_t capacity, const char *bridge_rel,
                               int need_util, const char *title) {
    static const char *const paths[] = {
        "/libraries/org/lwjgl/lwjgl/3.4.1/lwjgl-3.4.1.jar",
        "/libraries/org/lwjgl/lwjgl-glfw/3.4.1/lwjgl-glfw-3.4.1.jar",
        "/libraries/org/lwjgl/lwjgl-opengl/3.4.1/lwjgl-opengl-3.4.1.jar",
        "/libraries/org/lwjgl/lwjgl-openal/3.4.1/lwjgl-openal-3.4.1.jar",
        LEGACY_UTIL,
    };
    static const long long sizes[] = {1157957, 151893, 937660, 153919, 173360};
    size_t count = need_util ? 5 : 4;
    for (size_t i = 0; i < count; i++) {
        char path[512], url[512];
        snprintf(path, sizeof path, "%s%s", LX_ROOT, paths[i]);
        if (file_exists_nonempty(path, sizes[i])) continue;
        snprintf(url, sizeof url, "https://libraries.minecraft.net%s", paths[i] + strlen("/libraries"));
        int rc = download_file(url, path, title, paths[i], 0, 0);
        if (rc) return rc;
        if (!file_exists_nonempty(path, sizes[i])) return -1;
    }

    char bridge[512];
    snprintf(bridge, sizeof bridge, "%s%s", LX_ROOT, bridge_rel);
    mkdirs_parent(bridge);
    FILE *f = fopen(bridge, "wb");
    if (!f) return -1;
    int failed = fwrite(legacy152_bin, 1, legacy152_bin_size, f) != legacy152_bin_size;
    failed |= fclose(f) != 0;
    if (failed) return -1;
    snprintf(classpath, capacity, "-Djava.class.path=%s:%s:%s:%s:%s",
             bridge_rel, paths[0], paths[1], paths[2], paths[3]);
    return 0;
}

static int safe_resource_path(const char *path) {
    for (const char *component = path;;) {
        size_t length = strcspn(component, "/");
        if (!length || (length == 1 && component[0] == '.') ||
            (length == 2 && component[0] == '.' && component[1] == '.') ||
            memchr(component, ':', length) || memchr(component, '\\', length)) return 0;
        if (!component[length]) return 1;
        component += length + 1;
    }
}

static int copy_indexed_assets(json_t *objects, const char *dest_base) {
    static char buffer[64 * 1024];
    const char *name;
    json_t *asset;
    json_object_foreach(objects, name, asset) {
        const char *hash = json_string_value(json_object_get(asset, "hash"));
        long long size = json_integer_value(json_object_get(asset, "size"));
        if (!hash || strlen(hash) != 40 || strspn(hash, "0123456789abcdef") != 40 ||
            !safe_resource_path(name) || size <= 0) continue;

        char final[700], partial[720], object[512];
        int len = snprintf(final, sizeof final, "%s/%s", dest_base, name);
        if (len < 0 || (size_t)len >= sizeof final) return -1;
        if (file_exists_nonempty(final, size)) continue;
        snprintf(object, sizeof object, LX_ROOT "/assets/objects/%.2s/%s", hash, hash);
        snprintf(partial, sizeof partial, "%s.part", final);
        FILE *src = fopen(object, "rb");
        if (!src) return -1;
        mkdirs_parent(final);
        FILE *dst = fopen(partial, "wb");
        if (!dst) { fclose(src); return -1; }
        size_t count;
        long long copied = 0;
        while ((count = fread(buffer, 1, sizeof buffer, src)) > 0) {
            if (fwrite(buffer, 1, count, dst) != count) break;
            copied += count;
        }
        int failed = ferror(src) || ferror(dst) || copied != size;
        fclose(src);
        failed |= fclose(dst) != 0;
        if (!failed) {
            unlink(final);
            failed = rename(partial, final) != 0;
        }
        if (failed) { unlink(partial); return -1; }
    }
    return 0;
}

// --- Version catalog ---
static void add_or_update_ver(const char *id, const char *type, const char *url, const char *sha1, int installed) {
    for (int i = 0; i < n_all_vers; i++) {
        if (!strcmp(all_vers[i].id, id)) {
            if (installed) all_vers[i].installed = 1;
            if (url && *url && !all_vers[i].url[0]) snprintf(all_vers[i].url, sizeof all_vers[i].url, "%s", url);
            if (sha1 && *sha1 && !all_vers[i].sha1[0]) snprintf(all_vers[i].sha1, sizeof all_vers[i].sha1, "%s", sha1);
            return;
        }
    }
    if (n_all_vers == cap_all_vers) {
        cap_all_vers = cap_all_vers ? cap_all_vers * 2 : 256;
        all_vers = realloc(all_vers, (size_t)cap_all_vers * sizeof *all_vers);
    }
    McVer *v = &all_vers[n_all_vers++];
    memset(v, 0, sizeof *v);
    snprintf(v->id, sizeof v->id, "%s", id);
    snprintf(v->type, sizeof v->type, "%s", type ? type : "custom");
    if (url) snprintf(v->url, sizeof v->url, "%s", url);
    if (sha1) snprintf(v->sha1, sizeof v->sha1, "%s", sha1);
    v->installed = installed;
}

static void scan_installed_versions(void) {
    DIR *d = opendir(LX_ROOT "/versions");
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        char jp[600], jarp[600];
        snprintf(jp, sizeof jp, LX_ROOT "/versions/%s/%s.json", de->d_name, de->d_name);
        snprintf(jarp, sizeof jarp, LX_ROOT "/versions/%s/%s.jar", de->d_name, de->d_name);
        if (file_exists_nonempty(jp, 0)) {
            int has_jar = file_exists_nonempty(jarp, 0);
            if (!has_jar) {
                json_error_t je;
                json_t *j = json_load_file(jp, 0, &je);
                if (j) {
                    const char *par = json_string_value(json_object_get(j, "inheritsFrom"));
                    if (par && par[0]) {
                        char pjar[600];
                        snprintf(pjar, sizeof pjar, LX_ROOT "/versions/%s/%s.jar", par, par);
                        has_jar = file_exists_nonempty(pjar, 0);
                    }
                    json_decref(j);
                }
            }
            add_or_update_ver(de->d_name, "local", NULL, NULL, has_jar ? 1 : 0);
        }
    }
    closedir(d);
}

static void load_manifest(int try_network) {
    n_all_vers = 0;
    scan_installed_versions();
    MemBuf mb = {0};
    json_t *root = NULL;
    json_error_t jerr;
    if (try_network && download_to_mem(MANIFEST_URL, &mb, MANIFEST_CACHE) == 0) {
        root = json_loads(mb.data, 0, &jerr);
        free(mb.data);
    } else {
        root = json_load_file(MANIFEST_CACHE, 0, &jerr);
    }
    if (root) {
        json_t *vers = json_object_get(root, "versions");
        size_t n = json_array_size(vers);
        for (size_t i = 0; i < n; i++) {
            json_t *o = json_array_get(vers, i);
            const char *id = json_string_value(json_object_get(o, "id"));
            const char *tp = json_string_value(json_object_get(o, "type"));
            const char *ur = json_string_value(json_object_get(o, "url"));
            const char *sha = json_string_value(json_object_get(o, "sha1"));
            if (!id || !*id) continue;
            char jarp[512];
            snprintf(jarp, sizeof jarp, LX_ROOT "/versions/%s/%s.jar", id, id);
            add_or_update_ver(id, tp, ur, sha, file_exists_nonempty(jarp, 0));
        }
        json_decref(root);
    }
}

static void rebuild_filter(int *sel_idx) {
    vis_idx = realloc(vis_idx, (size_t)(n_all_vers ? n_all_vers : 1) * sizeof(int));
    n_vis = 0;
    int match_cfg = -1;
    for (int i = 0; i < n_all_vers; i++) {
        McVer *v = &all_vers[i];
        int ok = 0;
        if (cfg.filter == 0) ok = !strcmp(v->type, "release") || !strcmp(v->type, "local") || v->installed;
        else if (cfg.filter == 1) ok = !strcmp(v->type, "snapshot");
        else if (cfg.filter == 2) ok = 1;
        else if (cfg.filter == 3) ok = v->installed;
        else if (cfg.filter == 4) ok = !strcmp(v->id, "1.5.2");
        if (!ok) continue;
        if (!strcmp(v->id, cfg.selected_ver)) match_cfg = n_vis;
        vis_idx[n_vis++] = i;
    }
    if (match_cfg >= 0) *sel_idx = match_cfg;
    else if (*sel_idx >= n_vis) *sel_idx = n_vis > 0 ? n_vis - 1 : 0;
}

// --- Mojang rules & launch preparation ---
static int rules_allow_linux(json_t *rules) {
    if (!json_is_array(rules) || json_array_size(rules) == 0) return 1;
    int allow = 0;
    size_t n = json_array_size(rules);
    for (size_t i = 0; i < n; i++) {
        json_t *r = json_array_get(rules, i);
        const char *act = json_string_value(json_object_get(r, "action"));
        int is_allow = act && !strcmp(act, "allow");
        if (json_object_get(r, "features")) continue; // skip demo/resolution/quickplay conditional args
        json_t *os = json_object_get(r, "os");
        if (!os) {
            allow = is_allow;
            continue;
        }
        const char *osn = json_string_value(json_object_get(os, "name"));
        const char *arch = json_string_value(json_object_get(os, "arch"));
        int os_ok = (!osn || !strcmp(osn, "linux"));
        int arch_ok = (!arch || !strcmp(arch, "arm64") || !strcmp(arch, "aarch64"));
        if (os_ok && arch_ok) allow = is_allow;
    }
    return allow;
}

static int is_native_lib_name(const char *name, const char *path) {
    if (name && strstr(name, ":natives-")) return 1;
    if (path && strstr(path, "natives-")) return 1;
    return 0;
}

static int ci_contains(const char *hay, const char *needle) {
    size_t nl = strlen(needle);
    if (!nl) return 1;
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nl && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == nl) return 1;
    }
    return 0;
}

static void get_mc_ver_from_id(const char *ver_id, char *out, size_t cap) {
    const char *s = ver_id ? ver_id : "";
    if (!strncmp(s, "fabric-", 7)) s += 7;
    snprintf(out, cap, "%s", s);
}

static int dir_has_mods(const char *dir) {
    DIR *d = opendir(dir);
    if (!d) return 0;
    int found = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        const char *fn = de->d_name;
        size_t len = strlen(fn);
        if ((len > 4 && !strcasecmp(fn + len - 4, ".jar")) ||
            (len > 13 && !strcasecmp(fn + len - 13, ".jar.disabled"))) {
            found = 1;
            break;
        }
    }
    closedir(d);
    return found;
}

static void resolve_mods_dir(const char *ver_id, int for_write, char *host_dir, size_t hcap,
                             char *linux_dir, size_t lcap) {
    char mc_ver[64];
    get_mc_ver_from_id(ver_id, mc_ver, sizeof mc_ver);
    snprintf(host_dir, hcap, LX_ROOT "/mods/%s", mc_ver);
    snprintf(linux_dir, lcap, "/mods/%s", mc_ver);
    if (for_write) {
        mkdir(LX_ROOT "/mods", 0777);
        mkdir(host_dir, 0777);
        return;
    }
    if (dir_has_mods(host_dir)) return;
    if (dir_has_mods(LX_ROOT "/mods")) {
        snprintf(host_dir, hcap, "%s", LX_ROOT "/mods");
        snprintf(linux_dir, lcap, "/mods");
    }
}

static int has_controller_mod(const char *mods_dir) {
    DIR *d = opendir(mods_dir);
    if (!d) return 0;
    struct dirent *de;
    int found = 0;
    while ((de = readdir(d)) != NULL) {
        size_t len = strlen(de->d_name);
        if (len < 5 || strcasecmp(de->d_name + len - 4, ".jar")) continue;
        if (ci_contains(de->d_name, "midnightcontrols") || ci_contains(de->d_name, "controlify")) {
            found = 1;
            break;
        }
    }
    closedir(d);
    return found;
}

static int has_shader_mod(const char *mods_dir) {
    DIR *d = opendir(mods_dir);
    if (!d) return 0;
    struct dirent *de;
    int found = 0;
    while ((de = readdir(d)) != NULL) {
        size_t len = strlen(de->d_name);
        if (len < 5 || strcasecmp(de->d_name + len - 4, ".jar")) continue;
        if (ci_contains(de->d_name, "iris")) { found = 1; break; }
    }
    closedir(d);
    return found;
}

static void mods_meta_path(const char *host_dir, char *out, size_t cap) {
    snprintf(out, cap, "%s/mods_meta.json", host_dir);
}

static json_t *load_mods_meta(const char *host_dir) {
    char path[768];
    mods_meta_path(host_dir, path, sizeof path);
    json_error_t err;
    json_t *j = json_load_file(path, 0, &err);
    if (!j || !json_is_object(j)) {
        if (j) json_decref(j);
        return json_object();
    }
    return j;
}

static void save_mods_meta(const char *host_dir, json_t *meta) {
    char path[768];
    mods_meta_path(host_dir, path, sizeof path);
    mkdirs_parent(path);
    json_dump_file(meta, path, JSON_INDENT(2));
}

static json_t *load_shaders_meta(void) {
    json_error_t err;
    json_t *j = json_load_file(LX_ROOT "/shaderpacks/shaders_meta.json", 0, &err);
    if (!j || !json_is_object(j)) {
        if (j) json_decref(j);
        return json_object();
    }
    return j;
}

static void save_shaders_meta(json_t *meta) {
    const char *path = LX_ROOT "/shaderpacks/shaders_meta.json";
    mkdirs_parent(path);
    json_dump_file(meta, path, JSON_INDENT(2));
}

static void mods_meta_remove_file(const char *host_dir, const char *filename) {
    json_t *meta = load_mods_meta(host_dir);
    const char *key;
    json_t *val;
    char found[256] = "";
    void *iter = json_object_iter(meta);
    while (iter) {
        key = json_object_iter_key(iter);
        val = json_object_iter_value(iter);
        if (json_is_string(val)) {
            const char *mapped = json_string_value(val);
            size_t flen = strlen(filename);
            int match = !strcmp(mapped, filename);
            if (!match && flen > 9 && !strcmp(filename + flen - 9, ".disabled")) {
                size_t mlen = strlen(mapped);
                match = mlen == flen - 9 && !strncmp(mapped, filename, mlen);
            }
            if (match) { snprintf(found, sizeof found, "%s", key); break; }
        }
        iter = json_object_iter_next(meta, iter);
    }
    if (found[0]) {
        json_object_del(meta, found);
        save_mods_meta(host_dir, meta);
    }
    json_decref(meta);
}

static int key_eq(const char *s, size_t len, const char *lit) {
    size_t l = strlen(lit);
    return l == len && memcmp(s, lit, len) == 0;
}

// Minecraft's offline-mode player UUID: UUIDv3 (MD5) of "OfflinePlayer:" + username.
static void offline_uuid(char out[40]) {
    char input[64];
    int len = snprintf(input, sizeof input, "OfflinePlayer:%s", cfg.username);
    if (len < 0) len = 0;
    if ((size_t)len >= sizeof input) len = (int)sizeof input - 1;
    unsigned char h[16];
    if (mbedtls_md5_ret((const unsigned char *)input, (size_t)len, h) != 0) memset(h, 0, sizeof h);
    h[6] = (h[6] & 0x0f) | 0x30;
    h[8] = (h[8] & 0x3f) | 0x80;
    snprintf(out, 40, "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
             (unsigned)h[0], (unsigned)h[1], (unsigned)h[2], (unsigned)h[3],
             (unsigned)h[4], (unsigned)h[5], (unsigned)h[6], (unsigned)h[7],
             (unsigned)h[8], (unsigned)h[9], (unsigned)h[10], (unsigned)h[11],
             (unsigned)h[12], (unsigned)h[13], (unsigned)h[14], (unsigned)h[15]);
}

static char *subst_vars(const char *src, const char *ver, const char *assets_idx) {
    static char buf[1024];
    char uuid[40];
    offline_uuid(uuid);
    char *d = buf, *end = buf + sizeof buf - 1;
    for (const char *s = src; *s && d < end;) {
        if (s[0] == '$' && s[1] == '{') {
            const char *cl = strchr(s + 2, '}');
            if (cl) {
                size_t klen = (size_t)(cl - (s + 2));
                const char *rep = "";
                if (key_eq(s + 2, klen, "auth_player_name")) rep = cfg.username;
                else if (key_eq(s + 2, klen, "version_name")) rep = ver;
                else if (key_eq(s + 2, klen, "game_directory")) rep = "/";
                else if (key_eq(s + 2, klen, "assets_root")) rep = "/assets";
                else if (key_eq(s + 2, klen, "assets_index_name")) rep = assets_idx;
                else if (key_eq(s + 2, klen, "auth_uuid")) rep = uuid;
                else if (key_eq(s + 2, klen, "auth_access_token")) rep = "0";
                else if (key_eq(s + 2, klen, "clientid")) rep = "0";
                else if (key_eq(s + 2, klen, "auth_xuid")) rep = "0";
                else if (key_eq(s + 2, klen, "user_type")) rep = "msa";
                else if (key_eq(s + 2, klen, "version_type")) rep = "release";
                else if (key_eq(s + 2, klen, "user_properties")) rep = "{}";
                size_t rl = strlen(rep);
                if (d + rl < end) { memcpy(d, rep, rl); d += rl; }
                s = cl + 1;
                continue;
            }
        }
        *d++ = *s++;
    }
    *d = 0;
    return strdup(buf);
}

static void push_arg(char **out_argv, int *n, int max_args, char *arg) {
    if (!arg) return;
    if (*n < max_args - 1) out_argv[(*n)++] = arg;
    else free(arg);
}

typedef struct { char hash[48]; } AssetMiss;
typedef struct {
    CURL *easy;
    FILE *f;
    int task, active;
    char dst[600], part[610];
} AssetSlot;

static int download_assets_parallel(AssetMiss *missing, int miss) {
    if (miss <= 0) return 0;
    int *state = calloc((size_t)miss, sizeof *state);
    if (!state) return -1;
    CURLM *multi = curl_multi_init();
    if (!multi) { free(state); return -1; }
    AssetSlot slots[6];
    memset(slots, 0, sizeof slots);
    for (int i = 0; i < 6; i++) {
        slots[i].easy = make_curl();
        slots[i].task = -1;
        if (!slots[i].easy) {
            for (int k = 0; k < i; k++) curl_easy_cleanup(slots[k].easy);
            curl_multi_cleanup(multi);
            free(state);
            return -1;
        }
    }
    int started = 0, active = 0, done = 0, cancelled = 0;
    u64 last_draw = 0;
    for (;;) {
        while (started < miss && active < 6) {
            int s = -1;
            for (int i = 0; i < 6; i++) if (!slots[i].active) { s = i; break; }
            if (s < 0) break;
            AssetSlot *sl = &slots[s];
            const char *hash = missing[started].hash;
            snprintf(sl->dst, sizeof sl->dst, LX_ROOT "/assets/objects/%.2s/%s", hash, hash);
            size_t dl = strlen(sl->dst);
            memcpy(sl->part, sl->dst, dl);
            memcpy(sl->part + dl, ".part", 6);
            mkdirs_parent(sl->dst);
            sl->f = fopen(sl->part, "wb");
            if (!sl->f) {
                state[started] = 2;
                started++;
                continue;
            }
            setvbuf(sl->f, NULL, _IOFBF, 65536);
            char url[256];
            snprintf(url, sizeof url, "https://resources.download.minecraft.net/%.2s/%s", hash, hash);
            curl_easy_setopt(sl->easy, CURLOPT_URL, url);
            curl_easy_setopt(sl->easy, CURLOPT_WRITEFUNCTION, write_file_cb);
            curl_easy_setopt(sl->easy, CURLOPT_WRITEDATA, sl->f);
            curl_easy_setopt(sl->easy, CURLOPT_NOPROGRESS, 1L);
            curl_multi_add_handle(multi, sl->easy);
            sl->task = started;
            sl->active = 1;
            state[started] = 1;
            active++;
            started++;
        }
        padUpdate(&pad);
        if ((padGetButtons(&pad) & HidNpadButton_B) || progress_cancel_touched()) { cancelled = 1; break; }
        u64 now = armGetSystemTick();
        if (!last_draw || armTicksToNs(now - last_draw) >= 100000000ull) {
            last_draw = now;
            int cur = done + 1;
            if (cur > miss) cur = miss;
            render_progress_screen("Downloading Minecraft assets...", "Fetching missing objects in parallel",
                                   cur, miss, 0, 0);
        }
        if (active == 0 && started >= miss) break;
        int numfds = 0;
        curl_multi_wait(multi, NULL, 0, 50, &numfds);
        int running = 0;
        curl_multi_perform(multi, &running);
        CURLMsg *msg;
        int left = 0;
        while ((msg = curl_multi_info_read(multi, &left))) {
            if (msg->msg != CURLMSG_DONE) continue;
            CURL *e = msg->easy_handle;
            AssetSlot *sl = NULL;
            for (int i = 0; i < 6; i++)
                if (slots[i].active && slots[i].easy == e) { sl = &slots[i]; break; }
            if (!sl) continue;
            int idx = sl->task;
            CURLcode res = msg->data.result;
            long http = 0;
            curl_easy_getinfo(e, CURLINFO_RESPONSE_CODE, &http);
            int close_err = fclose(sl->f) != 0;
            sl->f = NULL;
            curl_multi_remove_handle(multi, e);
            sl->active = 0;
            sl->task = -1;
            active--;
            if (res == CURLE_OK && http >= 200 && http < 300 && !close_err) {
                unlink(sl->dst);
                if (rename(sl->part, sl->dst) == 0) { state[idx] = 3; done++; }
                else { unlink(sl->part); state[idx] = 2; }
            } else {
                lx_logf("launcher: parallel asset fail rc=%d (%s) http=%ld\n", (int)res, curl_easy_strerror(res), http);
                unlink(sl->part);
                state[idx] = 2;
            }
        }
    }
    if (cancelled) {
        for (int i = 0; i < 6; i++) {
            if (!slots[i].active) continue;
            curl_multi_remove_handle(multi, slots[i].easy);
            if (slots[i].f) fclose(slots[i].f);
            unlink(slots[i].part);
            slots[i].active = 0;
        }
    }
    for (int i = 0; i < 6; i++) {
        if (slots[i].easy) curl_easy_cleanup(slots[i].easy);
    }
    curl_multi_cleanup(multi);
    int rc = 0;
    if (cancelled) rc = -2;
    else {
        for (int i = 0; i < miss; i++) {
            if (state[i] != 2) continue;
            const char *hash = missing[i].hash;
            char dst[600], url[256];
            snprintf(dst, sizeof dst, LX_ROOT "/assets/objects/%.2s/%s", hash, hash);
            snprintf(url, sizeof url, "https://resources.download.minecraft.net/%.2s/%s", hash, hash);
            int r = download_file(url, dst, "Downloading Minecraft assets...", hash, i + 1, miss);
            if (r != 0) { rc = r == -2 ? -2 : -1; break; }
            state[i] = 3;
            done++;
        }
    }
    free(state);
    return rc;
}

static void write_asset_stamp(const char *ai_id, int total_objs, long long total_bytes) {
    char stamp[600];
    snprintf(stamp, sizeof stamp, LX_ROOT "/assets/indexes/%s.verified", ai_id);
    mkdirs_parent(stamp);
    FILE *f = fopen(stamp, "w");
    if (!f) return;
    fprintf(f, "%d %lld\n", total_objs, total_bytes);
    if (fclose(f) != 0) unlink(stamp);
}

static int resolve_lib_info(json_t *lib, char *out_path, size_t path_cap, char *out_url, size_t url_cap, long long *out_sz) {
    if (!rules_allow_linux(json_object_get(lib, "rules"))) return 0;
    const char *lname = json_string_value(json_object_get(lib, "name"));
    json_t *dls = json_object_get(lib, "downloads");
    if (dls) {
        json_t *art = json_object_get(dls, "artifact");
        if (!art) return 0; // native-only classifier entry (e.g. lwjgl-platform / jinput-platform)
        const char *lpath = json_string_value(json_object_get(art, "path"));
        if (!lpath || is_native_lib_name(lname, lpath)) return 0;
        snprintf(out_path, path_cap, "%s", lpath);
        const char *lurl = json_string_value(json_object_get(art, "url"));
        snprintf(out_url, url_cap, "%s", lurl ? lurl : "");
        *out_sz = json_integer_value(json_object_get(art, "size"));
        return 1;
    }
    if (!lname || is_native_lib_name(lname, NULL)) return 0;
    // Maven coordinate: group:artifact:version[:classifier]
    char copy[256]; snprintf(copy, sizeof copy, "%s", lname);
    char *c1 = strchr(copy, ':'); if (!c1) return 0; *c1++ = 0;
    char *c2 = strchr(c1, ':'); if (!c2) return 0; *c2++ = 0;
    char *c3 = strchr(c2, ':'); if (c3) *c3++ = 0;
    char grp[256]; snprintf(grp, sizeof grp, "%.255s", copy);
    for (char *p = grp; *p; p++) if (*p == '.') *p = '/';
    if (c3 && *c3) snprintf(out_path, path_cap, "%s/%s/%s/%s-%s-%s.jar", grp, c1, c2, c1, c2, c3);
    else snprintf(out_path, path_cap, "%s/%s/%s/%s-%s.jar", grp, c1, c2, c1, c2);
    const char *base = json_string_value(json_object_get(lib, "url"));
    if (base && *base) {
        size_t bl = strlen(base);
        snprintf(out_url, url_cap, "%s%s%s", base, base[bl - 1] == '/' ? "" : "/", out_path);
    } else {
        snprintf(out_url, url_cap, "https://libraries.minecraft.net/%s", out_path);
    }
    *out_sz = json_integer_value(json_object_get(lib, "size"));
    return 1;
}

static void lib_ga_key(const char *name, char *out, size_t cap) {
    if (!name) { out[0] = 0; return; }
    const char *c1 = strchr(name, ':');
    const char *c2 = c1 ? strchr(c1 + 1, ':') : NULL;
    size_t len = c2 ? (size_t)(c2 - name) : strlen(name);
    if (len >= cap) len = cap - 1;
    memcpy(out, name, len);
    out[len] = 0;
}

static int ga_seen_add(char (*seen)[128], int *nseen, int max_seen, const char *name) {
    char key[128]; lib_ga_key(name, key, sizeof key);
    if (!key[0]) return 0;
    for (int i = 0; i < *nseen; i++) if (!strcmp(seen[i], key)) return 1;
    if (*nseen < max_seen) snprintf(seen[(*nseen)++], 128, "%s", key);
    return 0;
}

static int count_missing_libs(json_t *libs, char (*seen)[128], int *nseen, int max_seen) {
    if (!json_is_array(libs)) return 0;
    int miss = 0;
    size_t n = json_array_size(libs);
    for (size_t i = 0; i < n; i++) {
        json_t *lib = json_array_get(libs, i);
        char lpath[512], lurl[512]; long long lsz = 0;
        if (!resolve_lib_info(lib, lpath, sizeof lpath, lurl, sizeof lurl, &lsz)) continue;
        const char *lname = json_string_value(json_object_get(lib, "name"));
        if (ga_seen_add(seen, nseen, max_seen, lname)) continue;
        char full[768]; snprintf(full, sizeof full, LX_ROOT "/libraries/%s", lpath);
        if (!file_exists_nonempty(full, lsz)) miss++;
    }
    return miss;
}

static int process_libs(json_t *libs, char (*seen)[128], int *nseen, int max_seen,
                        char **cp, size_t *cp_len, size_t *cp_cap, int *dl_cur, int dl_total) {
    if (!json_is_array(libs)) return 0;
    size_t n = json_array_size(libs);
    for (size_t i = 0; i < n; i++) {
        json_t *lib = json_array_get(libs, i);
        char lpath[512], lurl[512]; long long lsz = 0;
        if (!resolve_lib_info(lib, lpath, sizeof lpath, lurl, sizeof lurl, &lsz)) continue;
        const char *lname = json_string_value(json_object_get(lib, "name"));
        if (ga_seen_add(seen, nseen, max_seen, lname)) continue;
        char full[768]; snprintf(full, sizeof full, LX_ROOT "/libraries/%s", lpath);
        if (!file_exists_nonempty(full, lsz)) {
            if (!lurl[0]) continue;
            (*dl_cur)++;
            int rc = download_file(lurl, full, "Downloading Java libraries...", lpath, *dl_cur, dl_total);
            if (rc != 0) return rc;
        }
        size_t need = *cp_len + strlen("/libraries/") + strlen(lpath) + 2;
        if (need >= *cp_cap) { *cp_cap = need + 32768; *cp = realloc(*cp, *cp_cap); }
        *cp_len += (size_t)snprintf(*cp + *cp_len, *cp_cap - *cp_len, "/libraries/%s:", lpath);
    }
    return 0;
}

static int query_max_lazy_hole_mb(void) {
    u64 stack_lo = 0, stack_sz = 0;
    if (R_FAILED(svcGetInfo(&stack_lo, InfoType_StackRegionAddress, CUR_PROCESS_HANDLE, 0)) ||
        R_FAILED(svcGetInfo(&stack_sz, InfoType_StackRegionSize, CUR_PROCESS_HANDLE, 0)) || !stack_sz)
        return 0;
    u64 stack_hi = stack_lo + stack_sz;
    u64 best = 0, p = stack_lo;
    while (p < stack_hi) {
        MemoryInfo mi; u32 pi = 0;
        if (R_FAILED(svcQueryMemory(&mi, &pi, p)) || !mi.size) break;
        u64 next = mi.addr + mi.size;
        if (next <= p) break;
        if (mi.type == MemType_Unmapped) {
            u64 a = mi.addr < stack_lo ? stack_lo : mi.addr;
            u64 b = next > stack_hi ? stack_hi : next;
            if (b > a && b - a > best) best = b - a;
        }
        p = next;
    }
    return (int)(best >> 20);
}

static const McVer *find_mc_ver(const char *id) {
    for (int i = 0; i < n_all_vers; i++)
        if (!strcmp(all_vers[i].id, id)) return &all_vers[i];
    return NULL;
}

static int ensure_version_json(const char *id, const char *url, const char *sha1, const char *label,
                               char *errbuf, size_t errcap) {
    char path[512];
    snprintf(path, sizeof path, LX_ROOT "/versions/%s/%s.json", id, id);
    if (file_exists_nonempty(path, 0)) {
        if (file_matches_sha1(path, -1, sha1)) return 0;
        // Mojang occasionally mutates published metadata (for example an assetIndex URL for an
        // already released version). Keep a valid installed local JSON usable offline, but log it.
        json_error_t check_err;
        json_t *old = json_load_file(path, 0, &check_err);
        if (old && json_is_object(old)) {
            json_decref(old);
            lx_logf("launcher: local metadata %s.json digest differs from manifest; reusing valid local copy\n", id);
            lx_log_flush();
            return 0;
        }
        if (old) json_decref(old);
        unlink(path);
    }
    if (!url || !*url) {
        snprintf(errbuf, errcap, "Missing or corrupt metadata for %s (no download URL)", label);
        return -1;
    }
    render_progress_screen("Downloading version metadata...", label, 0, 0, 0, 0);
    MemBuf mb;
    if (download_to_mem(url, &mb, path) != 0) {
        snprintf(errbuf, errcap, "Failed to download %s.json", label);
        return -1;
    }
    free(mb.data);
    if (!file_matches_sha1(path, -1, sha1)) {
        unlink(path);
        snprintf(errbuf, errcap, "Downloaded %s.json failed size/SHA-1 verification", label);
        return -1;
    }
    {
        json_error_t check_err;
        json_t *check = json_load_file(path, 0, &check_err);
        int good = check && json_is_object(check);
        if (check) json_decref(check);
        if (!good) {
            unlink(path);
            snprintf(errbuf, errcap, "Downloaded %s.json is not valid JSON", label);
            return -1;
        }
    }
    return 0;
}

static int prepare_and_build_args(const McVer *v, char **out_argv, int max_args, char *errbuf, size_t errcap) {
    char vjson_path[512];
    int legacy = !strcmp(v->id, "1.5.2");
    snprintf(vjson_path, sizeof vjson_path, LX_ROOT "/versions/%s/%s.json", v->id, v->id);
    if (ensure_version_json(v->id, v->url, v->sha1, v->id, errbuf, errcap) != 0) return -1;

    json_error_t jerr;
    json_t *vj = json_load_file(vjson_path, 0, &jerr);
    if (!vj) { snprintf(errbuf, errcap, "Bad JSON: %s", jerr.text); return -1; }

    json_t *parent_vj = NULL;
    const char *parent_id = json_string_value(json_object_get(vj, "inheritsFrom"));
    int fabric_profile = parent_id && parent_id[0];
    char mods_host[600] = "", mods_linux[128] = "";
    lx_padkbm_enabled = 1;
    lx_dxt_auto_enabled = 1;
    if (fabric_profile) {
        resolve_mods_dir(v->id, 0, mods_host, sizeof mods_host, mods_linux, sizeof mods_linux);
        lx_dxt_auto_enabled = !has_shader_mod(mods_host);
        if (!lx_dxt_auto_enabled) lx_logf("launcher: Iris shader mod detected, auto-DXT disabled\n");
        if (has_controller_mod(mods_host)) {
            lx_padkbm_enabled = 0;
            lx_logf("launcher: controller mod detected, using native GLFW gamepad mode\n");
        }
        char pjson_path[512];
        snprintf(pjson_path, sizeof pjson_path, LX_ROOT "/versions/%s/%s.json", parent_id, parent_id);
        const McVer *pmeta = find_mc_ver(parent_id);
        if (ensure_version_json(parent_id, pmeta ? pmeta->url : NULL, pmeta ? pmeta->sha1 : NULL,
                                parent_id, errbuf, errcap) != 0) {
            json_decref(vj);
            return -1;
        }
        parent_vj = json_load_file(pjson_path, 0, &jerr);
        if (!parent_vj) {
            snprintf(errbuf, errcap, "Missing or invalid parent version %s.json", parent_id);
            json_decref(vj);
            return -1;
        }
    }
    json_t *jar_vj = parent_vj ? parent_vj : vj;

    // Load the asset index before resolving so virtual/map_to_resources layout and game directory are exact.
    json_t *ai_meta = json_object_get(vj, "assetIndex");
    if (!json_is_object(ai_meta)) ai_meta = json_object_get(jar_vj, "assetIndex");
    const char *ai_id_pre = json_string_value(json_object_get(ai_meta, "id"));
    const char *ai_url_pre = json_string_value(json_object_get(ai_meta, "url"));
    const char *ai_sha_pre = json_string_value(json_object_get(ai_meta, "sha1"));
    long long ai_sz_pre = json_integer_value(json_object_get(ai_meta, "size"));
    if (!ai_id_pre) ai_id_pre = "legacy";
    char ai_path[512];
    snprintf(ai_path, sizeof ai_path, LX_ROOT "/assets/indexes/%s.json", ai_id_pre);
    if (!file_matches_sha1(ai_path, ai_sz_pre, ai_sha_pre) && ai_url_pre && *ai_url_pre) {
        int rc = download_file(ai_url_pre, ai_path, "Downloading asset index...", ai_id_pre, 0, 0);
        if (rc != 0) {
            if (parent_vj) json_decref(parent_vj);
            json_decref(vj);
            snprintf(errbuf, errcap, rc == -2 ? "Cancelled" : "Asset index download failed");
            return -1;
        }
        if (!file_matches_sha1(ai_path, ai_sz_pre, ai_sha_pre)) {
            unlink(ai_path);
            snprintf(errbuf, errcap, "Asset index %s failed size/SHA-1 verification", ai_id_pre);
            if (parent_vj) json_decref(parent_vj);
            json_decref(vj);
            return -1;
        }
    }
    json_t *aij = json_load_file(ai_path, 0, &jerr);
    if (!aij) {
        snprintf(errbuf, errcap, "Missing or invalid asset index %s.json", ai_id_pre);
        if (parent_vj) json_decref(parent_vj);
        json_decref(vj);
        return -1;
    }

    char uuid[40];
    offline_uuid(uuid);
    LxArgContext ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.username = cfg.username;
    ctx.uuid = uuid;
    ctx.access_token = "0";
    ctx.user_type = "msa";
    ctx.version_type = (v->type[0] && strcmp(v->type, "local") && strcmp(v->type, "custom")) ? v->type : "release";
    LxPlan plan;
    if (lx_resolve_version(vj, parent_vj, aij, &ctx, &plan) != 0) {
        snprintf(errbuf, errcap, "Cannot launch %.63s: %.160s", v->id, plan.error[0] ? plan.error : "metadata resolution failed");
        lx_logf("launcher: resolution failed version=%s: %s\n", v->id, plan.error);
        lx_log_flush();
        lx_plan_free(&plan);
        json_decref(aij);
        if (parent_vj) json_decref(parent_vj);
        json_decref(vj);
        return -1;
    }
    lx_logf("launcher: resolved version=%s profile=%s mainClass=%s java_required=%d lwjgl=%d legacy_mode=%s assets=%s virtual=%d map_to_resources=%d game_dir=%s libs=%d\n",
            plan.version_id, plan.profile_kind, plan.main_class, plan.java_required, plan.lwjgl_generation,
            plan.legacy_bridge_mode, plan.assets_index_id, plan.asset_virtual, plan.asset_map_to_resources,
            plan.game_dir, plan.nlibs);
    lx_log_flush();

    const char *legacy_mode = plan.legacy_bridge_supported ? plan.legacy_bridge_mode : "";
    if (plan.legacy_requires_bridge && !plan.legacy_bridge_supported) {
        snprintf(errbuf, errcap, "Version %.100s cannot use the legacy bridge: %.110s", plan.version_id,
                 plan.legacy_blocker[0] ? plan.legacy_blocker : "no validated entry point for this legacy family");
        lx_logf("launcher: unsupported legacy family version=%s mainClass=%s lwjgl=%d mode=%s blocker=%s\n",
                plan.version_id, plan.main_class, plan.lwjgl_generation, plan.legacy_bridge_mode,
                plan.legacy_blocker);
        lx_log_flush();
        lx_plan_free(&plan);
        json_decref(aij);
        if (parent_vj) json_decref(parent_vj);
        json_decref(vj);
        return -1;
    }

    // 1. Client JAR
    char vjar_path[640];
    snprintf(vjar_path, sizeof vjar_path, LX_ROOT "%s", plan.client_path);
    if (!file_matches_sha1(vjar_path, plan.client_size, plan.client_sha1)) {
        if (!plan.client_url[0]) {
            snprintf(errbuf, errcap, "Missing or corrupt client JAR for %s and no download URL", plan.jar_id);
            lx_plan_free(&plan);
            json_decref(aij);
            if (parent_vj) json_decref(parent_vj);
            json_decref(vj);
            return -1;
        }
        int rc = download_file(plan.client_url, vjar_path, "Downloading client JAR", plan.jar_id, 0, 0);
        if (rc != 0 || !file_matches_sha1(vjar_path, plan.client_size, plan.client_sha1)) {
            if (rc == 0) unlink(vjar_path);
            snprintf(errbuf, errcap, rc == -2 ? "Cancelled" :
                     rc == 0 ? "Client JAR failed size/SHA-1 verification" : "Client JAR download failed");
            lx_plan_free(&plan);
            json_decref(aij);
            if (parent_vj) json_decref(parent_vj);
            json_decref(vj);
            return -1;
        }
    }

    // 2. Java libraries + classpath (ordered as resolved, child overrides parent by group:artifact).
    size_t cp_cap = 131072;
    char *cp = malloc(cp_cap);
    char *game_cp = NULL;
    if (!cp) {
        snprintf(errbuf, errcap, "Out of memory preparing Java classpath");
        lx_plan_free(&plan);
        json_decref(aij);
        if (parent_vj) json_decref(parent_vj);
        json_decref(vj);
        return -1;
    }
    if (legacy) {
        int rc = prepare_legacy_libs(cp, cp_cap, LEGACY_BRIDGE, 1, "Downloading Minecraft 1.5.2 libraries");
        if (rc != 0) {
            free(cp);
            snprintf(errbuf, errcap, rc == -2 ? "Cancelled" : "Minecraft 1.5.2 compatibility libraries unavailable");
            lx_plan_free(&plan);
            json_decref(aij);
            if (parent_vj) json_decref(parent_vj);
            json_decref(vj);
            return -1;
        }
    } else {
        int skip_lwjgl2 = legacy_mode[0] != 0;
        if (skip_lwjgl2) {
            int rc = prepare_legacy_libs(cp, cp_cap, LEGACY_BRIDGE_GENERAL, 0,
                                         "Downloading legacy compatibility libraries");
            if (rc != 0) {
                free(cp);
                snprintf(errbuf, errcap, rc == -2 ? "Cancelled" : "Legacy compatibility libraries unavailable");
                lx_plan_free(&plan);
                json_decref(aij);
                if (parent_vj) json_decref(parent_vj);
                json_decref(vj);
                return -1;
            }
        }
        int dl_total = 0, dl_cur = 0;
        for (int i = 0; i < plan.nlibs; i++) {
            if (skip_lwjgl2 && is_lwjgl2_library(&plan.libs[i])) continue;
            char full[1024];
            snprintf(full, sizeof full, LX_ROOT "/libraries/%s", plan.libs[i].path);
            if (!file_matches_sha1(full, plan.libs[i].size, plan.libs[i].sha1)) dl_total++;
        }
        for (int i = 0; i < plan.nlibs; i++) {
            LxResolvedLib *lib = &plan.libs[i];
            if (skip_lwjgl2 && is_lwjgl2_library(lib)) continue;
            char full[1024];
            snprintf(full, sizeof full, LX_ROOT "/libraries/%s", lib->path);
            if (!file_matches_sha1(full, lib->size, lib->sha1)) {
                if (!lib->url[0]) {
                    free(cp);
                    snprintf(errbuf, errcap, "Missing or corrupt library %.160s and no download URL", lib->name);
                    lx_plan_free(&plan);
                    json_decref(aij);
                    if (parent_vj) json_decref(parent_vj);
                    json_decref(vj);
                    return -1;
                }
                dl_cur++;
                int rc = download_file(lib->url, full, "Downloading Java libraries...", lib->path, dl_cur, dl_total);
                if (rc != 0) {
                    free(cp);
                    snprintf(errbuf, errcap, rc == -2 ? "Cancelled" : "Library download failed");
                    lx_plan_free(&plan);
                    json_decref(aij);
                    if (parent_vj) json_decref(parent_vj);
                    json_decref(vj);
                    return -1;
                }
                if (!file_matches_sha1(full, lib->size, lib->sha1)) {
                    unlink(full);
                    free(cp);
                    snprintf(errbuf, errcap, "Library %.160s failed size/SHA-1 verification", lib->name);
                    lx_plan_free(&plan);
                    json_decref(aij);
                    if (parent_vj) json_decref(parent_vj);
                    json_decref(vj);
                    return -1;
                }
            }
        }
        if (skip_lwjgl2) {
            size_t gcap = 4096;
            game_cp = malloc(gcap);
            if (!game_cp) {
                free(cp);
                snprintf(errbuf, errcap, "Out of memory preparing legacy game classpath");
                lx_plan_free(&plan);
                json_decref(aij);
                if (parent_vj) json_decref(parent_vj);
                json_decref(vj);
                return -1;
            }
            size_t glen = (size_t)snprintf(game_cp, gcap, "-Dmcnx.legacy.gameClasspath=");
            int first = 1;
            for (int i = 0; i < plan.nlibs; i++) {
                if (is_lwjgl2_library(&plan.libs[i])) continue;
                size_t need = glen + strlen("/libraries/") + strlen(plan.libs[i].path) + 3;
                if (need >= gcap) {
                    gcap = need + 16384;
                    char *np = realloc(game_cp, gcap);
                    if (!np) {
                        free(game_cp);
                        free(cp);
                        snprintf(errbuf, errcap, "Out of memory preparing legacy game classpath");
                        lx_plan_free(&plan);
                        json_decref(aij);
                        if (parent_vj) json_decref(parent_vj);
                        json_decref(vj);
                        return -1;
                    }
                    game_cp = np;
                }
                if (!first) game_cp[glen++] = ':';
                glen += (size_t)snprintf(game_cp + glen, gcap - glen, "/libraries/%s", plan.libs[i].path);
                first = 0;
            }
        } else {
            size_t cp_len = (size_t)snprintf(cp, cp_cap, "-Djava.class.path=");
            for (int i = 0; i < plan.nlibs; i++) {
                size_t need = cp_len + strlen("/libraries/") + strlen(plan.libs[i].path) + 2;
                if (need >= cp_cap) {
                    cp_cap = need + 32768;
                    char *np = realloc(cp, cp_cap);
                    if (!np) {
                        free(cp);
                        snprintf(errbuf, errcap, "Out of memory preparing Java classpath");
                        lx_plan_free(&plan);
                        json_decref(aij);
                        if (parent_vj) json_decref(parent_vj);
                        json_decref(vj);
                        return -1;
                    }
                    cp = np;
                }
                cp_len += (size_t)snprintf(cp + cp_len, cp_cap - cp_len, "/libraries/%s:", plan.libs[i].path);
            }
            size_t jneed = cp_len + strlen("/versions/") + 2 * strlen(plan.jar_id) + 8;
            if (jneed >= cp_cap) {
                cp_cap = jneed + 1024;
                char *np = realloc(cp, cp_cap);
                if (!np) {
                    free(cp);
                    snprintf(errbuf, errcap, "Out of memory preparing Java classpath");
                    lx_plan_free(&plan);
                    json_decref(aij);
                    if (parent_vj) json_decref(parent_vj);
                    json_decref(vj);
                    return -1;
                }
                cp = np;
            }
            snprintf(cp + cp_len, cp_cap - cp_len, "/versions/%s/%s.jar", plan.jar_id, plan.jar_id);
        }
    }

    // 3. Assets: download objects, then materialize virtual / map_to_resources layouts.
    json_t *objs = json_object_get(aij, "objects");
    if (!json_is_object(objs) && (legacy || legacy_mode[0] || plan.asset_virtual || plan.asset_map_to_resources)) {
        free(game_cp);
        free(cp);
        snprintf(errbuf, errcap, "Invalid asset index for %s", plan.version_id);
        lx_plan_free(&plan);
        json_decref(aij);
        if (parent_vj) json_decref(parent_vj);
        json_decref(vj);
        return -1;
    }
    if (json_is_object(objs)) {
        int total_objs = 0;
        long long total_bytes = 0;
        const char *k; json_t *val;
        json_object_foreach(objs, k, val) {
            const char *h = json_string_value(json_object_get(val, "hash"));
            long long sz = json_integer_value(json_object_get(val, "size"));
            if (!h || strlen(h) < 2) continue;
            total_objs++;
            total_bytes += sz;
        }
        char stamp_path[600];
        snprintf(stamp_path, sizeof stamp_path, LX_ROOT "/assets/indexes/%s.verified", plan.assets_index_id);
        int stamp_ok = 0;
        {
            FILE *sf = fopen(stamp_path, "r");
            int so = -1; long long sb = -1;
            if (sf && fscanf(sf, "%d %lld", &so, &sb) == 2 && so == total_objs && sb == total_bytes) stamp_ok = 1;
            if (sf) fclose(sf);
        }
        int miss = 0;
        if (!stamp_ok) {
            json_object_foreach(objs, k, val) {
                const char *h = json_string_value(json_object_get(val, "hash"));
                long long sz = json_integer_value(json_object_get(val, "size"));
                if (!h || strlen(h) < 2) continue;
                char ap[512]; snprintf(ap, sizeof ap, LX_ROOT "/assets/objects/%.2s/%s", h, h);
                if (!file_exists_nonempty(ap, sz)) miss++;
            }
        }
        if (miss > 0) {
            AssetMiss *missing = calloc((size_t)miss, sizeof *missing);
            if (!missing) {
                free(game_cp);
                free(cp);
                snprintf(errbuf, errcap, "Out of memory preparing asset downloads");
                lx_plan_free(&plan);
                json_decref(aij);
                if (parent_vj) json_decref(parent_vj);
                json_decref(vj);
                return -1;
            }
            int mi = 0;
            json_object_foreach(objs, k, val) {
                const char *h = json_string_value(json_object_get(val, "hash"));
                long long sz = json_integer_value(json_object_get(val, "size"));
                if (!h || strlen(h) < 2) continue;
                char ap[512]; snprintf(ap, sizeof ap, LX_ROOT "/assets/objects/%.2s/%s", h, h);
                if (file_exists_nonempty(ap, sz)) continue;
                int dup = 0;
                for (int j = 0; j < mi; j++)
                    if (!strcmp(missing[j].hash, h)) { dup = 1; break; }
                if (dup) continue;
                if (mi < miss) { snprintf(missing[mi].hash, sizeof missing[mi].hash, "%s", h); mi++; }
            }
            int arc = download_assets_parallel(missing, mi);
            free(missing);
            if (arc != 0) {
                free(game_cp);
                free(cp);
                snprintf(errbuf, errcap, arc == -2 ? "Cancelled" : "Asset download failed");
                lx_plan_free(&plan);
                json_decref(aij);
                if (parent_vj) json_decref(parent_vj);
                json_decref(vj);
                return -1;
            }
        }
        char asset_dest[700];
        int need_copy = 0;
        asset_dest[0] = 0;
        if (plan.asset_virtual) {
            snprintf(asset_dest, sizeof asset_dest, LX_ROOT "/assets/virtual/%s", plan.assets_index_id);
            need_copy = 1;
        } else if (plan.asset_map_to_resources) {
            if (!plan.legacy_dir[0]) {
                free(game_cp);
                free(cp);
                snprintf(errbuf, errcap, "Asset index %s needs map_to_resources but no isolated legacy directory", plan.assets_index_id);
                lx_plan_free(&plan);
                json_decref(aij);
                if (parent_vj) json_decref(parent_vj);
                json_decref(vj);
                return -1;
            }
            snprintf(asset_dest, sizeof asset_dest, LX_ROOT "%s/resources", plan.legacy_dir);
            need_copy = 1;
        }
        if (need_copy && copy_indexed_assets(objs, asset_dest) != 0) {
            free(game_cp);
            free(cp);
            snprintf(errbuf, errcap, "Could not materialize %s assets for %s",
                     plan.asset_virtual ? "virtual" : "map_to_resources", plan.version_id);
            lx_plan_free(&plan);
            json_decref(aij);
            if (parent_vj) json_decref(parent_vj);
            json_decref(vj);
            return -1;
        }
        if (!stamp_ok) write_asset_stamp(plan.assets_index_id, total_objs, total_bytes);
    }

    // 4. Construct JVM + Minecraft argv
    int n = 0;
    int eff_ram_mb = cfg.ram_mb;
    int hole_mb = query_max_lazy_hole_mb();
    if (hole_mb >= 672 && eff_ram_mb + 160 > hole_mb) {
        eff_ram_mb = (hole_mb - 160) & ~15;
        if (eff_ram_mb < 512) eff_ram_mb = 512;
        lx_logf("launcher: capped -Xmx %dm -> %dm to fit %d MiB lazy stack hole (160 MiB JIT/startup reserve)\n",
                cfg.ram_mb, eff_ram_mb, hole_mb);
    }
    char xmx[32]; snprintf(xmx, sizeof xmx, "-Xmx%dm", eff_ram_mb);
    char xms[32]; snprintf(xms, sizeof xms, "-Xms%dm", eff_ram_mb >= 640 ? 192 : 128);
    lx_logf("launcher: version=%s effective_heap=%d MiB (configured %d MiB, stack_hole %d MiB) xms=%s xmx=%s\n",
            v->id, eff_ram_mb, cfg.ram_mb, hole_mb, xms, xmx);
    lx_log_flush();
    push_arg(out_argv, &n, max_args, strdup("/jre/bin/java"));
    push_arg(out_argv, &n, max_args, strdup("-Djava.home=/jre"));
    push_arg(out_argv, &n, max_args, strdup("-Djava.io.tmpdir=/tmp"));
    push_arg(out_argv, &n, max_args, strdup("-Duser.home=/"));
    push_arg(out_argv, &n, max_args, strdup("-Djava.awt.headless=true"));
    push_arg(out_argv, &n, max_args, strdup("-Dorg.lwjgl.librarypath=/jre/lib"));
    push_arg(out_argv, &n, max_args, strdup("-Djava.library.path=/jre/lib"));
    push_arg(out_argv, &n, max_args, strdup("-Dorg.lwjgl.system.allocator=system"));
    push_arg(out_argv, &n, max_args, strdup("-Dorg.lwjgl.util.NoChecks=true"));
    if (plan.lwjgl_generation >= 3) {
        push_arg(out_argv, &n, max_args, strdup("-Dorg.lwjgl.sdl.libname=libglfw.so"));
        push_arg(out_argv, &n, max_args, strdup("-Dorg.lwjgl.shaderc.libname=libglfw.so"));
        push_arg(out_argv, &n, max_args, strdup("-Dorg.lwjgl.spvc.libname=libglfw.so"));
        push_arg(out_argv, &n, max_args, strdup("-Djna.boot.library.name=glfw"));
        push_arg(out_argv, &n, max_args, strdup("-Djna.boot.library.path=/jre/lib"));
        push_arg(out_argv, &n, max_args, strdup("-Djna.nounpack=true"));
        push_arg(out_argv, &n, max_args, strdup("-Djna.nosys=false"));
    }
    push_arg(out_argv, &n, max_args, strdup("-Djava.net.preferIPv4Stack=true"));
    if (fabric_profile) {
        char mods_arg[256];
        snprintf(mods_arg, sizeof mods_arg, "-Dfabric.modsFolder=%s", mods_linux);
        push_arg(out_argv, &n, max_args, strdup(mods_arg));
    }
    push_arg(out_argv, &n, max_args, strdup(xms));
    push_arg(out_argv, &n, max_args, strdup(xmx));
    char aot_host[512];
    snprintf(aot_host, sizeof aot_host, LX_ROOT "/aot/%s.aot", v->id);
    if (access(aot_host, F_OK) == 0) {
        char aot_arg[256];
        snprintf(aot_arg, sizeof aot_arg, "-XX:AOTCache=/aot/%s.aot", v->id);
        lx_logf("launcher: using AOT cache /aot/%s.aot\n", v->id);
        push_arg(out_argv, &n, max_args, strdup(aot_arg));
    }
    push_arg(out_argv, &n, max_args, strdup("-XX:NewRatio=2"));
    push_arg(out_argv, &n, max_args, strdup("-XX:SurvivorRatio=6"));
    push_arg(out_argv, &n, max_args, strdup("-XX:+UnlockDiagnosticVMOptions"));
    push_arg(out_argv, &n, max_args, strdup("-XX:+UnlockExperimentalVMOptions"));
    push_arg(out_argv, &n, max_args, strdup("-XX:+DisableExplicitGC"));
    push_arg(out_argv, &n, max_args, strdup("-XX:CICompilerCount=2"));
    push_arg(out_argv, &n, max_args, strdup("-XX:+UseSIMDForMemoryOps"));
    push_arg(out_argv, &n, max_args, strdup("-XX:+OptimizeStringConcat"));
    push_arg(out_argv, &n, max_args, strdup("-XX:-ImplicitNullChecks"));
    push_arg(out_argv, &n, max_args, strdup("-XX:-UseFastJNIAccessors"));
    push_arg(out_argv, &n, max_args, strdup("-XX:-SegmentedCodeCache"));
    push_arg(out_argv, &n, max_args, strdup("-XX:ReservedCodeCacheSize=64m"));
    push_arg(out_argv, &n, max_args, strdup("-XX:-UseCompressedClassPointers"));
    push_arg(out_argv, &n, max_args, strdup("-XX:-UseCompactObjectHeaders"));
    if (cfg.gc_mode == 2) {
        push_arg(out_argv, &n, max_args, strdup("-XX:+UseG1GC"));
        push_arg(out_argv, &n, max_args, strdup("-XX:MaxGCPauseMillis=20"));
        push_arg(out_argv, &n, max_args, strdup("-XX:G1HeapRegionSize=4m"));
        push_arg(out_argv, &n, max_args, strdup("-XX:ConcGCThreads=1"));
        push_arg(out_argv, &n, max_args, strdup("-XX:ParallelGCThreads=2"));
        push_arg(out_argv, &n, max_args, strdup("-XX:+ParallelRefProcEnabled"));
        push_arg(out_argv, &n, max_args, strdup("-XX:+UseStringDeduplication"));
    } else if (cfg.gc_mode == 1) {
        push_arg(out_argv, &n, max_args, strdup("-XX:+UseParallelGC"));
        push_arg(out_argv, &n, max_args, strdup("-XX:ParallelGCThreads=2"));
    } else {
        push_arg(out_argv, &n, max_args, strdup("-XX:+UseSerialGC"));
    }
    push_arg(out_argv, &n, max_args, strdup("-XX:MinHeapFreeRatio=20"));
    push_arg(out_argv, &n, max_args, strdup("-XX:MaxHeapFreeRatio=50"));
    push_arg(out_argv, &n, max_args, strdup("-XX:-VMContinuations"));
    if (lx_perf_enabled)
        push_arg(out_argv, &n, max_args, strdup("-Xlog:gc,safepoint=info:stdout:uptimemillis,tags"));

    for (int i = 0; i < plan.njvm_args && n < max_args - 4; i++)
        push_arg(out_argv, &n, max_args, strdup(plan.jvm_args[i]));
    if (game_cp) {
        push_arg(out_argv, &n, max_args, game_cp);
        game_cp = NULL;
    }
    int use_preload = 0;
    if (!legacy && !legacy_mode[0] && !fabric_profile && plan.lwjgl_generation >= 3) {
        const char *preload_rel = "/legacy/preload.jar";
        char preload_host[512];
        snprintf(preload_host, sizeof preload_host, "%s%s", LX_ROOT, preload_rel);
        mkdirs_parent(preload_host);
        FILE *pf = fopen(preload_host, "wb");
        if (pf) {
            int pfail = fwrite(preload_bin, 1, preload_bin_size, pf) != preload_bin_size;
            pfail |= fclose(pf) != 0;
            if (!pfail) {
                size_t cur_len = strlen(cp);
                size_t pneed = cur_len + 1 + strlen(preload_rel) + 1;
                if (pneed > cp_cap) {
                    size_t ncap = pneed + 1024;
                    char *np = realloc(cp, ncap);
                    if (np) {
                        cp = np;
                        cp_cap = ncap;
                    }
                }
                if (pneed <= cp_cap) {
                    snprintf(cp + cur_len, cp_cap - cur_len, ":%s", preload_rel);
                    use_preload = 1;
                }
            }
        }
    }

    push_arg(out_argv, &n, max_args, cp);
    cp = NULL;

    if (legacy) {
        char height[16];
        int requested = game_heights[cfg.video_mode];
        if (requested == 0)
            requested = appletGetOperationMode() == AppletOperationMode_Console ? 720 : 540;
        snprintf(height, sizeof height, "%d", requested);
        push_arg(out_argv, &n, max_args, strdup("net.mcnx.legacy.Launch"));
        push_arg(out_argv, &n, max_args, strdup("/versions/1.5.2/1.5.2.jar"));
        push_arg(out_argv, &n, max_args, strdup(LEGACY_UTIL));
        push_arg(out_argv, &n, max_args, strdup(LEGACY_DIRECTORY));
        push_arg(out_argv, &n, max_args, strdup(cfg.username));
        push_arg(out_argv, &n, max_args, strdup(height));
        if (n < max_args) out_argv[n] = NULL;
        lx_logf("launcher: launch prepared version=%s profile=legacy-1.5.2; transition to JVM initialization\n", v->id);
        lx_log_flush();
        free(game_cp);
        lx_plan_free(&plan);
        json_decref(aij);
        if (parent_vj) json_decref(parent_vj);
        json_decref(vj);
        return n;
    }

    if (legacy_mode[0]) {
        char width_s[16], height_s[16];
        int requested = game_heights[cfg.video_mode];
        if (requested == 0)
            requested = appletGetOperationMode() == AppletOperationMode_Console ? 720 : 540;
        int height = requested;
        int width = height * 16 / 9;
        snprintf(width_s, sizeof width_s, "%d", width);
        snprintf(height_s, sizeof height_s, "%d", height);
        if (!strcmp(legacy_mode, "main")) {
            push_arg(out_argv, &n, max_args, strdup("net.mcnx.legacy.Launch"));
            push_arg(out_argv, &n, max_args, strdup("main"));
            push_arg(out_argv, &n, max_args, strdup(plan.main_class));
            push_arg(out_argv, &n, max_args, strdup(plan.client_path));
            push_arg(out_argv, &n, max_args, strdup(plan.game_dir));
            push_arg(out_argv, &n, max_args, strdup(width_s));
            push_arg(out_argv, &n, max_args, strdup(height_s));
            for (int i = 0; i < plan.ngame_args && n < max_args - 1; i++)
                push_arg(out_argv, &n, max_args, strdup(plan.game_args[i]));
        } else if (!strcmp(legacy_mode, "rubydung")) {
            push_arg(out_argv, &n, max_args, strdup("net.mcnx.legacy.Launch"));
            push_arg(out_argv, &n, max_args, strdup("rubydung"));
            push_arg(out_argv, &n, max_args, strdup(plan.main_class));
            push_arg(out_argv, &n, max_args, strdup(plan.client_path));
            push_arg(out_argv, &n, max_args, strdup(plan.game_dir));
        } else if (!strcmp(legacy_mode, "headless")) {
            push_arg(out_argv, &n, max_args, strdup("net.mcnx.legacy.Launch"));
            push_arg(out_argv, &n, max_args, strdup("headless"));
            push_arg(out_argv, &n, max_args, strdup("net.minecraft.client.Minecraft"));
            push_arg(out_argv, &n, max_args, strdup(plan.client_path));
            push_arg(out_argv, &n, max_args, strdup(plan.game_dir));
            push_arg(out_argv, &n, max_args, strdup(width_s));
            push_arg(out_argv, &n, max_args, strdup(height_s));
            push_arg(out_argv, &n, max_args, strdup(cfg.username));
        }
        if (n < max_args) out_argv[n] = NULL;
        lx_logf("launcher: launch prepared version=%s profile=legacy-%s; transition to JVM initialization\n",
                v->id, legacy_mode);
        lx_log_flush();
        lx_plan_free(&plan);
        json_decref(aij);
        if (parent_vj) json_decref(parent_vj);
        json_decref(vj);
        return n;
    }

    if (use_preload) {
        push_arg(out_argv, &n, max_args, strdup("net.mcnx.Preload"));
    }
    push_arg(out_argv, &n, max_args, strdup(plan.main_class));
    for (int i = 0; i < plan.ngame_args && n < max_args - 1; i++)
        push_arg(out_argv, &n, max_args, strdup(plan.game_args[i]));
    if (n < max_args) out_argv[n] = NULL;
    lx_logf("launcher: launch prepared version=%s profile=%s mainClass=%s argc=%d; transition to JVM initialization\n",
            v->id, fabric_profile ? "fabric" : "vanilla", plan.main_class, n);
    lx_log_flush();
    lx_plan_free(&plan);
    json_decref(aij);
    if (parent_vj) json_decref(parent_vj);
    json_decref(vj);
    return n;
}

static void edit_username_kbd(void) {
    SwkbdConfig kbd;
    char out[32] = "";
    if (R_SUCCEEDED(swkbdCreate(&kbd, 0))) {
        swkbdConfigMakePresetDefault(&kbd);
        swkbdConfigSetInitialText(&kbd, cfg.username);
        swkbdConfigSetGuideText(&kbd, "Minecraft Username");
        if (R_SUCCEEDED(swkbdShow(&kbd, out, sizeof out)) && out[0]) {
            snprintf(cfg.username, sizeof cfg.username, "%s", out);
            save_cfg();
        }
        swkbdClose(&kbd);
    }
}

static int install_fabric_for_version(const McVer *v, char *out_id, size_t id_cap, char *err, size_t err_cap) {
    if (!v || !v->id[0]) {
        snprintf(err, err_cap, "No version selected");
        return -1;
    }
    if (strncmp(v->id, "fabric-", 7) == 0) {
        snprintf(err, err_cap, "Already a Fabric profile");
        return -1;
    }

    render_progress_screen("Install Fabric Loader", "Querying meta.fabricmc.net...", 1, 2, 0, 0);
    char url[512];
    snprintf(url, sizeof url, "https://meta.fabricmc.net/v2/versions/loader/%s", v->id);
    MemBuf mb = {0};
    if (download_to_mem(url, &mb, NULL) != 0) {
        snprintf(err, err_cap, "Failed to query Fabric Meta for %s", v->id);
        return -1;
    }
    json_error_t jerr;
    json_t *arr = json_loads(mb.data, 0, &jerr);
    free(mb.data);
    if (!arr || !json_is_array(arr) || json_array_size(arr) == 0) {
        if (arr) json_decref(arr);
        snprintf(err, err_cap, "No Fabric Loader available for %s", v->id);
        return -1;
    }
    json_t *first = json_array_get(arr, 0);
    const char *loader_ver = json_string_value(json_object_get(json_object_get(first, "loader"), "version"));
    char lver[64] = "";
    if (loader_ver && loader_ver[0]) snprintf(lver, sizeof lver, "%s", loader_ver);
    json_decref(arr);
    if (!lver[0]) {
        snprintf(err, err_cap, "Missing Fabric loader version");
        return -1;
    }

    render_progress_screen("Install Fabric Loader", "Downloading Fabric profile JSON...", 2, 2, 0, 0);
    snprintf(url, sizeof url, "https://meta.fabricmc.net/v2/versions/loader/%s/%s/profile/json", v->id, lver);
    memset(&mb, 0, sizeof mb);
    if (download_to_mem(url, &mb, NULL) != 0) {
        snprintf(err, err_cap, "Failed to download Fabric profile JSON");
        return -1;
    }
    json_t *prof = json_loads(mb.data, 0, &jerr);
    free(mb.data);
    if (!prof || !json_is_object(prof)) {
        if (prof) json_decref(prof);
        snprintf(err, err_cap, "Invalid Fabric profile JSON");
        return -1;
    }

    snprintf(out_id, id_cap, "fabric-%.55s", v->id);
    json_object_set_new(prof, "id", json_string(out_id));

    char path[512];
    snprintf(path, sizeof path, LX_ROOT "/versions/%s/%s.json", out_id, out_id);
    mkdirs_parent(path);
    int rc = json_dump_file(prof, path, JSON_INDENT(2));
    json_decref(prof);
    if (rc != 0) {
        snprintf(err, err_cap, "Failed to write %.230s", path);
        return -1;
    }
    lx_logf("launcher: installed Fabric profile %s (loader %s)\n", out_id, lver);
    lx_log_flush();
    return 0;
}

// --- Mod Manager (Local Mods + Modrinth Fabric Browser) ---
typedef struct {
    char name[160];
    long long size;
    int enabled;
} LocalMod;

typedef struct {
    char slug[96];
    char title[96];
    char desc[160];
    long long downloads;
} MrMod;

static void url_encode(const char *src, char *dst, size_t cap) {
    static const char hex[] = "0123456789ABCDEF";
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 4 < cap; i++) {
        unsigned char c = (unsigned char)src[i];
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            dst[j++] = (char)c;
        } else {
            dst[j++] = '%';
            dst[j++] = hex[c >> 4];
            dst[j++] = hex[c & 15];
        }
    }
    dst[j] = 0;
}

static int substr_ci(const char *hay, const char *needle) {
    if (!*needle) return 1;
    for (; *hay; hay++) {
        size_t i = 0;
        while (needle[i] && tolower((unsigned char)hay[i]) == tolower((unsigned char)needle[i])) i++;
        if (!needle[i]) return 1;
    }
    return 0;
}

static int cmp_local_mod(const void *a, const void *b) {
    return strcasecmp(((const LocalMod *)a)->name, ((const LocalMod *)b)->name);
}

static int scan_local_mods(const char *dir, LocalMod *out, int max_out) {
    mkdir(dir, 0777);
    DIR *d = opendir(dir);
    if (!d) return 0;
    int n = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && n < max_out) {
        const char *fn = de->d_name;
        size_t len = strlen(fn);
        int en = -1;
        if (len > 4 && !strcasecmp(fn + len - 4, ".jar")) en = 1;
        else if (len > 13 && !strcasecmp(fn + len - 13, ".jar.disabled")) en = 0;
        if (en < 0) continue;
        char full[1024];
        snprintf(full, sizeof full, "%.700s/%.200s", dir, fn);
        struct stat st;
        if (stat(full, &st) != 0 || S_ISDIR(st.st_mode)) continue;
        snprintf(out[n].name, sizeof out[n].name, "%s", fn);
        out[n].size = (long long)st.st_size;
        out[n].enabled = en;
        n++;
    }
    closedir(d);
    if (n > 1) qsort(out, (size_t)n, sizeof *out, cmp_local_mod);
    return n;
}

static int modrinth_fetch_search(const char *url, const char *detail, MrMod *out, int max_out,
                                 char *err, size_t err_cap) {
    render_progress_screen("Modrinth", detail, 0, 0, 0, 0);
    MemBuf mb = {0};
    if (download_to_mem(url, &mb, NULL) != 0) {
        snprintf(err, err_cap, "Failed to query api.modrinth.com");
        return -1;
    }
    json_error_t jerr;
    json_t *root = json_loads(mb.data, 0, &jerr);
    free(mb.data);
    if (!root || !json_is_object(root)) {
        if (root) json_decref(root);
        snprintf(err, err_cap, "Invalid Modrinth search JSON");
        return -1;
    }
    json_t *hits = json_object_get(root, "hits");
    int count = 0;
    size_t nh = json_array_size(hits);
    for (size_t i = 0; i < nh && count < max_out; i++) {
        json_t *h = json_array_get(hits, i);
        const char *slug = json_string_value(json_object_get(h, "slug"));
        const char *title = json_string_value(json_object_get(h, "title"));
        const char *desc = json_string_value(json_object_get(h, "description"));
        if (!slug || !title) continue;
        snprintf(out[count].slug, sizeof out[count].slug, "%s", slug);
        snprintf(out[count].title, sizeof out[count].title, "%s", title);
        snprintf(out[count].desc, sizeof out[count].desc, "%s", desc ? desc : "");
        out[count].downloads = json_integer_value(json_object_get(h, "downloads"));
        count++;
    }
    json_decref(root);
    return count;
}

static int fetch_modrinth_mods(const char *mc_ver, const char *query, MrMod *out, int max_out, char *err, size_t err_cap) {
    char ev[128], eq[256], url[1024];
    url_encode(mc_ver, ev, sizeof ev);
    if (query && query[0]) {
        url_encode(query, eq, sizeof eq);
        snprintf(url, sizeof url,
                 "https://api.modrinth.com/v2/search?limit=%d&index=downloads"
                 "&facets=%%5B%%5B%%22project_type%%3Amod%%22%%5D%%2C%%5B%%22categories%%3Afabric%%22%%5D%%2C%%5B%%22versions%%3A%s%%22%%5D%%5D"
                 "&query=%s", max_out, ev, eq);
    } else {
        snprintf(url, sizeof url,
                 "https://api.modrinth.com/v2/search?limit=%d&index=downloads"
                 "&facets=%%5B%%5B%%22project_type%%3Amod%%22%%5D%%2C%%5B%%22categories%%3Afabric%%22%%5D%%2C%%5B%%22versions%%3A%s%%22%%5D%%5D",
                 max_out, ev);
    }
    return modrinth_fetch_search(url, query && query[0] ? query : "Loading popular Fabric mods...",
                                 out, max_out, err, err_cap);
}

static int fetch_modrinth_shaders(const char *query, MrMod *out, int max_out, char *err, size_t err_cap) {
    char eq[256], url[1024];
    int has_q = query && query[0];
    if (has_q) url_encode(query, eq, sizeof eq);
    if (has_q) {
        snprintf(url, sizeof url,
                 "https://api.modrinth.com/v2/search?limit=%d&index=downloads"
                 "&facets=%%5B%%5B%%22project_type%%3Ashader%%22%%5D%%2C%%5B%%22categories%%3Airis%%22%%5D%%5D&query=%s",
                 max_out, eq);
    } else {
        snprintf(url, sizeof url,
                 "https://api.modrinth.com/v2/search?limit=%d&index=downloads"
                 "&facets=%%5B%%5B%%22project_type%%3Ashader%%22%%5D%%2C%%5B%%22categories%%3Airis%%22%%5D%%5D",
                 max_out);
    }
    int count = modrinth_fetch_search(url, has_q ? query : "Loading popular Iris shaderpacks...",
                                      out, max_out, err, err_cap);
    if (count != 0) return count;
    if (has_q) {
        snprintf(url, sizeof url,
                 "https://api.modrinth.com/v2/search?limit=%d&index=downloads"
                 "&facets=%%5B%%5B%%22project_type%%3Ashader%%22%%5D%%5D&query=%s", max_out, eq);
    } else {
        snprintf(url, sizeof url,
                 "https://api.modrinth.com/v2/search?limit=%d&index=downloads"
                 "&facets=%%5B%%5B%%22project_type%%3Ashader%%22%%5D%%5D", max_out);
    }
    return modrinth_fetch_search(url, has_q ? query : "Loading popular shaderpacks...",
                                 out, max_out, err, err_cap);
}

static int gv_matches_prefix(const char *gv, const char *mc_ver) {
    if (!gv || !mc_ver) return 0;
    size_t n = strlen(mc_ver);
    return strncmp(gv, mc_ver, n) == 0 && (gv[n] == 0 || gv[n] == '.');
}

typedef struct {
    char dep_ver_id[64];
    char mc_ver[64];
    int result;
} ModrinthDepVerCache;

static ModrinthDepVerCache modrinth_dep_ver_cache[8];
static int modrinth_dep_ver_cache_next;

static int modrinth_dep_ver_supports_mc(const char *dep_ver_id, const char *mc_ver) {
    if (!dep_ver_id || !dep_ver_id[0]) return 1;
    for (int i = 0; i < 8; i++) {
        if (modrinth_dep_ver_cache[i].dep_ver_id[0] &&
            !strcmp(modrinth_dep_ver_cache[i].dep_ver_id, dep_ver_id) &&
            !strcmp(modrinth_dep_ver_cache[i].mc_ver, mc_ver))
            return modrinth_dep_ver_cache[i].result;
    }
    char evid[192], url[512];
    url_encode(dep_ver_id, evid, sizeof evid);
    snprintf(url, sizeof url, "https://api.modrinth.com/v2/version/%s", evid);
    int result = 1;
    MemBuf mb = {0};
    if (download_to_mem(url, &mb, NULL) == 0) {
        json_error_t jerr;
        json_t *root = json_loads(mb.data, 0, &jerr);
        free(mb.data);
        if (root && json_is_object(root)) {
            result = 0;
            json_t *gvs = json_object_get(root, "game_versions");
            size_t ng = json_array_size(gvs);
            for (size_t i = 0; i < ng; i++) {
                const char *gv = json_string_value(json_array_get(gvs, i));
                if (gv && !strcmp(gv, mc_ver)) { result = 1; break; }
            }
        }
        if (root) json_decref(root);
    }
    int slot = modrinth_dep_ver_cache_next;
    modrinth_dep_ver_cache_next = (modrinth_dep_ver_cache_next + 1) % 8;
    snprintf(modrinth_dep_ver_cache[slot].dep_ver_id, sizeof modrinth_dep_ver_cache[slot].dep_ver_id,
             "%s", dep_ver_id);
    snprintf(modrinth_dep_ver_cache[slot].mc_ver, sizeof modrinth_dep_ver_cache[slot].mc_ver,
             "%s", mc_ver);
    modrinth_dep_ver_cache[slot].result = result;
    return result;
}

static int modrinth_ver_deps_compat(json_t *ver_obj, const char *mc_ver) {
    if (!ver_obj || !json_is_object(ver_obj)) return 1;
    json_t *deps = json_object_get(ver_obj, "dependencies");
    if (!json_is_array(deps)) return 1;
    size_t nd = json_array_size(deps);
    for (size_t i = 0; i < nd; i++) {
        json_t *d = json_array_get(deps, i);
        if (!json_is_object(d)) continue;
        const char *dtype = json_string_value(json_object_get(d, "dependency_type"));
        const char *dvid = json_string_value(json_object_get(d, "version_id"));
        if (dtype && !strcmp(dtype, "required") && dvid && dvid[0] &&
            !modrinth_dep_ver_supports_mc(dvid, mc_ver))
            return 0;
    }
    return 1;
}

static int install_modrinth_mod_rec(const char *slug_or_id, const char *pinned_ver_id, const char *mc_ver, int depth,
                                    const char *mods_host, char *out_file, size_t file_cap,
                                    int *out_deps_installed, char *err, size_t err_cap) {
    static char visited[32][64];
    static int n_visited;
    if (depth == 0) n_visited = 0;
    for (int i = 0; i < n_visited; i++)
        if (!strcmp(visited[i], slug_or_id)) return 0;
    if (n_visited < 32) snprintf(visited[n_visited++], sizeof visited[0], "%.63s", slug_or_id);
    char eslug[192], ev[128], url[512], evid[192];
    url_encode(slug_or_id, eslug, sizeof eslug);
    url_encode(mc_ver, ev, sizeof ev);
    render_progress_screen(depth == 0 ? "Install Mod" : "Install Dependency", slug_or_id, 0, 0, 0, 0);
    MemBuf mb = {0};
    json_error_t jerr;
    json_t *root_json = NULL;
    json_t *ver_obj = NULL;

    if (pinned_ver_id && pinned_ver_id[0]) {
        url_encode(pinned_ver_id, evid, sizeof evid);
        snprintf(url, sizeof url, "https://api.modrinth.com/v2/version/%s", evid);
        if (download_to_mem(url, &mb, NULL) == 0) {
            root_json = json_loads(mb.data, 0, &jerr);
            free(mb.data);
            if (root_json && json_is_object(root_json)) ver_obj = root_json;
        }
    } else {
        snprintf(url, sizeof url,
                 "https://api.modrinth.com/v2/project/%s/version?loaders=%%5B%%22fabric%%22%%5D&game_versions=%%5B%%22%s%%22%%5D",
                 eslug, ev);
        if (download_to_mem(url, &mb, NULL) == 0) {
            root_json = json_loads(mb.data, 0, &jerr);
            free(mb.data);
        }
        if (root_json && json_is_array(root_json) && json_array_size(root_json) > 0) {
            size_t nv = json_array_size(root_json);
            for (size_t i = 0; i < nv && i < 10; i++) {
                json_t *v = json_array_get(root_json, i);
                if (v && modrinth_ver_deps_compat(v, mc_ver)) {
                    ver_obj = v;
                    break;
                }
            }
            if (!ver_obj) ver_obj = json_array_get(root_json, 0);
        } else {
            if (root_json) { json_decref(root_json); root_json = NULL; }
            memset(&mb, 0, sizeof mb);
            snprintf(url, sizeof url,
                     "https://api.modrinth.com/v2/project/%s/version?loaders=%%5B%%22fabric%%22%%5D",
                     eslug);
            if (download_to_mem(url, &mb, NULL) == 0) {
                root_json = json_loads(mb.data, 0, &jerr);
                free(mb.data);
                if (root_json && json_is_array(root_json)) {
                    size_t nv = json_array_size(root_json);
                    for (size_t i = 0; i < nv && !ver_obj; i++) {
                        json_t *v = json_array_get(root_json, i);
                        json_t *gvs = json_object_get(v, "game_versions");
                        size_t ng = json_array_size(gvs);
                        for (size_t j = 0; j < ng; j++) {
                            if (gv_matches_prefix(json_string_value(json_array_get(gvs, j)), mc_ver)) {
                                ver_obj = v;
                                break;
                            }
                        }
                    }
                }
            }
        }
    }

    if (!ver_obj) {
        if (root_json) json_decref(root_json);
        snprintf(err, err_cap, "No Fabric build of %s for %s", slug_or_id, mc_ver);
        return -1;
    }

    json_t *files = json_object_get(ver_obj, "files");
    json_t *chosen = NULL;
    size_t nf = json_array_size(files);
    for (size_t i = 0; i < nf; i++) {
        json_t *f = json_array_get(files, i);
        if (json_is_true(json_object_get(f, "primary"))) { chosen = f; break; }
    }
    if (!chosen && nf > 0) chosen = json_array_get(files, 0);
    const char *fname = chosen ? json_string_value(json_object_get(chosen, "filename")) : NULL;
    const char *furl = chosen ? json_string_value(json_object_get(chosen, "url")) : NULL;
    if (!fname || !furl || !fname[0] || !furl[0]) {
        if (root_json) json_decref(root_json);
        snprintf(err, err_cap, "Missing mod file URL");
        return -1;
    }

    if (out_file && file_cap > 0) snprintf(out_file, file_cap, "%s", fname);
    char fname_copy[160], furl_copy[512], dst[1024];
    snprintf(fname_copy, sizeof fname_copy, "%.159s", fname);
    snprintf(furl_copy, sizeof furl_copy, "%.511s", furl);
    snprintf(dst, sizeof dst, "%.700s/%.200s", mods_host, fname_copy);

    int downloaded = 0;
    if (!file_exists_nonempty(dst, 0)) {
        int rc = download_file(furl_copy, dst, depth == 0 ? "Downloading Mod" : "Downloading Dependency",
                               fname_copy, 1, 1);
        if (rc != 0) {
            if (root_json) json_decref(root_json);
            snprintf(err, err_cap, rc == -2 ? "Cancelled" : "Download failed");
            return -1;
        }
        downloaded = 1;
        lx_logf("launcher: installed mod %s (%s)\n", fname_copy, mc_ver);
        lx_log_flush();
    }
    if (depth > 0 && downloaded && out_deps_installed) (*out_deps_installed)++;

    json_t *meta = load_mods_meta(mods_host);
    const char *old_name = json_string_value(json_object_get(meta, slug_or_id));
    if (old_name && old_name[0] && strcmp(old_name, fname_copy) != 0) {
        char old_path[1024], old_dis[1100];
        snprintf(old_path, sizeof old_path, "%.700s/%.200s", mods_host, old_name);
        snprintf(old_dis, sizeof old_dis, "%.1024s.disabled", old_path);
        unlink(old_path);
        unlink(old_dis);
        lx_logf("launcher: removed old mod file %s\n", old_name);
    }
    json_object_set_new(meta, slug_or_id, json_string(fname_copy));
    save_mods_meta(mods_host, meta);
    json_decref(meta);

    if (depth < 2) {
        json_t *deps = json_object_get(ver_obj, "dependencies");
        size_t nd = json_array_size(deps);
        for (size_t i = 0; i < nd; i++) {
            json_t *d = json_array_get(deps, i);
            const char *dtype = json_string_value(json_object_get(d, "dependency_type"));
            const char *dpid = json_string_value(json_object_get(d, "project_id"));
            const char *dvid = json_string_value(json_object_get(d, "version_id"));
            if (dtype && !strcmp(dtype, "required") && dpid && dpid[0]) {
                char derr[128] = "";
                if (install_modrinth_mod_rec(dpid, dvid, mc_ver, depth + 1, mods_host, NULL, 0,
                                             out_deps_installed, derr, sizeof derr) != 0) {
                    lx_logf("launcher: dep %s failed: %s\n", dpid, derr);
                }
            }
        }
    }

    if (root_json) json_decref(root_json);
    return 0;
}

static int install_modrinth_shader(const char *slug, char *out_file, size_t file_cap, char *err, size_t err_cap) {
    char eslug[192], url[512];
    url_encode(slug, eslug, sizeof eslug);
    snprintf(url, sizeof url, "https://api.modrinth.com/v2/project/%s/version", eslug);
    render_progress_screen("Install Shader", slug, 0, 0, 0, 0);
    MemBuf mb = {0};
    if (download_to_mem(url, &mb, NULL) != 0) {
        snprintf(err, err_cap, "Failed to query shader versions");
        return -1;
    }
    json_error_t jerr;
    json_t *arr = json_loads(mb.data, 0, &jerr);
    free(mb.data);
    json_t *ver_obj = NULL;
    if (arr && json_is_array(arr) && json_array_size(arr) > 0) ver_obj = json_array_get(arr, 0);
    if (!ver_obj) {
        if (arr) json_decref(arr);
        snprintf(err, err_cap, "No downloadable shaderpack found");
        return -1;
    }
    json_t *files = json_object_get(ver_obj, "files");
    json_t *chosen = NULL;
    size_t nf = json_array_size(files);
    for (size_t i = 0; i < nf; i++) {
        json_t *f = json_array_get(files, i);
        if (json_is_true(json_object_get(f, "primary"))) { chosen = f; break; }
    }
    if (!chosen && nf > 0) chosen = json_array_get(files, 0);
    const char *fname = chosen ? json_string_value(json_object_get(chosen, "filename")) : NULL;
    const char *furl = chosen ? json_string_value(json_object_get(chosen, "url")) : NULL;
    if (!fname || !furl || !fname[0] || !furl[0]) {
        json_decref(arr);
        snprintf(err, err_cap, "Missing shaderpack file URL");
        return -1;
    }
    char fname_copy[160], furl_copy[512], dst[1024];
    snprintf(fname_copy, sizeof fname_copy, "%.159s", fname);
    snprintf(furl_copy, sizeof furl_copy, "%.511s", furl);
    snprintf(dst, sizeof dst, LX_ROOT "/shaderpacks/%.200s", fname_copy);
    mkdir(LX_ROOT "/shaderpacks", 0777);
    if (!file_exists_nonempty(dst, 0)) {
        int rc = download_file(furl_copy, dst, "Downloading Shaderpack", fname_copy, 1, 1);
        if (rc != 0) {
            json_decref(arr);
            snprintf(err, err_cap, rc == -2 ? "Cancelled" : "Download failed");
            return -1;
        }
    }
    if (out_file && file_cap > 0) snprintf(out_file, file_cap, "%s", fname_copy);
    json_t *meta = load_shaders_meta();
    const char *old_name = json_string_value(json_object_get(meta, slug));
    if (old_name && old_name[0] && strcmp(old_name, fname_copy) != 0) {
        char old_path[1024];
        snprintf(old_path, sizeof old_path, LX_ROOT "/shaderpacks/%.200s", old_name);
        unlink(old_path);
    }
    json_object_set_new(meta, slug, json_string(fname_copy));
    save_shaders_meta(meta);
    json_decref(meta);
    lx_logf("launcher: installed shaderpack %s (%s)\n", fname_copy, slug);
    lx_log_flush();
    json_decref(arr);
    return 0;
}

static void iris_cfg_append(char *out, size_t cap, size_t *len, const char *s) {
    size_t l = strlen(s);
    if (*len >= cap - 1) return;
    if (*len + l > cap - 1) l = cap - 1 - *len;
    memcpy(out + *len, s, l);
    *len += l;
    out[*len] = 0;
}

static void iris_properties_update(const char *shaderpack, int force_max_shadow) {
    const char *path = LX_ROOT "/config/iris.properties";
    mkdirs_parent(path);
    char old[16384];
    size_t oldlen = 0;
    FILE *f = fopen(path, "rb");
    if (f) {
        oldlen = fread(old, 1, sizeof old - 1, f);
        fclose(f);
    }
    old[oldlen] = 0;
    char out[20480];
    size_t olen = 0;
    out[0] = 0;
    int seen_sp = 0, seen_ms = 0;
    if (oldlen == 0) {
        iris_cfg_append(out, sizeof out, &olen, "enableShaders=true\n");
        iris_cfg_append(out, sizeof out, &olen, "maxShadowRenderDistance=4\n");
        if (shaderpack && shaderpack[0]) {
            char line[256];
            snprintf(line, sizeof line, "shaderPack=%.200s\n", shaderpack);
            iris_cfg_append(out, sizeof out, &olen, line);
        }
    } else {
        const char *p = old;
        while (*p) {
            const char *nl = strchr(p, '\n');
            size_t l = nl ? (size_t)(nl - p) : strlen(p);
            if (l > 0 && p[l - 1] == '\r') l--;
            if (l > 511) l = 511;
            char line[512];
            memcpy(line, p, l);
            line[l] = 0;
            if (!strncmp(line, "shaderPack=", 11)) {
                seen_sp = 1;
                const char *val = line + 11;
                if (shaderpack && shaderpack[0] && !val[0]) {
                    char nl2[256];
                    snprintf(nl2, sizeof nl2, "shaderPack=%.200s\n", shaderpack);
                    iris_cfg_append(out, sizeof out, &olen, nl2);
                } else {
                    iris_cfg_append(out, sizeof out, &olen, line);
                    iris_cfg_append(out, sizeof out, &olen, "\n");
                }
            } else if (!strncmp(line, "maxShadowRenderDistance=", 24)) {
                seen_ms = 1;
                if (force_max_shadow) iris_cfg_append(out, sizeof out, &olen, "maxShadowRenderDistance=4\n");
                else {
                    iris_cfg_append(out, sizeof out, &olen, line);
                    iris_cfg_append(out, sizeof out, &olen, "\n");
                }
            } else {
                iris_cfg_append(out, sizeof out, &olen, line);
                iris_cfg_append(out, sizeof out, &olen, "\n");
            }
            p = nl ? nl + 1 : p + strlen(p);
        }
        if (!seen_sp && shaderpack && shaderpack[0]) {
            char line[256];
            snprintf(line, sizeof line, "shaderPack=%.200s\n", shaderpack);
            iris_cfg_append(out, sizeof out, &olen, line);
        }
        if (force_max_shadow && !seen_ms)
            iris_cfg_append(out, sizeof out, &olen, "maxShadowRenderDistance=4\n");
    }
    f = fopen(path, "wb");
    if (!f) return;
    fwrite(out, 1, olen, f);
    fclose(f);
}

static int scan_shaderpacks(char (*names)[160], int max_names) {
    mkdir(LX_ROOT "/shaderpacks", 0777);
    DIR *d = opendir(LX_ROOT "/shaderpacks");
    if (!d) return 0;
    int n = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && n < max_names) {
        size_t len = strlen(de->d_name);
        if (len < 5 || strcasecmp(de->d_name + len - 4, ".zip")) continue;
        char full[1024];
        snprintf(full, sizeof full, LX_ROOT "/shaderpacks/%.200s", de->d_name);
        struct stat st;
        if (stat(full, &st) != 0 || S_ISDIR(st.st_mode) || st.st_size <= 0) continue;
        snprintf(names[n], 160, "%.159s", de->d_name);
        n++;
    }
    closedir(d);
    return n;
}

static int shader_installed(const char *slug, json_t *smeta, char (*shader_files)[160], int n_shaders) {
    const char *mapped = smeta ? json_string_value(json_object_get(smeta, slug)) : NULL;
    if (mapped && mapped[0]) {
        for (int i = 0; i < n_shaders; i++)
            if (!strcasecmp(shader_files[i], mapped)) return 1;
    }
    for (int i = 0; i < n_shaders; i++)
        if (substr_ci(shader_files[i], slug)) return 1;
    return 0;
}

static void ensure_sodium_options(void) {
    const char *path = LX_ROOT "/config/sodium-options.json";
    if (access(path, F_OK) == 0) return;
    mkdirs_parent(path);
    FILE *f = fopen(path, "w");
    if (!f) return;
    static const char tuned[] =
        "{\n"
        "  \"performance\": {\n"
        "    \"chunk_builder_threads\": 2,\n"
        "    \"animate_only_visible_textures\": true,\n"
        "    \"use_entity_culling\": true,\n"
        "    \"use_fog_occlusion\": true,\n"
        "    \"use_block_face_culling\": true,\n"
        "    \"use_no_error_g_l_context\": true\n"
        "  },\n"
        "  \"advanced\": {\n"
        "    \"enable_memory_tracing\": false,\n"
        "    \"use_advanced_staging_buffers\": false,\n"
        "    \"cpu_render_ahead_limit\": 2\n"
        "  }\n"
        "}\n";
    fwrite(tuned, 1, sizeof tuned - 1, f);
    fclose(f);
}

static int install_perf_pack(const char *mc_ver, const char *mods_host) {
    static const char *const slugs[6] = {
        "sodium", "lithium", "ferrite-core", "entityculling", "immediatelyfast", "modernfix"
    };
    int ok = 0;
    for (int i = 0; i < 6; i++) {
        char fname[160] = "", err[128] = "";
        if (install_modrinth_mod_rec(slugs[i], NULL, mc_ver, 0, mods_host, fname, sizeof fname,
                                     NULL, err, sizeof err) == 0) ok++;
        else lx_logf("launcher: perf pack %s failed: %s\n", slugs[i], err);
    }
    ensure_sodium_options();
    return ok;
}

static void open_mod_manager(const char *selected_ver_id) {
    char mc_ver[64] = "26.1";
    if (selected_ver_id && selected_ver_id[0]) get_mc_ver_from_id(selected_ver_id, mc_ver, sizeof mc_ver);
    char active_host[600], active_linux[128], write_host[600], write_linux[128];
    resolve_mods_dir(selected_ver_id, 0, active_host, sizeof active_host, active_linux, sizeof active_linux);
    resolve_mods_dir(selected_ver_id, 1, write_host, sizeof write_host, write_linux, sizeof write_linux);

    LocalMod *lmods = calloc(256, sizeof *lmods);
    MrMod *mmods = calloc(30, sizeof *mmods);
    MrMod *smods = calloc(30, sizeof *smods);
    char (*shader_files)[160] = calloc(64, 160);
    if (!lmods || !mmods || !smods || !shader_files) {
        free(lmods); free(mmods); free(smods); free(shader_files);
        return;
    }

    int n_local = scan_local_mods(active_host, lmods, 256);
    json_t *meta = load_mods_meta(active_host);
    json_t *smeta = load_shaders_meta();
    int n_shaders = scan_shaderpacks(shader_files, 64);
    int n_mr = 0, mr_loaded = 0, n_sr = 0, sr_loaded = 0;
    int tab = 0; // 0 = Installed Mods, 1 = Modrinth Mods, 2 = Modrinth Shaders
    int sel[3] = { 0, 0, 0 }, scroll[3] = { 0, 0, 0 };
    char search_q[64] = "";
    char msg[256];
    snprintf(msg, sizeof msg, "Mod Manager for MC %s. Tap tabs/buttons or drag to scroll.", mc_ver);

    TouchState ts = {0};
    int dirty = 1, confirm_del = -1, drag_accum = 0;
    unsigned hold_tick = 0;
    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 down = padGetButtonsDown(&pad), held = padGetButtons(&pad);
        poll_touch(&ts);
        if (ts.changed || down) dirty = 1;
        if ((down & (HidNpadButton_B | HidNpadButton_Minus)) || touch_tapped(&ts, 1116, 15, 136, 36)) break;
        int other_down = down && (down & ~HidNpadButton_X) != 0;

        int do_up = (down & (HidNpadButton_Up | HidNpadButton_StickLUp)) != 0;
        int do_dn = (down & (HidNpadButton_Down | HidNpadButton_StickLDown)) != 0;
        u64 nav = HidNpadButton_Up | HidNpadButton_StickLUp | HidNpadButton_Down | HidNpadButton_StickLDown;
        if (!do_up && !do_dn && (held & nav)) {
            if (++hold_tick > 14 && (hold_tick % 3 == 0)) {
                do_up = (held & (HidNpadButton_Up | HidNpadButton_StickLUp)) != 0;
                do_dn = (held & (HidNpadButton_Down | HidNpadButton_StickLDown)) != 0;
            }
        } else if (!(held & nav)) hold_tick = 0;
        if (do_up || do_dn) dirty = 1;
        if (!dirty) { svcSleepThread(16000000ll); continue; }

        const int rows = 10, row_h = 48, row_h_tile = 42;
        int cur_n_pre = tab == 0 ? n_local : tab == 1 ? n_mr : n_sr;
        int taps_row = -1, taps_ry = 0;
        if (ts.tapped) {
            int tx = ts.tap_x, ty = ts.tap_y;
            if (tx >= 40 && tx < 1224 && ty >= 140 && ty < 620) {
                int r = (ty - 140) / row_h;
                int ry = 140 + r * row_h;
                int idx = scroll[tab] + r;
                if (r >= 0 && r < rows && ty <= ry + row_h_tile && idx >= 0 && idx < cur_n_pre) {
                    taps_row = idx;
                    taps_ry = ry;
                }
            }
        }
        int delete_hit = -1;
        if (tab == 0 && taps_row >= 0 && touch_tapped(&ts, 1112, taps_ry + 7, 96, 28)) delete_hit = taps_row;
        if (confirm_del >= 0 && (other_down || do_up || do_dn || (ts.tapped && delete_hit != confirm_del)))
            confirm_del = -1;

        if (ts.tapped) {
            int ty = ts.tap_y;
            if (ty >= 78 && ty <= 116) {
                int nt = -1;
                for (int t = 0; t < 3; t++) {
                    int bx = 28 + t * (210 + 10);
                    if (touch_tapped(&ts, bx, 78, 210, 38)) nt = t;
                }
                if (nt >= 0 && nt != tab) {
                    tab = nt;
                    confirm_del = -1;
                    if (tab == 1 && !mr_loaded) {
                        char err[256] = "";
                        int cnt = fetch_modrinth_mods(mc_ver, search_q, mmods, 30, err, sizeof err);
                        if (cnt >= 0) {
                            n_mr = cnt; mr_loaded = 1; sel[1] = 0; scroll[1] = 0;
                            snprintf(msg, sizeof msg, "Found %d Fabric mods on Modrinth for %s.", n_mr, mc_ver);
                        } else {
                            snprintf(msg, sizeof msg, "Modrinth error: %s", err);
                        }
                    } else if (tab == 2 && !sr_loaded) {
                        char err[256] = "";
                        int cnt = fetch_modrinth_shaders(search_q, smods, 30, err, sizeof err);
                        if (cnt >= 0) {
                            n_sr = cnt; sr_loaded = 1; sel[2] = 0; scroll[2] = 0;
                            snprintf(msg, sizeof msg, "Found %d shaderpacks on Modrinth.", n_sr);
                        } else {
                            snprintf(msg, sizeof msg, "Shader search error: %s", err);
                        }
                    }
                }
            }
        }
        if (down & (HidNpadButton_L | HidNpadButton_R)) {
            tab = (tab + ((down & HidNpadButton_R) ? 1 : 2)) % 3;
            confirm_del = -1;
            if (tab == 1 && !mr_loaded) {
                char err[256] = "";
                int cnt = fetch_modrinth_mods(mc_ver, search_q, mmods, 30, err, sizeof err);
                if (cnt >= 0) {
                    n_mr = cnt; mr_loaded = 1; sel[1] = 0; scroll[1] = 0;
                    snprintf(msg, sizeof msg, "Found %d Fabric mods on Modrinth for %s.", n_mr, mc_ver);
                } else {
                    snprintf(msg, sizeof msg, "Modrinth error: %s", err);
                }
            } else if (tab == 2 && !sr_loaded) {
                char err[256] = "";
                int cnt = fetch_modrinth_shaders(search_q, smods, 30, err, sizeof err);
                if (cnt >= 0) {
                    n_sr = cnt; sr_loaded = 1; sel[2] = 0; scroll[2] = 0;
                    snprintf(msg, sizeof msg, "Found %d shaderpacks on Modrinth.", n_sr);
                } else {
                    snprintf(msg, sizeof msg, "Shader search error: %s", err);
                }
            }
        }

        int cur_n = tab == 0 ? n_local : tab == 1 ? n_mr : n_sr;
        if (do_dn && sel[tab] + 1 < cur_n) sel[tab]++;
        if (do_up && sel[tab] > 0) sel[tab]--;
        if (down & HidNpadButton_ZL) {
            sel[tab] -= 10; if (sel[tab] < 0) sel[tab] = 0;
        }
        if (down & HidNpadButton_ZR) {
            sel[tab] += 10;
            if (sel[tab] >= cur_n) sel[tab] = cur_n > 0 ? cur_n - 1 : 0;
        }

        int max_scroll = cur_n > rows ? cur_n - rows : 0;
        if (!ts.active) drag_accum = 0;
        if (ts.active && ts.dragging && pt_in(ts.down_x, ts.down_y, 28, 128, 1224, 522)) {
            drag_accum += ts.drag_dy;
            while (drag_accum <= -row_h) {
                drag_accum += row_h;
                if (scroll[tab] < max_scroll) scroll[tab]++;
            }
            while (drag_accum >= row_h) {
                drag_accum -= row_h;
                if (scroll[tab] > 0) scroll[tab]--;
            }
            if (scroll[tab] < 0) scroll[tab] = 0;
            if (scroll[tab] > max_scroll) scroll[tab] = max_scroll;
            if (cur_n > 0) {
                if (sel[tab] < scroll[tab]) sel[tab] = scroll[tab];
                if (sel[tab] >= scroll[tab] + rows) sel[tab] = scroll[tab] + rows - 1;
                if (sel[tab] >= cur_n) sel[tab] = cur_n - 1;
            }
            dirty = 1;
        }

        int req_perf = 0, req_search_kbd = 0, req_iris = 0;
        int req_toggle = -1, req_delete = -1, req_install_mod = -1, req_install_shader = -1;

        if (ts.tapped) {
            if (tab == 0 && touch_tapped(&ts, 1112, 78, 140, 38)) req_perf = 1;
            else if (tab == 1) {
                if (touch_tapped(&ts, 970, 78, 112, 38)) req_search_kbd = 1;
                else if (touch_tapped(&ts, 1092, 78, 160, 38)) req_perf = 1;
            } else if (tab == 2) {
                if (touch_tapped(&ts, 970, 78, 112, 38)) req_search_kbd = 1;
                else if (touch_tapped(&ts, 1092, 78, 160, 38)) req_iris = 1;
            }
            if (taps_row >= 0) {
                if (tab == 0) {
                    if (touch_tapped(&ts, 968, taps_ry + 7, 110, 28)) {
                        sel[0] = taps_row;
                        req_toggle = taps_row;
                    } else if (touch_tapped(&ts, 1112, taps_ry + 7, 96, 28)) {
                        sel[0] = taps_row;
                        if (confirm_del == taps_row) {
                            req_delete = taps_row;
                            confirm_del = -1;
                        } else {
                            confirm_del = taps_row;
                            snprintf(msg, sizeof msg, "Press Delete again to confirm %s (tap elsewhere cancels)", lmods[taps_row].name);
                        }
                    } else if (taps_row == sel[0]) {
                        req_toggle = taps_row;
                    } else {
                        sel[0] = taps_row;
                    }
                } else if (tab == 1) {
                    if (touch_tapped(&ts, 1112, taps_ry + 7, 96, 28)) {
                        sel[1] = taps_row;
                        req_install_mod = taps_row;
                    } else if (taps_row == sel[1]) {
                        req_install_mod = taps_row;
                    } else {
                        sel[1] = taps_row;
                    }
                } else {
                    if (touch_tapped(&ts, 1112, taps_ry + 7, 96, 28)) {
                        sel[2] = taps_row;
                        req_install_shader = taps_row;
                    } else if (taps_row == sel[2]) {
                        req_install_shader = taps_row;
                    } else {
                        sel[2] = taps_row;
                    }
                }
            }
        }

        if (tab == 0 && cur_n > 0) {
            if (down & (HidNpadButton_A | HidNpadButton_StickR)) req_toggle = sel[0];
            else if ((down & HidNpadButton_X) && !other_down) {
                if (confirm_del == sel[0]) {
                    req_delete = sel[0];
                    confirm_del = -1;
                } else {
                    confirm_del = sel[0];
                    snprintf(msg, sizeof msg, "Press [X] again to delete %s (other button cancels)", lmods[sel[0]].name);
                }
            }
        } else if (tab == 1) {
            if (down & HidNpadButton_Y) req_search_kbd = 1;
            else if ((down & HidNpadButton_A) && n_mr > 0) req_install_mod = sel[1];
        } else if (tab == 2) {
            if (down & HidNpadButton_Y) req_search_kbd = 1;
            else if ((down & HidNpadButton_A) && n_sr > 0) req_install_shader = sel[2];
            else if ((down & HidNpadButton_X) && !other_down) req_iris = 1;
        }
        if (down & HidNpadButton_Plus) req_perf = 1;

        if (req_search_kbd && (tab == 1 || tab == 2)) {
            SwkbdConfig kbd;
            char out[64] = "";
            if (R_SUCCEEDED(swkbdCreate(&kbd, 0))) {
                swkbdConfigMakePresetDefault(&kbd);
                swkbdConfigSetInitialText(&kbd, search_q);
                swkbdConfigSetGuideText(&kbd, tab == 1 ? "Search Modrinth (empty = popular)"
                                                       : "Search Modrinth shaderpacks (empty = popular)");
                if (R_SUCCEEDED(swkbdShow(&kbd, out, sizeof out))) {
                    snprintf(search_q, sizeof search_q, "%.63s", out);
                    char err[256] = "";
                    if (tab == 1) {
                        int cnt = fetch_modrinth_mods(mc_ver, search_q, mmods, 30, err, sizeof err);
                        if (cnt >= 0) {
                            n_mr = cnt; mr_loaded = 1; sel[1] = 0; scroll[1] = 0;
                            snprintf(msg, sizeof msg, "Modrinth (%s): %d results.", search_q[0] ? search_q : "popular", n_mr);
                        } else {
                            snprintf(msg, sizeof msg, "Modrinth error: %s", err);
                        }
                    } else {
                        int cnt = fetch_modrinth_shaders(search_q, smods, 30, err, sizeof err);
                        if (cnt >= 0) {
                            n_sr = cnt; sr_loaded = 1; sel[2] = 0; scroll[2] = 0;
                            snprintf(msg, sizeof msg, "Modrinth shaders (%s): %d results.", search_q[0] ? search_q : "popular", n_sr);
                        } else {
                            snprintf(msg, sizeof msg, "Shader error: %s", err);
                        }
                    }
                }
                swkbdClose(&kbd);
            }
        }

        if (req_toggle >= 0 && req_toggle < n_local) {
            LocalMod *lm = &lmods[req_toggle];
            char src[1024], dst[1100];
            snprintf(src, sizeof src, "%.700s/%.200s", active_host, lm->name);
            if (lm->enabled) {
                snprintf(dst, sizeof dst, "%.1024s.disabled", src);
            } else {
                size_t len = strlen(lm->name);
                char base[160];
                snprintf(base, sizeof base, "%.159s", lm->name);
                if (len > 9) base[len - 9] = 0;
                snprintf(dst, sizeof dst, "%.700s/%.200s", active_host, base);
            }
            if (rename(src, dst) == 0) {
                snprintf(msg, sizeof msg, "%s: %s", lm->enabled ? "Disabled" : "Enabled", lm->name);
                n_local = scan_local_mods(active_host, lmods, 256);
                if (sel[0] >= n_local && n_local > 0) sel[0] = n_local - 1;
                if (n_local == 0) sel[0] = 0;
            }
        }

        if (req_delete >= 0 && req_delete < n_local) {
            char dname[160];
            snprintf(dname, sizeof dname, "%.159s", lmods[req_delete].name);
            char path[1024];
            snprintf(path, sizeof path, "%.700s/%.200s", active_host, dname);
            if (unlink(path) == 0) {
                mods_meta_remove_file(active_host, dname);
                snprintf(msg, sizeof msg, "Deleted: %s", dname);
                n_local = scan_local_mods(active_host, lmods, 256);
                if (meta) json_decref(meta);
                meta = load_mods_meta(active_host);
                if (sel[0] >= n_local && n_local > 0) sel[0] = n_local - 1;
                if (n_local == 0) sel[0] = 0;
            }
            confirm_del = -1;
        }

        if (req_install_mod >= 0 && req_install_mod < n_mr) {
            char fname[160] = "", err[256] = "";
            int deps = 0;
            if (install_modrinth_mod_rec(mmods[req_install_mod].slug, NULL, mc_ver, 0, write_host, fname, sizeof fname,
                                         &deps, err, sizeof err) == 0) {
                resolve_mods_dir(selected_ver_id, 0, active_host, sizeof active_host, active_linux, sizeof active_linux);
                n_local = scan_local_mods(active_host, lmods, 256);
                if (meta) json_decref(meta);
                meta = load_mods_meta(active_host);
                if (deps > 0) snprintf(msg, sizeof msg, "Installed: %s (+%d deps)", fname, deps);
                else snprintf(msg, sizeof msg, "Installed: %s", fname);
            } else {
                snprintf(msg, sizeof msg, "Install error: %s", err);
            }
        }

        if (req_install_shader >= 0 && req_install_shader < n_sr) {
            char fname[160] = "", err[256] = "";
            if (install_modrinth_shader(smods[req_install_shader].slug, fname, sizeof fname, err, sizeof err) == 0) {
                n_shaders = scan_shaderpacks(shader_files, 64);
                if (smeta) json_decref(smeta);
                smeta = load_shaders_meta();
                iris_properties_update(fname, 0);
                snprintf(msg, sizeof msg, "Installed shader: %s", fname);
            } else {
                snprintf(msg, sizeof msg, "Shader error: %s", err);
            }
        }

        if (req_iris) {
            char fname[160] = "", err[256] = "";
            if (install_modrinth_mod_rec("iris", NULL, mc_ver, 0, write_host, fname, sizeof fname,
                                         NULL, err, sizeof err) == 0) {
                resolve_mods_dir(selected_ver_id, 0, active_host, sizeof active_host, active_linux, sizeof active_linux);
                n_local = scan_local_mods(active_host, lmods, 256);
                if (meta) json_decref(meta);
                meta = load_mods_meta(active_host);
                iris_properties_update(NULL, 1);
                snprintf(msg, sizeof msg, "Installed Iris: %s (max shadows 4)", fname);
            } else {
                snprintf(msg, sizeof msg, "Iris install error: %s", err);
            }
        }

        if (req_perf) {
            int ok = install_perf_pack(mc_ver, write_host);
            resolve_mods_dir(selected_ver_id, 0, active_host, sizeof active_host, active_linux, sizeof active_linux);
            n_local = scan_local_mods(active_host, lmods, 256);
            if (meta) json_decref(meta);
            meta = load_mods_meta(active_host);
            snprintf(msg, sizeof msg, "Switch Performance Pack: Installed %d/6 mods", ok);
        }

        cur_n = tab == 0 ? n_local : tab == 1 ? n_mr : n_sr;
        if (cur_n <= 0) {
            sel[tab] = 0;
            scroll[tab] = 0;
        } else {
            if (sel[tab] < 0) sel[tab] = 0;
            if (sel[tab] >= cur_n) sel[tab] = cur_n - 1;
            max_scroll = cur_n > rows ? cur_n - rows : 0;
            if (sel[tab] < scroll[tab]) scroll[tab] = sel[tab];
            if (sel[tab] >= scroll[tab] + rows) scroll[tab] = sel[tab] - rows + 1;
            if (scroll[tab] > max_scroll) scroll[tab] = max_scroll;
            if (scroll[tab] < 0) scroll[tab] = 0;
        }

        SDL_SetRenderDrawColor(sdl_ren, RGB_BG, 255);
        SDL_RenderClear(sdl_ren);

        // Header chrome
        draw_rect(0, 0, 1280, 66, RGB_CHROME, 255);
        draw_rect(0, 66, 1280, 1, RGB_LINE, 255);
        draw_text(f_big, "MOD MANAGER", 28, 16, UI_EMERALD);
        int hx = 28 + text_width(f_big, "MOD MANAGER") + 16;
        char mcv[80];
        snprintf(mcv, sizeof mcv, "MC %.40s", mc_ver);
        hx += draw_pill(f_sm, mcv, hx, 20, 26, RGB_SKY_BG, UI_SKY) + 12;
        char folder[72];
        snprintf(folder, sizeof folder, "Mods: %.40s", active_linux);
        if (hx < 1080) draw_pill(f_sm, folder, hx, 20, 26, RGB_NEUTRAL_BG, UI_MUTED);
        draw_btn(1116, 15, 136, 36, "< Back [B]", 4, touch_pressed(&ts, 1116, 15, 136, 36));

        // Tabs + contextual action buttons
        for (int t = 0; t < 3; t++) {
            int bx = 28 + t * (210 + 10);
            char tl[48];
            if (t == 0) snprintf(tl, sizeof tl, "Installed Mods (%d)", n_local);
            else if (t == 1) snprintf(tl, sizeof tl, "Modrinth Mods");
            else snprintf(tl, sizeof tl, "Shaders (Iris)");
            int pr = touch_pressed(&ts, bx, 78, 210, 38);
            if (t == tab) {
                draw_rrect(bx, 78, 210, 38, 12, RGB_SEL_FILL, 255);
                draw_rrect_outline(bx, 78, 210, 38, 12, RGB_SEL_BORDER, 255);
            } else {
                draw_rrect(bx, 78, 210, 38, 12, pr ? 38 : 28, pr ? 53 : 39, pr ? 80 : 59, 255);
                draw_rrect_outline(bx, 78, 210, 38, 12, RGB_BORDER, 255);
            }
            draw_text_centered(f_sm, tl, bx, 78, 210, 38, t == tab ? UI_BRIGHT_EMERALD : UI_MUTED);
        }
        if ((tab == 1 || tab == 2) && search_q[0]) {
            char sq[96];
            snprintf(sq, sizeof sq, "Q: %.40s", search_q);
            draw_text_clipped(f_sm, sq, 690, 88, 265, UI_AMBER);
        }
        if (tab == 0) {
            draw_btn(1112, 78, 140, 38, "Perf Pack (6) [+]", 1, touch_pressed(&ts, 1112, 78, 140, 38));
        } else if (tab == 1) {
            draw_btn(970, 78, 112, 38, "Search [Y]", 2, touch_pressed(&ts, 970, 78, 112, 38));
            draw_btn(1092, 78, 160, 38, "Perf Pack (6) [+]", 1, touch_pressed(&ts, 1092, 78, 160, 38));
        } else {
            draw_btn(970, 78, 112, 38, "Search [Y]", 2, touch_pressed(&ts, 970, 78, 112, 38));
            draw_btn(1092, 78, 160, 38, "Install Iris [X]", 1, touch_pressed(&ts, 1092, 78, 160, 38));
        }

        // List card
        draw_rrect(28, 128, 1224, 522, 16, RGB_CARD, 255);
        draw_rrect_outline(28, 128, 1224, 522, 16, RGB_BORDER, 255);
        if (cur_n == 0) {
            const char *empty = tab == 0 ? "No mods in this profile mods folder. Tap Modrinth Mods to browse."
                              : tab == 1 ? "No Modrinth results. Tap Search or change the query."
                                         : "No shaderpacks found. Tap Search or change the query.";
            draw_text(f_med, empty, 56, 174, UI_MUTED);
        }
        for (int r = 0; r < rows && scroll[tab] + r < cur_n; r++) {
            int idx = scroll[tab] + r;
            int ry = 140 + r * row_h;
            int is_sel = (idx == sel[tab]);
            if (is_sel) {
                draw_rrect(40, ry, 1184, row_h_tile, 10, RGB_SEL_FILL, 255);
                draw_rrect_outline(40, ry, 1184, row_h_tile, 10, RGB_SEL_BORDER, 255);
                draw_rrect(40, ry + 5, 4, row_h_tile - 10, 2, RGB_SEL_ACCENT, 255);
            }
            if (tab == 0) {
                LocalMod *lm = &lmods[idx];
                draw_text_clipped(f_med, lm->name, 56, ry + 9, 620, is_sel ? UI_WHITE : UI_TEXT);
                char sz[32];
                snprintf(sz, sizeof sz, "%.2f MB", (double)lm->size / (1024.0 * 1024.0));
                draw_text_clipped(f_sm, sz, 830, ry + 12, 112, UI_MUTED);
                int ptx = 968, pty = ry + 7, ptw = 110, pth = 28;
                int ptp = touch_pressed(&ts, ptx, pty, ptw, pth);
                draw_rrect(ptx, pty, ptw, pth, 14, lm->enabled ? (ptp ? 26 : 20) : (ptp ? 90 : 69),
                           lm->enabled ? (ptp ? 101 : 83) : (ptp ? 36 : 26),
                           lm->enabled ? (ptp ? 52 : 45) : (ptp ? 8 : 3), 255);
                draw_rrect_outline(ptx, pty, ptw, pth, 14, lm->enabled ? 74 : 251,
                                   lm->enabled ? 222 : 191, lm->enabled ? 128 : 36, 255);
                draw_text_centered(f_sm, lm->enabled ? "ENABLED" : "DISABLED", ptx, pty, ptw, pth,
                                   lm->enabled ? UI_EMERALD : UI_AMBER);
                int dtx = 1112, dty = ry + 7, dtw = 96, dth = 28;
                draw_btn(dtx, dty, dtw, dth, confirm_del == idx ? "Confirm?" : "Delete",
                         confirm_del == idx ? 3 : 4, touch_pressed(&ts, dtx, dty, dtw, dth));
            } else if (tab == 1) {
                MrMod *mm = &mmods[idx];
                draw_text_clipped(f_med, mm->title, 56, ry + 9, 306, is_sel ? UI_WHITE : UI_TEXT);
                char dstr[32];
                if (mm->downloads >= 1000000) snprintf(dstr, sizeof dstr, "%.1fM dl", (double)mm->downloads / 1e6);
                else if (mm->downloads >= 1000) snprintf(dstr, sizeof dstr, "%.0fK dl", (double)mm->downloads / 1e3);
                else snprintf(dstr, sizeof dstr, "%lld dl", mm->downloads);
                draw_pill(f_sm, dstr, 376, ry + 9, 24, RGB_SKY_BG, UI_SKY);
                draw_text_clipped(f_sm, mm->desc, 480, ry + 12, 504, UI_MUTED);
                const char *mapped = meta ? json_string_value(json_object_get(meta, mm->slug)) : NULL;
                int inst = 0;
                if (mapped && mapped[0]) inst = 1;
                else {
                    for (int k = 0; k < n_local; k++)
                        if (substr_ci(lmods[k].name, mm->slug)) { inst = 1; break; }
                }
                if (inst) draw_pill(f_sm, "INSTALLED", 996, ry + 9, 24, RGB_EMERALD_BG, UI_EMERALD);
                draw_btn(1112, ry + 7, 96, 28, inst ? "Update" : "Install", inst ? 2 : 1,
                         touch_pressed(&ts, 1112, ry + 7, 96, 28));
            } else {
                MrMod *mm = &smods[idx];
                draw_text_clipped(f_med, mm->title, 56, ry + 9, 306, is_sel ? UI_WHITE : UI_TEXT);
                char dstr[32];
                if (mm->downloads >= 1000000) snprintf(dstr, sizeof dstr, "%.1fM dl", (double)mm->downloads / 1e6);
                else if (mm->downloads >= 1000) snprintf(dstr, sizeof dstr, "%.0fK dl", (double)mm->downloads / 1e3);
                else snprintf(dstr, sizeof dstr, "%lld dl", mm->downloads);
                draw_pill(f_sm, dstr, 376, ry + 9, 24, RGB_SKY_BG, UI_SKY);
                draw_text_clipped(f_sm, mm->desc, 480, ry + 12, 504, UI_MUTED);
                if (shader_installed(mm->slug, smeta, shader_files, n_shaders))
                    draw_pill(f_sm, "INSTALLED", 996, ry + 9, 24, RGB_EMERALD_BG, UI_EMERALD);
                draw_btn(1112, ry + 7, 96, 28, "Install", 1, touch_pressed(&ts, 1112, ry + 7, 96, 28));
            }
        }
        draw_scrollbar(1238, 140, 480, scroll[tab], rows, cur_n);

        // Footer chrome
        draw_rect(0, 662, 1280, 58, RGB_CHROME, 255);
        draw_rect(0, 662, 1280, 1, RGB_LINE, 255);
        draw_text_clipped(f_sm, msg, 28, 671, 1224, UI_AMBER);
        const char *help = tab == 0 ? "[A] Toggle  [X] Delete  [ZL/ZR] Page  [+] Perf Pack  [L/R] Tab  [B] Back  |  Tap rows/buttons or drag to scroll"
                          : tab == 1 ? "[A] Install  [Y] Search  [ZL/ZR] Page  [+] Perf Pack  [L/R] Tab  [B] Back  |  Tap Install or drag to scroll"
                                     : "[A] Install Shader  [X] Install Iris  [Y] Search  [L/R] Tab  [B] Back  |  Tap buttons or drag to scroll";
        draw_text_clipped(f_sm, help, 28, 691, 1224, UI_MUTED);
        SDL_RenderPresent(sdl_ren);
        dirty = 0;
    }

    if (meta) json_decref(meta);
    if (smeta) json_decref(smeta);
    free(lmods);
    free(mmods);
    free(smods);
    free(shader_files);
}

// --- Scrollable Minecraft Crash & Log Viewer ---
static void find_latest_crash_report(char *out_path, size_t cap) {
    out_path[0] = 0;
    DIR *d = opendir(LX_ROOT "/crash-reports");
    if (!d) return;
    char best[256] = "";
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        size_t len = strlen(de->d_name);
        if (len > 4 && !strcmp(de->d_name + len - 4, ".txt")) {
            if (strcmp(de->d_name, best) > 0) snprintf(best, sizeof best, "%s", de->d_name);
        }
    }
    closedir(d);
    if (best[0]) snprintf(out_path, cap, LX_ROOT "/crash-reports/%s", best);
}

static void free_log_lines(char **lines, int count) {
    if (!lines) return;
    for (int i = 0; i < count; i++) free(lines[i]);
    free(lines);
}

static void load_log_lines(const char *path, int keep_tail, char ***out_lines, int *out_count) {
    *out_lines = NULL;
    *out_count = 0;
    if (!path || !path[0]) return;
    FILE *f = fopen(path, "rb");
    if (!f) return;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return; }
    long sz = ftell(f);
    if (sz <= 0) { fclose(f); return; }
    long max_read = 131072;
    long off = (keep_tail && sz > max_read) ? (sz - max_read) : 0;
    size_t rsz = (size_t)((sz - off > max_read) ? max_read : (sz - off));
    if (fseek(f, off, SEEK_SET) != 0) { fclose(f); return; }
    char *buf = malloc(rsz + 1);
    if (!buf) { fclose(f); return; }
    size_t nread = fread(buf, 1, rsz, f);
    fclose(f);
    buf[nread] = 0;

    char *p = buf;
    if (off > 0) {
        char *nl = strchr(p, '\n');
        if (nl) p = nl + 1;
    }

    int cap = 1500, n = 0;
    char **lines = calloc((size_t)cap, sizeof *lines);
    if (!lines) { free(buf); return; }

    while (*p) {
        char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        while (len > 0 && p[len - 1] == '\r') len--;
        if (len == 0) {
            char *dup = strdup("");
            if (keep_tail && n == cap) {
                free(lines[0]);
                memmove(lines, lines + 1, (size_t)(cap - 1) * sizeof *lines);
                n--;
            }
            if (n < cap) lines[n++] = dup;
            else free(dup);
        } else {
            for (size_t pos = 0; pos < len; pos += 106) {
                size_t chunk = len - pos;
                if (chunk > 106) chunk = 106;
                char *dup = malloc(chunk + 1);
                if (!dup) break;
                memcpy(dup, p + pos, chunk);
                dup[chunk] = 0;
                if (keep_tail && n == cap) {
                    free(lines[0]);
                    memmove(lines, lines + 1, (size_t)(cap - 1) * sizeof *lines);
                    n--;
                }
                if (n < cap) lines[n++] = dup;
                else free(dup);
            }
        }
        if (!nl) break;
        p = nl + 1;
    }

    free(buf);
    *out_lines = lines;
    *out_count = n;
}

static int log_is_error_line(const char *ln) {
    return strstr(ln, "ERROR") || strstr(ln, "Exception") || strstr(ln, "Fatal") ||
           strstr(ln, "FATAL") || strstr(ln, "Caused by");
}

static void open_log_viewer(int crash_exit_code) {
    char paths[4][600];
    char crash_path[512];
    find_latest_crash_report(crash_path, sizeof crash_path);
    snprintf(paths[0], sizeof paths[0], "%s", LX_ROOT "/logs/latest.log");
    snprintf(paths[1], sizeof paths[1], "%s", crash_path);
    snprintf(paths[2], sizeof paths[2], "%s", file_exists_nonempty(LX_ROOT "/lx.prev.log", 0) ?
             LX_ROOT "/lx.prev.log" : LX_ROOT "/lx.log");
    snprintf(paths[3], sizeof paths[3], "%s", file_exists_nonempty(LX_ROOT "/h.prev.log", 0) ?
             LX_ROOT "/h.prev.log" : LX_ROOT "/h.log");
    const int keep_tail[4] = { 1, 0, 1, 1 };
    const char *tab_names[4] = { "latest.log", "Crash Report", "lx.prev.log", "Mesa h.prev.log" };

    char **lines[4] = { NULL, NULL, NULL, NULL };
    int counts[4] = { 0, 0, 0, 0 };
    int scroll[4] = { 0, 0, 0, 0 };
    const int vis_rows = 22;
    const int line_h = 22;

    for (int t = 0; t < 4; t++) {
        load_log_lines(paths[t], keep_tail[t], &lines[t], &counts[t]);
        if (keep_tail[t] && counts[t] > vis_rows) scroll[t] = counts[t] - vis_rows;
    }

    int tab = 0;
    if (counts[0] == 0) {
        if (counts[1] > 0) tab = 1;
        else if (counts[2] > 0) tab = 2;
        else if (counts[3] > 0) tab = 3;
    }

    TouchState ts = {0};
    int dirty = 1, drag_accum = 0;
    unsigned hold_tick = 0;
    char log_status[128] = "";
    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 down = padGetButtonsDown(&pad);
        u64 held = padGetButtons(&pad);
        poll_touch(&ts);
        if ((down & (HidNpadButton_B | HidNpadButton_Minus)) || touch_tapped(&ts, 1116, 15, 136, 36)) break;
        if (down || ts.changed) dirty = 1;

        int do_up = (down & (HidNpadButton_Up | HidNpadButton_StickLUp)) != 0;
        int do_dn = (down & (HidNpadButton_Down | HidNpadButton_StickLDown)) != 0;
        u64 nav = HidNpadButton_Up | HidNpadButton_StickLUp | HidNpadButton_Down | HidNpadButton_StickLDown;
        if (!do_up && !do_dn && (held & nav)) {
            if (++hold_tick > 14 && (hold_tick % 3 == 0)) {
                do_up = (held & (HidNpadButton_Up | HidNpadButton_StickLUp)) != 0;
                do_dn = (held & (HidNpadButton_Down | HidNpadButton_StickLDown)) != 0;
            }
        } else if (!(held & nav)) {
            hold_tick = 0;
        }
        if (do_up || do_dn) dirty = 1;
        if (!dirty) {
            svcSleepThread(16000000ll);
            continue;
        }

        if (ts.tapped && ts.tap_y >= 78 && ts.tap_y <= 116) {
            for (int t = 0; t < 4; t++) {
                int bx = 28 + t * 192;
                if (touch_tapped(&ts, bx, 78, 184, 38)) { tab = t; log_status[0] = 0; break; }
            }
        }
        if (down & HidNpadButton_L) { tab = (tab + 3) % 4; log_status[0] = 0; }
        if (down & HidNpadButton_R) { tab = (tab + 1) % 4; log_status[0] = 0; }

        int max_sc = counts[tab] > vis_rows ? (counts[tab] - vis_rows) : 0;
        if (!ts.active) drag_accum = 0;
        if (ts.active && ts.dragging && pt_in(ts.down_x, ts.down_y, 28, 128, 1224, 522)) {
            drag_accum += ts.drag_dy;
            while (drag_accum <= -line_h) {
                drag_accum += line_h;
                if (scroll[tab] < max_sc) scroll[tab]++;
            }
            while (drag_accum >= line_h) {
                drag_accum -= line_h;
                if (scroll[tab] > 0) scroll[tab]--;
            }
            if (scroll[tab] < 0) scroll[tab] = 0;
            if (scroll[tab] > max_sc) scroll[tab] = max_sc;
            dirty = 1;
        }
        if (do_up && scroll[tab] > 0) scroll[tab]--;
        if (do_dn && scroll[tab] < max_sc) scroll[tab]++;
        if (down & HidNpadButton_ZL) { scroll[tab] -= 18; if (scroll[tab] < 0) scroll[tab] = 0; }
        if (down & HidNpadButton_ZR) { scroll[tab] += 18; if (scroll[tab] > max_sc) scroll[tab] = max_sc; }

        int do_topend = (down & HidNpadButton_Y) != 0 || touch_tapped(&ts, 1120, 78, 132, 38);
        int do_error = (down & HidNpadButton_X) != 0 || touch_tapped(&ts, 956, 78, 154, 38);
        if (do_topend) {
            if (scroll[tab] >= max_sc) scroll[tab] = 0;
            else scroll[tab] = max_sc;
            snprintf(log_status, sizeof log_status, "%s", scroll[tab] ? "Jumped to bottom" : "Jumped to top");
        }
        if (do_error) {
            if (counts[tab] <= 0) {
                snprintf(log_status, sizeof log_status, "No log lines");
            } else {
                int start = scroll[tab] + 1;
                int found = -1;
                for (int i = 0; i < counts[tab]; i++) {
                    int idx = (start + i) % counts[tab];
                    if (log_is_error_line(lines[tab][idx])) { found = idx; break; }
                }
                if (found >= 0) {
                    scroll[tab] = found > max_sc ? max_sc : found;
                    snprintf(log_status, sizeof log_status, "Match at line %d", found + 1);
                } else {
                    snprintf(log_status, sizeof log_status, "No error lines found");
                }
            }
        }

        SDL_SetRenderDrawColor(sdl_ren, RGB_BG, 255);
        SDL_RenderClear(sdl_ren);

        // Header chrome
        draw_rect(0, 0, 1280, 66, RGB_CHROME, 255);
        draw_rect(0, 66, 1280, 1, RGB_LINE, 255);
        draw_text(f_big, "CRASH & LOG VIEWER", 28, 16, UI_EMERALD);
        if (crash_exit_code != 0) {
            char eb[64];
            snprintf(eb, sizeof eb, "Exit Code: %d", crash_exit_code);
            int ex = 28 + text_width(f_big, "CRASH & LOG VIEWER") + 16;
            if (ex < 1080) draw_pill(f_sm, eb, ex, 21, 24, RGB_RED_BG, UI_RED);
        }
        draw_btn(1116, 15, 136, 36, "< Back [B]", 4, touch_pressed(&ts, 1116, 15, 136, 36));

        // Tabs + action buttons
        for (int t = 0; t < 4; t++) {
            int bx = 28 + t * 192;
            int pr = touch_pressed(&ts, bx, 78, 184, 38);
            if (t == tab) {
                draw_rrect(bx, 78, 184, 38, 12, RGB_SEL_FILL, 255);
                draw_rrect_outline(bx, 78, 184, 38, 12, RGB_SEL_BORDER, 255);
            } else {
                draw_rrect(bx, 78, 184, 38, 12, pr ? 38 : 28, pr ? 53 : 39, pr ? 80 : 59, 255);
                draw_rrect_outline(bx, 78, 184, 38, 12, RGB_BORDER, 255);
            }
            draw_text_centered(f_sm, tab_names[t], bx, 78, 184, 38, t == tab ? UI_BRIGHT_EMERALD : UI_MUTED);
        }
        if (counts[tab] > 0) {
            char pos[64];
            snprintf(pos, sizeof pos, "Lines %d-%d / %d", scroll[tab] + 1,
                     (scroll[tab] + vis_rows < counts[tab]) ? (scroll[tab] + vis_rows) : counts[tab],
                     counts[tab]);
            draw_text_clipped(f_sm, pos, 802, 89, 146, UI_MUTED);
        }
        draw_btn(956, 78, 154, 38, "Next Error [X]", 3, touch_pressed(&ts, 956, 78, 154, 38));
        draw_btn(1120, 78, 132, 38, "Top/End [Y]", 0, touch_pressed(&ts, 1120, 78, 132, 38));

        // Log card
        draw_rrect(28, 128, 1224, 522, 16, RGB_CARD, 255);
        draw_rrect_outline(28, 128, 1224, 522, 16, RGB_BORDER, 255);
        if (counts[tab] == 0) {
            draw_text(f_med, tab == 1 ? "No crash reports found in sdmc:/mc/crash-reports." : "Log file is empty or missing.",
                      52, 164, UI_MUTED);
        } else {
            for (int r = 0; r < vis_rows && scroll[tab] + r < counts[tab]; r++) {
                const char *ln = lines[tab][scroll[tab] + r];
                if (!ln[0]) continue;
                SDL_Color lc = UI_TEXT;
                if (strstr(ln, "ERROR") || strstr(ln, "Exception") || strstr(ln, "Fatal") ||
                    strstr(ln, "Caused by") || strstr(ln, "Incompatible") || strstr(ln, "requires") || strstr(ln, "missing")) {
                    lc = UI_RED;
                } else if (strstr(ln, "WARN") || strstr(ln, "Fix:")) {
                    lc = UI_AMBER;
                }
                draw_text_clipped(f_sm, ln, 48, 140 + r * line_h, 1178, lc);
            }
        }
        draw_scrollbar(1238, 140, 484, scroll[tab], vis_rows, counts[tab]);

        // Footer chrome
        draw_rect(0, 662, 1280, 58, RGB_CHROME, 255);
        draw_rect(0, 662, 1280, 1, RGB_LINE, 255);
        draw_text_clipped(f_sm, paths[tab][0] ? paths[tab] : "(none)", 28, 671, 760, UI_MUTED);
        if (log_status[0]) draw_text_clipped(f_sm, log_status, 800, 671, 452, UI_AMBER);
        draw_text_clipped(f_sm,
                          "[Up/Down] Scroll  [ZL/ZR] Page  [L/R] Tab  [X] Next Error  [Y] Top/End  [B] Back  |  Tap buttons or drag log to scroll",
                          28, 691, 1224, UI_MUTED);
        SDL_RenderPresent(sdl_ren);
        dirty = 0;
    }

    for (int t = 0; t < 4; t++) free_log_lines(lines[t], counts[t]);
}

static int is_online(int nifm_ok) {
    if (!nifm_ok) return 1;
    NifmInternetConnectionType ct = NifmInternetConnectionType_WiFi;
    u32 ws = 0;
    NifmInternetConnectionStatus st = NifmInternetConnectionStatus_ConnectingUnknown1;
    Result rc = nifmGetInternetConnectionStatus(&ct, &ws, &st);
    return R_SUCCEEDED(rc) && st == NifmInternetConnectionStatus_Connected;
}

static int clear_asset_verify_cache(void) {
    DIR *d = opendir(LX_ROOT "/assets/indexes");
    if (!d) return 0;
    int removed = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        size_t len = strlen(de->d_name);
        if (len <= 9 || strcmp(de->d_name + len - 9, ".verified")) continue;
        char path[1024];
        snprintf(path, sizeof path, LX_ROOT "/assets/indexes/%.255s", de->d_name);
        if (unlink(path) == 0) removed++;
    }
    closedir(d);
    return removed;
}

static void apply_runtime_cfg(void) {
    lx_gyro_enabled = cfg.gyro_enabled;
    lx_gyro_sens = cfg.gyro_sens;
    lx_game_height = game_heights[cfg.video_mode];
    lx_glthread_enabled = cfg.mesa_glthread;
    lx_gyro_invert_y = cfg.gyro_invert_y;
    lx_padkbm_mode = cfg.padkbm_mode;
    lx_padpos_enabled = cfg.padpos;
    lx_audio_enabled = cfg.audio_enabled;
    lx_vsync_mode = cfg.vsync_mode;
    lx_dxt_mode = cfg.dxt_mode;
    lx_gl_driver = cfg.gl_driver;
    lx_perf_enabled = cfg.perf_log || access(LX_ROOT "/perf", F_OK) == 0;
}

static const char *const settings_labels[] = {
    "Username", "JVM RAM", "Resolution", "Gyro Aim", "Gyro Sensitivity", "Gyro Invert Y",
    "Controller Mode", "Button Layout", "Mesa GLThread", "Perf & GC Logging", "Audio",
    "VSync Mode", "GC Mode", "Texture DXT", "GL Driver",
    "Action: Apply CPU Preset (8 Render / 5 Sim)",
    "Action: Clear Asset Verify Cache (Repair on next launch)",
    "Action: Refresh Mojang Version Manifest"
};

static void settings_value(int row, char *out, size_t cap) {
    switch (row) {
    case 0: snprintf(out, cap, "%.31s", cfg.username); break;
    case 1: snprintf(out, cap, "%d MiB", cfg.ram_mb); break;
    case 2:
        if (game_heights[cfg.video_mode] == 0) snprintf(out, cap, "Auto (720p/540p)");
        else snprintf(out, cap, "%dp", game_heights[cfg.video_mode]);
        break;
    case 3: snprintf(out, cap, "%s", cfg.gyro_enabled ? "ON" : "OFF"); break;
    case 4: snprintf(out, cap, "%.1fx", cfg.gyro_sens); break;
    case 5: snprintf(out, cap, "%s", cfg.gyro_invert_y ? "ON" : "OFF"); break;
    case 6:
        snprintf(out, cap, "%s", cfg.padkbm_mode == 1 ? "Force Pad-KBM" :
                 cfg.padkbm_mode == 2 ? "Force Native GLFW" : "Auto");
        break;
    case 7: snprintf(out, cap, "%s", cfg.padpos ? "Xbox (Positional)" : "Nintendo (A/B)"); break;
    case 8: snprintf(out, cap, "%s", cfg.mesa_glthread ? "ON (Experimental)" : "OFF"); break;
    case 9: snprintf(out, cap, "%s", cfg.perf_log ? "ON" : "OFF"); break;
    case 10: snprintf(out, cap, "%s", cfg.audio_enabled ? "ON" : "OFF"); break;
    case 11:
        snprintf(out, cap, "%s", cfg.vsync_mode == 1 ? "Force OFF (Max FPS)" :
                 cfg.vsync_mode == 2 ? "Force 60Hz" :
                 cfg.vsync_mode == 3 ? "Half 30Hz (Shaders)" : "Game Default");
        break;
    case 12:
        snprintf(out, cap, "%s", cfg.gc_mode == 1 ? "ParallelGC (2T)" :
                 cfg.gc_mode == 2 ? "G1GC (Low Pause)" : "SerialGC (Low RAM)");
        break;
    case 13:
        snprintf(out, cap, "%s", cfg.dxt_mode == 1 ? "Always On" :
                 cfg.dxt_mode == 2 ? "Off" : "Auto (Off w/ Iris)");
        break;
    case 14: snprintf(out, cap, "%s", cfg.gl_driver == 1 ? "Zink (NVK)" : "NVC0 (Native)"); break;
    case 15: case 16: case 17: snprintf(out, cap, "Run"); break;
    }
}

static void open_settings_modal(int nifm_ok) {
    const int n_items = (int)(sizeof settings_labels / sizeof settings_labels[0]);
    const int visible = 12;
    const int row_y0 = 102, row_h = 42, tile_h = 38;
    const int row_x = 106, row_w = 1056;
    int sel = 0, scroll = 0, dirty = 1, drag_accum = 0;
    unsigned hold_tick = 0;
    char status[192] = "Tap a setting or its arrows, or drag to scroll. [B] Back.";
    TouchState ts = {0};
    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 down = padGetButtonsDown(&pad), held = padGetButtons(&pad);
        poll_touch(&ts);
        if ((down & (HidNpadButton_B | HidNpadButton_Minus)) || touch_tapped(&ts, 1116, 15, 136, 36)) break;
        if (down || ts.changed) dirty = 1;
        int do_up = (down & (HidNpadButton_Up | HidNpadButton_StickLUp)) != 0;
        int do_dn = (down & (HidNpadButton_Down | HidNpadButton_StickLDown)) != 0;
        u64 nav = HidNpadButton_Up | HidNpadButton_StickLUp | HidNpadButton_Down | HidNpadButton_StickLDown;
        if (!do_up && !do_dn && (held & nav)) {
            if (++hold_tick > 14 && (hold_tick % 3 == 0)) {
                do_up = (held & (HidNpadButton_Up | HidNpadButton_StickLUp)) != 0;
                do_dn = (held & (HidNpadButton_Down | HidNpadButton_StickLDown)) != 0;
            }
        } else if (!(held & nav)) hold_tick = 0;
        if (do_up || do_dn) dirty = 1;
        if (!dirty) { svcSleepThread(16000000ll); continue; }

        int dir = 0, act = 0;
        if (ts.tapped) {
            int tx = ts.tap_x, ty = ts.tap_y;
            if (ty >= row_y0 && ty < row_y0 + visible * row_h) {
                int r = (ty - row_y0) / row_h;
                int ry = row_y0 + r * row_h;
                int idx = scroll + r;
                if (r >= 0 && r < visible && idx >= 0 && idx < n_items &&
                    tx >= row_x && tx < row_x + row_w && ty >= ry && ty <= ry + tile_h) {
                    sel = idx;
                    if (idx >= 1 && idx <= 14) {
                        if (pt_in(tx, ty, 760, ry + 4, 40, 30)) dir = -1;
                        else if (pt_in(tx, ty, 1110, ry + 4, 40, 30)) dir = 1;
                        else act = 1;
                    } else {
                        act = 1;
                    }
                }
            }
        }

        int max_scroll = n_items > visible ? n_items - visible : 0;
        if (!ts.active) drag_accum = 0;
        if (ts.active && ts.dragging && pt_in(ts.down_x, ts.down_y, 90, 88, 1100, 562)) {
            drag_accum += ts.drag_dy;
            while (drag_accum <= -row_h) {
                drag_accum += row_h;
                if (scroll < max_scroll) scroll++;
            }
            while (drag_accum >= row_h) {
                drag_accum -= row_h;
                if (scroll > 0) scroll--;
            }
            if (scroll < 0) scroll = 0;
            if (scroll > max_scroll) scroll = max_scroll;
            if (sel < scroll) sel = scroll;
            if (sel >= scroll + visible) sel = scroll + visible - 1;
            if (sel >= n_items) sel = n_items - 1;
            dirty = 1;
        }

        if (do_up && sel > 0) sel--;
        if (do_dn && sel < n_items - 1) sel++;
        if (down & HidNpadButton_ZL) { sel -= 10; if (sel < 0) sel = 0; dirty = 1; }
        if (down & HidNpadButton_ZR) { sel += 10; if (sel >= n_items) sel = n_items - 1; dirty = 1; }
        if (sel < scroll) scroll = sel;
        if (sel >= scroll + visible) scroll = sel - visible + 1;
        if (scroll > max_scroll) scroll = max_scroll;
        if (scroll < 0) scroll = 0;

        if (down & HidNpadButton_Right) dir = 1;
        else if (down & HidNpadButton_Left) dir = -1;
        if (down & HidNpadButton_A) act = 1;

        int changed = 0;
        switch (sel) {
        case 0:
            if (act) { edit_username_kbd(); snprintf(status, sizeof status, "Username saved."); }
            break;
        case 1: {
            int d = dir ? dir : (act ? 1 : 0);
            if (d) {
                int k = 0; while (k < 6 && ram_steps[k] != cfg.ram_mb) k++;
                if (k >= 6) { k = 0; while (k < 5 && ram_steps[k] <= cfg.ram_mb) k++; }
                k = (k + d + 6) % 6;
                cfg.ram_mb = ram_steps[k];
                changed = 1;
            }
            break;
        }
        case 2: {
            int d = dir ? dir : (act ? 1 : 0);
            if (d) {
                cfg.video_mode = (cfg.video_mode + d + 4) % 4;
                changed = 1;
            }
            break;
        }
        case 3: if (act || dir) { cfg.gyro_enabled = !cfg.gyro_enabled; changed = 1; } break;
        case 4: {
            int d = dir ? dir : (act ? 1 : 0);
            if (d) {
                int k = 0; while (k < 7 && sens_steps[k] < cfg.gyro_sens - 0.05f) k++;
                k = (k + d + 7) % 7;
                cfg.gyro_sens = sens_steps[k];
                changed = 1;
            }
            break;
        }
        case 5: if (act || dir) { cfg.gyro_invert_y = !cfg.gyro_invert_y; changed = 1; } break;
        case 6: {
            int d = dir ? dir : (act ? 1 : 0);
            if (d) { cfg.padkbm_mode = (cfg.padkbm_mode + d + 3) % 3; changed = 1; }
            break;
        }
        case 7: if (act || dir) { cfg.padpos = !cfg.padpos; changed = 1; } break;
        case 8: if (act || dir) { cfg.mesa_glthread = !cfg.mesa_glthread; changed = 1; } break;
        case 9: if (act || dir) { cfg.perf_log = !cfg.perf_log; changed = 1; } break;
        case 10: if (act || dir) { cfg.audio_enabled = !cfg.audio_enabled; changed = 1; } break;
        case 11: {
            int d = dir ? dir : (act ? 1 : 0);
            if (d) { cfg.vsync_mode = (cfg.vsync_mode + d + 4) % 4; changed = 1; }
            break;
        }
        case 12: {
            int d = dir ? dir : (act ? 1 : 0);
            if (d) { cfg.gc_mode = (cfg.gc_mode + d + 3) % 3; changed = 1; }
            break;
        }
        case 13: {
            int d = dir ? dir : (act ? 1 : 0);
            if (d) { cfg.dxt_mode = (cfg.dxt_mode + d + 3) % 3; changed = 1; }
            break;
        }
        case 14: {
            int d = dir ? dir : (act ? 1 : 0);
            if (d) { cfg.gl_driver = (cfg.gl_driver + d + 2) % 2; changed = 1; }
            break;
        }
        case 15:
            if (act) {
                int rc = apply_cpu_profile();
                snprintf(status, sizeof status, "%s", rc == 0 ?
                         "CPU preset applied. You can adjust distances in Minecraft." :
                         "Could not apply CPU preset. Check options.txt and SD card space.");
            }
            break;
        case 16:
            if (act) {
                int removed = clear_asset_verify_cache();
                snprintf(status, sizeof status, "Cleared %d asset verify stamp%s.", removed, removed == 1 ? "" : "s");
            }
            break;
        case 17:
            if (act) {
                render_progress_screen("Refresh Version Manifest", "Fetching version_manifest_v2.json...", 0, 0, 0, 0);
                load_manifest(is_online(nifm_ok));
                snprintf(status, sizeof status, "Version manifest refreshed (%d versions).", n_all_vers);
            }
            break;
        }
        if (changed) {
            apply_runtime_cfg();
            save_cfg();
        }

        SDL_SetRenderDrawColor(sdl_ren, RGB_BG, 255);
        SDL_RenderClear(sdl_ren);

        // Header chrome
        draw_rect(0, 0, 1280, 66, RGB_CHROME, 255);
        draw_rect(0, 66, 1280, 1, RGB_LINE, 255);
        draw_text(f_big, "SETTINGS & TUNING", 28, 16, UI_EMERALD);
        draw_btn(1116, 15, 136, 36, "< Back [B]", 4, touch_pressed(&ts, 1116, 15, 136, 36));

        // Scrollable settings card
        draw_rrect(90, 88, 1100, 562, 16, RGB_CARD, 255);
        draw_rrect_outline(90, 88, 1100, 562, 16, RGB_BORDER, 255);
        for (int r = 0; r < visible && scroll + r < n_items; r++) {
            int i = scroll + r;
            int ry = row_y0 + r * row_h;
            int is_sel = (i == sel);
            if (is_sel) {
                draw_rrect(row_x, ry, row_w, tile_h, 10, RGB_SEL_FILL, 255);
                draw_rrect_outline(row_x, ry, row_w, tile_h, 10, RGB_SEL_BORDER, 255);
                draw_rrect(row_x, ry + 4, 4, tile_h - 8, 2, RGB_SEL_ACCENT, 255);
            }
            TTF_Font *lf = i <= 14 ? f_med : f_sm;
            int ly = i <= 14 ? ry + 7 : ry + 10;
            draw_text_clipped(lf, settings_labels[i], 122, ly, 620, is_sel ? UI_WHITE : UI_TEXT);

            if (i == 0) {
                int pr = touch_pressed(&ts, 760, ry + 4, 390, 30);
                draw_rrect(760, ry + 4, 390, 30, 15, pr ? 7 : 12, pr ? 89 : 74, pr ? 133 : 110, 255);
                draw_rrect_outline(760, ry + 4, 390, 30, 15, RGB_SKY_FG, 255);
                char uval[64];
                snprintf(uval, sizeof uval, "Edit  |  %.28s", cfg.username);
                draw_text_clipped(f_sm, uval, 776, ry + 10, 358, UI_WHITE);
            } else if (i >= 15) {
                int pr = touch_pressed(&ts, 760, ry + 4, 390, 30);
                draw_rrect(760, ry + 4, 390, 30, 15, pr ? 21 : 20, pr ? 128 : 83, pr ? 61 : 45, 255);
                draw_rrect_outline(760, ry + 4, 390, 30, 15, RGB_CTA_BORDER, 255);
                draw_text_centered(f_sm, "Run", 760, ry + 4, 390, 30, UI_WHITE);
            } else {
                int cpr = touch_pressed(&ts, 760, ry + 4, 390, 30);
                int lpr = touch_pressed(&ts, 760, ry + 4, 40, 30);
                int rpr = touch_pressed(&ts, 1110, ry + 4, 40, 30);
                draw_rrect(760, ry + 4, 390, 30, 15, cpr ? 38 : 28, cpr ? 53 : 39, cpr ? 80 : 59, 255);
                draw_rrect_outline(760, ry + 4, 390, 30, 15, is_sel ? 46 : 36, is_sel ? 111 : 48, is_sel ? 82 : 71, 255);
                draw_text_centered(f_med, "<", 760, ry + 4, 40, 30, lpr ? UI_WHITE : UI_MUTED);
                draw_text_centered(f_med, ">", 1110, ry + 4, 40, 30, rpr ? UI_WHITE : UI_MUTED);
                char val[64];
                settings_value(i, val, sizeof val);
                draw_text_centered(f_sm, val, 802, ry + 4, 306, 30, is_sel ? UI_BRIGHT_EMERALD : UI_WHITE);
            }
        }
        draw_scrollbar(1172, row_y0, 504, scroll, visible, n_items);
        {
            char pg[64];
            int last = scroll + visible < n_items ? scroll + visible : n_items;
            snprintf(pg, sizeof pg, "Showing %d-%d of %d  |  Drag to scroll", scroll + 1, last, n_items);
            draw_text_clipped(f_sm, pg, 106, 620, 260, UI_MUTED);
            if (sel == 14)
                draw_text_clipped(f_sm,
                                  "OpenGL backend: native NVC0 or Zink over NVK Vulkan (auto-falls back if unavailable)",
                                  380, 620, 780, UI_MUTED);
        }

        // Footer chrome
        draw_rect(0, 662, 1280, 58, RGB_CHROME, 255);
        draw_rect(0, 662, 1280, 1, RGB_LINE, 255);
        draw_text_clipped(f_sm, status, 28, 671, 1224, UI_AMBER);
        draw_text_clipped(f_sm,
                          "[Up/Down or ZL/ZR] Select  [Left/Right or A] Change/Run  [B] Back  |  Tap controls, arrows or drag to scroll",
                          28, 691, 1224, UI_MUTED);
        SDL_RenderPresent(sdl_ren);
        dirty = 0;
    }
}

int lx_launcher_run(char **out_argv, int max_args) {
    mkdir(LX_ROOT, 0777);
    mkdir(LX_ROOT "/versions", 0777);
    mkdir(LX_ROOT "/libraries", 0777);
    mkdir(LX_ROOT "/assets", 0777);

    int nifm_ok = R_SUCCEEDED(nifmInitialize(NifmServiceType_User));
    int psm_ok = R_SUCCEEDED(psmInitialize());
    curl_global_init(CURL_GLOBAL_DEFAULT);
    setenv("MESA_SWITCH_GL_DRIVER", "nvc0", 1);
    unsetenv("MESA_LOADER_DRIVER_OVERRIDE");

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        lx_logf("launcher: SDL_Init failed: %s\n", SDL_GetError());
        lx_log_flush();
        if (g_dl_curl) { curl_easy_cleanup(g_dl_curl); g_dl_curl = NULL; }
        curl_global_cleanup();
        if (nifm_ok) nifmExit();
        if (psm_ok) psmExit();
        return -1;
    }
    sdl_win = SDL_CreateWindow("mc-nx-jvm", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720, SDL_WINDOW_SHOWN);
    sdl_ren = SDL_CreateRenderer(sdl_win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (sdl_ren) SDL_SetRenderDrawBlendMode(sdl_ren, SDL_BLENDMODE_BLEND);
    TTF_Init();

    f_big = TTF_OpenFontRW(SDL_RWFromConstMem(font_bin, (int)font_bin_size), 1, 28);
    f_med = TTF_OpenFontRW(SDL_RWFromConstMem(font_bin, (int)font_bin_size), 1, 20);
    f_sm  = TTF_OpenFontRW(SDL_RWFromConstMem(font_bin, (int)font_bin_size), 1, 15);
    lx_logf("launcher: UI started (font %p)\n", (void *)f_med);
    lx_log_flush();

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    int modules_ready = 0;
    char modules_error[256] = "";
    {
        ModulesUiProgress mp = { 0, -1 };
        int mrc = lx_jre_modules_ensure_interactive(modules_ui_progress, &mp, modules_ui_cancel, NULL,
                                                    modules_error, sizeof modules_error);
        if (mrc == LX_MODULES_OK) {
            modules_ready = 1;
            lx_logf("launcher: Java runtime modules ready before downloads\n");
        } else {
            lx_logf("launcher: Java runtime modules unavailable (%d): %s\n", mrc, modules_error);
        }
        lx_log_flush();
    }
    int online = is_online(nifm_ok);
    render_progress_screen("Minecraft Switch Launcher",
                           online ? "Fetching Mojang version manifest..." : "Offline: loading cached manifest...",
                           0, 0, 0, 0);
    load_manifest(online);
    lx_logf("launcher: manifest loaded (%d versions)\n", n_all_vers);
    lx_log_flush();

    int sel = 0, scroll = 0, launched_n = -1;
    char status_msg[256] = "Ready. Pick any version and press [A] or tap PLAY.";
    if (!modules_ready) {
        if (!strcmp(modules_error, "JDK modules installation cancelled"))
            snprintf(status_msg, sizeof status_msg, "Java runtime installation cancelled.");
        else
            snprintf(status_msg, sizeof status_msg, "Java runtime error: %.210s", modules_error);
    }
    rebuild_filter(&sel);

    FILE *lef = fopen(LX_ROOT "/last_exit", "r");
    if (lef) {
        int last_code = 1;
        if (fscanf(lef, "%d", &last_code) != 1) last_code = 1;
        fclose(lef);
        remove(LX_ROOT "/last_exit");
        lx_logf("launcher: previous launch returned exit code %d (see lx.log/lx.prev.log; native crash reports have no exit line)\n", last_code);
        lx_log_flush();
        if (last_code != 0) {
            snprintf(status_msg, sizeof status_msg, "Previous launch exited with code %d. Tap Logs or press [B] anytime.", last_code);
            open_log_viewer(last_code);
        }
    }

    u32 bat_pct = 0;
    PsmChargerType chg_type = PsmChargerType_Unconnected;
    unsigned bat_tick = 0;
    int dirty = 1, drag_accum = 0;
    unsigned hold_tick = 0;
    const int rows = 10, row_h = 48, row_tile_h = 42;
    TouchState ts = {0};

    while (appletMainLoop()) {
        if (psm_ok && (bat_tick++ % 60 == 0)) {
            u32 np = bat_pct;
            PsmChargerType nc = chg_type;
            psmGetBatteryChargePercentage(&np);
            psmGetChargerType(&nc);
            if (np != bat_pct || nc != chg_type) {
                bat_pct = np;
                chg_type = nc;
                dirty = 1;
            }
        }
        padUpdate(&pad);
        u64 down = padGetButtonsDown(&pad), held = padGetButtons(&pad);
        poll_touch(&ts);
        if (down || ts.changed) dirty = 1;
        if ((down & HidNpadButton_Minus) || touch_tapped(&ts, 1156, 15, 96, 36)) {
            launched_n = -1;
            break;
        }

        int do_up = (down & (HidNpadButton_Up | HidNpadButton_StickLUp)) != 0;
        int do_dn = (down & (HidNpadButton_Down | HidNpadButton_StickLDown)) != 0;
        u64 nav = HidNpadButton_Up | HidNpadButton_StickLUp | HidNpadButton_Down | HidNpadButton_StickLDown;
        if (!do_up && !do_dn && (held & nav)) {
            if (++hold_tick > 14 && (hold_tick % 3 == 0)) {
                do_up = (held & (HidNpadButton_Up | HidNpadButton_StickLUp)) != 0;
                do_dn = (held & (HidNpadButton_Down | HidNpadButton_StickLDown)) != 0;
            }
        } else if (!(held & nav)) {
            hold_tick = 0;
        }
        if (do_up || do_dn) dirty = 1;
        if (!dirty) {
            svcSleepThread(16000000ll);
            continue;
        }

        int activate = 0;
        int req_logs = 0, req_mods = 0, req_settings = 0, req_user = 0, req_fabric = 0;
        int req_ram_next = 0, req_sens_next = 0, req_res_next = 0, req_gc_next = 0, req_gyro_toggle = 0;

        if (ts.tapped) {
            int tx = ts.tap_x, ty = ts.tap_y;
            if (touch_tapped(&ts, 1028, 15, 120, 36)) req_logs = 1;
            if (ty >= 78 && ty <= 116) {
                for (int t = 0; t < FILTER_COUNT; t++) {
                    int bx = 28 + t * 246;
                    if (touch_tapped(&ts, bx, 78, 236, 38)) {
                        cfg.filter = t;
                        rebuild_filter(&sel);
                        scroll = 0;
                        save_cfg();
                        break;
                    }
                }
            }
            if (tx >= 40 && tx < 746 && ty >= 140 && ty < 620) {
                int r = (ty - 140) / row_h;
                int ry = 140 + r * row_h;
                int idx = scroll + r;
                if (r >= 0 && r < rows && ty <= ry + row_tile_h && idx >= 0 && idx < n_vis) {
                    if (idx == sel) activate = 1;
                    else sel = idx;
                }
            }
            if (touch_tapped(&ts, 812, 214, 418, 58) && n_vis > 0) activate = 1;
            if (touch_tapped(&ts, 812, 286, 203, 44)) req_mods = 1;
            if (touch_tapped(&ts, 1027, 286, 203, 44)) req_fabric = 1;
            if (touch_tapped(&ts, 812, 342, 203, 44)) req_settings = 1;
            if (touch_tapped(&ts, 1027, 342, 203, 44)) req_logs = 1;
            if (touch_tapped(&ts, 812, 396, 418, 44)) req_user = 1;
            if (touch_tapped(&ts, 812, 446, 418, 44)) req_ram_next = 1;
            if (touch_tapped(&ts, 812, 496, 418, 44)) req_res_next = 1;
            if (touch_tapped(&ts, 812, 546, 418, 44)) req_gc_next = 1;
            if (touch_tapped(&ts, 1130, 607, 86, 26)) req_sens_next = 1;
            else if (touch_tapped(&ts, 812, 596, 418, 44)) req_gyro_toggle = 1;
        }

        if (down & HidNpadButton_B) req_logs = 1;
        if (down & HidNpadButton_L) {
            cfg.filter = (cfg.filter + FILTER_COUNT - 1) % FILTER_COUNT;
            rebuild_filter(&sel);
            scroll = 0;
            save_cfg();
        }
        if (down & HidNpadButton_ZL) req_mods = 1;
        if (down & HidNpadButton_R) {
            cfg.filter = (cfg.filter + 1) % FILTER_COUNT;
            rebuild_filter(&sel);
            scroll = 0;
            save_cfg();
        }
        if (down & HidNpadButton_X) req_user = 1;
        if (down & HidNpadButton_Y) req_settings = 1;
        if (down & HidNpadButton_Right) req_sens_next = 1;
        if (down & HidNpadButton_Left) req_ram_next = 1;
        if (down & HidNpadButton_StickL) req_res_next = 1;
        if (down & HidNpadButton_ZR) req_fabric = 1;
        if ((down & (HidNpadButton_A | HidNpadButton_Plus)) && n_vis > 0) activate = 1;

        if (do_dn && sel + 1 < n_vis) sel++;
        if (do_up && sel > 0) sel--;
        if (down & HidNpadButton_StickRUp) { sel -= 10; if (sel < 0) sel = 0; }
        if (down & HidNpadButton_StickRDown) { sel += 10; if (sel >= n_vis) sel = n_vis > 0 ? n_vis - 1 : 0; }

        int max_scroll = n_vis > rows ? n_vis - rows : 0;
        if (!ts.active) drag_accum = 0;
        if (ts.active && ts.dragging && pt_in(ts.down_x, ts.down_y, 28, 128, 744, 522)) {
            drag_accum += ts.drag_dy;
            while (drag_accum <= -row_h) {
                drag_accum += row_h;
                if (scroll < max_scroll) scroll++;
            }
            while (drag_accum >= row_h) {
                drag_accum -= row_h;
                if (scroll > 0) scroll--;
            }
            if (scroll < 0) scroll = 0;
            if (scroll > max_scroll) scroll = max_scroll;
            if (n_vis > 0) {
                if (sel < scroll) sel = scroll;
                if (sel >= scroll + rows) sel = scroll + rows - 1;
                if (sel >= n_vis) sel = n_vis - 1;
            }
            dirty = 1;
        }

        if (down & HidNpadButton_StickR) {
            int rc = apply_cpu_profile();
            snprintf(status_msg, sizeof status_msg, "%s", rc == 0
                     ? "CPU preset applied. You can adjust the distances in Minecraft."
                     : "Could not apply CPU preset. Check options.txt and SD card space.");
        }

        if (req_logs) { open_log_viewer(0); dirty = 1; }
        if (req_mods) {
            const char *mid = (n_vis > 0 && sel >= 0 && sel < n_vis) ? all_vers[vis_idx[sel]].id : cfg.selected_ver;
            open_mod_manager(mid);
            dirty = 1;
        }
        if (req_settings) {
            open_settings_modal(nifm_ok);
            rebuild_filter(&sel);
            online = is_online(nifm_ok);
            dirty = 1;
        }
        if (req_user) { edit_username_kbd(); dirty = 1; }
        if (req_ram_next) {
            int k = 0; while (k < 6 && ram_steps[k] <= cfg.ram_mb) k++;
            cfg.ram_mb = ram_steps[k % 6];
            apply_runtime_cfg();
            save_cfg();
        }
        if (req_sens_next) {
            int k = 0; while (k < 7 && sens_steps[k] <= cfg.gyro_sens + 0.05f) k++;
            cfg.gyro_sens = sens_steps[k % 7];
            apply_runtime_cfg();
            save_cfg();
        }
        if (req_res_next) {
            cfg.video_mode = (cfg.video_mode + 1) % (int)(sizeof game_heights / sizeof game_heights[0]);
            apply_runtime_cfg();
            save_cfg();
        }
        if (req_gc_next) {
            cfg.gc_mode = (cfg.gc_mode + 1) % 3;
            apply_runtime_cfg();
            save_cfg();
            snprintf(status_msg, sizeof status_msg, "GC mode: %s",
                     cfg.gc_mode == 0 ? "SerialGC" : cfg.gc_mode == 1 ? "ParallelGC" : "G1GC");
        }
        if (req_gyro_toggle) {
            cfg.gyro_enabled = !cfg.gyro_enabled;
            apply_runtime_cfg();
            save_cfg();
        }
        if (req_fabric && n_vis > 0) {
            McVer *v = &all_vers[vis_idx[sel]];
            char fid[64] = "", err[256] = "";
            if (install_fabric_for_version(v, fid, sizeof fid, err, sizeof err) == 0) {
                snprintf(cfg.selected_ver, sizeof cfg.selected_ver, "%s", fid);
                save_cfg();
                scan_installed_versions();
                rebuild_filter(&sel);
                snprintf(status_msg, sizeof status_msg, "Installed %s! Tap PLAY or press [A].", fid);
            } else {
                snprintf(status_msg, sizeof status_msg, "Fabric error: %s", err);
            }
        }
        if (activate && n_vis > 0) {
            McVer *v = &all_vers[vis_idx[sel]];
            snprintf(cfg.selected_ver, sizeof cfg.selected_ver, "%s", v->id);
            save_cfg();
            lx_gl_driver = cfg.gl_driver;
            if (!modules_ready) {
                ModulesUiProgress mp = { 0, -1 };
                char merr[256] = "";
                int mrc = lx_jre_modules_ensure_interactive(modules_ui_progress, &mp, modules_ui_cancel, NULL,
                                                            merr, sizeof merr);
                if (mrc != LX_MODULES_OK) {
                    snprintf(status_msg, sizeof status_msg, "Java runtime error: %.210s", merr);
                    lx_logf("launcher: launch blocked before downloads/JVM: modules failure (%d): %s\n", mrc, merr);
                    lx_log_flush();
                    SDL_SetRenderDrawColor(sdl_ren, RGB_BG, 255);
                    SDL_RenderClear(sdl_ren);
                    draw_rrect(140, 200, 1000, 300, 18, RGB_CARD, 255);
                    draw_rrect_outline(140, 200, 1000, 300, 18, RGB_BORDER, 255);
                    draw_text_clipped(f_big, "Java runtime error", 180, 228, 920, UI_AMBER);
                    draw_text_clipped(f_med, merr, 180, 286, 920, UI_WHITE);
                    draw_text_clipped(f_sm, "Press [A] to return. See sdmc:/mc/lx.log for details.", 180, 342, 920, UI_MUTED);
                    SDL_RenderPresent(sdl_ren);
                    svcSleepThread(1500000000ll);
                    dirty = 1;
                    continue;
                }
                modules_ready = 1;
                lx_logf("launcher: Java runtime modules ready before game downloads\n");
                lx_log_flush();
            }
            char err[256] = "";
            int n = prepare_and_build_args(v, out_argv, max_args, err, sizeof err);
            if (n > 0) {
                launched_n = n;
                break;
            }
            snprintf(status_msg, sizeof status_msg, "Error: %s", err);
            scan_installed_versions();
            rebuild_filter(&sel);
        }

        if (n_vis <= 0) {
            sel = 0;
            scroll = 0;
        } else {
            if (sel < 0) sel = 0;
            if (sel >= n_vis) sel = n_vis - 1;
            max_scroll = n_vis > rows ? n_vis - rows : 0;
            if (scroll < 0) scroll = 0;
            if (scroll > max_scroll) scroll = max_scroll;
            if (sel < scroll) scroll = sel;
            if (sel >= scroll + rows) scroll = sel - rows + 1;
        }

        SDL_SetRenderDrawColor(sdl_ren, RGB_BG, 255);
        SDL_RenderClear(sdl_ren);

        // Header chrome
        draw_rect(0, 0, 1280, 66, RGB_CHROME, 255);
        draw_rect(0, 66, 1280, 1, RGB_LINE, 255);
        draw_mc_icon(28, 15, 36);
        draw_text(f_big, "MINECRAFT", 76, 16, UI_EMERALD);
        int hx = 76 + text_width(f_big, "MINECRAFT") + 10;
        draw_text(f_med, "HORIZON NX", hx, 21, UI_WHITE);
        hx += text_width(f_med, "HORIZON NX") + 14;
        draw_pill(f_sm, "OpenJDK 25 JIT", hx, 21, 26, RGB_SKY_BG, UI_SKY);

        draw_pill(f_sm, online ? "ONLINE" : "OFFLINE", 790, 21, 24,
                  online ? 20 : 69, online ? 83 : 26, online ? 45 : 3,
                  online ? UI_EMERALD : UI_AMBER);
        if (psm_ok) draw_battery_widget(896, 23, bat_pct, chg_type);
        draw_btn(1028, 15, 120, 36, "Logs [B]", 4, touch_pressed(&ts, 1028, 15, 120, 36));
        draw_btn(1156, 15, 96, 36, "Quit [-]", 4, touch_pressed(&ts, 1156, 15, 96, 36));

        // Filter tabs
        for (int t = 0; t < FILTER_COUNT; t++) {
            int bx = 28 + t * 246;
            int pr = touch_pressed(&ts, bx, 78, 236, 38);
            if (t == cfg.filter) {
                draw_rrect(bx, 78, 236, 38, 12, RGB_SEL_FILL, 255);
                draw_rrect_outline(bx, 78, 236, 38, 12, RGB_SEL_BORDER, 255);
            } else {
                draw_rrect(bx, 78, 236, 38, 12, pr ? 38 : 28, pr ? 53 : 39, pr ? 80 : 59, 255);
                draw_rrect_outline(bx, 78, 236, 38, 12, RGB_BORDER, 255);
            }
            draw_text_centered(f_sm, filter_names[t], bx, 78, 236, 38, t == cfg.filter ? UI_BRIGHT_EMERALD : UI_MUTED);
        }

        // Left version list card
        draw_rrect(28, 128, 744, 522, 16, RGB_CARD, 255);
        draw_rrect_outline(28, 128, 744, 522, 16, RGB_BORDER, 255);
        if (n_vis == 0) {
            draw_text_clipped(f_med, "No versions match this filter.", 52, 166, 696, UI_MUTED);
        }
        for (int r = 0; r < rows && scroll + r < n_vis; r++) {
            int idx = vis_idx[scroll + r];
            McVer *v = &all_vers[idx];
            int ry = 140 + r * row_h;
            int is_sel = (scroll + r == sel);
            if (is_sel) {
                draw_rrect(40, ry, 706, row_tile_h, 10, RGB_SEL_FILL, 255);
                draw_rrect_outline(40, ry, 706, row_tile_h, 10, RGB_SEL_BORDER, 255);
                draw_rrect(40, ry + 5, 4, row_tile_h - 10, 2, RGB_SEL_ACCENT, 255);
            }
            draw_text_clipped(f_med, v->id, 54, ry + 9, 310, is_sel ? UI_WHITE : UI_TEXT);
            const char *tp;
            Uint8 tr, tg, tb;
            SDL_Color tfg;
            if (!strcmp(v->id, "1.5.2")) {
                tp = "CLASSIC"; tr = 69; tg = 26; tb = 3; tfg = UI_AMBER;
            } else if (!strncmp(v->id, "fabric-", 7)) {
                tp = "FABRIC"; tr = 12; tg = 74; tb = 110; tfg = UI_SKY;
            } else if (!strcmp(v->type, "release")) {
                tp = "RELEASE"; tr = 20; tg = 83; tb = 45; tfg = UI_EMERALD;
            } else if (!strcmp(v->type, "snapshot")) {
                tp = "SNAPSHOT"; tr = 69; tg = 26; tb = 3; tfg = UI_AMBER;
            } else if (!strcmp(v->type, "local") || !strcmp(v->type, "custom")) {
                tp = "LOCAL"; tr = 30; tg = 41; tb = 59; tfg = UI_MUTED;
            } else {
                tp = "CLASSIC"; tr = 69; tg = 26; tb = 3; tfg = UI_AMBER;
            }
            draw_pill(f_sm, tp, 374, ry + 9, 24, tr, tg, tb, tfg);
            const char *st = v->installed ? "INSTALLED" : "DOWNLOAD";
            int sw = text_width(f_sm, st) + 18;
            draw_pill(f_sm, st, 746 - 12 - sw, ry + 9, 24,
                      v->installed ? 20 : 30, v->installed ? 83 : 41, v->installed ? 45 : 59,
                      v->installed ? UI_EMERALD : UI_MUTED);
        }
        draw_scrollbar(758, 140, 480, scroll, rows, n_vis);

        // Right hero launch & tuning card
        draw_rrect(790, 128, 462, 522, 16, RGB_CARD, 255);
        draw_rrect_outline(790, 128, 462, 522, 16, RGB_BORDER, 255);
        draw_text(f_sm, "SELECTED VERSION", 812, 140, UI_MUTED);
        int has_sel = n_vis > 0 && sel >= 0 && sel < n_vis;
        const char *sel_id = has_sel ? all_vers[vis_idx[sel]].id : "(none)";
        int sel_installed = has_sel ? all_vers[vis_idx[sel]].installed : 0;
        const char *sel_pill = !has_sel ? "NO VERSION" : (sel_installed ? "INSTALLED" : "DOWNLOAD");
        int sel_pw = text_width(f_sm, sel_pill) + 18;
        int sel_px = 1230 - sel_pw;
        draw_text_clipped(f_big, sel_id, 812, 158, sel_px - 812 - 10, UI_WHITE);
        draw_pill(f_sm, sel_pill, sel_px, 162, 24,
                  !has_sel ? 30 : (sel_installed ? 20 : 30),
                  !has_sel ? 41 : (sel_installed ? 83 : 41),
                  !has_sel ? 59 : (sel_installed ? 45 : 59),
                  !has_sel ? UI_MUTED : (sel_installed ? UI_EMERALD : UI_MUTED));

        if (has_sel) draw_btn(812, 214, 418, 58, sel_installed ? "PLAY  [A]" : "DOWNLOAD & PLAY  [A]",
                              1, touch_pressed(&ts, 812, 214, 418, 58));
        else draw_btn(812, 214, 418, 58, "NO VERSION SELECTED", 4, 0);

        draw_btn(812, 286, 203, 44, "Mods & Shaders [ZL]", 2, touch_pressed(&ts, 812, 286, 203, 44));
        draw_btn(1027, 286, 203, 44, "Install Fabric [ZR]", 0, touch_pressed(&ts, 1027, 286, 203, 44));
        draw_btn(812, 342, 203, 44, "Settings [Y]", 0, touch_pressed(&ts, 812, 342, 203, 44));
        draw_btn(1027, 342, 203, 44, "Crash / Logs [B]", 0, touch_pressed(&ts, 1027, 342, 203, 44));

        // Quick tuning tiles (all tappable)
        int t1p = touch_pressed(&ts, 812, 396, 418, 44);
        draw_rrect(812, 396, 418, 44, 10, t1p ? 38 : 28, t1p ? 53 : 39, t1p ? 80 : 59, 255);
        draw_rrect_outline(812, 396, 418, 44, 10, RGB_BORDER, 255);
        draw_text(f_sm, "Player [X]", 826, 409, UI_MUTED);
        draw_text_clipped(f_med, cfg.username, 958, 405, 258, UI_WHITE);

        int t2p = touch_pressed(&ts, 812, 446, 418, 44);
        draw_rrect(812, 446, 418, 44, 10, t2p ? 38 : 28, t2p ? 53 : 39, t2p ? 80 : 59, 255);
        draw_rrect_outline(812, 446, 418, 44, 10, RGB_BORDER, 255);
        draw_text(f_sm, "JVM RAM [<]", 826, 459, UI_MUTED);
        {
            char ram[32];
            snprintf(ram, sizeof ram, "%d MiB", cfg.ram_mb);
            draw_text_clipped(f_med, ram, 958, 455, 258, UI_WHITE);
        }

        int t3p = touch_pressed(&ts, 812, 496, 418, 44);
        draw_rrect(812, 496, 418, 44, 10, t3p ? 38 : 28, t3p ? 53 : 39, t3p ? 80 : 59, 255);
        draw_rrect_outline(812, 496, 418, 44, 10, RGB_BORDER, 255);
        draw_text(f_sm, "Resolution [L3]", 826, 509, UI_MUTED);
        {
            char res[32];
            if (game_heights[cfg.video_mode] == 0) snprintf(res, sizeof res, "Auto");
            else snprintf(res, sizeof res, "%dp", game_heights[cfg.video_mode]);
            draw_text_clipped(f_med, res, 958, 505, 258, UI_WHITE);
        }

        int t4p = touch_pressed(&ts, 812, 546, 418, 44);
        draw_rrect(812, 546, 418, 44, 10, t4p ? 38 : 28, t4p ? 53 : 39, t4p ? 80 : 59, 255);
        draw_rrect_outline(812, 546, 418, 44, 10, RGB_BORDER, 255);
        draw_text(f_sm, "GC Mode", 826, 559, UI_MUTED);
        draw_text_clipped(f_med, cfg.gc_mode == 1 ? "Parallel" : cfg.gc_mode == 2 ? "G1GC" : "Serial",
                          958, 555, 258, UI_WHITE);

        int t5p = touch_pressed(&ts, 812, 596, 418, 44);
        draw_rrect(812, 596, 418, 44, 10, t5p ? 38 : 28, t5p ? 53 : 39, t5p ? 80 : 59, 255);
        draw_rrect_outline(812, 596, 418, 44, 10, RGB_BORDER, 255);
        draw_text(f_sm, "Gyro Aim", 826, 609, UI_MUTED);
        {
            draw_text_clipped(f_med, cfg.gyro_enabled ? "ON" : "OFF", 952, 607, 170,
                              cfg.gyro_enabled ? UI_EMERALD : UI_AMBER);
            int bp = touch_pressed(&ts, 1130, 607, 86, 26);
            draw_rrect(1130, 607, 86, 26, 13, bp ? 7 : 12, bp ? 89 : 74, bp ? 133 : 110, 255);
            draw_rrect_outline(1130, 607, 86, 26, 13, RGB_SKY_FG, 255);
            char sens[16];
            snprintf(sens, sizeof sens, "%.1fx", cfg.gyro_sens);
            draw_text_centered(f_sm, sens, 1130, 607, 86, 26, UI_WHITE);
        }

        // Compact footer chrome
        draw_rect(0, 662, 1280, 58, RGB_CHROME, 255);
        draw_rect(0, 662, 1280, 1, RGB_LINE, 255);
        SDL_Color scol = UI_AMBER;
        if (!strncmp(status_msg, "Ready", 5) || !strncmp(status_msg, "Installed", 9) ||
            !strncmp(status_msg, "CPU preset applied", 18) || !strncmp(status_msg, "Disabled", 8) ||
            !strncmp(status_msg, "Enabled", 7))
            scol = UI_EMERALD;
        draw_text_clipped(f_sm, status_msg, 28, 681, 780, scol);
        const char *hint = "[A] Play  [ZL] Mods  [Y] Settings  [B] Logs  Touch & Swipe";
        int hwid = text_width(f_sm, hint);
        int hint_x = 1252 - hwid;
        if (hint_x < 820) hint_x = 820;
        draw_text_clipped(f_sm, hint, hint_x, 681, 1252 - hint_x, UI_MUTED);

        SDL_RenderPresent(sdl_ren);
        dirty = 0;
    }

    apply_runtime_cfg();

    free(all_vers);
    all_vers = NULL;
    n_all_vers = cap_all_vers = 0;
    free(vis_idx);
    vis_idx = NULL;
    n_vis = 0;

    if (f_big) TTF_CloseFont(f_big);
    if (f_med) TTF_CloseFont(f_med);
    if (f_sm) TTF_CloseFont(f_sm);
    TTF_Quit();
    SDL_DestroyRenderer(sdl_ren);
    SDL_DestroyWindow(sdl_win);
    SDL_Quit();
    if (g_dl_curl) { curl_easy_cleanup(g_dl_curl); g_dl_curl = NULL; }
    curl_global_cleanup();
    if (nifm_ok) nifmExit();
    if (psm_ok) psmExit();
    return launched_n;
}
