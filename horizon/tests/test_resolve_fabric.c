// Focused host regression test for Fabric/legacy argument inheritance in lx_resolve.c.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <jansson.h>
#include "../lxnx/lx_resolve.h"

static int failures;

#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s (line %d)\n", msg, __LINE__); failures++; } } while (0)

static int has_arg_value(char **args, int n, const char *option, const char *value) {
    for (int i = 0; i + 1 < n; i++)
        if (!strcmp(args[i], option) && !strcmp(args[i + 1], value)) return 1;
    return 0;
}

static int has_arg(char **args, int n, const char *needle) {
    for (int i = 0; i < n; i++) if (!strcmp(args[i], needle)) return 1;
    return 0;
}

static int any_unsubstituted(char **args, int n) {
    for (int i = 0; i < n; i++) if (strstr(args[i], "${")) return 1;
    return 0;
}

int main(void) {
    json_error_t err;
    json_t *parent = json_loads(
        "{"
        "\"id\":\"26.1.2\","
        "\"type\":\"release\","
        "\"mainClass\":\"net.minecraft.client.main.Main\","
        "\"javaVersion\":{\"majorVersion\":25},"
        "\"assetIndex\":{\"id\":\"30\",\"url\":\"https://example.invalid/30.json\","
        "\"sha1\":\"0000000000000000000000000000000000000000\",\"size\":1},"
        "\"arguments\":{"
        "\"game\":["
        "\"--username\",\"${auth_player_name}\","
        "\"--version\",\"${version_name}\","
        "\"--gameDir\",\"${game_directory}\","
        "\"--assetsDir\",\"${assets_root}\","
        "\"--assetIndex\",\"${assets_index_name}\","
        "\"--uuid\",\"${auth_uuid}\","
        "\"--accessToken\",\"${auth_access_token}\""
        "],"
        "\"jvm\":[\"-Djava.library.path=${natives_directory}\",\"-Dminecraft.launcher.brand=${launcher_name}\"]"
        "},"
        "\"libraries\":[{\"name\":\"org.lwjgl:lwjgl:3.4.1\",\"downloads\":{\"artifact\":{"
        "\"path\":\"org/lwjgl/lwjgl/3.4.1/lwjgl-3.4.1.jar\","
        "\"url\":\"https://example.invalid/lwjgl-3.4.1.jar\","
        "\"sha1\":\"0000000000000000000000000000000000000000\",\"size\":1}}}]"
        "}", 0, &err);
    json_t *child = json_loads(
        "{"
        "\"id\":\"fabric-26.1.2\","
        "\"inheritsFrom\":\"26.1.2\","
        "\"mainClass\":\"net.fabricmc.loader.impl.launch.knot.KnotClient\","
        "\"arguments\":{\"game\":[],\"jvm\":[\"-DFabricMcEmu=net.minecraft.client.main.Main\"]}"
        "}", 0, &err);
    if (!parent || !child) {
        printf("FAIL: parse fixture: %s\n", err.text);
        if (parent) json_decref(parent);
        if (child) json_decref(child);
        return 1;
    }

    LxArgContext ctx = { "TestUser", "00000000-0000-3000-8000-000000000000", "0", "msa", "release" };
    LxPlan plan;
    int rc = lx_resolve_version(child, parent, NULL, &ctx, &plan);
    CHECK(rc == 0 && plan.ok, "Fabric child resolves with inherited parent arguments");
    CHECK(plan.ngame_args > 0, "Fabric child inherits non-empty game arguments");
    CHECK(has_arg_value(plan.game_args, plan.ngame_args, "--assetsDir", "/assets"),
          "inherited --assetsDir present and substituted");
    CHECK(has_arg_value(plan.game_args, plan.ngame_args, "--assetIndex", "30"),
          "inherited --assetIndex present and substituted");
    CHECK(has_arg_value(plan.game_args, plan.ngame_args, "--username", "TestUser"),
          "inherited --username present and substituted");
    CHECK(has_arg_value(plan.game_args, plan.ngame_args, "--gameDir", "/"),
          "inherited --gameDir present and substituted");
    CHECK(!any_unsubstituted(plan.game_args, plan.ngame_args), "no raw placeholders in inherited game args");
    CHECK(has_arg(plan.jvm_args, plan.njvm_args, "-DFabricMcEmu=net.minecraft.client.main.Main"),
          "child JVM argument retained alongside parent JVM arguments");
    lx_plan_free(&plan);

    // Child arguments object with only jvm + parent minecraftArguments falls back to legacy game args.
    json_t *legacy_parent = json_loads(
        "{\"id\":\"1.5.2\",\"type\":\"release\",\"mainClass\":\"net.minecraft.client.Minecraft\","
        "\"minecraftArguments\":\"--username ${auth_player_name} --gameDir ${game_directory} --assetsDir ${game_assets}\","
        "\"javaVersion\":{\"majorVersion\":8}}", 0, &err);
    json_t *child_jvm_only = json_loads(
        "{\"id\":\"fabric-1.5.2\",\"inheritsFrom\":\"1.5.2\","
        "\"mainClass\":\"net.fabricmc.loader.impl.launch.knot.KnotClient\","
        "\"arguments\":{\"jvm\":[\"-DFabricMcEmu=net.minecraft.client.main.Main\"]}}", 0, &err);
    if (!legacy_parent || !child_jvm_only) {
        printf("FAIL: parse legacy fallback fixture: %s\n", err.text);
        if (legacy_parent) json_decref(legacy_parent);
        if (child_jvm_only) json_decref(child_jvm_only);
        json_decref(child);
        json_decref(parent);
        return 1;
    }
    rc = lx_resolve_version(child_jvm_only, legacy_parent, NULL, &ctx, &plan);
    CHECK(rc == 0 && plan.ok, "arguments.jvm child with legacy parent resolves");
    CHECK(plan.ngame_args > 0, "legacy minecraftArguments inherited when child has no game args");
    CHECK(has_arg_value(plan.game_args, plan.ngame_args, "--username", "TestUser"),
          "legacy inherited --username substituted");
    CHECK(has_arg_value(plan.game_args, plan.ngame_args, "--gameDir", "/"),
          "legacy inherited --gameDir substituted");
    lx_plan_free(&plan);

    json_decref(child_jvm_only);
    json_decref(legacy_parent);
    json_decref(child);
    json_decref(parent);
    printf(failures ? "resolve_fabric_test: FAILED (%d)\n" : "resolve_fabric_test: PASS\n", failures);
    return failures ? 1 : 0;
}
