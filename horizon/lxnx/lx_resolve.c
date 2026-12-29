#include "lx_resolve.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void copy_str(char *dst, size_t cap, const char *src) {
    if (!cap) return;
    snprintf(dst, cap, "%s", src ? src : "");
}

static const char *jstr(const json_t *o, const char *key) {
    if (!json_is_object(o)) return NULL;
    return json_string_value(json_object_get(o, key));
}

static int is_native_lib_name(const char *name, const char *path) {
    if (name && strstr(name, ":natives-")) return 1;
    if (path && strstr(path, "natives-")) return 1;
    return 0;
}

int lx_rules_allow(const json_t *rules) {
    if (!json_is_array(rules) || json_array_size(rules) == 0) return 1;
    int allow = 0;
    size_t n = json_array_size(rules);
    for (size_t i = 0; i < n; i++) {
        json_t *r = json_array_get(rules, i);
        if (!json_is_object(r)) continue;
        const char *act = jstr(r, "action");
        int is_allow = act && !strcmp(act, "allow");
        int applies = 1;

        json_t *features = json_object_get(r, "features");
        if (json_is_object(features)) {
            const char *key;
            json_t *val;
            json_object_foreach(features, key, val) {
                // The launcher does not enable demo/quick-play/custom-resolution features.
                int wanted = json_is_true(val) ? 1 : 0;
                if (wanted) { applies = 0; break; }
            }
        }
        if (!applies) continue;

        json_t *os = json_object_get(r, "os");
        if (json_is_object(os)) {
            const char *osn = jstr(os, "name");
            const char *arch = jstr(os, "arch");
            int os_ok = !osn || !strcmp(osn, "linux");
            int arch_ok = !arch || !strcmp(arch, "arm64") || !strcmp(arch, "aarch64");
            if (!os_ok || !arch_ok) continue;
        }
        allow = is_allow;
    }
    return allow;
}

static int safe_id(const char *id) {
    if (!id || !*id || !strcmp(id, ".") || !strcmp(id, "..")) return 0;
    for (const char *p = id; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (c < 0x20 || c == 0x7f || c == '/' || c == '\\' || c == ':') return 0;
    }
    return 1;
}

static void path_component(const char *src, char *out, size_t cap) {
    size_t n = 0;
    for (const char *p = src; *p && n + 1 < cap; p++) {
        unsigned char c = (unsigned char)*p;
        out[n++] = (isalnum(c) || c == '.' || c == '_' || c == '-') ? (char)c : '_';
    }
    out[n] = 0;
    if (!n && cap > 1) snprintf(out, cap, "version");
}

int lx_resolve_library_entry(const json_t *lib, LxResolvedLib *out) {
    memset(out, 0, sizeof *out);
    if (!json_is_object(lib)) return 0;
    if (!lx_rules_allow(json_object_get(lib, "rules"))) return 0;
    const char *lname = jstr(lib, "name");
    json_t *dls = json_object_get(lib, "downloads");
    if (json_is_object(dls)) {
        json_t *art = json_object_get(dls, "artifact");
        if (!json_is_object(art)) return 0; // native-only classifier entry
        const char *lpath = jstr(art, "path");
        if (!lpath || !*lpath || is_native_lib_name(lname, lpath)) return 0;
        copy_str(out->name, sizeof out->name, lname ? lname : lpath);
        copy_str(out->path, sizeof out->path, lpath);
        const char *lurl = jstr(art, "url");
        copy_str(out->url, sizeof out->url, lurl ? lurl : "");
        const char *sha = jstr(art, "sha1");
        copy_str(out->sha1, sizeof out->sha1, sha ? sha : "");
        json_t *sz = json_object_get(art, "size");
        out->size = json_is_integer(sz) ? (long long)json_integer_value(sz) : 0;
        return 1;
    }
    if (!lname || is_native_lib_name(lname, NULL)) return 0;
    char copy[256];
    copy_str(copy, sizeof copy, lname);
    char *c1 = strchr(copy, ':');
    if (!c1) return 0;
    *c1++ = 0;
    char *c2 = strchr(c1, ':');
    if (!c2) return 0;
    *c2++ = 0;
    char *c3 = strchr(c2, ':');
    if (c3) *c3++ = 0;
    char grp[256];
    copy_str(grp, sizeof grp, copy);
    for (char *p = grp; *p; p++) if (*p == '.') *p = '/';
    if (c3 && *c3)
        snprintf(out->path, sizeof out->path, "%s/%s/%s/%s-%s-%s.jar", grp, c1, c2, c1, c2, c3);
    else
        snprintf(out->path, sizeof out->path, "%s/%s/%s/%s-%s.jar", grp, c1, c2, c1, c2);
    copy_str(out->name, sizeof out->name, lname);
    const char *base = jstr(lib, "url");
    if (base && *base) {
        size_t bl = strlen(base);
        snprintf(out->url, sizeof out->url, "%s%s%s", base, base[bl - 1] == '/' ? "" : "/", out->path);
    } else {
        snprintf(out->url, sizeof out->url, "https://libraries.minecraft.net/%s", out->path);
    }
    const char *sha = jstr(lib, "sha1");
    copy_str(out->sha1, sizeof out->sha1, sha ? sha : "");
    json_t *sz = json_object_get(lib, "size");
    out->size = json_is_integer(sz) ? (long long)json_integer_value(sz) : 0;
    return 1;
}

