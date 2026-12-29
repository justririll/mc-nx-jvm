// Native RenderPearl bridge for Minecraft 26.4.1 / LWJGL 3.4.3 on Horizon OS.
// shaderc and SPIRV-Cross are statically linked; lwjgl-shaderc/lwjgl-spvc resolve their C functions
// via dlopen("libglfw.so") -> lxh_dlsym(). HotSpot dlsym fallback resolves missing JNI entry points here.
#include "lx_renderpearl.h"
#include <stdio.h>
#include <string.h>

#ifndef LX_RENDERPEARL_HOST_TEST
#include <shaderc/shaderc.h>
#include <spirv_cross/spirv_cross_c.h>
#include "lx.h"

// C entry points present in libshaderc_combined.a but not in the installed headers.
#define LX_RP_EXTERN(fn) extern void fn(void);
LX_RP_EXTERN(spvBinaryDestroy)
LX_RP_EXTERN(spvBinaryParse)
LX_RP_EXTERN(spvBinaryToText)
LX_RP_EXTERN(spvContextCreate)
LX_RP_EXTERN(spvContextDestroy)
LX_RP_EXTERN(spvDiagnosticCreate)
LX_RP_EXTERN(spvDiagnosticDestroy)
LX_RP_EXTERN(spvDiagnosticPrint)
LX_RP_EXTERN(spvFuzzerOptionsCreate)
LX_RP_EXTERN(spvFuzzerOptionsDestroy)
LX_RP_EXTERN(spvFuzzerOptionsEnableAllPasses)
LX_RP_EXTERN(spvFuzzerOptionsEnableFuzzerPassValidation)
LX_RP_EXTERN(spvFuzzerOptionsEnableReplayValidation)
LX_RP_EXTERN(spvFuzzerOptionsSetRandomSeed)
LX_RP_EXTERN(spvFuzzerOptionsSetReplayRange)
LX_RP_EXTERN(spvFuzzerOptionsSetShrinkerStepLimit)
LX_RP_EXTERN(spvOpcodeString)
LX_RP_EXTERN(spvOptimizerCreate)
LX_RP_EXTERN(spvOptimizerDestroy)
LX_RP_EXTERN(spvOptimizerOptionsCreate)
LX_RP_EXTERN(spvOptimizerOptionsDestroy)
LX_RP_EXTERN(spvOptimizerOptionsSetMaxIdBound)
LX_RP_EXTERN(spvOptimizerOptionsSetPreserveBindings)
LX_RP_EXTERN(spvOptimizerOptionsSetPreserveSpecConstants)
LX_RP_EXTERN(spvOptimizerOptionsSetRunValidator)
LX_RP_EXTERN(spvOptimizerOptionsSetValidatorOptions)
LX_RP_EXTERN(spvOptimizerRegisterLegalizationPasses)
LX_RP_EXTERN(spvOptimizerRegisterPassFromFlag)
LX_RP_EXTERN(spvOptimizerRegisterPassesFromFlags)
LX_RP_EXTERN(spvOptimizerRegisterPassesFromFlagsWhilePreservingTheInterface)
LX_RP_EXTERN(spvOptimizerRegisterPerformancePasses)
LX_RP_EXTERN(spvOptimizerRegisterSizePasses)
LX_RP_EXTERN(spvOptimizerRun)
LX_RP_EXTERN(spvOptimizerSetMessageConsumer)
LX_RP_EXTERN(spvParseTargetEnv)
LX_RP_EXTERN(spvParseVulkanEnv)
LX_RP_EXTERN(spvReducerOptionsCreate)
LX_RP_EXTERN(spvReducerOptionsDestroy)
LX_RP_EXTERN(spvReducerOptionsSetFailOnValidationError)
LX_RP_EXTERN(spvReducerOptionsSetStepLimit)
LX_RP_EXTERN(spvReducerOptionsSetTargetFunction)
LX_RP_EXTERN(spvSoftwareVersionDetailsString)
LX_RP_EXTERN(spvSoftwareVersionString)
LX_RP_EXTERN(spvTargetEnvDescription)
LX_RP_EXTERN(spvTextDestroy)
LX_RP_EXTERN(spvTextToBinary)
LX_RP_EXTERN(spvTextToBinaryWithOptions)
LX_RP_EXTERN(spvValidate)
LX_RP_EXTERN(spvValidateBinary)
LX_RP_EXTERN(spvValidateWithOptions)
LX_RP_EXTERN(spvValidatorOptionsCreate)
LX_RP_EXTERN(spvValidatorOptionsDestroy)
LX_RP_EXTERN(spvValidatorOptionsSetAllowLocalSizeId)
LX_RP_EXTERN(spvValidatorOptionsSetAllowOffsetTextureOperand)
LX_RP_EXTERN(spvValidatorOptionsSetAllowVulkan32BitBitwise)
LX_RP_EXTERN(spvValidatorOptionsSetBeforeHlslLegalization)
LX_RP_EXTERN(spvValidatorOptionsSetFriendlyNames)
LX_RP_EXTERN(spvValidatorOptionsSetRelaxBlockLayout)
LX_RP_EXTERN(spvValidatorOptionsSetRelaxLogicalPointer)
LX_RP_EXTERN(spvValidatorOptionsSetRelaxStoreStruct)
LX_RP_EXTERN(spvValidatorOptionsSetScalarBlockLayout)
LX_RP_EXTERN(spvValidatorOptionsSetSkipBlockLayout)
LX_RP_EXTERN(spvValidatorOptionsSetUniformBufferStandardLayout)
LX_RP_EXTERN(spvValidatorOptionsSetUniversalLimit)
LX_RP_EXTERN(spvValidatorOptionsSetWorkgroupScalarBlockLayout)
LX_RP_EXTERN(glslang_finalize_process)
LX_RP_EXTERN(glslang_get_version)
LX_RP_EXTERN(glslang_glsl_mapper_create)
LX_RP_EXTERN(glslang_glsl_mapper_delete)
LX_RP_EXTERN(glslang_glsl_resolver_create)
LX_RP_EXTERN(glslang_glsl_resolver_delete)
LX_RP_EXTERN(glslang_initialize_process)
LX_RP_EXTERN(glslang_program_SPIRV_generate)
LX_RP_EXTERN(glslang_program_SPIRV_generate_with_options)
LX_RP_EXTERN(glslang_program_SPIRV_get)
LX_RP_EXTERN(glslang_program_SPIRV_get_messages)
LX_RP_EXTERN(glslang_program_SPIRV_get_ptr)
LX_RP_EXTERN(glslang_program_SPIRV_get_size)
LX_RP_EXTERN(glslang_program_add_shader)
LX_RP_EXTERN(glslang_program_add_source_text)
LX_RP_EXTERN(glslang_program_create)
LX_RP_EXTERN(glslang_program_delete)
LX_RP_EXTERN(glslang_program_get_info_debug_log)
LX_RP_EXTERN(glslang_program_get_info_log)
LX_RP_EXTERN(glslang_program_link)
LX_RP_EXTERN(glslang_program_map_io)
LX_RP_EXTERN(glslang_program_map_io_with_resolver_and_mapper)
LX_RP_EXTERN(glslang_program_set_source_file)
LX_RP_EXTERN(glslang_shader_create)
LX_RP_EXTERN(glslang_shader_delete)
LX_RP_EXTERN(glslang_shader_get_info_debug_log)
LX_RP_EXTERN(glslang_shader_get_info_log)
LX_RP_EXTERN(glslang_shader_get_preprocessed_code)
LX_RP_EXTERN(glslang_shader_parse)
LX_RP_EXTERN(glslang_shader_preprocess)
LX_RP_EXTERN(glslang_shader_set_default_uniform_block_name)
LX_RP_EXTERN(glslang_shader_set_default_uniform_block_set_and_binding)
LX_RP_EXTERN(glslang_shader_set_entry_point)
LX_RP_EXTERN(glslang_shader_set_glsl_version)
LX_RP_EXTERN(glslang_shader_set_invert_y)
LX_RP_EXTERN(glslang_shader_set_options)
LX_RP_EXTERN(glslang_shader_set_preamble)
LX_RP_EXTERN(glslang_shader_set_preprocessed_code)
LX_RP_EXTERN(glslang_shader_set_resource_set_binding)
LX_RP_EXTERN(glslang_shader_shift_binding)
LX_RP_EXTERN(glslang_shader_shift_binding_for_set)
#undef LX_RP_EXTERN
#else
static void rp_host_mock_fn(void) {}
#endif

