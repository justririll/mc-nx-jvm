// Portable Mojang version metadata resolver: rules, parent/child merge, library conflicts,
// classpath/library metadata, arguments schemas, placeholders, Java requirement, asset layout
// and legacy-family classification. Used by the Horizon launcher and host regression tests.
#pragma once
#include <jansson.h>
#include <stddef.h>

typedef struct {
    char name[256];
    char path[512];
    char url[768];
    char sha1[48];
    long long size;
} LxResolvedLib;

typedef struct {
    const char *username;
    const char *uuid;
    const char *access_token;
    const char *user_type;
    const char *version_type;
} LxArgContext;

typedef struct {
    int ok;
    char error[512];
    char version_id[128];
    char parent_id[128];
    char jar_id[128];
    char profile_kind[32];
    char main_class[256];
    int java_required;
    int java_supported;
    int lwjgl_generation;
    int is_classic_152;
    int is_launchwrapper;
    int is_rubydung;
    int legacy_bridge_supported;
    int legacy_requires_bridge;
    char legacy_bridge_mode[24];
    char legacy_blocker[192];

    int has_assets_index;
    char assets_index_id[128];
    char assets_index_url[512];
    char assets_index_sha1[48];
    long long assets_index_size;
    int asset_virtual;
    int asset_map_to_resources;

    char legacy_dir[192];
    char game_dir[192];

    char client_url[512];
    char client_sha1[48];
    long long client_size;
    char client_path[512];

    int nlibs;
    LxResolvedLib *libs;
    int njvm_args;
    char **jvm_args;
    int ngame_args;
    char **game_args;
} LxPlan;

// Production Mojang rule evaluation for Horizon (linux/aarch64, all optional features false).
int lx_rules_allow(const json_t *rules);

// Resolve effective metadata. parent may be NULL; asset_index may be NULL when not yet loaded.
int lx_resolve_version(const json_t *version, const json_t *parent, const json_t *asset_index,
                       const LxArgContext *ctx, LxPlan *plan);

// Re-evaluate asset-layout fields after the asset index JSON becomes available.
void lx_plan_apply_asset_index(LxPlan *plan, const json_t *asset_index);

// Substitute Mojang ${...} placeholders into a freshly allocated string.
char *lx_resolve_subst(const LxPlan *plan, const LxArgContext *ctx, const char *src);

void lx_plan_free(LxPlan *plan);
int lx_java_supported(int major_required);

// Build a Maven-style library descriptor from a JSON library entry (rules applied). Returns 1 if a
// Java classpath artifact is applicable, 0 if excluded/native-only. Exposed for host fixture tests.
int lx_resolve_library_entry(const json_t *lib, LxResolvedLib *out);
