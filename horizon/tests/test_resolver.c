// Host regression test for the production version metadata resolver (lx_resolve.c).
// Runs every entry of the official manifest against cached version/asset-index metadata and checks
// representative families plus Fabric inheritance, rules, placeholders, Java compatibility and errors.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <jansson.h>
#include "../lxnx/lx_resolve.h"

static int failures;

#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s (line %d)\n", msg, __LINE__); failures++; } } while (0)

static json_t *loadf(const char *dir, const char *name) {
    char path[1024];
    snprintf(path, sizeof path, "%s/%s.json", dir, name);
    json_error_t err;
    json_t *j = json_load_file(path, 0, &err);
    if (!j) printf("WARN: cannot load %s: %s\n", path, err.text);
    return j;
}

static int has_arg(char **args, int n, const char *prefix) {
    for (int i = 0; i < n; i++) if (!strncmp(args[i], prefix, strlen(prefix))) return 1;
    return 0;
}

static int has_arg_value(char **args, int n, const char *option, const char *value) {
    for (int i = 0; i + 1 < n; i++)
        if (!strcmp(args[i], option) && !strcmp(args[i + 1], value)) return 1;
    return 0;
}

static int any_unsubstituted(char **args, int n) {
    for (int i = 0; i < n; i++) if (strstr(args[i], "${")) return 1;
    return 0;
}

static void json_str(FILE *f, const char *s) {
    fputc('"', f);
    for (; s && *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') { fputc('\\', f); fputc(c, f); }
        else if (c < 0x20) fprintf(f, "\\u%04x", c);
        else fputc(c, f);
    }
    fputc('"', f);
}