// Serialize shaderc compilation: glslang's static threadPoolAllocator is shared process-wide.
#ifndef LX_RENDERPEARL_HOST_TEST
static Mutex shaderc_mu;

static shaderc_compilation_result_t rp_shaderc_compile_into_spv(
    const shaderc_compiler_t compiler, const char *source_text,
    size_t source_text_size, shaderc_shader_kind shader_kind,
    const char *input_file_name, const char *entry_point_name,
    const shaderc_compile_options_t additional_options) {
    mutexLock(&shaderc_mu);
    shaderc_compilation_result_t result = shaderc_compile_into_spv(compiler, source_text, source_text_size,
        shader_kind, input_file_name, entry_point_name, additional_options);
    mutexUnlock(&shaderc_mu);
    return result;
}

static shaderc_compilation_result_t rp_shaderc_compile_into_spv_assembly(
    const shaderc_compiler_t compiler, const char *source_text,
    size_t source_text_size, shaderc_shader_kind shader_kind,
    const char *input_file_name, const char *entry_point_name,
    const shaderc_compile_options_t additional_options) {
    mutexLock(&shaderc_mu);
    shaderc_compilation_result_t result = shaderc_compile_into_spv_assembly(compiler, source_text, source_text_size,
        shader_kind, input_file_name, entry_point_name, additional_options);
    mutexUnlock(&shaderc_mu);
    return result;
}

static shaderc_compilation_result_t rp_shaderc_compile_into_preprocessed_text(
    const shaderc_compiler_t compiler, const char *source_text,
    size_t source_text_size, shaderc_shader_kind shader_kind,
    const char *input_file_name, const char *entry_point_name,
    const shaderc_compile_options_t additional_options) {
    mutexLock(&shaderc_mu);
    shaderc_compilation_result_t result = shaderc_compile_into_preprocessed_text(compiler, source_text, source_text_size,
        shader_kind, input_file_name, entry_point_name, additional_options);
    mutexUnlock(&shaderc_mu);
    return result;
}

static shaderc_compilation_result_t rp_shaderc_assemble_into_spv(
    const shaderc_compiler_t compiler, const char *source_assembly,
    size_t source_assembly_size, const shaderc_compile_options_t additional_options) {
    mutexLock(&shaderc_mu);
    shaderc_compilation_result_t result = shaderc_assemble_into_spv(compiler, source_assembly, source_assembly_size,
        additional_options);
    mutexUnlock(&shaderc_mu);
    return result;
}
#endif

static uint64_t rp_zero_stub(void) { return 0; }

typedef void (*LxRpFn)(void);
typedef struct { const char *name; LxRpFn fn; } LxRpEntry;

// --- Minimal JNI compatibility for JNA and LWJGL 3.4.3 ---
typedef void (*LxJniExceptionClearFn)(void *env);
typedef void *(*LxJniGetStaticFieldIdFn)(void *env, void *cls, const char *name, const char *sig);
typedef void *(*LxJniGetStaticObjectFieldFn)(void *env, void *cls, void *fid);
typedef void *(*LxJniNewStringUtfFn)(void *env, const char *utf);

static void *rp_new_string_utf(void *env, const char *utf) {
    if (!env) return NULL;
    void **vtable = *(void ***)env;
    if (!vtable) return NULL;
    LxJniNewStringUtfFn fn = (LxJniNewStringUtfFn)vtable[LX_JNI_NEW_STRING_UTF_SLOT];
    return fn ? fn(env, utf) : NULL;
}

static void *rp_get_static_string_field(void *env, void *cls, const char *field_name) {
    if (!env || !cls) return NULL;
    void **vtable = *(void ***)env;
    if (!vtable) return NULL;
    LxJniGetStaticFieldIdFn get_fid = (LxJniGetStaticFieldIdFn)vtable[LX_JNI_GET_STATIC_FIELD_ID_SLOT];
    LxJniGetStaticObjectFieldFn get_obj = (LxJniGetStaticObjectFieldFn)vtable[LX_JNI_GET_STATIC_OBJECT_FIELD_SLOT];
    if (!get_fid || !get_obj) return NULL;
    void *fid = get_fid(env, cls, field_name, "Ljava/lang/String;");
    if (!fid) {
        LxJniExceptionClearFn clear_exc = (LxJniExceptionClearFn)vtable[LX_JNI_EXCEPTION_CLEAR_SLOT];
        if (clear_exc) clear_exc(env);
        return NULL;
    }
    return get_obj(env, cls, fid);
}

