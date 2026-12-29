// RenderPearl native bridge: shaderc + SPIRV-Cross symbols and minimal JNA/JNI compatibility.
#pragma once
#include <stdint.h>
#include <stddef.h>

#define LX_RENDERPEARL_JNA_NATIVE_VERSION "7.0.4"
#define LX_RENDERPEARL_JNA_API_CHECKSUM "5fb98531302accd485c534c452dd952a"
#define LX_JNI_EXCEPTION_CLEAR_SLOT 17
#define LX_JNI_GET_STATIC_FIELD_ID_SLOT 144
#define LX_JNI_GET_STATIC_OBJECT_FIELD_SLOT 145
#define LX_JNI_NEW_STRING_UTF_SLOT 167

#ifdef __cplusplus
extern "C" {
#endif

// Returns the native shaderc_*/glslang_*/spv*/spvc_* function pointer, or NULL when unknown.
void *lx_renderpearl_sym(const char *name);

// Returns the native JNI compatibility entry point for Java_* symbols, or NULL when unknown.
void *lx_jni_compat_sym(const char *name);

#ifdef __cplusplus
}
#endif
