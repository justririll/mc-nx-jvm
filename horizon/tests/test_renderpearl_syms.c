// Host regression test for the RenderPearl native bridge (Wave 12).
// Verifies every shaderc/SPIRV-Cross/SPIRV-Tools/glslang symbol and the JNA/LWJGL JNI compatibility entry points.
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "../lxnx/lx_renderpearl.h"

static int failures;

#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s (line %d)\n", msg, __LINE__); failures++; } } while (0)
#define CHECK_EQ(a, b, msg) do { long long _a = (long long)(a), _b = (long long)(b); \
    if (_a != _b) { printf("FAIL: %s: got %lld expected %lld (line %d)\n", msg, _a, _b, __LINE__); failures++; } } while (0)

static const char *const expected_symbols[] = {
    "glslang_decode_resource_limits", "glslang_default_resource", "glslang_default_resource_string",
    "glslang_finalize_process", "glslang_get_version", "glslang_glsl_mapper_create",
    "glslang_glsl_mapper_delete", "glslang_glsl_resolver_create", "glslang_glsl_resolver_delete",
    "glslang_initialize_process", "glslang_program_SPIRV_generate", "glslang_program_SPIRV_generate_with_options",
    "glslang_program_SPIRV_get", "glslang_program_SPIRV_get_messages", "glslang_program_SPIRV_get_ptr",
    "glslang_program_SPIRV_get_size", "glslang_program_add_shader", "glslang_program_add_source_text",
    "glslang_program_create", "glslang_program_delete", "glslang_program_get_info_debug_log",
    "glslang_program_get_info_log", "glslang_program_link", "glslang_program_map_io",
    "glslang_program_map_io_with_resolver_and_mapper", "glslang_program_set_source_file", "glslang_resource",
    "glslang_shader_create", "glslang_shader_delete", "glslang_shader_get_info_debug_log",
    "glslang_shader_get_info_log", "glslang_shader_get_preprocessed_code", "glslang_shader_parse",
    "glslang_shader_preprocess", "glslang_shader_set_default_uniform_block_name", "glslang_shader_set_default_uniform_block_set_and_binding",
    "glslang_shader_set_entry_point", "glslang_shader_set_glsl_version", "glslang_shader_set_invert_y",
    "glslang_shader_set_options", "glslang_shader_set_preamble", "glslang_shader_set_preprocessed_code",
    "glslang_shader_set_resource_set_binding", "glslang_shader_shift_binding", "glslang_shader_shift_binding_for_set",
    "shaderc_assemble_into_spv", "shaderc_compile_into_preprocessed_text", "shaderc_compile_into_spv",
    "shaderc_compile_into_spv_assembly", "shaderc_compile_options_add_macro_definition", "shaderc_compile_options_clone",
    "shaderc_compile_options_initialize", "shaderc_compile_options_release", "shaderc_compile_options_set_auto_bind_uniforms",
    "shaderc_compile_options_set_auto_combined_image_sampler", "shaderc_compile_options_set_auto_map_locations", "shaderc_compile_options_set_binding_base",
    "shaderc_compile_options_set_binding_base_for_stage", "shaderc_compile_options_set_forced_version_profile", "shaderc_compile_options_set_generate_debug_info",
    "shaderc_compile_options_set_generate_nonsemantic_debug_info", "shaderc_compile_options_set_generate_nonsemantic_debug_source", "shaderc_compile_options_set_hlsl_16bit_types",
    "shaderc_compile_options_set_hlsl_functionality1", "shaderc_compile_options_set_hlsl_io_mapping", "shaderc_compile_options_set_hlsl_offsets",
    "shaderc_compile_options_set_hlsl_register_set_and_binding", "shaderc_compile_options_set_hlsl_register_set_and_binding_for_stage", "shaderc_compile_options_set_include_callbacks",
    "shaderc_compile_options_set_invert_y", "shaderc_compile_options_set_limit", "shaderc_compile_options_set_max_id_bound",
    "shaderc_compile_options_set_nan_clamp", "shaderc_compile_options_set_optimization_level", "shaderc_compile_options_set_preserve_bindings",
    "shaderc_compile_options_set_source_language", "shaderc_compile_options_set_suppress_warnings", "shaderc_compile_options_set_target_env",
    "shaderc_compile_options_set_target_spirv", "shaderc_compile_options_set_vulkan_rules_relaxed", "shaderc_compile_options_set_warnings_as_errors",
    "shaderc_compiler_initialize", "shaderc_compiler_release", "shaderc_get_spv_version",
    "shaderc_parse_version_profile", "shaderc_result_get_bytes", "shaderc_result_get_compilation_status",
    "shaderc_result_get_error_message", "shaderc_result_get_length", "shaderc_result_get_num_errors",
    "shaderc_result_get_num_warnings", "shaderc_result_release", "spvBinaryDestroy",
    "spvBinaryParse", "spvBinaryToText", "spvContextCreate",
    "spvContextDestroy", "spvDiagnosticCreate", "spvDiagnosticDestroy",
    "spvDiagnosticPrint", "spvFuzzerOptionsCreate", "spvFuzzerOptionsDestroy",
    "spvFuzzerOptionsEnableAllPasses", "spvFuzzerOptionsEnableFuzzerPassValidation", "spvFuzzerOptionsEnableReplayValidation",
    "spvFuzzerOptionsSetRandomSeed", "spvFuzzerOptionsSetReplayRange", "spvFuzzerOptionsSetShrinkerStepLimit",
    "spvOpcodeString", "spvOptimizerCreate", "spvOptimizerDestroy",
    "spvOptimizerOptionsCreate", "spvOptimizerOptionsDestroy", "spvOptimizerOptionsSetMaxIdBound",
    "spvOptimizerOptionsSetPreserveBindings", "spvOptimizerOptionsSetPreserveSpecConstants", "spvOptimizerOptionsSetRunValidator",
    "spvOptimizerOptionsSetValidatorOptions", "spvOptimizerRegisterLegalizationPasses", "spvOptimizerRegisterPassFromFlag",
    "spvOptimizerRegisterPassesFromFlags", "spvOptimizerRegisterPassesFromFlagsWhilePreservingTheInterface", "spvOptimizerRegisterPerformancePasses",
    "spvOptimizerRegisterSizePasses", "spvOptimizerRun", "spvOptimizerSetMessageConsumer",
    "spvParseTargetEnv", "spvParseVulkanEnv", "spvReducerOptionsCreate",
    "spvReducerOptionsDestroy", "spvReducerOptionsSetFailOnValidationError", "spvReducerOptionsSetStepLimit",
    "spvReducerOptionsSetTargetFunction", "spvSoftwareVersionDetailsString", "spvSoftwareVersionString",
    "spvTargetEnvDescription", "spvTextDestroy", "spvTextToBinary",
    "spvTextToBinaryWithOptions", "spvValidate", "spvValidateBinary",
    "spvValidateWithOptions", "spvValidatorOptionsCreate", "spvValidatorOptionsDestroy",
    "spvValidatorOptionsSetAllowLocalSizeId", "spvValidatorOptionsSetAllowOffsetTextureOperand", "spvValidatorOptionsSetAllowVulkan32BitBitwise",
    "spvValidatorOptionsSetBeforeHlslLegalization", "spvValidatorOptionsSetFriendlyNames", "spvValidatorOptionsSetRelaxBlockLayout",
    "spvValidatorOptionsSetRelaxLogicalPointer", "spvValidatorOptionsSetRelaxStoreStruct", "spvValidatorOptionsSetScalarBlockLayout",
    "spvValidatorOptionsSetSkipBlockLayout", "spvValidatorOptionsSetUniformBufferStandardLayout", "spvValidatorOptionsSetUniversalLimit",
    "spvValidatorOptionsSetWorkgroupScalarBlockLayout", "spvc_compiler_add_header_line", "spvc_compiler_buffer_get_hlsl_counter_buffer",
    "spvc_compiler_buffer_is_hlsl_counter_buffer", "spvc_compiler_build_combined_image_samplers", "spvc_compiler_build_dummy_sampler_for_combined_images",
    "spvc_compiler_compile", "spvc_compiler_create_compiler_options", "spvc_compiler_create_shader_resources",
    "spvc_compiler_create_shader_resources_for_active_variables", "spvc_compiler_flatten_buffer_block", "spvc_compiler_get_active_buffer_ranges",
    "spvc_compiler_get_active_interface_variables", "spvc_compiler_get_binary_offset_for_decoration", "spvc_compiler_get_buffer_block_decorations",
    "spvc_compiler_get_cleansed_entry_point_name", "spvc_compiler_get_combined_image_samplers", "spvc_compiler_get_constant_handle",
    "spvc_compiler_get_current_id_bound", "spvc_compiler_get_declared_capabilities", "spvc_compiler_get_declared_extensions",
    "spvc_compiler_get_declared_struct_member_size", "spvc_compiler_get_declared_struct_size", "spvc_compiler_get_declared_struct_size_runtime_array",
    "spvc_compiler_get_decoration", "spvc_compiler_get_decoration_string", "spvc_compiler_get_entry_points",
    "spvc_compiler_get_execution_mode_argument", "spvc_compiler_get_execution_mode_argument_by_index", "spvc_compiler_get_execution_model",
    "spvc_compiler_get_execution_modes", "spvc_compiler_get_member_decoration", "spvc_compiler_get_member_decoration_string",
    "spvc_compiler_get_member_name", "spvc_compiler_get_name", "spvc_compiler_get_num_required_extensions",
    "spvc_compiler_get_remapped_declared_block_name", "spvc_compiler_get_required_extension", "spvc_compiler_get_specialization_constants",
    "spvc_compiler_get_type_handle", "spvc_compiler_get_work_group_size_specialization_constants", "spvc_compiler_has_active_builtin",
    "spvc_compiler_has_decoration", "spvc_compiler_has_member_decoration", "spvc_compiler_hlsl_add_resource_binding",
    "spvc_compiler_hlsl_add_vertex_attribute_remap", "spvc_compiler_hlsl_is_resource_used", "spvc_compiler_hlsl_remap_num_workgroups_builtin",
    "spvc_compiler_hlsl_set_resource_binding_flags", "spvc_compiler_hlsl_set_root_constants_layout", "spvc_compiler_install_compiler_options",
    "spvc_compiler_mask_stage_output_by_builtin", "spvc_compiler_mask_stage_output_by_location", "spvc_compiler_msl_add_discrete_descriptor_set",
    "spvc_compiler_msl_add_dynamic_buffer", "spvc_compiler_msl_add_inline_uniform_block", "spvc_compiler_msl_add_resource_binding",
    "spvc_compiler_msl_add_resource_binding_2", "spvc_compiler_msl_add_shader_input", "spvc_compiler_msl_add_shader_input_2",
    "spvc_compiler_msl_add_shader_output", "spvc_compiler_msl_add_shader_output_2", "spvc_compiler_msl_add_vertex_attribute",
    "spvc_compiler_msl_get_automatic_resource_binding", "spvc_compiler_msl_get_automatic_resource_binding_secondary", "spvc_compiler_msl_get_combined_sampler_suffix",
    "spvc_compiler_msl_is_rasterization_disabled", "spvc_compiler_msl_is_resource_used", "spvc_compiler_msl_is_shader_input_used",
    "spvc_compiler_msl_is_shader_output_used", "spvc_compiler_msl_is_vertex_attribute_used", "spvc_compiler_msl_needs_aux_buffer",
    "spvc_compiler_msl_needs_buffer_size_buffer", "spvc_compiler_msl_needs_input_threadgroup_mem", "spvc_compiler_msl_needs_output_buffer",
    "spvc_compiler_msl_needs_patch_output_buffer", "spvc_compiler_msl_needs_swizzle_buffer", "spvc_compiler_msl_remap_constexpr_sampler",
    "spvc_compiler_msl_remap_constexpr_sampler_by_binding", "spvc_compiler_msl_remap_constexpr_sampler_by_binding_ycbcr", "spvc_compiler_msl_remap_constexpr_sampler_ycbcr",
    "spvc_compiler_msl_set_argument_buffer_device_address_space", "spvc_compiler_msl_set_combined_sampler_suffix", "spvc_compiler_msl_set_fragment_output_components",
    "spvc_compiler_options_set_bool", "spvc_compiler_options_set_uint", "spvc_compiler_rename_entry_point",
    "spvc_compiler_require_extension", "spvc_compiler_set_decoration", "spvc_compiler_set_decoration_string",
    "spvc_compiler_set_enabled_interface_variables", "spvc_compiler_set_entry_point", "spvc_compiler_set_execution_mode",
    "spvc_compiler_set_execution_mode_with_arguments", "spvc_compiler_set_member_decoration", "spvc_compiler_set_member_decoration_string",
    "spvc_compiler_set_member_name", "spvc_compiler_set_name", "spvc_compiler_type_struct_member_array_stride",
    "spvc_compiler_type_struct_member_matrix_stride", "spvc_compiler_type_struct_member_offset", "spvc_compiler_unset_decoration",
    "spvc_compiler_unset_execution_mode", "spvc_compiler_unset_member_decoration", "spvc_compiler_update_active_builtins",
    "spvc_compiler_variable_is_depth_or_compare", "spvc_constant_get_scalar_fp16", "spvc_constant_get_scalar_fp32",
    "spvc_constant_get_scalar_fp64", "spvc_constant_get_scalar_i16", "spvc_constant_get_scalar_i32",
    "spvc_constant_get_scalar_i64", "spvc_constant_get_scalar_i8", "spvc_constant_get_scalar_u16",
    "spvc_constant_get_scalar_u32", "spvc_constant_get_scalar_u64", "spvc_constant_get_scalar_u8",
    "spvc_constant_get_subconstants", "spvc_constant_get_type", "spvc_constant_set_scalar_fp16",
    "spvc_constant_set_scalar_fp32", "spvc_constant_set_scalar_fp64", "spvc_constant_set_scalar_i16",
    "spvc_constant_set_scalar_i32", "spvc_constant_set_scalar_i64", "spvc_constant_set_scalar_i8",
    "spvc_constant_set_scalar_u16", "spvc_constant_set_scalar_u32", "spvc_constant_set_scalar_u64",
    "spvc_constant_set_scalar_u8", "spvc_context_create", "spvc_context_create_compiler",
    "spvc_context_destroy", "spvc_context_get_last_error_string", "spvc_context_parse_spirv",
    "spvc_context_release_allocations", "spvc_context_set_error_callback", "spvc_get_commit_revision_and_timestamp",
    "spvc_get_version", "spvc_hlsl_resource_binding_init", "spvc_msl_constexpr_sampler_init",
    "spvc_msl_get_aux_buffer_struct_version", "spvc_msl_resource_binding_init", "spvc_msl_resource_binding_init_2",
    "spvc_msl_sampler_ycbcr_conversion_init", "spvc_msl_shader_input_init", "spvc_msl_shader_interface_var_init",
    "spvc_msl_shader_interface_var_init_2", "spvc_msl_vertex_attribute_init", "spvc_resources_get_builtin_resource_list_for_type",
    "spvc_resources_get_resource_list_for_type", "spvc_type_array_dimension_is_literal", "spvc_type_get_array_dimension",
    "spvc_type_get_base_type_id", "spvc_type_get_basetype", "spvc_type_get_bit_width",
    "spvc_type_get_columns", "spvc_type_get_image_access_qualifier", "spvc_type_get_image_arrayed",
    "spvc_type_get_image_dimension", "spvc_type_get_image_is_depth", "spvc_type_get_image_is_storage",
    "spvc_type_get_image_multisampled", "spvc_type_get_image_sampled_type", "spvc_type_get_image_storage_format",
    "spvc_type_get_member_type", "spvc_type_get_num_array_dimensions", "spvc_type_get_num_member_types",
    "spvc_type_get_storage_class", "spvc_type_get_vector_size",
};