static void lib_ga_key(const char *name, char *out, size_t cap) {
    if (!name) { if (cap) out[0] = 0; return; }
    const char *c1 = strchr(name, ':');
    const char *c2 = c1 ? strchr(c1 + 1, ':') : NULL;
    size_t len = c2 ? (size_t)(c2 - name) : strlen(name);
    if (len >= cap) len = cap - 1;
    memcpy(out, name, len);
    out[len] = 0;
}

typedef struct {
    char (*seen)[128];
    int nseen, max;
} SeenList;

static int seen_add(SeenList *s, const char *name) {
    char key[128];
    lib_ga_key(name, key, sizeof key);
    if (!key[0]) return 0;
    for (int i = 0; i < s->nseen; i++) if (!strcmp(s->seen[i], key)) return 1;
    if (s->nseen < s->max) copy_str(s->seen[s->nseen++], 128, key);
    return 0;
}

static void plan_error(LxPlan *plan, const char *fmt, const char *a, const char *b) {
    if (plan->ok) plan->ok = 0;
    if (plan->error[0]) return;
    if (a && b) snprintf(plan->error, sizeof plan->error, fmt, a, b);
    else if (a) snprintf(plan->error, sizeof plan->error, fmt, a);
    else snprintf(plan->error, sizeof plan->error, "%s", fmt);
}

static int plan_add_lib(LxPlan *plan, int *cap, const LxResolvedLib *lib) {
    if (plan->nlibs == *cap) {
        int ncap = *cap ? *cap * 2 : 64;
        LxResolvedLib *p = realloc(plan->libs, (size_t)ncap * sizeof *p);
        if (!p) return -1;
        plan->libs = p;
        *cap = ncap;
    }
    plan->libs[plan->nlibs++] = *lib;
    return 0;
}

static int plan_add_args(char ***arr, int *count, const char *value) {
    char **p = realloc(*arr, (size_t)(*count + 1) * sizeof *p);
    if (!p) return -1;
    *arr = p;
    char *s = strdup(value ? value : "");
    if (!s) return -1;
    (*arr)[(*count)++] = s;
    return 0;
}