int main(int argc, char **argv) {
    if (argc != 4) {
        fprintf(stderr, "usage: %s <cache-dir> <version-matrix.json> <out-matrix.json>\n", argv[0]);
        return 2;
    }
    const char *cache = argv[1];
    const char *outpath = argv[3];
    char vdir[1024], adir[1024];
    snprintf(vdir, sizeof vdir, "%s/versions-current", cache);
    snprintf(adir, sizeof adir, "%s/asset-indexes", cache);
    char mpath[1024];
    snprintf(mpath, sizeof mpath, "%s/current_manifest.json", cache);
    json_error_t jerr;
    json_t *manifest = json_load_file(mpath, 0, &jerr);
    if (!manifest) { printf("FAIL: manifest: %s\n", jerr.text); return 1; }
    json_t *versions = json_object_get(manifest, "versions");
    size_t n = json_array_size(versions);
    FILE *out = fopen(outpath, "w");
    if (!out) { perror(outpath); return 2; }
    fprintf(out, "[\n");
    int count = 0, ok_count = 0;
    int n_classic = 0, n_legacy_main = 0, n_headless = 0, n_rubydung = 0, n_blocked = 0;
    for (size_t i = 0; i < n; i++) {
        json_t *mv = json_array_get(versions, i);
        const char *id = json_string_value(json_object_get(mv, "id"));
        const char *type = json_string_value(json_object_get(mv, "type"));
        json_t *vj = loadf(vdir, id);
        if (!vj) { printf("FAIL: missing cached metadata for %s\n", id); failures++; continue; }
        const char *ai_id = NULL;
        json_t *ai = json_object_get(vj, "assetIndex");
        if (json_is_object(ai)) ai_id = json_string_value(json_object_get(ai, "id"));
        json_t *aij = ai_id ? loadf(adir, ai_id) : NULL;
        LxArgContext ctx = { "TestUser", "00000000-0000-3000-8000-000000000000", "0", "msa", type ? type : "release" };
        LxPlan plan;
        int rc = lx_resolve_version(vj, NULL, aij, &ctx, &plan);
        int ok = rc == 0 && plan.ok;
        if (ok) ok_count++; else { printf("FAIL: resolve %s: %s\n", id, plan.error); failures++; }
        if (plan.legacy_bridge_supported) {
            if (!strcmp(plan.legacy_bridge_mode, "classic152")) n_classic++;
            else if (!strcmp(plan.legacy_bridge_mode, "main")) n_legacy_main++;
            else if (!strcmp(plan.legacy_bridge_mode, "headless")) n_headless++;
            else if (!strcmp(plan.legacy_bridge_mode, "rubydung")) n_rubydung++;
        } else if (plan.legacy_blocker[0]) {
            n_blocked++;
        }
        if (getenv("RESOLVER_VERBOSE") && !strcmp(id, getenv("RESOLVER_VERBOSE"))) {
            printf("VERBOSE %s rc=%d main=%s lwjgl=%d java=%d game_dir=%s libs=%d jvm=%d game=%d\n",
                   id, rc, plan.main_class, plan.lwjgl_generation, plan.java_required, plan.game_dir,
                   plan.nlibs, plan.njvm_args, plan.ngame_args);
            for (int k = 0; k < plan.njvm_args; k++) printf("  JVM %s\n", plan.jvm_args[k]);
            for (int k = 0; k < plan.ngame_args; k++) printf("  GAME %s\n", plan.game_args[k]);
        }
        if (i) fprintf(out, ",\n");
        fprintf(out, "  {\"id\": "); json_str(out, id);
        fprintf(out, ", \"latest_manifest_type\": "); json_str(out, type ? type : "");
        fprintf(out, ", \"resolved\": %s", ok ? "true" : "false");
        fprintf(out, ", \"error\": "); json_str(out, plan.error);
        fprintf(out, ", \"profile\": "); json_str(out, plan.profile_kind);
        fprintf(out, ", \"mainClass\": "); json_str(out, plan.main_class);
        fprintf(out, ", \"javaRequired\": %d", plan.java_required);
        fprintf(out, ", \"javaSupported\": %s", plan.java_supported ? "true" : "false");
        fprintf(out, ", \"lwjglGeneration\": %d", plan.lwjgl_generation);
        fprintf(out, ", \"classic152\": %s", plan.is_classic_152 ? "true" : "false");
        fprintf(out, ", \"launchwrapper\": %s", plan.is_launchwrapper ? "true" : "false");
        fprintf(out, ", \"rubydung\": %s", plan.is_rubydung ? "true" : "false");
        fprintf(out, ", \"legacyBridgeSupported\": %s", plan.legacy_bridge_supported ? "true" : "false");
        fprintf(out, ", \"legacyBridgeMode\": "); json_str(out, plan.legacy_bridge_mode);
        fprintf(out, ", \"legacyBlocker\": "); json_str(out, plan.legacy_blocker);
        fprintf(out, ", \"assetIndex\": "); json_str(out, plan.assets_index_id);
        fprintf(out, ", \"assetVirtual\": %s", plan.asset_virtual ? "true" : "false");
        fprintf(out, ", \"assetMapToResources\": %s", plan.asset_map_to_resources ? "true" : "false");
        fprintf(out, ", \"legacyDir\": "); json_str(out, plan.legacy_dir);
        fprintf(out, ", \"gameDir\": "); json_str(out, plan.game_dir);
        fprintf(out, ", \"clientSize\": %lld", plan.client_size);
        fprintf(out, ", \"clientSha1\": "); json_str(out, plan.client_sha1);
        fprintf(out, ", \"libraries\": %d", plan.nlibs);
        fprintf(out, ", \"jvmArgs\": %d", plan.njvm_args);
        fprintf(out, ", \"gameArgs\": %d", plan.ngame_args);
        fprintf(out, ", \"unsubstitutedPlaceholders\": %s", any_unsubstituted(plan.jvm_args, plan.njvm_args) || any_unsubstituted(plan.game_args, plan.ngame_args) ? "true" : "false");
        fprintf(out, "}");
        lx_plan_free(&plan);
        if (aij) json_decref(aij);
        json_decref(vj);
        count++;
    }
    fprintf(out, "\n]\n");
    fclose(out);
    printf("resolver_manifest: total=%d resolved=%d failures=%d\n", count, ok_count, failures);
    printf("resolver_families: classic152=%d main=%d headless=%d rubydung=%d blocked=%d\n",
           n_classic, n_legacy_main, n_headless, n_rubydung, n_blocked);
    CHECK(n_classic == 1, "exactly one classic152 version");
    CHECK(n_legacy_main == 267, "267 LWJGL2 main.Main versions classified");
    CHECK(n_headless == 69, "69 default LaunchWrapper versions classified headless");
    CHECK(n_rubydung == 5, "5 RubyDung versions classified");
    CHECK(n_blocked == 7, "7 AlphaVanillaTweaker versions explicitly blocked");

    // Representative family assertions -------------------------------------------------------------
    const char *must[] = { "rd-132211", "rd-20090515", "c0.0.11a", "a1.0.4", "b1.7.3", "1.0", "1.5.2",
                           "1.6.4", "1.7.10", "1.8.9", "1.12.2", "1.13.2", "1.16.5", "1.18.2",
                           "1.20.1", "1.21.1", "26.1", "26.1.2", "26.3", "26.4.1" };
    for (size_t k = 0; k < sizeof must / sizeof must[0]; k++) {
        const char *id = must[k];
        json_t *vj = loadf(vdir, id);
        if (!vj) { printf("FAIL: family fixture missing %s\n", id); failures++; continue; }
        json_t *ai = json_object_get(vj, "assetIndex");
        const char *aid = json_string_value(json_object_get(ai, "id"));
        json_t *aij = aid ? loadf(adir, aid) : NULL;
        LxArgContext ctx = { "TestUser", "00000000-0000-3000-8000-000000000000", "0", "msa", "release" };
        LxPlan p;
        int rc = lx_resolve_version(vj, NULL, aij, &ctx, &p);
        CHECK(rc == 0 && p.ok, "family resolves");
        CHECK(!any_unsubstituted(p.jvm_args, p.njvm_args) && !any_unsubstituted(p.game_args, p.ngame_args),
              "no raw placeholders in launcher args");
        CHECK(!has_arg(p.jvm_args, p.njvm_args, "-Xmx") && !has_arg(p.jvm_args, p.njvm_args, "-Xss"),
              "desktop heap/stack flags filtered");
        CHECK(!has_arg(p.jvm_args, p.njvm_args, "-XstartOnFirstThread"), "OSX flag filtered");
        CHECK(!has_arg(p.jvm_args, p.njvm_args, "-Dos.name"), "desktop os.name filtered");
        if (!strcmp(id, "rd-132211")) {
            CHECK(p.is_rubydung && p.lwjgl_generation == 2, "rd-132211 classification");
            CHECK(p.asset_map_to_resources && !strcmp(p.game_dir, "/legacy/rd-132211"), "rd-132211 isolated map_to_resources dir");
            CHECK(p.legacy_bridge_supported && !strcmp(p.legacy_bridge_mode, "rubydung") && !p.legacy_blocker[0],
                  "rd-132211 bridge mode rubydung");
        } else if (!strcmp(id, "b1.7.3") || !strcmp(id, "1.0") || !strcmp(id, "c0.0.11a") || !strcmp(id, "a1.0.4")) {
            CHECK(p.is_launchwrapper && p.asset_map_to_resources, "pre-1.6 launchwrapper map_to_resources");
            char expect[128]; snprintf(expect, sizeof expect, "/legacy/%s", id);
            CHECK(!strcmp(p.game_dir, expect), "pre-1.6 isolated game dir");
            CHECK(has_arg(p.game_args, p.ngame_args, "--gameDir"), "pre-1.6 --gameDir present");
            CHECK(has_arg(p.game_args, p.ngame_args, "--assetsDir"), "pre-1.6 --assetsDir present");
            if (!strcmp(id, "b1.7.3") || !strcmp(id, "1.0")) {
                CHECK(p.legacy_bridge_supported && !strcmp(p.legacy_bridge_mode, "headless") && !p.legacy_blocker[0],
                      "default pre-1.6 launchwrapper classified headless");
            } else {
                CHECK(!p.legacy_bridge_supported && !strcmp(p.legacy_bridge_mode, "unsupported")
                              && strstr(p.legacy_blocker, "AlphaVanillaTweaker"),
                      "AlphaVanillaTweaker explicitly blocked with concrete reason");
            }
        } else if (!strcmp(id, "1.5.2")) {
            CHECK(p.is_classic_152 && !strcmp(p.game_dir, "/legacy/1.5.2") && p.asset_map_to_resources, "1.5.2 classic preserved");
            CHECK(p.legacy_bridge_supported && !strcmp(p.legacy_bridge_mode, "classic152") && !p.legacy_blocker[0],
                  "1.5.2 bridge mode classic152");
        } else if (!strcmp(id, "1.6.4")) {
            CHECK(!strcmp(p.game_dir, "/") && p.asset_virtual && !p.asset_map_to_resources, "1.6.4 legacy virtual assets, modern root");
            CHECK(p.lwjgl_generation == 2, "1.6.4 lwjgl2 classified");
            CHECK(p.legacy_bridge_supported && !strcmp(p.legacy_bridge_mode, "main") && !p.legacy_blocker[0],
                  "1.6.4 bridge mode main");
            CHECK(has_arg_value(p.game_args, p.ngame_args, "--assetsDir", "/assets/virtual/legacy"),
                  "1.6.4 virtual game_assets points at /assets/virtual/legacy");
        } else if (!strcmp(id, "1.7.10") || !strcmp(id, "1.8.9") || !strcmp(id, "1.12.2")) {
            CHECK(p.lwjgl_generation == 2 && p.ngame_args > 5 && !strcmp(p.game_dir, "/"), "LWJGL2 mainClass Main legacy");
            CHECK(!strcmp(p.main_class, "net.minecraft.client.main.Main"), "legacy main class");
            CHECK(p.legacy_bridge_supported && !strcmp(p.legacy_bridge_mode, "main") && !p.legacy_blocker[0],
                  "LWJGL2 main.Main bridge mode main");
        } else if (!strcmp(id, "26.1.2")) {
            CHECK(p.lwjgl_generation == 3 && p.java_required == 25 && p.java_supported, "26.1.2 Java25/LWJGL3");
            CHECK(!p.legacy_requires_bridge && !p.legacy_bridge_supported && !p.legacy_bridge_mode[0] && !p.legacy_blocker[0],
                  "modern LWJGL3 does not enter legacy bridge");
            CHECK(has_arg(p.game_args, p.ngame_args, "TestUser"), "placeholder username substituted");
            CHECK(!has_arg(p.game_args, p.ngame_args, "--demo"), "demo feature rule skipped");
            CHECK(!has_arg(p.game_args, p.ngame_args, "--width"), "custom resolution feature rule skipped");
            CHECK(has_arg(p.game_args, p.ngame_args, "--version"), "--version arg present");
            CHECK(has_arg(p.game_args, p.ngame_args, "--gameDir"), "--gameDir arg present");
        } else if (!strcmp(id, "rd-20090515")) {
            CHECK(p.is_rubydung && p.asset_map_to_resources && !strcmp(p.game_dir, "/legacy/rd-20090515"), "second RubyDung isolated");
        } else {
            CHECK(p.lwjgl_generation == 3 && p.profile_kind && !strcmp(p.profile_kind, "vanilla"), "modern LWJGL3 resolved");
        }
        lx_plan_free(&p);
        if (aij) json_decref(aij);
        json_decref(vj);
    }

    // Fabric child profile inherits parent client metadata and arguments, child lib wins by GA.
    {
        json_t *parent = loadf(vdir, "26.1.2");
        json_error_t e;
        json_t *child = json_loads("{\"id\":\"fabric-26.1.2\",\"inheritsFrom\":\"26.1.2\","
            "\"mainClass\":\"net.fabricmc.loader.impl.launch.knot.KnotClient\","
            "\"libraries\":[{\"name\":\"net.fabricmc:fabric-loader:0.16.0\","
            "\"url\":\"https://maven.fabricmc.net/\","
            "\"downloads\":{\"artifact\":{\"path\":\"net/fabricmc/fabric-loader/0.16.0/fabric-loader-0.16.0.jar\","
            "\"url\":\"https://maven.fabricmc.net/net/fabricmc/fabric-loader/0.16.0/fabric-loader-0.16.0.jar\","
            "\"sha1\":\"0000000000000000000000000000000000000000\",\"size\":1}}},"
            "{\"name\":\"com.google.guava:guava:99.0\","
            "\"downloads\":{\"artifact\":{\"path\":\"com/google/guava/guava/99.0/guava-99.0.jar\","
            "\"url\":\"https://example.invalid/guava.jar\",\"size\":2}}}]}", 0, &e);
        json_t *aij = loadf(adir, "30");
        LxArgContext ctx = { "TestUser", "00000000-0000-3000-8000-000000000000", "0", "msa", "release" };
        LxPlan p;
        int rc = lx_resolve_version(child, parent, aij, &ctx, &p);
        CHECK(rc == 0 && p.ok, "Fabric profile resolves");
        CHECK(!strcmp(p.jar_id, "26.1.2") && !strcmp(p.profile_kind, "fabric"), "Fabric uses parent jar/profile");
        CHECK(!strcmp(p.main_class, "net.fabricmc.loader.impl.launch.knot.KnotClient"), "Fabric main class");
        CHECK(p.nlibs > 1 && strstr(p.libs[0].name, "fabric-loader"), "Fabric child library first");
        int guava_count = 0;
        for (int i = 0; i < p.nlibs; i++) if (strstr(p.libs[i].name, "com.google.guava:guava")) guava_count++;
        CHECK(guava_count == 1, "child library conflict overrides parent GA");
        CHECK(!has_arg(p.game_args, p.ngame_args, "--width"), "parent game args inherited with rules");
        lx_plan_free(&p);
        if (aij) json_decref(aij);
        json_decref(child); json_decref(parent);
    }

    // Error fixtures: missing parent, unsupported Java, malformed version, rules edge cases.
    {
        json_error_t e;
        json_t *v = json_loads("{\"id\":\"x\",\"inheritsFrom\":\"missing\"}", 0, &e);
        LxArgContext ctx = { "u", "0", "0", "msa", "release" };
        LxPlan p;
        int rc = lx_resolve_version(v, NULL, NULL, &ctx, &p);
        CHECK(rc != 0 && strstr(p.error, "missing parent"), "missing parent actionable error");
        lx_plan_free(&p); json_decref(v);

        v = json_loads("{\"id\":\"future\",\"javaVersion\":{\"majorVersion\":99},"
                       "\"downloads\":{\"client\":{\"url\":\"u\",\"size\":1}},"
                       "\"mainClass\":\"m\"}", 0, &e);
        rc = lx_resolve_version(v, NULL, NULL, &ctx, &p);
        CHECK(rc != 0 && strstr(p.error, "Java 99"), "unsupported Java actionable error");
        lx_plan_free(&p); json_decref(v);

        v = json_loads("{\"id\":\"bad/id\",\"mainClass\":\"m\"}", 0, &e);
        rc = lx_resolve_version(v, NULL, NULL, &ctx, &p);
        CHECK(rc != 0, "invalid version id rejected");
        lx_plan_free(&p); json_decref(v);

        json_t *rules = json_loads("[{\"action\":\"allow\"},{\"action\":\"disallow\",\"os\":{\"name\":\"windows\"}}]", 0, &e);
        CHECK(lx_rules_allow(rules) == 1, "linux rule allow");
        json_decref(rules);
        rules = json_loads("[{\"action\":\"allow\",\"os\":{\"name\":\"linux\",\"arch\":\"arm64\"}}]", 0, &e);
        CHECK(lx_rules_allow(rules) == 1, "linux arm64 rule allow");
        json_decref(rules);
        rules = json_loads("[{\"action\":\"allow\",\"os\":{\"name\":\"linux\",\"arch\":\"x86\"}}]", 0, &e);
        CHECK(lx_rules_allow(rules) == 0, "x86 rule excluded");
        json_decref(rules);
        rules = json_loads("[{\"action\":\"allow\"},{\"action\":\"allow\",\"features\":{\"is_demo_user\":true}}]", 0, &e);
        CHECK(lx_rules_allow(rules) == 1, "feature-true rule does not leak");
        json_decref(rules);
        rules = json_loads("[{\"action\":\"allow\",\"features\":{\"has_custom_resolution\":true}}]", 0, &e);
        CHECK(lx_rules_allow(rules) == 0, "feature-only rule excluded when feature false");
        json_decref(rules);
    }

    json_decref(manifest);
    printf(failures ? "resolver_test: FAILED (%d)\n" : "resolver_test: PASS\n", failures);
    return failures ? 1 : 0;
}