#define VTABLE_SIZE 256
static void *mock_vtable[VTABLE_SIZE];
static const char *captured_utf;
static void *mock_new_string_utf(void *env, const char *utf) {
    (void)env;
    captured_utf = utf;
    return (void *)(uintptr_t)0x12345678u;
}
static const char *captured_field;
static void *mock_get_static_field_id(void *env, void *cls, const char *name, const char *sig) {
    (void)env; (void)cls; (void)sig;
    captured_field = name;
    return (void *)(uintptr_t)0xfeedbeefu;
}
static void *mock_get_static_object_field(void *env, void *cls, void *fid) {
    (void)env; (void)cls;
    return fid == (void *)(uintptr_t)0xfeedbeefu ? (void *)(uintptr_t)0x87654321u : NULL;
}

static void test_renderpearl_symbols(void) {
    CHECK(lx_renderpearl_sym(NULL) == NULL, "NULL renderpearl symbol returns NULL");
    CHECK(lx_renderpearl_sym("shaderc_definitely_missing") == NULL, "unknown shaderc symbol returns NULL");
    CHECK(lx_renderpearl_sym("spvc_definitely_missing") == NULL, "unknown spvc symbol returns NULL");
    int missing = 0;
    for (size_t i = 0; i < sizeof expected_symbols / sizeof *expected_symbols; i++) {
        if (!lx_renderpearl_sym(expected_symbols[i])) {
            printf("FAIL: missing RenderPearl symbol %s\n", expected_symbols[i]);
            missing++;
        }
    }
    CHECK_EQ(missing, 0, "all RenderPearl symbols resolve");
    // Spot-check the functions Minecraft/RenderPearl call every launch.
    CHECK(lx_renderpearl_sym("shaderc_compile_into_spv") != NULL, "shaderc_compile_into_spv");
    CHECK(lx_renderpearl_sym("shaderc_compiler_initialize") != NULL, "shaderc_compiler_initialize");
    CHECK(lx_renderpearl_sym("spvc_context_create") != NULL, "spvc_context_create");
    CHECK(lx_renderpearl_sym("spvc_compiler_compile") != NULL, "spvc_compiler_compile");
    CHECK(lx_renderpearl_sym("spvValidateBinary") != NULL, "spvValidateBinary");
}