char *lx_resolve_subst(const LxPlan *plan, const LxArgContext *ctx, const char *src) {
    size_t cap = strlen(src ? src : "") + 256;
    char *out = malloc(cap);
    if (!out) return NULL;
    size_t len = 0;
    const char *s = src ? src : "";
    while (*s) {
        if (s[0] == '$' && s[1] == '{') {
            const char *cl = strchr(s + 2, '}');
            if (cl) {
                size_t klen = (size_t)(cl - (s + 2));
                const char *rep = "";
                char repbuf[256];
#define KEY(lit) (klen == sizeof(lit) - 1 && !strncmp(s + 2, lit, klen))
                if (KEY("auth_player_name")) rep = ctx && ctx->username ? ctx->username : "Player";
                else if (KEY("version_name")) rep = plan->version_id;
                else if (KEY("game_directory")) rep = plan->game_dir;
                else if (KEY("assets_root")) rep = "/assets";
                else if (KEY("game_assets")) {
                    if (plan->asset_virtual) {
                        snprintf(repbuf, sizeof repbuf, "/assets/virtual/%s",
                                 plan->assets_index_id[0] ? plan->assets_index_id : "legacy");
                        rep = repbuf;
                    } else {
                        rep = "/assets";
                    }
                }
                else if (KEY("assets_index_name")) rep = plan->assets_index_id;
                else if (KEY("auth_uuid")) rep = ctx && ctx->uuid ? ctx->uuid : "00000000-0000-0000-0000-000000000000";
                else if (KEY("auth_access_token")) rep = ctx && ctx->access_token ? ctx->access_token : "0";
                else if (KEY("auth_session")) rep = "0";
                else if (KEY("clientid")) rep = "0";
                else if (KEY("auth_xuid")) rep = "0";
                else if (KEY("user_type")) rep = ctx && ctx->user_type ? ctx->user_type : "msa";
                else if (KEY("version_type")) rep = ctx && ctx->version_type ? ctx->version_type : "release";
                else if (KEY("user_properties")) rep = "{}";
                else if (KEY("natives_directory")) rep = "/jre/lib";
                else if (KEY("launcher_name")) rep = "mc-nx-jvm";
                else if (KEY("launcher_version")) rep = "1.0";
                else if (KEY("resolution_width")) rep = "854";
                else if (KEY("resolution_height")) rep = "480";
                else if (KEY("quickPlayPath") || KEY("quickPlaySingleplayer") ||
                         KEY("quickPlayMultiplayer") || KEY("quickPlayRealms")) rep = "";
                else rep = "";
#undef KEY
                size_t rl = strlen(rep);
                if (len + rl + 1 > cap) {
                    while (len + rl + 1 > cap) cap *= 2;
                    char *np = realloc(out, cap);
                    if (!np) { free(out); return NULL; }
                    out = np;
                }
                memcpy(out + len, rep, rl);
                len += rl;
                s = cl + 1;
                continue;
            }
        }
        if (len + 2 > cap) {
            cap *= 2;
            char *np = realloc(out, cap);
            if (!np) { free(out); return NULL; }
            out = np;
        }
        out[len++] = *s++;
    }
    out[len] = 0;
    return out;
}

static int jvm_arg_allowed(const char *arg) {
    if (!arg || !*arg) return 0;
    if (!strcmp(arg, "-cp") || !strcmp(arg, "${classpath}")) return 0;
    if (!strncmp(arg, "-Xmx", 4) || !strncmp(arg, "-Xms", 4) || !strncmp(arg, "-Xss", 4)) return 0;
    if (!strncmp(arg, "-Dos.name", 9) || !strncmp(arg, "-Dos.version", 12)) return 0;
    if (!strncmp(arg, "-Djava.library.path", 19)) return 0; // Horizon sets /jre/lib
    if (!strncmp(arg, "-XX:HeapDumpPath", 17)) return 0;
    if (!strcmp(arg, "-XX:-UseBASE64Intrinsics")) return 0;
    if (!strcmp(arg, "-XstartOnFirstThread")) return 0;
    if (!strncmp(arg, "-D", 2) || !strncmp(arg, "-XX:", 4)) return 1;
    if (!strncmp(arg, "--", 2)) return 1;
    return 0;
}

static int jvm_paired_option(const char *arg) {
    return arg && (!strcmp(arg, "--add-exports") || !strcmp(arg, "--add-opens") ||
                   !strcmp(arg, "--add-modules") || !strcmp(arg, "--enable-native-access"));
}

static void emit_jvm_token_list(const json_t *arr, const LxPlan *plan, const LxArgContext *ctx, LxPlan *out) {
    size_t n = json_array_size(arr);
    for (size_t i = 0; i < n; i++) {
        const char *sv = json_string_value(json_array_get(arr, i));
        if (!sv) continue;
        if (jvm_paired_option(sv) && i + 1 < n) {
            const char *val = json_string_value(json_array_get(arr, i + 1));
            if (val && *val && val[0] != '-') {
                char *sub = lx_resolve_subst(plan, ctx, val);
                if (sub) {
                    size_t need = strlen(sv) + 1 + strlen(sub) + 1;
                    char *joined = malloc(need);
                    if (joined) {
                        snprintf(joined, need, "%s=%s", sv, sub);
                        plan_add_args(&out->jvm_args, &out->njvm_args, joined);
                        free(joined);
                    }
                    free(sub);
                }
                i++;
                continue;
            }
        }
        if (!jvm_arg_allowed(sv)) continue;
        char *sub = lx_resolve_subst(plan, ctx, sv);
        if (sub) { plan_add_args(&out->jvm_args, &out->njvm_args, sub); free(sub); }
    }
}