static void Java_com_sun_jna_Native_initIDs(void *env, void *cls) { (void)env; (void)cls; }

static void *Java_com_sun_jna_Native_getNativeVersion(void *env, void *cls) {
    // Dynamically read com.sun.jna.Native.VERSION_NATIVE so all JNA versions (5.14 / 5.17 / 5.19+) match.
    void *dyn = rp_get_static_string_field(env, cls, "VERSION_NATIVE");
    return dyn ? dyn : rp_new_string_utf(env, LX_RENDERPEARL_JNA_NATIVE_VERSION);
}

static void *Java_com_sun_jna_Native_getAPIChecksum(void *env, void *cls) {
    (void)cls;
    return rp_new_string_utf(env, LX_RENDERPEARL_JNA_API_CHECKSUM);
}

static int32_t Java_com_sun_jna_Native_sizeof(void *env, void *cls, int32_t type) {
    (void)env; (void)cls;
    // TYPE_VOIDP, TYPE_LONG, TYPE_WCHAR_T, TYPE_SIZE_T, TYPE_BOOL, TYPE_LONG_DOUBLE
    static const int32_t sizes[6] = { 8, 8, 4, 8, 1, 16 };
    return (type >= 0 && type < 6) ? sizes[type] : -1;
}

static void Java_com_sun_jna_Native_setProtected(void *env, void *cls, int32_t prot) {
    (void)env; (void)cls; (void)prot;
}

static int32_t Java_com_sun_jna_Native_isProtected(void *env, void *cls) {
    (void)env; (void)cls;
    return 0;
}

static int64_t Java_com_sun_jna_Native_open(void *env, void *cls, const char *name, int32_t flags) {
    (void)env; (void)cls; (void)name; (void)flags;
    return 0;
}

static void Java_com_sun_jna_Native_close(void *env, void *cls, int64_t handle) {
    (void)env; (void)cls; (void)handle;
}

static int64_t Java_com_sun_jna_Native_findSymbol(void *env, void *cls, int64_t handle, const char *name) {
    (void)env; (void)cls; (void)handle; (void)name;
    return 0;
}

static int32_t Java_com_sun_jna_Native_getLastError(void *env, void *cls) {
    (void)env; (void)cls;
    return 0;
}

static void Java_com_sun_jna_Native_setLastError(void *env, void *cls, int32_t err) {
    (void)env; (void)cls; (void)err;
}

static int32_t Java_org_lwjgl_system_MemoryUtil_ngetPageSize(void *env, void *cls) {
    (void)env; (void)cls;
    return 4096;
}

static int32_t Java_org_lwjgl_system_MemoryUtil_ngetCacheLineSize(void *env, void *cls) {
    (void)env; (void)cls;
    return 64;
}

static const LxRpEntry jni_compat_table[] = {
    { "Java_com_sun_jna_Native_initIDs", (LxRpFn)Java_com_sun_jna_Native_initIDs },
    { "Java_com_sun_jna_Native_getNativeVersion", (LxRpFn)Java_com_sun_jna_Native_getNativeVersion },
    { "Java_com_sun_jna_Native_getAPIChecksum", (LxRpFn)Java_com_sun_jna_Native_getAPIChecksum },
    { "Java_com_sun_jna_Native_sizeof", (LxRpFn)Java_com_sun_jna_Native_sizeof },
    { "Java_com_sun_jna_Native_setProtected", (LxRpFn)Java_com_sun_jna_Native_setProtected },
    { "Java_com_sun_jna_Native_isProtected", (LxRpFn)Java_com_sun_jna_Native_isProtected },
    { "Java_com_sun_jna_Native_open", (LxRpFn)Java_com_sun_jna_Native_open },
    { "Java_com_sun_jna_Native_close", (LxRpFn)Java_com_sun_jna_Native_close },
    { "Java_com_sun_jna_Native_findSymbol", (LxRpFn)Java_com_sun_jna_Native_findSymbol },
    { "Java_com_sun_jna_Native_getLastError", (LxRpFn)Java_com_sun_jna_Native_getLastError },
    { "Java_com_sun_jna_Native_setLastError", (LxRpFn)Java_com_sun_jna_Native_setLastError },
    { "Java_org_lwjgl_system_MemoryUtil_ngetPageSize", (LxRpFn)Java_org_lwjgl_system_MemoryUtil_ngetPageSize },
    { "Java_org_lwjgl_system_MemoryUtil_ngetCacheLineSize", (LxRpFn)Java_org_lwjgl_system_MemoryUtil_ngetCacheLineSize },
};

#ifdef LX_RENDERPEARL_HOST_TEST
#define RP(sym, fn) { sym, (LxRpFn)rp_host_mock_fn }
#else
#define RP(sym, fn) { sym, (LxRpFn)(fn) }
#endif
#define RP_STUB(sym) { sym, (LxRpFn)rp_zero_stub }