static void test_jni_compat(void) {
    CHECK(lx_jni_compat_sym(NULL) == NULL, "NULL JNI symbol returns NULL");
    CHECK(lx_jni_compat_sym("Java_unknown_Method") == NULL, "unknown Java_ symbol returns NULL");

    const char *const names[] = {
        "Java_com_sun_jna_Native_initIDs",
        "Java_com_sun_jna_Native_getNativeVersion",
        "Java_com_sun_jna_Native_getAPIChecksum",
        "Java_com_sun_jna_Native_sizeof",
        "Java_com_sun_jna_Native_setProtected",
        "Java_com_sun_jna_Native_isProtected",
        "Java_com_sun_jna_Native_open",
        "Java_com_sun_jna_Native_close",
        "Java_com_sun_jna_Native_findSymbol",
        "Java_com_sun_jna_Native_getLastError",
        "Java_com_sun_jna_Native_setLastError",
        "Java_org_lwjgl_system_MemoryUtil_ngetPageSize",
        "Java_org_lwjgl_system_MemoryUtil_ngetCacheLineSize",
    };
    int missing = 0;
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
        if (!lx_jni_compat_sym(names[i])) {
            printf("FAIL: missing JNI compat symbol %s\n", names[i]);
            missing++;
        }
    }
    CHECK_EQ(missing, 0, "all JNI compat symbols resolve");

    int (*get_page_size)(void *, void *) = lx_jni_compat_sym("Java_org_lwjgl_system_MemoryUtil_ngetPageSize");
    int (*get_cache_line)(void *, void *) = lx_jni_compat_sym("Java_org_lwjgl_system_MemoryUtil_ngetCacheLineSize");
    int32_t (*sizeof_fn)(void *, void *, int32_t) = lx_jni_compat_sym("Java_com_sun_jna_Native_sizeof");
    int32_t (*is_protected)(void *, void *) = lx_jni_compat_sym("Java_com_sun_jna_Native_isProtected");
    int32_t (*get_last_error)(void *, void *) = lx_jni_compat_sym("Java_com_sun_jna_Native_getLastError");
    int64_t (*open_fn)(void *, void *, const char *, int32_t) = lx_jni_compat_sym("Java_com_sun_jna_Native_open");
    int64_t (*find_symbol)(void *, void *, int64_t, const char *) = lx_jni_compat_sym("Java_com_sun_jna_Native_findSymbol");
    void (*close_fn)(void *, void *, int64_t) = lx_jni_compat_sym("Java_com_sun_jna_Native_close");
    void (*set_protected)(void *, void *, int32_t) = lx_jni_compat_sym("Java_com_sun_jna_Native_setProtected");
    void (*set_last_error)(void *, void *, int32_t) = lx_jni_compat_sym("Java_com_sun_jna_Native_setLastError");
    void (*init_ids)(void *, void *) = lx_jni_compat_sym("Java_com_sun_jna_Native_initIDs");
    CHECK(get_page_size && get_cache_line && sizeof_fn && is_protected && get_last_error && open_fn && find_symbol &&
          close_fn && set_protected && set_last_error && init_ids, "JNI compat pointers non-NULL");
    CHECK_EQ(get_page_size(NULL, NULL), 4096, "LWJGL ngetPageSize");
    CHECK_EQ(get_cache_line(NULL, NULL), 64, "LWJGL ngetCacheLineSize");
    CHECK_EQ(is_protected(NULL, NULL), 0, "JNA isProtected");
    CHECK_EQ(get_last_error(NULL, NULL), 0, "JNA getLastError");
    CHECK_EQ(open_fn(NULL, NULL, "libc.so.6", 0), 0, "JNA open fails cleanly");
    CHECK_EQ(find_symbol(NULL, NULL, 0, "malloc"), 0, "JNA findSymbol fails cleanly");
    CHECK_EQ(sizeof_fn(NULL, NULL, 0), 8, "JNA sizeof(TYPE_VOIDP)");
    CHECK_EQ(sizeof_fn(NULL, NULL, 1), 8, "JNA sizeof(TYPE_LONG)");
    CHECK_EQ(sizeof_fn(NULL, NULL, 2), 4, "JNA sizeof(TYPE_WCHAR_T)");
    CHECK_EQ(sizeof_fn(NULL, NULL, 3), 8, "JNA sizeof(TYPE_SIZE_T)");
    CHECK_EQ(sizeof_fn(NULL, NULL, 4), 1, "JNA sizeof(TYPE_BOOL)");
    CHECK_EQ(sizeof_fn(NULL, NULL, 5), 16, "JNA sizeof(TYPE_LONG_DOUBLE)");
    CHECK_EQ(sizeof_fn(NULL, NULL, -1), -1, "JNA sizeof invalid negative");
    CHECK_EQ(sizeof_fn(NULL, NULL, 6), -1, "JNA sizeof invalid high");
    init_ids(NULL, NULL);
    set_protected(NULL, NULL, 1);
    close_fn(NULL, NULL, 0);
    set_last_error(NULL, NULL, 0);

    // Verify NewStringUTF is fetched from the exact standard JNI vtable slot 167.
    CHECK_EQ(LX_JNI_EXCEPTION_CLEAR_SLOT, 17, "JNI ExceptionClear slot constant");
    CHECK_EQ(LX_JNI_GET_STATIC_FIELD_ID_SLOT, 144, "JNI GetStaticFieldID slot constant");
    CHECK_EQ(LX_JNI_GET_STATIC_OBJECT_FIELD_SLOT, 145, "JNI GetStaticObjectField slot constant");
    CHECK_EQ(LX_JNI_NEW_STRING_UTF_SLOT, 167, "JNI NewStringUTF slot constant");
    void *env_cell = mock_vtable;
    mock_vtable[167] = (void *)mock_new_string_utf;
    void *(*get_native_version)(void *, void *) = lx_jni_compat_sym("Java_com_sun_jna_Native_getNativeVersion");
    void *(*get_api_checksum)(void *, void *) = lx_jni_compat_sym("Java_com_sun_jna_Native_getAPIChecksum");
    captured_utf = NULL;
    void *ret = get_native_version(&env_cell, NULL);
    CHECK(ret == (void *)(uintptr_t)0x12345678u, "getNativeVersion fallback returns NewStringUTF result");
    CHECK(captured_utf && strcmp(captured_utf, "7.0.4") == 0, "getNativeVersion fallback returns VERSION_NATIVE");
    CHECK(captured_utf && strcmp(captured_utf, LX_RENDERPEARL_JNA_NATIVE_VERSION) == 0, "VERSION_NATIVE macro matches");
    // Dynamic VERSION_NATIVE lookup when cls and GetStaticFieldID/GetStaticObjectField are provided.
    mock_vtable[144] = (void *)mock_get_static_field_id;
    mock_vtable[145] = (void *)mock_get_static_object_field;
    captured_field = NULL;
    ret = get_native_version(&env_cell, (void *)(uintptr_t)0x1111u);
    CHECK(ret == (void *)(uintptr_t)0x87654321u, "getNativeVersion returns dynamic VERSION_NATIVE field");
    CHECK(captured_field && strcmp(captured_field, "VERSION_NATIVE") == 0, "getNativeVersion queries VERSION_NATIVE");
    mock_vtable[144] = NULL;
    mock_vtable[145] = NULL;
    captured_utf = NULL;
    ret = get_api_checksum(&env_cell, NULL);
    CHECK(ret == (void *)(uintptr_t)0x12345678u, "getAPIChecksum returns NewStringUTF result");
    CHECK(captured_utf && strcmp(captured_utf, "5fb98531302accd485c534c452dd952a") == 0, "getAPIChecksum exact value");
    CHECK(captured_utf && strcmp(captured_utf, LX_RENDERPEARL_JNA_API_CHECKSUM) == 0, "API checksum macro matches");
    CHECK(get_native_version(NULL, NULL) == NULL, "getNativeVersion NULL env safe");
    CHECK(get_api_checksum(NULL, NULL) == NULL, "getAPIChecksum NULL env safe");
}

int main(void) {
    test_renderpearl_symbols();
    test_jni_compat();
    if (failures) {
        printf("test_renderpearl_syms: %d FAILURE(S)\n", failures);
        return 1;
    }
    printf("test_renderpearl_syms: PASS (%zu symbols, %zu JNI compat functions)\n",
           sizeof expected_symbols / sizeof *expected_symbols, (size_t)13);
    return 0;
}