static void collect_jvm_array(const json_t *arr, const LxPlan *plan, const LxArgContext *ctx,
                              LxPlan *out) {
    if (!json_is_array(arr)) return;
    size_t n = json_array_size(arr);
    for (size_t i = 0; i < n; i++) {
        json_t *it = json_array_get(arr, i);
        if (json_is_string(it)) {
            const char *sv = json_string_value(it);
            if (jvm_paired_option(sv) && i + 1 < n && json_is_string(json_array_get(arr, i + 1))) {
                const char *val = json_string_value(json_array_get(arr, i + 1));
                if (val && *val && val[0] != '-') {
                    char *sub = lx_resolve_subst(plan, ctx, val);
                    if (sub) {
                        size_t need = strlen(sv) + 1 + strlen(sub) + 1;
                        char *joined = malloc(need);
                        if (joined) {
                            snprintf(joined, need, "%s=%s", sv, sub);
                            plan_add_args(&out->jvm_args, &out->njvm_args, joined);
                            free(joined);
                        }
                        free(sub);
                    }
                    i++;
                    continue;
                }
            }
            if (!jvm_arg_allowed(sv)) continue;
            char *sub = lx_resolve_subst(plan, ctx, sv);
            if (sub) { plan_add_args(&out->jvm_args, &out->njvm_args, sub); free(sub); }
        } else if (json_is_object(it) && lx_rules_allow(json_object_get(it, "rules"))) {
            json_t *val = json_object_get(it, "value");
            if (json_is_string(val)) {
                const char *sv = json_string_value(val);
                if (jvm_arg_allowed(sv)) {
                    char *sub = lx_resolve_subst(plan, ctx, sv);
                    if (sub) { plan_add_args(&out->jvm_args, &out->njvm_args, sub); free(sub); }
                }
            } else if (json_is_array(val)) {
                emit_jvm_token_list(val, plan, ctx, out);
            }
        }
    }
}

static void collect_game_array(const json_t *arr, const LxPlan *plan, const LxArgContext *ctx,
                               LxPlan *out) {
    if (!json_is_array(arr)) return;
    size_t n = json_array_size(arr);
    for (size_t i = 0; i < n; i++) {
        json_t *it = json_array_get(arr, i);
        if (json_is_string(it)) {
            char *sub = lx_resolve_subst(plan, ctx, json_string_value(it));
            if (sub) { plan_add_args(&out->game_args, &out->ngame_args, sub); free(sub); }
        } else if (json_is_object(it) && lx_rules_allow(json_object_get(it, "rules"))) {
            json_t *val = json_object_get(it, "value");
            if (json_is_string(val)) {
                char *sub = lx_resolve_subst(plan, ctx, json_string_value(val));
                if (sub) { plan_add_args(&out->game_args, &out->ngame_args, sub); free(sub); }
            } else if (json_is_array(val)) {
                size_t nv = json_array_size(val);
                for (size_t k = 0; k < nv; k++) {
                    const char *sv = json_string_value(json_array_get(val, k));
                    if (!sv) continue;
                    char *sub = lx_resolve_subst(plan, ctx, sv);
                    if (sub) { plan_add_args(&out->game_args, &out->ngame_args, sub); free(sub); }
                }
            }
        }
    }
}

