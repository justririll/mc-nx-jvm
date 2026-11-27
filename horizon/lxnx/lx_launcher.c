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
#include <sys/stat.h>
#include <unistd.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <curl/curl.h>
#include <jansson.h>
#include "lx.h"
#include "font_bin.h"

extern int lx_padkbm_enabled;
extern int lx_gyro_enabled;
extern float lx_gyro_sens;

#define MANIFEST_URL "https://piston-meta.mojang.com/mc/game/version_manifest_v2.json"
#define MANIFEST_CACHE LX_ROOT "/versions/version_manifest_v2.json"
#define CONFIG_PATH LX_ROOT "/launcher.json"

typedef struct {
    char id[64];
    char type[24];
    char url[256];
    int installed;
} McVer;

typedef struct {
    char username[32];
    char selected_ver[64];
    int ram_mb;
    int gyro_enabled;
    float gyro_sens;
    int filter; // 0=Releases, 1=Snapshots, 2=All, 3=Installed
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
    char tmp[512];
    snprintf(tmp, sizeof tmp, "%s", path);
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

static void save_cfg(void) {
    mkdirs_parent(CONFIG_PATH);
    json_t *j = json_object();
    json_object_set_new(j, "username", json_string(cfg.username));
    json_object_set_new(j, "selected_ver", json_string(cfg.selected_ver));
    json_object_set_new(j, "ram_mb", json_integer(cfg.ram_mb));
    json_object_set_new(j, "gyro_enabled", json_integer(cfg.gyro_enabled));
    json_object_set_new(j, "gyro_sens", json_real((double)cfg.gyro_sens));
    json_object_set_new(j, "filter", json_integer(cfg.filter));
    json_dump_file(j, CONFIG_PATH, JSON_INDENT(2));
    json_decref(j);
}

static void load_cfg(void) {
    snprintf(cfg.username, sizeof cfg.username, "SwitchPlayer");
    snprintf(cfg.selected_ver, sizeof cfg.selected_ver, "26.1.2");
    cfg.ram_mb = 896;
    cfg.gyro_enabled = 1;
    cfg.gyro_sens = 2.0f;
    cfg.filter = 0;
    json_error_t err;
    json_t *j = json_load_file(CONFIG_PATH, 0, &err);
    if (!j) return;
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
    if (json_is_integer(jf)) cfg.filter = (int)json_integer_value(jf);
    json_decref(j);
}

// --- Rendering helpers ---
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

static void draw_rect(int x, int y, int w, int h, Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
    SDL_SetRenderDrawColor(sdl_ren, r, g, b, a);
    SDL_Rect rc = { x, y, w, h };
    SDL_RenderFillRect(sdl_ren, &rc);
}

static void draw_outline(int x, int y, int w, int h, Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
    SDL_SetRenderDrawColor(sdl_ren, r, g, b, a);
    SDL_Rect rc = { x, y, w, h };
    SDL_RenderDrawRect(sdl_ren, &rc);
}

static void render_progress_screen(const char *title, const char *detail, int cur, int total, curl_off_t dlnow, curl_off_t dltotal) {
    SDL_SetRenderDrawColor(sdl_ren, 16, 19, 26, 255);
    SDL_RenderClear(sdl_ren);
    draw_rect(140, 220, 1000, 260, 26, 31, 42, 255);
    draw_outline(140, 220, 1000, 260, 74, 222, 128, 255);
    SDL_Color white = { 242, 246, 252, 255 };
    SDL_Color green = { 74, 222, 128, 255 };
    SDL_Color muted = { 160, 174, 192, 255 };
    draw_text(f_big, title, 180, 252, green);
    draw_text(f_med, detail, 180, 310, white);
    draw_rect(180, 366, 920, 34, 40, 46, 60, 255);
    double bytes_pct = dltotal > 0 ? (double)dlnow / (double)dltotal : 0.0;
    if (bytes_pct < 0) bytes_pct = 0;
    if (bytes_pct > 1) bytes_pct = 1;
    double frac = total > 0 ? ((double)(cur > 0 ? cur - 1 : 0) + bytes_pct) / (double)total : bytes_pct;
    if (frac < 0) frac = 0;
    if (frac > 1) frac = 1;
    draw_rect(182, 368, (int)(916 * frac), 30, 74, 222, 128, 255);
    char sub[128];
    if (total > 0) {
        snprintf(sub, sizeof sub, "%d / %d (%d%%)   [Hold B to cancel]", cur, total, (int)(frac * 100.0));
    } else if (dltotal > 0) {
        snprintf(sub, sizeof sub, "%.1f / %.1f MB (%d%%)   [Hold B to cancel]",
                 (double)dlnow / (1024.0 * 1024.0), (double)dltotal / (1024.0 * 1024.0), (int)(frac * 100.0));
    } else if (dlnow > 0) {
        snprintf(sub, sizeof sub, "%.1f MB ...   [Hold B to cancel]", (double)dlnow / (1024.0 * 1024.0));
    } else {
        snprintf(sub, sizeof sub, "Connecting...   [Hold B to cancel]");
    }
    draw_text(f_sm, sub, 180, 418, muted);
    SDL_RenderPresent(sdl_ren);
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

// --- Version catalog ---
static void add_or_update_ver(const char *id, const char *type, const char *url, int installed) {
    for (int i = 0; i < n_all_vers; i++) {
        if (!strcmp(all_vers[i].id, id)) {
            if (installed) all_vers[i].installed = 1;
            if (url && *url && !all_vers[i].url[0]) snprintf(all_vers[i].url, sizeof all_vers[i].url, "%s", url);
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
            add_or_update_ver(de->d_name, "local", NULL, has_jar ? 1 : 0);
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
            if (!id || !*id) continue;
            char jarp[512];
            snprintf(jarp, sizeof jarp, LX_ROOT "/versions/%s/%s.jar", id, id);
            add_or_update_ver(id, tp, ur, file_exists_nonempty(jarp, 0));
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

static int has_controller_mod(void) {
    DIR *d = opendir(LX_ROOT "/mods");
    if (!d) return 0;
    struct dirent *de;
    int found = 0;
    while ((de = readdir(d)) != NULL) {
        size_t len = strlen(de->d_name);
        if (len < 5 || strcmp(de->d_name + len - 4, ".jar")) continue;
        if (ci_contains(de->d_name, "midnightcontrols") || ci_contains(de->d_name, "controlify")) {
            found = 1;
            break;
        }
    }
    closedir(d);
    return found;
}

static char *subst_vars(const char *src, const char *ver, const char *assets_idx) {
    static char buf[1024];
    char *d = buf, *end = buf + sizeof buf - 1;
    for (const char *s = src; *s && d < end;) {
        if (s[0] == '$' && s[1] == '{') {
            const char *cl = strchr(s + 2, '}');
            if (cl) {
                size_t klen = (size_t)(cl - (s + 2));
                const char *rep = "";
                if (!strncmp(s + 2, "auth_player_name", klen)) rep = cfg.username;
                else if (!strncmp(s + 2, "version_name", klen)) rep = ver;
                else if (!strncmp(s + 2, "game_directory", klen)) rep = "/";
                else if (!strncmp(s + 2, "assets_root", klen)) rep = "/assets";
                else if (!strncmp(s + 2, "assets_index_name", klen)) rep = assets_idx;
                else if (!strncmp(s + 2, "auth_uuid", klen)) rep = "00000000-0000-3000-8000-000000000000";
                else if (!strncmp(s + 2, "auth_access_token", klen)) rep = "0";
                else if (!strncmp(s + 2, "clientid", klen)) rep = "0";
                else if (!strncmp(s + 2, "auth_xuid", klen)) rep = "0";
                else if (!strncmp(s + 2, "user_type", klen)) rep = "msa";
                else if (!strncmp(s + 2, "version_type", klen)) rep = "release";
                else if (!strncmp(s + 2, "user_properties", klen)) rep = "{}";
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
    char grp[128]; snprintf(grp, sizeof grp, "%s", copy);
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
        char full[512]; snprintf(full, sizeof full, LX_ROOT "/libraries/%s", lpath);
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
        char full[512]; snprintf(full, sizeof full, LX_ROOT "/libraries/%s", lpath);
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

static int prepare_and_build_args(const McVer *v, char **out_argv, int max_args, char *errbuf, size_t errcap) {
    char vjson_path[512], vjar_path[512];
    snprintf(vjson_path, sizeof vjson_path, LX_ROOT "/versions/%s/%s.json", v->id, v->id);

    if (!file_exists_nonempty(vjson_path, 0)) {
        if (!v->url[0]) { snprintf(errbuf, errcap, "No download URL for %s", v->id); return -1; }
        render_progress_screen("Downloading version metadata...", v->id, 0, 0, 0, 0);
        MemBuf mb;
        if (download_to_mem(v->url, &mb, vjson_path) != 0) {
            snprintf(errbuf, errcap, "Failed to download %s.json", v->id);
            return -1;
        }
        free(mb.data);
    }

    json_error_t jerr;
    json_t *vj = json_load_file(vjson_path, 0, &jerr);
    if (!vj) { snprintf(errbuf, errcap, "Bad JSON: %s", jerr.text); return -1; }

    json_t *parent_vj = NULL;
    const char *parent_id = json_string_value(json_object_get(vj, "inheritsFrom"));
    const char *jar_id = (parent_id && parent_id[0]) ? parent_id : v->id;
    lx_padkbm_enabled = 1;
    if (parent_id && parent_id[0]) {
        if (has_controller_mod()) {
            lx_padkbm_enabled = 0;
            lx_logf("launcher: controller mod detected, using native GLFW gamepad mode\n");
        }
        char pjson_path[512];
        snprintf(pjson_path, sizeof pjson_path, LX_ROOT "/versions/%s/%s.json", parent_id, parent_id);
        parent_vj = json_load_file(pjson_path, 0, &jerr);
        if (!parent_vj) { json_decref(vj); snprintf(errbuf, errcap, "Missing parent version %s.json", parent_id); return -1; }
    }
    json_t *jar_vj = parent_vj ? parent_vj : vj;
    snprintf(vjar_path, sizeof vjar_path, LX_ROOT "/versions/%s/%s.jar", jar_id, jar_id);

    // 1. Client JAR
    json_t *dl_client = json_object_get(json_object_get(jar_vj, "downloads"), "client");
    long long client_sz = json_integer_value(json_object_get(dl_client, "size"));
    const char *client_url = json_string_value(json_object_get(dl_client, "url"));
    if (!file_exists_nonempty(vjar_path, client_sz)) {
        if (!client_url) { if (parent_vj) json_decref(parent_vj); json_decref(vj); snprintf(errbuf, errcap, "Missing client URL"); return -1; }
        int rc = download_file(client_url, vjar_path, "Downloading client JAR", jar_id, 0, 0);
        if (rc != 0) { if (parent_vj) json_decref(parent_vj); json_decref(vj); snprintf(errbuf, errcap, rc == -2 ? "Cancelled" : "Client JAR download failed"); return -1; }
    }

    // 2. Pure-Java libraries + build classpath (child overrides parent by group:artifact)
    json_t *libs = json_object_get(vj, "libraries");
    json_t *parent_libs = parent_vj ? json_object_get(parent_vj, "libraries") : NULL;
    size_t cp_cap = 131072;
    char *cp = malloc(cp_cap);
    size_t cp_len = (size_t)snprintf(cp, cp_cap, "-Djava.class.path=");

    char (*seen_cnt)[128] = calloc(256, 128);
    char (*seen_dl)[128] = calloc(256, 128);
    int nseen_cnt = 0, nseen_dl = 0;
    int dl_total = count_missing_libs(libs, seen_cnt, &nseen_cnt, 256);
    if (parent_libs) dl_total += count_missing_libs(parent_libs, seen_cnt, &nseen_cnt, 256);
    free(seen_cnt);

    int dl_cur = 0;
    int lrc = process_libs(libs, seen_dl, &nseen_dl, 256, &cp, &cp_len, &cp_cap, &dl_cur, dl_total);
    if (lrc == 0 && parent_libs)
        lrc = process_libs(parent_libs, seen_dl, &nseen_dl, 256, &cp, &cp_len, &cp_cap, &dl_cur, dl_total);
    free(seen_dl);
    if (lrc != 0) {
        free(cp);
        if (parent_vj) json_decref(parent_vj);
        json_decref(vj);
        snprintf(errbuf, errcap, lrc == -2 ? "Cancelled" : "Library download failed");
        return -1;
    }
    size_t jneed = cp_len + strlen("/versions/") + 2 * strlen(jar_id) + 8;
    if (jneed >= cp_cap) { cp_cap = jneed + 1024; cp = realloc(cp, cp_cap); }
    snprintf(cp + cp_len, cp_cap - cp_len, "/versions/%s/%s.jar", jar_id, jar_id);

    // 3. Assets index + asset objects
    json_t *ai = json_object_get(vj, "assetIndex");
    if (!ai && parent_vj) ai = json_object_get(parent_vj, "assetIndex");
    const char *ai_id = json_string_value(json_object_get(ai, "id"));
    const char *ai_url = json_string_value(json_object_get(ai, "url"));
    long long ai_sz = json_integer_value(json_object_get(ai, "size"));
    if (!ai_id) ai_id = "legacy";
    char ai_path[512];
    snprintf(ai_path, sizeof ai_path, LX_ROOT "/assets/indexes/%s.json", ai_id);
    if (!file_exists_nonempty(ai_path, ai_sz) && ai_url) {
        int rc = download_file(ai_url, ai_path, "Downloading asset index...", ai_id, 0, 0);
        if (rc != 0) { free(cp); if (parent_vj) json_decref(parent_vj); json_decref(vj); snprintf(errbuf, errcap, rc == -2 ? "Cancelled" : "Asset index download failed"); return -1; }
    }
    json_t *aij = json_load_file(ai_path, 0, &jerr);
    if (aij) {
        json_t *objs = json_object_get(aij, "objects");
        int miss = 0;
        const char *k; json_t *val;
        json_object_foreach(objs, k, val) {
            const char *h = json_string_value(json_object_get(val, "hash"));
            long long sz = json_integer_value(json_object_get(val, "size"));
            if (!h || strlen(h) < 2) continue;
            char ap[512]; snprintf(ap, sizeof ap, LX_ROOT "/assets/objects/%.2s/%s", h, h);
            if (!file_exists_nonempty(ap, sz)) miss++;
        }
        int acur = 0;
        if (miss > 0) {
            json_object_foreach(objs, k, val) {
                const char *h = json_string_value(json_object_get(val, "hash"));
                long long sz = json_integer_value(json_object_get(val, "size"));
                if (!h || strlen(h) < 2) continue;
                char ap[512]; snprintf(ap, sizeof ap, LX_ROOT "/assets/objects/%.2s/%s", h, h);
                if (file_exists_nonempty(ap, sz)) continue;
                acur++;
                char aurl[256]; snprintf(aurl, sizeof aurl, "https://resources.download.minecraft.net/%.2s/%s", h, h);
                int rc = download_file(aurl, ap, "Downloading Minecraft assets...", k, acur, miss);
                if (rc != 0) { free(cp); json_decref(aij); if (parent_vj) json_decref(parent_vj); json_decref(vj); snprintf(errbuf, errcap, rc == -2 ? "Cancelled" : "Asset download failed"); return -1; }
            }
        }
        json_decref(aij);
    }

    // 4. Construct JVM + Minecraft argv
    int n = 0;
    char xmx[32]; snprintf(xmx, sizeof xmx, "-Xmx%dm", cfg.ram_mb);
    out_argv[n++] = strdup("/jre/bin/java");
    out_argv[n++] = strdup("-Djava.home=/jre");
    out_argv[n++] = strdup("-Djava.io.tmpdir=/tmp");
    out_argv[n++] = strdup("-Duser.home=/");
    out_argv[n++] = strdup("-Djava.awt.headless=true");
    out_argv[n++] = strdup("-Dorg.lwjgl.librarypath=/jre/lib");
    out_argv[n++] = strdup("-Djava.library.path=/jre/lib");
    out_argv[n++] = strdup("-Dorg.lwjgl.system.allocator=system");
    out_argv[n++] = strdup("-Dorg.lwjgl.util.NoChecks=true");
    out_argv[n++] = strdup("-Djava.net.preferIPv4Stack=true");
    out_argv[n++] = strdup("-Xms256m");
    out_argv[n++] = strdup(xmx);
    out_argv[n++] = strdup("-XX:+UnlockDiagnosticVMOptions");
    out_argv[n++] = strdup("-XX:-ImplicitNullChecks");
    out_argv[n++] = strdup("-XX:-UseFastJNIAccessors");
    out_argv[n++] = strdup("-XX:-SegmentedCodeCache");
    out_argv[n++] = strdup("-XX:ReservedCodeCacheSize=48m");
    out_argv[n++] = strdup("-XX:-UseCompressedClassPointers");
    out_argv[n++] = strdup("-XX:-UseCompactObjectHeaders");
    out_argv[n++] = strdup("-XX:+UseSerialGC");
    out_argv[n++] = strdup("-XX:MinHeapFreeRatio=15");
    out_argv[n++] = strdup("-XX:MaxHeapFreeRatio=30");
    out_argv[n++] = strdup("-XX:+UnlockExperimentalVMOptions");
    out_argv[n++] = strdup("-XX:-VMContinuations");

    json_t *args_obj = json_object_get(vj, "arguments");
    json_t *child_jvm = json_object_get(args_obj, "jvm");
    if (json_is_array(child_jvm)) {
        size_t nj = json_array_size(child_jvm);
        for (size_t i = 0; i < nj && n < max_args - 4; i++) {
            const char *js = json_string_value(json_array_get(child_jvm, i));
            if (js && (!strncmp(js, "-D", 2) || !strncmp(js, "-XX:", 4)))
                out_argv[n++] = strdup(js);
        }
    }
    out_argv[n++] = cp;

    const char *mc = json_string_value(json_object_get(vj, "mainClass"));
    if (!mc && parent_vj) mc = json_string_value(json_object_get(parent_vj, "mainClass"));
    out_argv[n++] = strdup(mc ? mc : "net.minecraft.client.main.Main");

    json_t *game_args = json_object_get(args_obj, "game");
    if ((!json_is_array(game_args) || json_array_size(game_args) == 0) && parent_vj)
        game_args = json_object_get(json_object_get(parent_vj, "arguments"), "game");
    if (json_is_array(game_args)) {
        size_t ng = json_array_size(game_args);
        for (size_t i = 0; i < ng && n < max_args - 1; i++) {
            json_t *it = json_array_get(game_args, i);
            if (json_is_string(it)) {
                out_argv[n++] = subst_vars(json_string_value(it), v->id, ai_id);
            } else if (json_is_object(it) && rules_allow_linux(json_object_get(it, "rules"))) {
                json_t *val = json_object_get(it, "value");
                if (json_is_string(val)) out_argv[n++] = subst_vars(json_string_value(val), v->id, ai_id);
                else if (json_is_array(val)) {
                    size_t nv = json_array_size(val);
                    for (size_t k = 0; k < nv && n < max_args - 1; k++) {
                        const char *sv = json_string_value(json_array_get(val, k));
                        if (sv) out_argv[n++] = subst_vars(sv, v->id, ai_id);
                    }
                }
            }
        }
    } else {
        const char *ma = json_string_value(json_object_get(vj, "minecraftArguments"));
        if (!ma && parent_vj) ma = json_string_value(json_object_get(parent_vj, "minecraftArguments"));
        if (ma) {
            char *dup = strdup(ma), *tok = strtok(dup, " ");
            while (tok && n < max_args - 1) {
                out_argv[n++] = subst_vars(tok, v->id, ai_id);
                tok = strtok(NULL, " ");
            }
            free(dup);
        }
    }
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

static int scan_local_mods(LocalMod *out, int max_out) {
    mkdir(LX_ROOT "/mods", 0777);
    DIR *d = opendir(LX_ROOT "/mods");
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
        char full[512];
        snprintf(full, sizeof full, LX_ROOT "/mods/%s", fn);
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

    render_progress_screen("Modrinth", query && query[0] ? query : "Loading popular Fabric mods...", 0, 0, 0, 0);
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

static int gv_matches_prefix(const char *gv, const char *mc_ver) {
    if (!gv || !mc_ver) return 0;
    size_t n = strlen(mc_ver);
    return strncmp(gv, mc_ver, n) == 0 && (gv[n] == 0 || gv[n] == '.');
}

static int install_modrinth_mod_rec(const char *slug_or_id, const char *mc_ver, int depth,
                                    char *out_file, size_t file_cap, int *out_deps_installed,
                                    char *err, size_t err_cap) {
    char eslug[192], ev[128], url[512];
    url_encode(slug_or_id, eslug, sizeof eslug);
    url_encode(mc_ver, ev, sizeof ev);
    snprintf(url, sizeof url,
             "https://api.modrinth.com/v2/project/%s/version?loaders=%%5B%%22fabric%%22%%5D&game_versions=%%5B%%22%s%%22%%5D",
             eslug, ev);
    render_progress_screen(depth == 0 ? "Install Mod" : "Install Dependency", slug_or_id, 0, 0, 0, 0);
    MemBuf mb = {0};
    json_error_t jerr;
    json_t *arr = NULL;
    if (download_to_mem(url, &mb, NULL) == 0) {
        arr = json_loads(mb.data, 0, &jerr);
        free(mb.data);
    }

    json_t *ver_obj = NULL;
    if (arr && json_is_array(arr) && json_array_size(arr) > 0) {
        ver_obj = json_array_get(arr, 0);
    } else {
        if (arr) { json_decref(arr); arr = NULL; }
        snprintf(url, sizeof url,
                 "https://api.modrinth.com/v2/project/%s/version?loaders=%%5B%%22fabric%%22%%5D",
                 eslug);
        memset(&mb, 0, sizeof mb);
        if (download_to_mem(url, &mb, NULL) == 0) {
            arr = json_loads(mb.data, 0, &jerr);
            free(mb.data);
            if (arr && json_is_array(arr)) {
                size_t nv = json_array_size(arr);
                for (size_t i = 0; i < nv && !ver_obj; i++) {
                    json_t *v = json_array_get(arr, i);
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

    if (!ver_obj) {
        if (arr) json_decref(arr);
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
        json_decref(arr);
        snprintf(err, err_cap, "Missing mod file URL");
        return -1;
    }

    if (out_file && file_cap > 0) snprintf(out_file, file_cap, "%s", fname);
    char fname_copy[160], furl_copy[512], dst[512];
    snprintf(fname_copy, sizeof fname_copy, "%s", fname);
    snprintf(furl_copy, sizeof furl_copy, "%s", furl);
    snprintf(dst, sizeof dst, LX_ROOT "/mods/%s", fname_copy);

    int downloaded = 0;
    if (!file_exists_nonempty(dst, 0)) {
        int rc = download_file(furl_copy, dst, depth == 0 ? "Downloading Mod" : "Downloading Dependency",
                               fname_copy, 1, 1);
        if (rc != 0) {
            json_decref(arr);
            snprintf(err, err_cap, rc == -2 ? "Cancelled" : "Download failed");
            return -1;
        }
        downloaded = 1;
        lx_logf("launcher: installed mod %s (%s)\n", fname_copy, mc_ver);
        lx_log_flush();
    }
    if (depth > 0 && downloaded && out_deps_installed) (*out_deps_installed)++;

    if (depth < 2) {
        json_t *deps = json_object_get(ver_obj, "dependencies");
        size_t nd = json_array_size(deps);
        for (size_t i = 0; i < nd; i++) {
            json_t *d = json_array_get(deps, i);
            const char *dtype = json_string_value(json_object_get(d, "dependency_type"));
            const char *dpid = json_string_value(json_object_get(d, "project_id"));
            if (dtype && !strcmp(dtype, "required") && dpid && dpid[0]) {
                char derr[128] = "";
                if (install_modrinth_mod_rec(dpid, mc_ver, depth + 1, NULL, 0,
                                             out_deps_installed, derr, sizeof derr) != 0) {
                    lx_logf("launcher: dep %s failed: %s\n", dpid, derr);
                }
            }
        }
    }

    json_decref(arr);
    return 0;
}

static void open_mod_manager(const char *selected_ver_id) {
    char mc_ver[64] = "26.1";
    if (selected_ver_id && selected_ver_id[0]) {
        const char *s = !strncmp(selected_ver_id, "fabric-", 7) ? selected_ver_id + 7 : selected_ver_id;
        snprintf(mc_ver, sizeof mc_ver, "%s", s);
    }

    LocalMod *lmods = calloc(256, sizeof *lmods);
    MrMod *mmods = calloc(30, sizeof *mmods);
    if (!lmods || !mmods) { free(lmods); free(mmods); return; }

    int n_local = scan_local_mods(lmods, 256);
    int n_mr = 0, mr_loaded = 0;
    int tab = 0; // 0 = Installed, 1 = Modrinth
    int sel[2] = { 0, 0 }, scroll[2] = { 0, 0 };
    char search_q[64] = "";
    char msg[256];
    snprintf(msg, sizeof msg, "Mod Manager for MC %s. [L/R] Switch tab, [B] Back.", mc_ver);

    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 down = padGetButtonsDown(&pad);
        if (down & (HidNpadButton_B | HidNpadButton_Minus)) break;

        if (down & (HidNpadButton_L | HidNpadButton_R)) {
            tab ^= 1;
            if (tab == 1 && !mr_loaded) {
                char err[256] = "";
                int cnt = fetch_modrinth_mods(mc_ver, search_q, mmods, 30, err, sizeof err);
                if (cnt >= 0) {
                    n_mr = cnt; mr_loaded = 1; sel[1] = 0; scroll[1] = 0;
                    snprintf(msg, sizeof msg, "Found %d Fabric mods on Modrinth for %s.", n_mr, mc_ver);
                } else {
                    snprintf(msg, sizeof msg, "Modrinth error: %s", err);
                }
            }
        }

        int cur_n = (tab == 0) ? n_local : n_mr;
        if (down & (HidNpadButton_Down | HidNpadButton_StickLDown)) {
            if (sel[tab] + 1 < cur_n) sel[tab]++;
        }
        if (down & (HidNpadButton_Up | HidNpadButton_StickLUp)) {
            if (sel[tab] > 0) sel[tab]--;
        }

        if (tab == 0 && cur_n > 0) {
            LocalMod *lm = &lmods[sel[0]];
            if (down & HidNpadButton_A) {
                char src[512], dst[512];
                snprintf(src, sizeof src, LX_ROOT "/mods/%s", lm->name);
                if (lm->enabled) {
                    snprintf(dst, sizeof dst, LX_ROOT "/mods/%s.disabled", lm->name);
                } else {
                    size_t len = strlen(lm->name);
                    char base[160];
                    snprintf(base, sizeof base, "%s", lm->name);
                    if (len > 9) base[len - 9] = 0;
                    snprintf(dst, sizeof dst, LX_ROOT "/mods/%s", base);
                }
                if (rename(src, dst) == 0) {
                    snprintf(msg, sizeof msg, "%s: %s", lm->enabled ? "Disabled" : "Enabled", lm->name);
                    n_local = scan_local_mods(lmods, 256);
                    if (sel[0] >= n_local && n_local > 0) sel[0] = n_local - 1;
                }
            } else if (down & HidNpadButton_X) {
                char path[512];
                snprintf(path, sizeof path, LX_ROOT "/mods/%s", lm->name);
                if (unlink(path) == 0) {
                    snprintf(msg, sizeof msg, "Deleted: %s", lm->name);
                    n_local = scan_local_mods(lmods, 256);
                    if (sel[0] >= n_local && n_local > 0) sel[0] = n_local - 1;
                    if (n_local == 0) sel[0] = 0;
                }
            }
        } else if (tab == 1) {
            if (down & HidNpadButton_Y) {
                SwkbdConfig kbd;
                char out[64] = "";
                if (R_SUCCEEDED(swkbdCreate(&kbd, 0))) {
                    swkbdConfigMakePresetDefault(&kbd);
                    swkbdConfigSetInitialText(&kbd, search_q);
                    swkbdConfigSetGuideText(&kbd, "Search Modrinth (empty = popular)");
                    if (R_SUCCEEDED(swkbdShow(&kbd, out, sizeof out))) {
                        snprintf(search_q, sizeof search_q, "%s", out);
                        char err[256] = "";
                        int cnt = fetch_modrinth_mods(mc_ver, search_q, mmods, 30, err, sizeof err);
                        if (cnt >= 0) {
                            n_mr = cnt; mr_loaded = 1; sel[1] = 0; scroll[1] = 0;
                            snprintf(msg, sizeof msg, "Modrinth (%s): %d results.", search_q[0] ? search_q : "popular", n_mr);
                        } else {
                            snprintf(msg, sizeof msg, "Modrinth error: %s", err);
                        }
                    }
                    swkbdClose(&kbd);
                }
            } else if ((down & HidNpadButton_A) && n_mr > 0) {
                MrMod *mm = &mmods[sel[1]];
                char fname[160] = "", err[256] = "";
                int deps = 0;
                if (install_modrinth_mod_rec(mm->slug, mc_ver, 0, fname, sizeof fname, &deps, err, sizeof err) == 0) {
                    n_local = scan_local_mods(lmods, 256);
                    if (deps > 0) snprintf(msg, sizeof msg, "Installed: %s (+%d deps)", fname, deps);
                    else snprintf(msg, sizeof msg, "Installed: %s", fname);
                } else {
                    snprintf(msg, sizeof msg, "Install error: %s", err);
                }
            }
        }

        const int rows = 11;
        cur_n = (tab == 0) ? n_local : n_mr;
        if (sel[tab] < scroll[tab]) scroll[tab] = sel[tab];
        if (sel[tab] >= scroll[tab] + rows) scroll[tab] = sel[tab] - rows + 1;

        SDL_SetRenderDrawColor(sdl_ren, 15, 18, 25, 255);
        SDL_RenderClear(sdl_ren);
        SDL_Color white = { 242, 246, 252, 255 };
        SDL_Color green = { 74, 222, 128, 255 };
        SDL_Color muted = { 148, 163, 184, 255 };
        SDL_Color amber = { 251, 191, 36, 255 };

        draw_rect(0, 0, 1280, 74, 22, 27, 38, 255);
        draw_text(f_big, "MOD MANAGER", 36, 20, green);
        char hdr[96];
        snprintf(hdr, sizeof hdr, "Target MC: %s   |   Installed: %d", mc_ver, n_local);
        draw_text(f_med, hdr, 300, 24, white);

        const char *tabs[2] = { "Installed Mods (/mc/mods)", "Browse Modrinth (Fabric)" };
        for (int t = 0; t < 2; t++) {
            int tx = 36 + t * 320;
            draw_rect(tx, 90, 304, 36, t == tab ? 38 : 26, t == tab ? 88 : 31, t == tab ? 60 : 42, 255);
            draw_outline(tx, 90, 304, 36, t == tab ? 74 : 52, t == tab ? 222 : 62, t == tab ? 128 : 80, 255);
            draw_text(f_sm, tabs[t], tx + 16, 99, t == tab ? white : muted);
        }
        if (tab == 1 && search_q[0]) {
            char sq[96]; snprintf(sq, sizeof sq, "Query: \"%s\"", search_q);
            draw_text(f_sm, sq, 700, 99, amber);
        }

        draw_rect(36, 138, 1208, 496, 22, 26, 36, 255);
        draw_outline(36, 138, 1208, 496, 46, 56, 74, 255);

        if (tab == 0) {
            if (n_local == 0) draw_text(f_med, "No mods in sdmc:/mc/mods. Press [R] to browse Modrinth.", 62, 168, muted);
            for (int r = 0; r < rows && scroll[0] + r < n_local; r++) {
                LocalMod *lm = &lmods[scroll[0] + r];
                int ry = 148 + r * 43;
                int is_sel = (scroll[0] + r == sel[0]);
                if (is_sel) {
                    draw_rect(46, ry, 1188, 38, 36, 62, 50, 255);
                    draw_outline(46, ry, 1188, 38, 74, 222, 128, 255);
                }
                draw_text(f_med, lm->name, 62, ry + 7, is_sel ? white : muted);
                char sz[32]; snprintf(sz, sizeof sz, "%.2f MB", (double)lm->size / (1024.0 * 1024.0));
                draw_text(f_sm, sz, 900, ry + 10, muted);
                draw_text(f_sm, lm->enabled ? "ENABLED" : "DISABLED", 1080, ry + 10, lm->enabled ? green : amber);
            }
        } else {
            if (n_mr == 0) draw_text(f_med, "No Modrinth results. Press [Y] to search or change query.", 62, 168, muted);
            for (int r = 0; r < rows && scroll[1] + r < n_mr; r++) {
                MrMod *mm = &mmods[scroll[1] + r];
                int ry = 148 + r * 43;
                int is_sel = (scroll[1] + r == sel[1]);
                if (is_sel) {
                    draw_rect(46, ry, 1188, 38, 36, 62, 50, 255);
                    draw_outline(46, ry, 1188, 38, 74, 222, 128, 255);
                }
                draw_text(f_med, mm->title, 62, ry + 7, is_sel ? white : muted);
                char dstr[32];
                if (mm->downloads >= 1000000) snprintf(dstr, sizeof dstr, "%.1fM dl", (double)mm->downloads / 1e6);
                else if (mm->downloads >= 1000) snprintf(dstr, sizeof dstr, "%.0fK dl", (double)mm->downloads / 1e3);
                else snprintf(dstr, sizeof dstr, "%lld dl", mm->downloads);
                draw_text(f_sm, dstr, 340, ry + 10, muted);
                char short_d[68];
                snprintf(short_d, sizeof short_d, "%.64s%s", mm->desc, strlen(mm->desc) > 64 ? "..." : "");
                draw_text(f_sm, short_d, 440, ry + 10, muted);
                int inst = 0;
                for (int k = 0; k < n_local; k++) {
                    if (substr_ci(lmods[k].name, mm->slug)) { inst = 1; break; }
                }
                if (inst) draw_text(f_sm, "INSTALLED", 1090, ry + 10, green);
            }
        }

        draw_rect(0, 650, 1280, 70, 22, 27, 38, 255);
        draw_text(f_sm, msg, 36, 660, amber);
        draw_text(f_sm,
                  tab == 0 ? "[A] Toggle Enable   [X] Delete   [L/R] Modrinth   [B] Back"
                           : "[A] Install Mod   [Y] Search   [L/R] Installed   [B] Back",
                  36, 686, white);
        SDL_RenderPresent(sdl_ren);
    }

    free(lmods);
    free(mmods);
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

static void open_log_viewer(int crash_exit_code) {
    char crash_path[512];
    find_latest_crash_report(crash_path, sizeof crash_path);
    const char *paths[3] = {
        LX_ROOT "/logs/latest.log",
        crash_path,
        LX_ROOT "/lx.log"
    };
    const int keep_tail[3] = { 1, 0, 1 };
    const char *tab_names[3] = { "latest.log", "Crash Report", "lx.log" };

    char **lines[3] = { NULL, NULL, NULL };
    int counts[3] = { 0, 0, 0 };
    int scroll[3] = { 0, 0, 0 };
    const int vis_rows = 21;

    for (int t = 0; t < 3; t++) {
        load_log_lines(paths[t], keep_tail[t], &lines[t], &counts[t]);
        if (keep_tail[t] && counts[t] > vis_rows) scroll[t] = counts[t] - vis_rows;
    }

    int tab = 0;
    if (counts[0] == 0 && counts[1] > 0) tab = 1;
    else if (counts[0] == 0 && counts[2] > 0) tab = 2;

    unsigned hold_tick = 0;
    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 down = padGetButtonsDown(&pad);
        u64 held = padGetButtons(&pad);
        if (down & (HidNpadButton_B | HidNpadButton_Minus)) break;
        if (down & HidNpadButton_L) tab = (tab + 2) % 3;
        if (down & HidNpadButton_R) tab = (tab + 1) % 3;

        int max_sc = counts[tab] > vis_rows ? (counts[tab] - vis_rows) : 0;
        int do_up = (down & (HidNpadButton_Up | HidNpadButton_StickLUp)) != 0;
        int do_dn = (down & (HidNpadButton_Down | HidNpadButton_StickLDown)) != 0;
        if (!do_up && !do_dn && ((held & (HidNpadButton_Up | HidNpadButton_StickLUp | HidNpadButton_Down | HidNpadButton_StickLDown)) != 0)) {
            if (++hold_tick > 14 && (hold_tick % 3 == 0)) {
                do_up = (held & (HidNpadButton_Up | HidNpadButton_StickLUp)) != 0;
                do_dn = (held & (HidNpadButton_Down | HidNpadButton_StickLDown)) != 0;
            }
        } else if (!(held & (HidNpadButton_Up | HidNpadButton_StickLUp | HidNpadButton_Down | HidNpadButton_StickLDown))) {
            hold_tick = 0;
        }
        if (do_up && scroll[tab] > 0) scroll[tab]--;
        if (do_dn && scroll[tab] < max_sc) scroll[tab]++;
        if (down & HidNpadButton_ZL) { scroll[tab] -= 18; if (scroll[tab] < 0) scroll[tab] = 0; }
        if (down & HidNpadButton_ZR) { scroll[tab] += 18; if (scroll[tab] > max_sc) scroll[tab] = max_sc; }

        SDL_SetRenderDrawColor(sdl_ren, 15, 18, 25, 255);
        SDL_RenderClear(sdl_ren);
        SDL_Color white = { 226, 232, 240, 255 };
        SDL_Color green = { 74, 222, 128, 255 };
        SDL_Color muted = { 148, 163, 184, 255 };
        SDL_Color amber = { 251, 191, 36, 255 };
        SDL_Color red   = { 248, 113, 113, 255 };

        draw_rect(0, 0, 1280, 74, 22, 27, 38, 255);
        draw_text(f_big, "MINECRAFT CRASH / LOG VIEWER", 36, 20, green);
        if (crash_exit_code != 0) {
            char eb[64]; snprintf(eb, sizeof eb, "Last exit code: %d", crash_exit_code);
            draw_text(f_med, eb, 980, 24, red);
        }

        for (int t = 0; t < 3; t++) {
            int tx = 36 + t * 230;
            draw_rect(tx, 90, 214, 36, t == tab ? 38 : 26, t == tab ? 88 : 31, t == tab ? 60 : 42, 255);
            draw_outline(tx, 90, 214, 36, t == tab ? 74 : 52, t == tab ? 222 : 62, t == tab ? 128 : 80, 255);
            draw_text(f_sm, tab_names[t], tx + 16, 99, t == tab ? white : muted);
        }
        if (counts[tab] > 0) {
            char pos[64];
            snprintf(pos, sizeof pos, "Lines %d-%d / %d", scroll[tab] + 1,
                     (scroll[tab] + vis_rows < counts[tab]) ? (scroll[tab] + vis_rows) : counts[tab],
                     counts[tab]);
            draw_text(f_sm, pos, 1020, 99, muted);
        }

        draw_rect(36, 138, 1208, 496, 18, 22, 31, 255);
        draw_outline(36, 138, 1208, 496, 46, 56, 74, 255);

        if (counts[tab] == 0) {
            draw_text(f_med, tab == 1 ? "No crash reports found in sdmc:/mc/crash-reports." : "Log file is empty or missing.", 62, 168, muted);
        } else {
            for (int r = 0; r < vis_rows && scroll[tab] + r < counts[tab]; r++) {
                const char *ln = lines[tab][scroll[tab] + r];
                if (!ln[0]) continue;
                SDL_Color lc = white;
                if (strstr(ln, "ERROR") || strstr(ln, "Exception") || strstr(ln, "Fatal") ||
                    strstr(ln, "Caused by") || strstr(ln, "Incompatible") || strstr(ln, "requires") || strstr(ln, "missing")) {
                    lc = red;
                } else if (strstr(ln, "WARN") || strstr(ln, "Fix:")) {
                    lc = amber;
                }
                draw_text(f_sm, ln, 50, 148 + r * 22, lc);
            }
        }

        draw_rect(0, 650, 1280, 70, 22, 27, 38, 255);
        draw_text(f_sm, paths[tab][0] ? paths[tab] : "(none)", 36, 660, muted);
        draw_text(f_sm, "[Up/Down] Scroll   [ZL/ZR] Page   [L/R] Switch Tab   [B] Back to Launcher", 36, 686, white);
        SDL_RenderPresent(sdl_ren);
    }

    for (int t = 0; t < 3; t++) free_log_lines(lines[t], counts[t]);
}

int lx_launcher_run(char **out_argv, int max_args) {
    mkdir(LX_ROOT, 0777);
    mkdir(LX_ROOT "/versions", 0777);
    mkdir(LX_ROOT "/libraries", 0777);
    mkdir(LX_ROOT "/assets", 0777);

    socketInitializeDefault();
    int psm_ok = R_SUCCEEDED(psmInitialize());
    curl_global_init(CURL_GLOBAL_DEFAULT);

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        lx_logf("launcher: SDL_Init failed: %s\n", SDL_GetError());
        lx_log_flush();
        if (g_dl_curl) { curl_easy_cleanup(g_dl_curl); g_dl_curl = NULL; }
        curl_global_cleanup();
        if (psm_ok) psmExit();
        socketExit();
        return -1;
    }
    sdl_win = SDL_CreateWindow("mc-nx-jvm", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720, SDL_WINDOW_SHOWN);
    sdl_ren = SDL_CreateRenderer(sdl_win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    TTF_Init();

    f_big = TTF_OpenFontRW(SDL_RWFromConstMem(font_bin, (int)font_bin_size), 1, 28);
    f_med = TTF_OpenFontRW(SDL_RWFromConstMem(font_bin, (int)font_bin_size), 1, 20);
    f_sm  = TTF_OpenFontRW(SDL_RWFromConstMem(font_bin, (int)font_bin_size), 1, 15);
    lx_logf("launcher: UI started (font %p)\n", (void *)f_med);
    lx_log_flush();

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    load_cfg();

    render_progress_screen("Minecraft Switch Launcher", "Fetching Mojang version manifest...", 0, 0, 0, 0);
    load_manifest(1);
    lx_logf("launcher: manifest loaded (%d versions)\n", n_all_vers);
    lx_log_flush();

    int sel = 0, scroll = 0, launched_n = -1;
    char status_msg[256] = "Ready. Pick any version and press [A] to Download & Play.";
    rebuild_filter(&sel);

    FILE *lef = fopen(LX_ROOT "/last_exit", "r");
    if (lef) {
        int last_code = 1;
        if (fscanf(lef, "%d", &last_code) != 1) last_code = 1;
        fclose(lef);
        remove(LX_ROOT "/last_exit");
        if (last_code != 0) {
            snprintf(status_msg, sizeof status_msg, "Previous launch exited with code %d. Press [B] anytime for logs.", last_code);
            open_log_viewer(last_code);
        }
    }

    u32 bat_pct = 0;
    PsmChargerType chg_type = PsmChargerType_Unconnected;
    unsigned bat_tick = 0;

    static const char *filter_names[4] = { "Releases", "Snapshots", "All Versions", "Installed Only" };
    static const int ram_steps[6] = { 768, 896, 1024, 1280, 1408, 1536 };
    static const float sens_steps[7] = { 0.5f, 1.0f, 1.5f, 2.0f, 2.5f, 3.0f, 4.0f };

    while (appletMainLoop()) {
        if (psm_ok && (bat_tick++ % 60 == 0)) {
            psmGetBatteryChargePercentage(&bat_pct);
            psmGetChargerType(&chg_type);
        }
        padUpdate(&pad);
        u64 down = padGetButtonsDown(&pad);
        if (down & HidNpadButton_Minus) { launched_n = -1; break; }
        if (down & HidNpadButton_B) open_log_viewer(0);
        if (down & HidNpadButton_L) {
            cfg.filter = (cfg.filter + 3) % 4;
            rebuild_filter(&sel); scroll = 0; save_cfg();
        }
        if (down & HidNpadButton_ZL) {
            open_mod_manager(n_vis > 0 ? all_vers[vis_idx[sel]].id : cfg.selected_ver);
        }
        if (down & HidNpadButton_R) {
            cfg.filter = (cfg.filter + 1) % 4;
            rebuild_filter(&sel); scroll = 0; save_cfg();
        }
        if (down & (HidNpadButton_Down | HidNpadButton_StickLDown)) {
            if (sel + 1 < n_vis) sel++;
        }
        if (down & (HidNpadButton_Up | HidNpadButton_StickLUp)) {
            if (sel > 0) sel--;
        }
        if (down & HidNpadButton_X) edit_username_kbd();
        if (down & HidNpadButton_Y) {
            cfg.gyro_enabled = !cfg.gyro_enabled;
            save_cfg();
        }
        if (down & HidNpadButton_Right) {
            int k = 0; while (k < 6 && sens_steps[k] <= cfg.gyro_sens + 0.05f) k++;
            cfg.gyro_sens = sens_steps[k % 7];
            save_cfg();
        }
        if (down & HidNpadButton_Left) {
            int k = 0; while (k < 6 && ram_steps[k] <= cfg.ram_mb) k++;
            cfg.ram_mb = ram_steps[k % 6];
            save_cfg();
        }
        if ((down & HidNpadButton_ZR) && n_vis > 0) {
            McVer *v = &all_vers[vis_idx[sel]];
            char fid[64] = "", err[256] = "";
            if (install_fabric_for_version(v, fid, sizeof fid, err, sizeof err) == 0) {
                snprintf(cfg.selected_ver, sizeof cfg.selected_ver, "%s", fid);
                save_cfg();
                scan_installed_versions();
                rebuild_filter(&sel);
                snprintf(status_msg, sizeof status_msg, "Installed %s! Press [A] to Download & Play.", fid);
            } else {
                snprintf(status_msg, sizeof status_msg, "Fabric error: %s", err);
            }
        }
        if ((down & (HidNpadButton_A | HidNpadButton_Plus)) && n_vis > 0) {
            McVer *v = &all_vers[vis_idx[sel]];
            snprintf(cfg.selected_ver, sizeof cfg.selected_ver, "%s", v->id);
            save_cfg();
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

        const int rows = 11;
        if (sel < scroll) scroll = sel;
        if (sel >= scroll + rows) scroll = sel - rows + 1;

        SDL_SetRenderDrawColor(sdl_ren, 15, 18, 25, 255);
        SDL_RenderClear(sdl_ren);

        SDL_Color white = { 242, 246, 252, 255 };
        SDL_Color green = { 74, 222, 128, 255 };
        SDL_Color muted = { 148, 163, 184, 255 };
        SDL_Color amber = { 251, 191, 36, 255 };
        SDL_Color red   = { 248, 113, 113, 255 };

        // Header
        draw_rect(0, 0, 1280, 74, 22, 27, 38, 255);
        draw_text(f_big, "MINECRAFT // HORIZON NX", 36, 20, green);
        draw_text(f_sm, "OpenJDK 25 Server JIT  |  Cortex-A57  |  6-Axis Gyro Aim", 450, 28, muted);
        if (psm_ok) {
            char bat_str[32];
            snprintf(bat_str, sizeof bat_str, "BAT %u%%%s", (unsigned)bat_pct,
                     chg_type != PsmChargerType_Unconnected ? " CHG" : "");
            SDL_Color bc = (chg_type != PsmChargerType_Unconnected) ? green : (bat_pct <= 20 ? red : white);
            draw_text(f_med, bat_str, 1095, 24, bc);
        }

        // Filter tabs
        for (int t = 0; t < 4; t++) {
            int tx = 36 + t * 200;
            if (t == cfg.filter) draw_rect(tx, 90, 188, 36, 38, 88, 60, 255);
            else draw_rect(tx, 90, 188, 36, 26, 31, 42, 255);
            draw_outline(tx, 90, 188, 36, t == cfg.filter ? 74 : 52, t == cfg.filter ? 222 : 62, t == cfg.filter ? 128 : 80, 255);
            draw_text(f_sm, filter_names[t], tx + 16, 99, t == cfg.filter ? white : muted);
        }

        // Version list
        draw_rect(36, 138, 760, 496, 22, 26, 36, 255);
        draw_outline(36, 138, 760, 496, 46, 56, 74, 255);
        for (int r = 0; r < rows && scroll + r < n_vis; r++) {
            int idx = vis_idx[scroll + r];
            McVer *v = &all_vers[idx];
            int ry = 148 + r * 43;
            int is_sel = (scroll + r == sel);
            if (is_sel) {
                draw_rect(46, ry, 740, 38, 36, 62, 50, 255);
                draw_outline(46, ry, 740, 38, 74, 222, 128, 255);
            }
            draw_text(f_med, v->id, 62, ry + 7, is_sel ? white : muted);
            draw_text(f_sm, v->type, 360, ry + 10, !strcmp(v->type, "release") ? green : amber);
            draw_text(f_sm, v->installed ? "INSTALLED" : "DOWNLOAD", 640, ry + 10, v->installed ? green : muted);
        }

        // Right settings panel
        draw_rect(816, 138, 428, 496, 22, 26, 36, 255);
        draw_outline(816, 138, 428, 496, 46, 56, 74, 255);
        draw_text(f_med, "Launch Profile & Tuning", 838, 156, white);
        char line[128];
        snprintf(line, sizeof line, "Player [X]:  %s", cfg.username);
        draw_text(f_med, line, 838, 210, white);
        snprintf(line, sizeof line, "RAM [D-Left]:  %d MiB", cfg.ram_mb);
        draw_text(f_med, line, 838, 256, white);
        snprintf(line, sizeof line, "Gyro Aim [Y]:  %s", cfg.gyro_enabled ? "ON" : "OFF");
        draw_text(f_med, line, 838, 302, cfg.gyro_enabled ? green : amber);
        snprintf(line, sizeof line, "Gyro Sens [D-Right]:  %.1fx", cfg.gyro_sens);
        draw_text(f_med, line, 838, 348, white);

        draw_text(f_sm, "Switch Controls (In-Game):", 838, 412, green);
        draw_text(f_sm, "Sticks: Move & Look + Gyro Fine Aim", 838, 440, muted);
        draw_text(f_sm, "ZR/ZL: Mine/Use   A: Jump   B: Sneak", 838, 466, muted);
        draw_text(f_sm, "X: Inventory  Y: Drop  L/R: Hotbar", 838, 492, muted);
        draw_text(f_sm, "+: Pause   -: F3   Down+Minus: Gyro", 838, 518, muted);
        draw_text(f_sm, "Minus+Plus: Switch Keyboard", 838, 544, muted);

        // Footer
        draw_rect(0, 650, 1280, 70, 22, 27, 38, 255);
        draw_text(f_sm, status_msg, 36, 660, amber);
        draw_text(f_sm, "[A] Play  [ZL] Mods  [ZR] Fabric  [B] Logs  [L/R] Filter  [X] User  [Y] Gyro  [-] Quit", 36, 686, white);

        SDL_RenderPresent(sdl_ren);
    }

    lx_gyro_enabled = cfg.gyro_enabled;
    lx_gyro_sens = cfg.gyro_sens;

    if (f_big) TTF_CloseFont(f_big);
    if (f_med) TTF_CloseFont(f_med);
    if (f_sm) TTF_CloseFont(f_sm);
    TTF_Quit();
    SDL_DestroyRenderer(sdl_ren);
    SDL_DestroyWindow(sdl_win);
    SDL_Quit();
    if (g_dl_curl) { curl_easy_cleanup(g_dl_curl); g_dl_curl = NULL; }
    curl_global_cleanup();
    if (psm_ok) psmExit();
    socketExit();
    return launched_n;
}