static const LxRpEntry renderpearl_table[] = {
    RP("shaderc_assemble_into_spv", rp_shaderc_assemble_into_spv),
    RP("shaderc_compile_into_preprocessed_text", rp_shaderc_compile_into_preprocessed_text),
    RP("shaderc_compile_into_spv", rp_shaderc_compile_into_spv),
    RP("shaderc_compile_into_spv_assembly", rp_shaderc_compile_into_spv_assembly),
    RP("shaderc_compile_options_add_macro_definition", shaderc_compile_options_add_macro_definition),
    RP("shaderc_compile_options_clone", shaderc_compile_options_clone),
    RP("shaderc_compile_options_initialize", shaderc_compile_options_initialize),
    RP("shaderc_compile_options_release", shaderc_compile_options_release),
    RP("shaderc_compile_options_set_auto_bind_uniforms", shaderc_compile_options_set_auto_bind_uniforms),
    RP("shaderc_compile_options_set_auto_combined_image_sampler", shaderc_compile_options_set_auto_combined_image_sampler),
    RP("shaderc_compile_options_set_auto_map_locations", shaderc_compile_options_set_auto_map_locations),
    RP("shaderc_compile_options_set_binding_base", shaderc_compile_options_set_binding_base),
    RP("shaderc_compile_options_set_binding_base_for_stage", shaderc_compile_options_set_binding_base_for_stage),
    RP("shaderc_compile_options_set_forced_version_profile", shaderc_compile_options_set_forced_version_profile),
    RP("shaderc_compile_options_set_generate_debug_info", shaderc_compile_options_set_generate_debug_info),
    RP("shaderc_compile_options_set_generate_nonsemantic_debug_info", shaderc_compile_options_set_generate_nonsemantic_debug_info),
    RP("shaderc_compile_options_set_generate_nonsemantic_debug_source", shaderc_compile_options_set_generate_nonsemantic_debug_source),
    RP("shaderc_compile_options_set_hlsl_16bit_types", shaderc_compile_options_set_hlsl_16bit_types),
    RP("shaderc_compile_options_set_hlsl_functionality1", shaderc_compile_options_set_hlsl_functionality1),
    RP("shaderc_compile_options_set_hlsl_io_mapping", shaderc_compile_options_set_hlsl_io_mapping),
    RP("shaderc_compile_options_set_hlsl_offsets", shaderc_compile_options_set_hlsl_offsets),
    RP("shaderc_compile_options_set_hlsl_register_set_and_binding", shaderc_compile_options_set_hlsl_register_set_and_binding),
    RP("shaderc_compile_options_set_hlsl_register_set_and_binding_for_stage", shaderc_compile_options_set_hlsl_register_set_and_binding_for_stage),
    RP("shaderc_compile_options_set_include_callbacks", shaderc_compile_options_set_include_callbacks),
    RP("shaderc_compile_options_set_invert_y", shaderc_compile_options_set_invert_y),
    RP("shaderc_compile_options_set_limit", shaderc_compile_options_set_limit),
    RP("shaderc_compile_options_set_max_id_bound", shaderc_compile_options_set_max_id_bound),
    RP("shaderc_compile_options_set_nan_clamp", shaderc_compile_options_set_nan_clamp),
    RP("shaderc_compile_options_set_optimization_level", shaderc_compile_options_set_optimization_level),
    RP("shaderc_compile_options_set_preserve_bindings", shaderc_compile_options_set_preserve_bindings),
    RP("shaderc_compile_options_set_source_language", shaderc_compile_options_set_source_language),
    RP("shaderc_compile_options_set_suppress_warnings", shaderc_compile_options_set_suppress_warnings),
    RP("shaderc_compile_options_set_target_env", shaderc_compile_options_set_target_env),
    RP("shaderc_compile_options_set_target_spirv", shaderc_compile_options_set_target_spirv),
    RP("shaderc_compile_options_set_vulkan_rules_relaxed", shaderc_compile_options_set_vulkan_rules_relaxed),
    RP("shaderc_compile_options_set_warnings_as_errors", shaderc_compile_options_set_warnings_as_errors),
    RP("shaderc_compiler_initialize", shaderc_compiler_initialize),
    RP("shaderc_compiler_release", shaderc_compiler_release),
    RP("shaderc_get_spv_version", shaderc_get_spv_version),
    RP("shaderc_parse_version_profile", shaderc_parse_version_profile),
    RP("shaderc_result_get_bytes", shaderc_result_get_bytes),
    RP("shaderc_result_get_compilation_status", shaderc_result_get_compilation_status),
    RP("shaderc_result_get_error_message", shaderc_result_get_error_message),
    RP("shaderc_result_get_length", shaderc_result_get_length),
    RP("shaderc_result_get_num_errors", shaderc_result_get_num_errors),
    RP("shaderc_result_get_num_warnings", shaderc_result_get_num_warnings),
    RP("shaderc_result_release", shaderc_result_release),
    RP("glslang_finalize_process", glslang_finalize_process),
    RP("glslang_get_version", glslang_get_version),
    RP("glslang_glsl_mapper_create", glslang_glsl_mapper_create),
    RP("glslang_glsl_mapper_delete", glslang_glsl_mapper_delete),
    RP("glslang_glsl_resolver_create", glslang_glsl_resolver_create),
    RP("glslang_glsl_resolver_delete", glslang_glsl_resolver_delete),
    RP("glslang_initialize_process", glslang_initialize_process),
    RP("glslang_program_SPIRV_generate", glslang_program_SPIRV_generate),
    RP("glslang_program_SPIRV_generate_with_options", glslang_program_SPIRV_generate_with_options),
    RP("glslang_program_SPIRV_get", glslang_program_SPIRV_get),
    RP("glslang_program_SPIRV_get_messages", glslang_program_SPIRV_get_messages),
    RP("glslang_program_SPIRV_get_ptr", glslang_program_SPIRV_get_ptr),
    RP("glslang_program_SPIRV_get_size", glslang_program_SPIRV_get_size),
    RP("glslang_program_add_shader", glslang_program_add_shader),
    RP("glslang_program_add_source_text", glslang_program_add_source_text),
    RP("glslang_program_create", glslang_program_create),
    RP("glslang_program_delete", glslang_program_delete),
    RP("glslang_program_get_info_debug_log", glslang_program_get_info_debug_log),
    RP("glslang_program_get_info_log", glslang_program_get_info_log),
    RP("glslang_program_link", glslang_program_link),
    RP("glslang_program_map_io", glslang_program_map_io),
    RP("glslang_program_map_io_with_resolver_and_mapper", glslang_program_map_io_with_resolver_and_mapper),
    RP("glslang_program_set_source_file", glslang_program_set_source_file),
    RP("glslang_shader_create", glslang_shader_create),
    RP("glslang_shader_delete", glslang_shader_delete),
    RP("glslang_shader_get_info_debug_log", glslang_shader_get_info_debug_log),
    RP("glslang_shader_get_info_log", glslang_shader_get_info_log),
    RP("glslang_shader_get_preprocessed_code", glslang_shader_get_preprocessed_code),
    RP("glslang_shader_parse", glslang_shader_parse),
    RP("glslang_shader_preprocess", glslang_shader_preprocess),
    RP("glslang_shader_set_default_uniform_block_name", glslang_shader_set_default_uniform_block_name),
    RP("glslang_shader_set_default_uniform_block_set_and_binding", glslang_shader_set_default_uniform_block_set_and_binding),
    RP("glslang_shader_set_entry_point", glslang_shader_set_entry_point),
    RP("glslang_shader_set_glsl_version", glslang_shader_set_glsl_version),
    RP("glslang_shader_set_invert_y", glslang_shader_set_invert_y),
    RP("glslang_shader_set_options", glslang_shader_set_options),
    RP("glslang_shader_set_preamble", glslang_shader_set_preamble),
    RP("glslang_shader_set_preprocessed_code", glslang_shader_set_preprocessed_code),
    RP("glslang_shader_set_resource_set_binding", glslang_shader_set_resource_set_binding),
    RP("glslang_shader_shift_binding", glslang_shader_shift_binding),
    RP("glslang_shader_shift_binding_for_set", glslang_shader_shift_binding_for_set),
    RP_STUB("glslang_decode_resource_limits"),
    RP_STUB("glslang_default_resource"),
    RP_STUB("glslang_default_resource_string"),
    RP_STUB("glslang_resource"),
    RP("spvc_compiler_add_header_line", spvc_compiler_add_header_line),
    RP("spvc_compiler_buffer_get_hlsl_counter_buffer", spvc_compiler_buffer_get_hlsl_counter_buffer),
    RP("spvc_compiler_buffer_is_hlsl_counter_buffer", spvc_compiler_buffer_is_hlsl_counter_buffer),
    RP("spvc_compiler_build_combined_image_samplers", spvc_compiler_build_combined_image_samplers),
    RP("spvc_compiler_build_dummy_sampler_for_combined_images", spvc_compiler_build_dummy_sampler_for_combined_images),
    RP("spvc_compiler_compile", spvc_compiler_compile),
    RP("spvc_compiler_create_compiler_options", spvc_compiler_create_compiler_options),
    RP("spvc_compiler_create_shader_resources", spvc_compiler_create_shader_resources),
    RP("spvc_compiler_create_shader_resources_for_active_variables", spvc_compiler_create_shader_resources_for_active_variables),
    RP("spvc_compiler_flatten_buffer_block", spvc_compiler_flatten_buffer_block),
    RP("spvc_compiler_get_active_buffer_ranges", spvc_compiler_get_active_buffer_ranges),
    RP("spvc_compiler_get_active_interface_variables", spvc_compiler_get_active_interface_variables),
    RP("spvc_compiler_get_binary_offset_for_decoration", spvc_compiler_get_binary_offset_for_decoration),
    RP("spvc_compiler_get_buffer_block_decorations", spvc_compiler_get_buffer_block_decorations),
    RP("spvc_compiler_get_cleansed_entry_point_name", spvc_compiler_get_cleansed_entry_point_name),
    RP("spvc_compiler_get_combined_image_samplers", spvc_compiler_get_combined_image_samplers),
    RP("spvc_compiler_get_constant_handle", spvc_compiler_get_constant_handle),
    RP("spvc_compiler_get_current_id_bound", spvc_compiler_get_current_id_bound),
    RP("spvc_compiler_get_declared_capabilities", spvc_compiler_get_declared_capabilities),
    RP("spvc_compiler_get_declared_extensions", spvc_compiler_get_declared_extensions),
    RP("spvc_compiler_get_declared_struct_member_size", spvc_compiler_get_declared_struct_member_size),
    RP("spvc_compiler_get_declared_struct_size", spvc_compiler_get_declared_struct_size),
    RP("spvc_compiler_get_declared_struct_size_runtime_array", spvc_compiler_get_declared_struct_size_runtime_array),
    RP("spvc_compiler_get_decoration", spvc_compiler_get_decoration),
    RP("spvc_compiler_get_decoration_string", spvc_compiler_get_decoration_string),
    RP("spvc_compiler_get_entry_points", spvc_compiler_get_entry_points),
    RP("spvc_compiler_get_execution_mode_argument", spvc_compiler_get_execution_mode_argument),
    RP("spvc_compiler_get_execution_mode_argument_by_index", spvc_compiler_get_execution_mode_argument_by_index),
    RP("spvc_compiler_get_execution_model", spvc_compiler_get_execution_model),
    RP("spvc_compiler_get_execution_modes", spvc_compiler_get_execution_modes),
    RP("spvc_compiler_get_member_decoration", spvc_compiler_get_member_decoration),
    RP("spvc_compiler_get_member_decoration_string", spvc_compiler_get_member_decoration_string),
    RP("spvc_compiler_get_member_name", spvc_compiler_get_member_name),
    RP("spvc_compiler_get_name", spvc_compiler_get_name),
    RP("spvc_compiler_get_num_required_extensions", spvc_compiler_get_num_required_extensions),
    RP("spvc_compiler_get_remapped_declared_block_name", spvc_compiler_get_remapped_declared_block_name),
    RP("spvc_compiler_get_required_extension", spvc_compiler_get_required_extension),
    RP("spvc_compiler_get_specialization_constants", spvc_compiler_get_specialization_constants),
    RP("spvc_compiler_get_type_handle", spvc_compiler_get_type_handle),
    RP("spvc_compiler_get_work_group_size_specialization_constants", spvc_compiler_get_work_group_size_specialization_constants),
    RP("spvc_compiler_has_active_builtin", spvc_compiler_has_active_builtin),
    RP("spvc_compiler_has_decoration", spvc_compiler_has_decoration),
    RP("spvc_compiler_has_member_decoration", spvc_compiler_has_member_decoration),
    RP("spvc_compiler_hlsl_add_resource_binding", spvc_compiler_hlsl_add_resource_binding),
    RP("spvc_compiler_hlsl_add_vertex_attribute_remap", spvc_compiler_hlsl_add_vertex_attribute_remap),
    RP("spvc_compiler_hlsl_is_resource_used", spvc_compiler_hlsl_is_resource_used),
    RP("spvc_compiler_hlsl_remap_num_workgroups_builtin", spvc_compiler_hlsl_remap_num_workgroups_builtin),
    RP("spvc_compiler_hlsl_set_resource_binding_flags", spvc_compiler_hlsl_set_resource_binding_flags),
    RP("spvc_compiler_hlsl_set_root_constants_layout", spvc_compiler_hlsl_set_root_constants_layout),
    RP("spvc_compiler_install_compiler_options", spvc_compiler_install_compiler_options),
    RP("spvc_compiler_mask_stage_output_by_builtin", spvc_compiler_mask_stage_output_by_builtin),
    RP("spvc_compiler_mask_stage_output_by_location", spvc_compiler_mask_stage_output_by_location),
    RP("spvc_compiler_msl_add_discrete_descriptor_set", spvc_compiler_msl_add_discrete_descriptor_set),
    RP("spvc_compiler_msl_add_dynamic_buffer", spvc_compiler_msl_add_dynamic_buffer),
    RP("spvc_compiler_msl_add_inline_uniform_block", spvc_compiler_msl_add_inline_uniform_block),
    RP("spvc_compiler_msl_add_resource_binding", spvc_compiler_msl_add_resource_binding),
    RP("spvc_compiler_msl_add_resource_binding_2", spvc_compiler_msl_add_resource_binding_2),
    RP("spvc_compiler_msl_add_shader_input", spvc_compiler_msl_add_shader_input),
    RP("spvc_compiler_msl_add_shader_input_2", spvc_compiler_msl_add_shader_input_2),
    RP("spvc_compiler_msl_add_shader_output", spvc_compiler_msl_add_shader_output),
    RP("spvc_compiler_msl_add_shader_output_2", spvc_compiler_msl_add_shader_output_2),
    RP("spvc_compiler_msl_add_vertex_attribute", spvc_compiler_msl_add_vertex_attribute),
    RP("spvc_compiler_msl_get_automatic_resource_binding", spvc_compiler_msl_get_automatic_resource_binding),
    RP("spvc_compiler_msl_get_automatic_resource_binding_secondary", spvc_compiler_msl_get_automatic_resource_binding_secondary),
    RP("spvc_compiler_msl_get_combined_sampler_suffix", spvc_compiler_msl_get_combined_sampler_suffix),
    RP("spvc_compiler_msl_is_rasterization_disabled", spvc_compiler_msl_is_rasterization_disabled),
    RP("spvc_compiler_msl_is_resource_used", spvc_compiler_msl_is_resource_used),
    RP("spvc_compiler_msl_is_shader_input_used", spvc_compiler_msl_is_shader_input_used),
    RP("spvc_compiler_msl_is_shader_output_used", spvc_compiler_msl_is_shader_output_used),
    RP("spvc_compiler_msl_is_vertex_attribute_used", spvc_compiler_msl_is_vertex_attribute_used),
    RP("spvc_compiler_msl_needs_aux_buffer", spvc_compiler_msl_needs_aux_buffer),
    RP("spvc_compiler_msl_needs_buffer_size_buffer", spvc_compiler_msl_needs_buffer_size_buffer),
    RP("spvc_compiler_msl_needs_input_threadgroup_mem", spvc_compiler_msl_needs_input_threadgroup_mem),
    RP("spvc_compiler_msl_needs_output_buffer", spvc_compiler_msl_needs_output_buffer),
    RP("spvc_compiler_msl_needs_patch_output_buffer", spvc_compiler_msl_needs_patch_output_buffer),
    RP("spvc_compiler_msl_needs_swizzle_buffer", spvc_compiler_msl_needs_swizzle_buffer),
    RP("spvc_compiler_msl_remap_constexpr_sampler", spvc_compiler_msl_remap_constexpr_sampler),
    RP("spvc_compiler_msl_remap_constexpr_sampler_by_binding", spvc_compiler_msl_remap_constexpr_sampler_by_binding),
    RP("spvc_compiler_msl_remap_constexpr_sampler_by_binding_ycbcr", spvc_compiler_msl_remap_constexpr_sampler_by_binding_ycbcr),
    RP("spvc_compiler_msl_remap_constexpr_sampler_ycbcr", spvc_compiler_msl_remap_constexpr_sampler_ycbcr),
    RP("spvc_compiler_msl_set_argument_buffer_device_address_space", spvc_compiler_msl_set_argument_buffer_device_address_space),
    RP("spvc_compiler_msl_set_combined_sampler_suffix", spvc_compiler_msl_set_combined_sampler_suffix),
    RP("spvc_compiler_msl_set_fragment_output_components", spvc_compiler_msl_set_fragment_output_components),
    RP("spvc_compiler_options_set_bool", spvc_compiler_options_set_bool),
    RP("spvc_compiler_options_set_uint", spvc_compiler_options_set_uint),
    RP("spvc_compiler_rename_entry_point", spvc_compiler_rename_entry_point),
    RP("spvc_compiler_require_extension", spvc_compiler_require_extension),
    RP("spvc_compiler_set_decoration", spvc_compiler_set_decoration),
    RP("spvc_compiler_set_decoration_string", spvc_compiler_set_decoration_string),
    RP("spvc_compiler_set_enabled_interface_variables", spvc_compiler_set_enabled_interface_variables),
    RP("spvc_compiler_set_entry_point", spvc_compiler_set_entry_point),
    RP("spvc_compiler_set_execution_mode", spvc_compiler_set_execution_mode),
    RP("spvc_compiler_set_execution_mode_with_arguments", spvc_compiler_set_execution_mode_with_arguments),
    RP("spvc_compiler_set_member_decoration", spvc_compiler_set_member_decoration),
    RP("spvc_compiler_set_member_decoration_string", spvc_compiler_set_member_decoration_string),
    RP("spvc_compiler_set_member_name", spvc_compiler_set_member_name),
    RP("spvc_compiler_set_name", spvc_compiler_set_name),
    RP("spvc_compiler_type_struct_member_array_stride", spvc_compiler_type_struct_member_array_stride),
    RP("spvc_compiler_type_struct_member_matrix_stride", spvc_compiler_type_struct_member_matrix_stride),
    RP("spvc_compiler_type_struct_member_offset", spvc_compiler_type_struct_member_offset),
    RP("spvc_compiler_unset_decoration", spvc_compiler_unset_decoration),
    RP("spvc_compiler_unset_execution_mode", spvc_compiler_unset_execution_mode),
    RP("spvc_compiler_unset_member_decoration", spvc_compiler_unset_member_decoration),
    RP("spvc_compiler_update_active_builtins", spvc_compiler_update_active_builtins),
    RP("spvc_compiler_variable_is_depth_or_compare", spvc_compiler_variable_is_depth_or_compare),
    RP("spvc_constant_get_scalar_fp16", spvc_constant_get_scalar_fp16),
    RP("spvc_constant_get_scalar_fp32", spvc_constant_get_scalar_fp32),
    RP("spvc_constant_get_scalar_fp64", spvc_constant_get_scalar_fp64),
    RP("spvc_constant_get_scalar_i16", spvc_constant_get_scalar_i16),
    RP("spvc_constant_get_scalar_i32", spvc_constant_get_scalar_i32),
    RP("spvc_constant_get_scalar_i64", spvc_constant_get_scalar_i64),
    RP("spvc_constant_get_scalar_i8", spvc_constant_get_scalar_i8),
    RP("spvc_constant_get_scalar_u16", spvc_constant_get_scalar_u16),
    RP("spvc_constant_get_scalar_u32", spvc_constant_get_scalar_u32),
    RP("spvc_constant_get_scalar_u64", spvc_constant_get_scalar_u64),
    RP("spvc_constant_get_scalar_u8", spvc_constant_get_scalar_u8),
    RP("spvc_constant_get_subconstants", spvc_constant_get_subconstants),
    RP("spvc_constant_get_type", spvc_constant_get_type),
    RP("spvc_constant_set_scalar_fp16", spvc_constant_set_scalar_fp16),
    RP("spvc_constant_set_scalar_fp32", spvc_constant_set_scalar_fp32),
    RP("spvc_constant_set_scalar_fp64", spvc_constant_set_scalar_fp64),
    RP("spvc_constant_set_scalar_i16", spvc_constant_set_scalar_i16),
    RP("spvc_constant_set_scalar_i32", spvc_constant_set_scalar_i32),
    RP("spvc_constant_set_scalar_i64", spvc_constant_set_scalar_i64),
    RP("spvc_constant_set_scalar_i8", spvc_constant_set_scalar_i8),
    RP("spvc_constant_set_scalar_u16", spvc_constant_set_scalar_u16),
    RP("spvc_constant_set_scalar_u32", spvc_constant_set_scalar_u32),
    RP("spvc_constant_set_scalar_u64", spvc_constant_set_scalar_u64),
    RP("spvc_constant_set_scalar_u8", spvc_constant_set_scalar_u8),
    RP("spvc_context_create", spvc_context_create),
    RP("spvc_context_create_compiler", spvc_context_create_compiler),
    RP("spvc_context_destroy", spvc_context_destroy),
    RP("spvc_context_get_last_error_string", spvc_context_get_last_error_string),
    RP("spvc_context_parse_spirv", spvc_context_parse_spirv),
    RP("spvc_context_release_allocations", spvc_context_release_allocations),
    RP("spvc_context_set_error_callback", spvc_context_set_error_callback),
    RP("spvc_get_commit_revision_and_timestamp", spvc_get_commit_revision_and_timestamp),
    RP("spvc_get_version", spvc_get_version),
    RP("spvc_hlsl_resource_binding_init", spvc_hlsl_resource_binding_init),
    RP("spvc_msl_constexpr_sampler_init", spvc_msl_constexpr_sampler_init),
    RP("spvc_msl_get_aux_buffer_struct_version", spvc_msl_get_aux_buffer_struct_version),
    RP("spvc_msl_resource_binding_init", spvc_msl_resource_binding_init),
    RP("spvc_msl_resource_binding_init_2", spvc_msl_resource_binding_init_2),
    RP("spvc_msl_sampler_ycbcr_conversion_init", spvc_msl_sampler_ycbcr_conversion_init),
    RP("spvc_msl_shader_input_init", spvc_msl_shader_input_init),
    RP("spvc_msl_shader_interface_var_init", spvc_msl_shader_interface_var_init),
    RP("spvc_msl_shader_interface_var_init_2", spvc_msl_shader_interface_var_init_2),
    RP("spvc_msl_vertex_attribute_init", spvc_msl_vertex_attribute_init),
    RP("spvc_resources_get_builtin_resource_list_for_type", spvc_resources_get_builtin_resource_list_for_type),
    RP("spvc_resources_get_resource_list_for_type", spvc_resources_get_resource_list_for_type),
    RP("spvc_type_array_dimension_is_literal", spvc_type_array_dimension_is_literal),
    RP("spvc_type_get_array_dimension", spvc_type_get_array_dimension),
    RP("spvc_type_get_base_type_id", spvc_type_get_base_type_id),
    RP("spvc_type_get_basetype", spvc_type_get_basetype),
    RP("spvc_type_get_bit_width", spvc_type_get_bit_width),
    RP("spvc_type_get_columns", spvc_type_get_columns),
    RP("spvc_type_get_image_access_qualifier", spvc_type_get_image_access_qualifier),
    RP("spvc_type_get_image_arrayed", spvc_type_get_image_arrayed),
    RP("spvc_type_get_image_dimension", spvc_type_get_image_dimension),
    RP("spvc_type_get_image_is_depth", spvc_type_get_image_is_depth),
    RP("spvc_type_get_image_is_storage", spvc_type_get_image_is_storage),
    RP("spvc_type_get_image_multisampled", spvc_type_get_image_multisampled),
    RP("spvc_type_get_image_sampled_type", spvc_type_get_image_sampled_type),
    RP("spvc_type_get_image_storage_format", spvc_type_get_image_storage_format),
    RP("spvc_type_get_member_type", spvc_type_get_member_type),
    RP("spvc_type_get_num_array_dimensions", spvc_type_get_num_array_dimensions),
    RP("spvc_type_get_num_member_types", spvc_type_get_num_member_types),
    RP("spvc_type_get_storage_class", spvc_type_get_storage_class),
    RP("spvc_type_get_vector_size", spvc_type_get_vector_size),
    RP("spvBinaryDestroy", spvBinaryDestroy),
    RP("spvBinaryParse", spvBinaryParse),
    RP("spvBinaryToText", spvBinaryToText),
    RP("spvContextCreate", spvContextCreate),
    RP("spvContextDestroy", spvContextDestroy),
    RP("spvDiagnosticCreate", spvDiagnosticCreate),
    RP("spvDiagnosticDestroy", spvDiagnosticDestroy),
    RP("spvDiagnosticPrint", spvDiagnosticPrint),
    RP("spvFuzzerOptionsCreate", spvFuzzerOptionsCreate),
    RP("spvFuzzerOptionsDestroy", spvFuzzerOptionsDestroy),
    RP("spvFuzzerOptionsEnableAllPasses", spvFuzzerOptionsEnableAllPasses),
    RP("spvFuzzerOptionsEnableFuzzerPassValidation", spvFuzzerOptionsEnableFuzzerPassValidation),
    RP("spvFuzzerOptionsEnableReplayValidation", spvFuzzerOptionsEnableReplayValidation),
    RP("spvFuzzerOptionsSetRandomSeed", spvFuzzerOptionsSetRandomSeed),
    RP("spvFuzzerOptionsSetReplayRange", spvFuzzerOptionsSetReplayRange),
    RP("spvFuzzerOptionsSetShrinkerStepLimit", spvFuzzerOptionsSetShrinkerStepLimit),
    RP("spvOpcodeString", spvOpcodeString),
    RP("spvOptimizerCreate", spvOptimizerCreate),
    RP("spvOptimizerDestroy", spvOptimizerDestroy),
    RP("spvOptimizerOptionsCreate", spvOptimizerOptionsCreate),
    RP("spvOptimizerOptionsDestroy", spvOptimizerOptionsDestroy),
    RP("spvOptimizerOptionsSetMaxIdBound", spvOptimizerOptionsSetMaxIdBound),
    RP("spvOptimizerOptionsSetPreserveBindings", spvOptimizerOptionsSetPreserveBindings),
    RP("spvOptimizerOptionsSetPreserveSpecConstants", spvOptimizerOptionsSetPreserveSpecConstants),
    RP("spvOptimizerOptionsSetRunValidator", spvOptimizerOptionsSetRunValidator),
    RP("spvOptimizerOptionsSetValidatorOptions", spvOptimizerOptionsSetValidatorOptions),
    RP("spvOptimizerRegisterLegalizationPasses", spvOptimizerRegisterLegalizationPasses),
    RP("spvOptimizerRegisterPassFromFlag", spvOptimizerRegisterPassFromFlag),
    RP("spvOptimizerRegisterPassesFromFlags", spvOptimizerRegisterPassesFromFlags),
    RP("spvOptimizerRegisterPassesFromFlagsWhilePreservingTheInterface", spvOptimizerRegisterPassesFromFlagsWhilePreservingTheInterface),
    RP("spvOptimizerRegisterPerformancePasses", spvOptimizerRegisterPerformancePasses),
    RP("spvOptimizerRegisterSizePasses", spvOptimizerRegisterSizePasses),
    RP("spvOptimizerRun", spvOptimizerRun),
    RP("spvOptimizerSetMessageConsumer", spvOptimizerSetMessageConsumer),
    RP("spvParseTargetEnv", spvParseTargetEnv),
    RP("spvParseVulkanEnv", spvParseVulkanEnv),
    RP("spvReducerOptionsCreate", spvReducerOptionsCreate),
    RP("spvReducerOptionsDestroy", spvReducerOptionsDestroy),
    RP("spvReducerOptionsSetFailOnValidationError", spvReducerOptionsSetFailOnValidationError),
    RP("spvReducerOptionsSetStepLimit", spvReducerOptionsSetStepLimit),
    RP("spvReducerOptionsSetTargetFunction", spvReducerOptionsSetTargetFunction),
    RP("spvSoftwareVersionDetailsString", spvSoftwareVersionDetailsString),
    RP("spvSoftwareVersionString", spvSoftwareVersionString),
    RP("spvTargetEnvDescription", spvTargetEnvDescription),
    RP("spvTextDestroy", spvTextDestroy),
    RP("spvTextToBinary", spvTextToBinary),
    RP("spvTextToBinaryWithOptions", spvTextToBinaryWithOptions),
    RP("spvValidate", spvValidate),
    RP("spvValidateBinary", spvValidateBinary),
    RP("spvValidateWithOptions", spvValidateWithOptions),
    RP("spvValidatorOptionsCreate", spvValidatorOptionsCreate),
    RP("spvValidatorOptionsDestroy", spvValidatorOptionsDestroy),
    RP("spvValidatorOptionsSetAllowLocalSizeId", spvValidatorOptionsSetAllowLocalSizeId),
    RP("spvValidatorOptionsSetAllowOffsetTextureOperand", spvValidatorOptionsSetAllowOffsetTextureOperand),
    RP("spvValidatorOptionsSetAllowVulkan32BitBitwise", spvValidatorOptionsSetAllowVulkan32BitBitwise),
    RP("spvValidatorOptionsSetBeforeHlslLegalization", spvValidatorOptionsSetBeforeHlslLegalization),
    RP("spvValidatorOptionsSetFriendlyNames", spvValidatorOptionsSetFriendlyNames),
    RP("spvValidatorOptionsSetRelaxBlockLayout", spvValidatorOptionsSetRelaxBlockLayout),
    RP("spvValidatorOptionsSetRelaxLogicalPointer", spvValidatorOptionsSetRelaxLogicalPointer),
    RP("spvValidatorOptionsSetRelaxStoreStruct", spvValidatorOptionsSetRelaxStoreStruct),
    RP("spvValidatorOptionsSetScalarBlockLayout", spvValidatorOptionsSetScalarBlockLayout),
    RP("spvValidatorOptionsSetSkipBlockLayout", spvValidatorOptionsSetSkipBlockLayout),
    RP("spvValidatorOptionsSetUniformBufferStandardLayout", spvValidatorOptionsSetUniformBufferStandardLayout),
    RP("spvValidatorOptionsSetUniversalLimit", spvValidatorOptionsSetUniversalLimit),
    RP("spvValidatorOptionsSetWorkgroupScalarBlockLayout", spvValidatorOptionsSetWorkgroupScalarBlockLayout),
};

#undef RP
#undef RP_STUB

void *lx_renderpearl_sym(const char *name) {
    if (!name) return NULL;
    for (size_t i = 0; i < sizeof renderpearl_table / sizeof *renderpearl_table; i++) {
        if (!strcmp(renderpearl_table[i].name, name))
            return (void *)renderpearl_table[i].fn;
    }
#ifndef LX_RENDERPEARL_HOST_TEST
    static int missing_logged;
    if (!missing_logged) {
        missing_logged = 1;
        lx_logf("renderpearl: missing %s\n", name);
    }
#endif
    return NULL;
}

void *lx_jni_compat_sym(const char *name) {
    if (!name) return NULL;
    for (size_t i = 0; i < sizeof jni_compat_table / sizeof *jni_compat_table; i++) {
        if (!strcmp(jni_compat_table[i].name, name))
            return (void *)jni_compat_table[i].fn;
    }
    return NULL;
}