static void collect_minecraft_args(const char *ma, const LxPlan *plan, const LxArgContext *ctx,
                                   LxPlan *out) {
    if (!ma) return;
    const char *p = ma;
    while (*p) {
        while (*p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
        if (!*p) break;
        const char *start = p;
        while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') p++;
        size_t len = (size_t)(p - start);
        char *tok = malloc(len + 1);
        if (!tok) break;
        memcpy(tok, start, len);
        tok[len] = 0;
        char *sub = lx_resolve_subst(plan, ctx, tok);
        if (sub) { plan_add_args(&out->game_args, &out->ngame_args, sub); free(sub); }
        free(tok);
    }
}

static void extract_tweak_class(const char *args, char *out, size_t cap) {
    if (cap) out[0] = 0;
    if (!args) return;
    const char *p = args;
    while (*p) {
        while (*p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
        if (!*p) break;
        const char *start = p;
        while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') p++;
        size_t len = (size_t)(p - start);
        if (len == sizeof("--tweakClass") - 1 && !strncmp(start, "--tweakClass", len)) {
            while (*p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
            if (!*p) return;
            start = p;
            while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') p++;
            copy_str(out, cap, "");
            size_t vlen = (size_t)(p - start);
            if (vlen >= cap) vlen = cap ? cap - 1 : 0;
            if (vlen) memcpy(out, start, vlen);
            if (cap) out[vlen] = 0;
            return;
        }
    }
}

void lx_plan_apply_asset_index(LxPlan *plan, const json_t *asset_index) {
    if (!plan || !json_is_object(asset_index)) return;
    plan->asset_virtual = json_is_true(json_object_get(asset_index, "virtual"));
    plan->asset_map_to_resources = json_is_true(json_object_get(asset_index, "map_to_resources"));
}

int lx_java_supported(int major_required) {
    return major_required <= 25;
}

int lx_resolve_version(const json_t *version, const json_t *parent, const json_t *asset_index,
                       const LxArgContext *ctx, LxPlan *plan) {
    memset(plan, 0, sizeof *plan);
    plan->ok = 1;
    if (!json_is_object(version)) {
        plan_error(plan, "version metadata is not a JSON object", NULL, NULL);
        return -1;
    }
    const json_t *jar_vj = json_is_object(parent) ? parent : version;
    const char *id = jstr(version, "id");
    copy_str(plan->version_id, sizeof plan->version_id, id ? id : "");
    const char *parent_id = jstr(version, "inheritsFrom");
    copy_str(plan->parent_id, sizeof plan->parent_id, parent_id ? parent_id : "");
    copy_str(plan->jar_id, sizeof plan->jar_id, (parent_id && parent_id[0]) ? parent_id : plan->version_id);
    if (!plan->version_id[0] || !safe_id(plan->version_id)) {
        plan_error(plan, "invalid or missing version id in metadata", NULL, NULL);
        return -1;
    }
    if (parent_id && parent_id[0] && !json_is_object(parent)) {
        plan_error(plan, "missing parent version metadata: %s", parent_id, NULL);
        return -1;
    }

    const char *mc = jstr(version, "mainClass");
    if (!mc || !*mc) mc = jstr(jar_vj, "mainClass");
    if (!mc || !*mc) mc = "net.minecraft.client.main.Main";
    copy_str(plan->main_class, sizeof plan->main_class, mc);
    plan->is_classic_152 = !strcmp(plan->version_id, "1.5.2");
    plan->is_launchwrapper = !strncmp(plan->main_class, "net.minecraft.launchwrapper.Launch", sizeof("net.minecraft.launchwrapper.Launch") - 1);
    plan->is_rubydung = strstr(plan->main_class, "RubyDung") != NULL;
    if (parent_id && parent_id[0]) copy_str(plan->profile_kind, sizeof plan->profile_kind, "fabric");
    else if (plan->is_classic_152) copy_str(plan->profile_kind, sizeof plan->profile_kind, "legacy");
    else if (plan->is_launchwrapper || plan->is_rubydung) copy_str(plan->profile_kind, sizeof plan->profile_kind, "old");
    else copy_str(plan->profile_kind, sizeof plan->profile_kind, "vanilla");

    // Java requirement from the version metadata (base version for inherited profiles).
    int java_major = 0;
    json_t *jv = json_object_get(jar_vj, "javaVersion");
    if (!json_is_object(jv)) jv = json_object_get(version, "javaVersion");
    if (json_is_object(jv)) {
        json_t *maj = json_object_get(jv, "majorVersion");
        if (json_is_integer(maj)) java_major = (int)json_integer_value(maj);
    }
    plan->java_required = java_major;
    plan->java_supported = lx_java_supported(java_major);
    if (!plan->java_supported) {
        char req[32];
        snprintf(req, sizeof req, "Java %d", java_major);
        plan_error(plan, "version requires %s but the bundled runtime is OpenJDK 25", req, NULL);
        return -1;
    }

    // Client jar metadata.
    json_t *client = json_object_get(json_object_get(jar_vj, "downloads"), "client");
    if (!json_is_object(client)) client = json_object_get(json_object_get(version, "downloads"), "client");
    if (json_is_object(client)) {
        copy_str(plan->client_url, sizeof plan->client_url, jstr(client, "url"));
        copy_str(plan->client_sha1, sizeof plan->client_sha1, jstr(client, "sha1"));
        json_t *sz = json_object_get(client, "size");
        plan->client_size = json_is_integer(sz) ? (long long)json_integer_value(sz) : 0;
    }
    snprintf(plan->client_path, sizeof plan->client_path, "/versions/%s/%s.jar", plan->jar_id, plan->jar_id);

    // Asset index metadata and layout.
    json_t *ai = json_object_get(version, "assetIndex");
    if (!json_is_object(ai)) ai = json_object_get(jar_vj, "assetIndex");
    if (json_is_object(ai)) {
        plan->has_assets_index = 1;
        const char *ai_id = jstr(ai, "id");
        copy_str(plan->assets_index_id, sizeof plan->assets_index_id, ai_id ? ai_id : "legacy");
        copy_str(plan->assets_index_url, sizeof plan->assets_index_url, jstr(ai, "url"));
        copy_str(plan->assets_index_sha1, sizeof plan->assets_index_sha1, jstr(ai, "sha1"));
        json_t *sz = json_object_get(ai, "size");
        plan->assets_index_size = json_is_integer(sz) ? (long long)json_integer_value(sz) : 0;
    } else {
        copy_str(plan->assets_index_id, sizeof plan->assets_index_id, "legacy");
    }
    if (json_is_object(asset_index)) lx_plan_apply_asset_index(plan, asset_index);

    // Legacy directory isolation: keep /legacy/1.5.2; isolate other old launchwrapper/RubyDung/pre-1.6 clients.
    if (plan->is_classic_152) {
        copy_str(plan->legacy_dir, sizeof plan->legacy_dir, "/legacy/1.5.2");
    } else if (plan->is_launchwrapper || plan->is_rubydung || plan->asset_map_to_resources) {
        char comp[128];
        path_component(plan->version_id, comp, sizeof comp);
        snprintf(plan->legacy_dir, sizeof plan->legacy_dir, "/legacy/%s", comp);
    }
    copy_str(plan->game_dir, sizeof plan->game_dir, plan->legacy_dir[0] ? plan->legacy_dir : "/");

    // Libraries: child overrides parent by group:artifact; skip rules/native-only entries.
    int lib_cap = 0;
    char (*seen)[128] = calloc(512, 128);
    SeenList sl = { seen, 0, 512 };
    if (!seen) { plan_error(plan, "out of memory resolving libraries", NULL, NULL); lx_plan_free(plan); return -1; }
    const json_t *arrays[2] = { json_object_get(version, "libraries"), json_object_get(parent, "libraries") };
    for (int ai_i = 0; ai_i < 2; ai_i++) {
        const json_t *libs = arrays[ai_i];
        if (!json_is_array(libs)) continue;
        size_t n = json_array_size(libs);
        for (size_t i = 0; i < n; i++) {
            json_t *lib = json_array_get(libs, i);
            LxResolvedLib rl;
            if (!lx_resolve_library_entry(lib, &rl)) continue;
            if (seen_add(&sl, rl.name)) continue;
            if (plan_add_lib(plan, &lib_cap, &rl) != 0) {
                free(seen);
                plan_error(plan, "out of memory resolving libraries", NULL, NULL);
                lx_plan_free(plan);
                return -1;
            }
            if (strstr(rl.name, "lwjgl") || strstr(rl.path, "lwjgl")) {
                if (strstr(rl.name, "org.lwjgl:lwjgl:3.") || strstr(rl.path, "org/lwjgl/lwjgl/3."))
                    plan->lwjgl_generation = 3;
                else if (!plan->lwjgl_generation)
                    plan->lwjgl_generation = 2;
            }
        }
    }
    free(seen);

    // Effective legacy bridge classification. 1.5.2 keeps its gated classic entry; other pre-1.6
    // LaunchWrapper clients without a tweak use the generic headless Minecraft path; AlphaVanillaTweaker
    // requires an AWT applet/Alphatweak injection entry and is explicitly blocked.
    const char *tweak_args = jstr(version, "minecraftArguments");
    if (!tweak_args || !*tweak_args) tweak_args = jstr(parent, "minecraftArguments");
    char tweak_class[256];
    extract_tweak_class(tweak_args, tweak_class, sizeof tweak_class);
    plan->legacy_requires_bridge = plan->is_classic_152 || plan->is_launchwrapper
            || plan->is_rubydung || plan->lwjgl_generation == 2;
    if (plan->is_classic_152) {
        copy_str(plan->legacy_bridge_mode, sizeof plan->legacy_bridge_mode, "classic152");
        plan->legacy_bridge_supported = 1;
    } else if (plan->is_rubydung) {
        copy_str(plan->legacy_bridge_mode, sizeof plan->legacy_bridge_mode, "rubydung");
        plan->legacy_bridge_supported = 1;
    } else if (plan->is_launchwrapper) {
        if (tweak_class[0]) {
            copy_str(plan->legacy_bridge_mode, sizeof plan->legacy_bridge_mode, "unsupported");
            if (!strcmp(tweak_class, "net.minecraft.launchwrapper.AlphaVanillaTweaker")) {
                snprintf(plan->legacy_blocker, sizeof plan->legacy_blocker,
                         "LaunchWrapper AlphaVanillaTweaker requires an AWT applet/Alphatweak injection entry; the default headless Minecraft entry is not valid");
            } else {
                snprintf(plan->legacy_blocker, sizeof plan->legacy_blocker,
                         "LaunchWrapper tweakClass %.100s requires a custom tweak entry not supported by the bridge",
                         tweak_class);
            }
        } else if (plan->lwjgl_generation == 2) {
            copy_str(plan->legacy_bridge_mode, sizeof plan->legacy_bridge_mode, "headless");
            plan->legacy_bridge_supported = 1;
        } else {
            copy_str(plan->legacy_bridge_mode, sizeof plan->legacy_bridge_mode, "unsupported");
            snprintf(plan->legacy_blocker, sizeof plan->legacy_blocker,
                     "LaunchWrapper entry without LWJGL 2 metadata is not validated by the bridge");
        }
    } else if (plan->lwjgl_generation == 2 && !strcmp(plan->main_class, "net.minecraft.client.main.Main")) {
        copy_str(plan->legacy_bridge_mode, sizeof plan->legacy_bridge_mode, "main");
        plan->legacy_bridge_supported = 1;
    } else if (plan->lwjgl_generation == 2) {
        copy_str(plan->legacy_bridge_mode, sizeof plan->legacy_bridge_mode, "unsupported");
        snprintf(plan->legacy_blocker, sizeof plan->legacy_blocker,
                 "LWJGL 2 entry class %.100s is not a validated bridge entry point", plan->main_class);
    }

    // Arguments: inherit parent and child argument objects in order; fall back to minecraftArguments cleanly.
    LxArgContext local_ctx;
    if (!ctx) {
        memset(&local_ctx, 0, sizeof local_ctx);
        local_ctx.username = "Player";
        local_ctx.version_type = "release";
        ctx = &local_ctx;
    }
    const json_t *parent_args = json_is_object(parent) ? json_object_get(parent, "arguments") : NULL;
    const json_t *child_args = json_object_get(version, "arguments");
    if (json_is_object(parent_args)) {
        collect_jvm_array(json_object_get(parent_args, "jvm"), plan, ctx, plan);
        collect_game_array(json_object_get(parent_args, "game"), plan, ctx, plan);
    } else if (json_is_object(parent)) {
        const char *pma = jstr(parent, "minecraftArguments");
        if (pma && *pma) collect_minecraft_args(pma, plan, ctx, plan);
    }
    if (json_is_object(child_args)) {
        collect_jvm_array(json_object_get(child_args, "jvm"), plan, ctx, plan);
        collect_game_array(json_object_get(child_args, "game"), plan, ctx, plan);
    } else {
        const char *cma = jstr(version, "minecraftArguments");
        if (cma && *cma) {
            if (plan->ngame_args == 0) collect_minecraft_args(cma, plan, ctx, plan);
        }
    }
    return plan->ok ? 0 : -1;
}

void lx_plan_free(LxPlan *plan) {
    if (!plan) return;
    free(plan->libs);
    for (int i = 0; i < plan->njvm_args; i++) free(plan->jvm_args[i]);
    free(plan->jvm_args);
    for (int i = 0; i < plan->ngame_args; i++) free(plan->game_args[i]);
    free(plan->game_args);
    memset(plan, 0, sizeof *plan);
}
