// Host regression test for the native SDL3 shim (Wave 11).
// Verifies the exact lwjgl-sdl ABI structs/constants, all eagerly resolved module functions,
// and core shim behavior on the host stand-in path.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include "../lxnx/lx_sdl3.h"

static int failures;

#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s (line %d)\n", msg, __LINE__); failures++; } } while (0)
#define CHECK_EQ(a, b, msg) do { long long _a = (long long)(a), _b = (long long)(b); \
    if (_a != _b) { printf("FAIL: %s: got %lld expected %lld (line %d)\n", msg, _a, _b, __LINE__); failures++; } } while (0)
#define OFF(type, field, expected) CHECK_EQ(offsetof(type, field), expected, #type "." #field)

static const char *const minecraft_functions[] = {
    "SDL_AddSurfaceAlternateImage", "SDL_ClearComposition", "SDL_CreateSurfaceFrom", "SDL_CreateSystemCursor",
    "SDL_CreateWindow", "SDL_DestroySurface", "SDL_DestroyWindow", "SDL_FlushEvents",
    "SDL_GL_CreateContext", "SDL_GL_DestroyContext", "SDL_GL_GetAttribute", "SDL_GL_GetProcAddress",
    "SDL_GL_LoadLibrary", "SDL_GL_MakeCurrent", "SDL_GL_SetAttribute", "SDL_GL_SetSwapInterval",
    "SDL_GL_SwapWindow", "SDL_GL_UnloadLibrary", "SDL_GetClipboardText", "SDL_GetClosestFullscreenDisplayMode",
    "SDL_GetCurrentDisplayMode", "SDL_GetCurrentVideoDriver", "SDL_GetDefaultCursor", "SDL_GetDesktopDisplayMode",
    "SDL_GetDisplayBounds", "SDL_GetDisplayForWindow", "SDL_GetDisplayName", "SDL_GetDisplays",
    "SDL_GetError", "SDL_GetFullscreenDisplayModes", "SDL_GetGlobalMouseState", "SDL_GetKeyFromScancode",
    "SDL_GetKeyName", "SDL_GetKeyboardState", "SDL_GetModState", "SDL_GetMouseState",
    "SDL_GetPixelFormatDetails", "SDL_GetPlatform", "SDL_GetPointerProperty", "SDL_GetPrimaryDisplay",
    "SDL_GetTicksNS", "SDL_GetWindowFlags", "SDL_GetWindowFromEvent", "SDL_GetWindowFullscreenMode",
    "SDL_GetWindowPixelDensity", "SDL_GetWindowPosition", "SDL_GetWindowProperties", "SDL_GetWindowSizeInPixels",
    "SDL_HideCursor", "SDL_Init", "SDL_OpenURL", "SDL_PollEvent",
    "SDL_PumpEvents", "SDL_Quit", "SDL_RestoreWindow", "SDL_SetAppMetadataProperty",
    "SDL_SetClipboardText", "SDL_SetCursor", "SDL_SetHint", "SDL_SetLogOutputFunction",
    "SDL_SetLogPriorities", "SDL_SetTextInputArea", "SDL_SetWindowBordered", "SDL_SetWindowFullscreen",
    "SDL_SetWindowFullscreenMode", "SDL_SetWindowIcon", "SDL_SetWindowMaximumSize", "SDL_SetWindowMinimumSize",
    "SDL_SetWindowMouseGrab", "SDL_SetWindowPosition", "SDL_SetWindowRelativeMouseMode", "SDL_SetWindowSize",
    "SDL_SetWindowTitle", "SDL_ShowCursor", "SDL_ShowMessageBox", "SDL_ShowSimpleMessageBox",
    "SDL_ShowWindow", "SDL_StartTextInput", "SDL_StopTextInput", "SDL_SyncWindow",
    "SDL_Vulkan_CreateSurface", "SDL_Vulkan_GetInstanceExtensions", "SDL_Vulkan_GetPresentationSupport", "SDL_Vulkan_GetVkGetInstanceProcAddr",
    "SDL_Vulkan_LoadLibrary", "SDL_Vulkan_UnloadLibrary", "SDL_WarpMouseInWindow", "SDL_free",
};

static const char *const used_module_functions[] = {
    "SDL_AddEventWatch", "SDL_AddHintCallback", "SDL_AddSurfaceAlternateImage", "SDL_AddTimer",
    "SDL_AddTimerNS", "SDL_BlitSurface", "SDL_BlitSurface9Grid", "SDL_BlitSurfaceScaled",
    "SDL_BlitSurfaceTiled", "SDL_BlitSurfaceTiledWithScale", "SDL_BlitSurfaceUnchecked", "SDL_BlitSurfaceUncheckedScaled",
    "SDL_CaptureMouse", "SDL_ClearClipboardData", "SDL_ClearComposition", "SDL_ClearError",
    "SDL_ClearProperty", "SDL_ClearSurface", "SDL_ConvertPixels", "SDL_ConvertPixelsAndColorspace",
    "SDL_ConvertSurface", "SDL_ConvertSurfaceAndColorspace", "SDL_CopyProperties", "SDL_CreateAnimatedCursor",
    "SDL_CreateColorCursor", "SDL_CreateCursor", "SDL_CreateEnvironment", "SDL_CreatePalette",
    "SDL_CreatePopupWindow", "SDL_CreateProperties", "SDL_CreateSurface", "SDL_CreateSurfaceFrom",
    "SDL_CreateSurfacePalette", "SDL_CreateSystemCursor", "SDL_CreateWindow", "SDL_CreateWindowWithProperties",
    "SDL_CursorVisible", "SDL_Delay", "SDL_DelayNS", "SDL_DelayPrecise",
    "SDL_DestroyCursor", "SDL_DestroyEnvironment", "SDL_DestroyPalette", "SDL_DestroyProperties",
    "SDL_DestroySurface", "SDL_DestroyWindow", "SDL_DestroyWindowSurface", "SDL_DisableScreenSaver",
    "SDL_DuplicateSurface", "SDL_EGL_GetCurrentConfig", "SDL_EGL_GetCurrentDisplay", "SDL_EGL_GetProcAddress",
    "SDL_EGL_GetWindowSurface", "SDL_EGL_SetAttributeCallbacks", "SDL_EnableScreenSaver", "SDL_EnumerateProperties",
    "SDL_EventEnabled", "SDL_FillSurfaceRect", "SDL_FillSurfaceRects", "SDL_FilterEvents",
    "SDL_FlashWindow", "SDL_FlipSurface", "SDL_FlushEvent", "SDL_FlushEvents",
    "SDL_GL_CreateContext", "SDL_GL_DestroyContext", "SDL_GL_ExtensionSupported", "SDL_GL_GetAttribute",
    "SDL_GL_GetCurrentContext", "SDL_GL_GetCurrentWindow", "SDL_GL_GetProcAddress", "SDL_GL_GetSwapInterval",
    "SDL_GL_LoadLibrary", "SDL_GL_MakeCurrent", "SDL_GL_ResetAttributes", "SDL_GL_SetAttribute",
    "SDL_GL_SetSwapInterval", "SDL_GL_SwapWindow", "SDL_GL_UnloadLibrary", "SDL_GetAppMetadataProperty",
    "SDL_GetBooleanProperty", "SDL_GetClipboardData", "SDL_GetClipboardMimeTypes", "SDL_GetClipboardText",
    "SDL_GetClosestFullscreenDisplayMode", "SDL_GetCurrentDisplayMode", "SDL_GetCurrentDisplayOrientation", "SDL_GetCurrentVideoDriver",
    "SDL_GetCursor", "SDL_GetDefaultCursor", "SDL_GetDefaultLogOutputFunction", "SDL_GetDesktopDisplayMode",
    "SDL_GetDisplayBounds", "SDL_GetDisplayContentScale", "SDL_GetDisplayForPoint", "SDL_GetDisplayForRect",
    "SDL_GetDisplayForWindow", "SDL_GetDisplayName", "SDL_GetDisplayProperties", "SDL_GetDisplayUsableBounds",
    "SDL_GetDisplays", "SDL_GetEnvironment", "SDL_GetEnvironmentVariable", "SDL_GetEnvironmentVariables",
    "SDL_GetError", "SDL_GetEventDescription", "SDL_GetEventFilter", "SDL_GetFloatProperty",
    "SDL_GetFullscreenDisplayModes", "SDL_GetGlobalMouseState", "SDL_GetGlobalProperties", "SDL_GetGrabbedWindow",
    "SDL_GetHint", "SDL_GetHintBoolean", "SDL_GetKeyFromName", "SDL_GetKeyFromScancode",
    "SDL_GetKeyName", "SDL_GetKeyboardFocus", "SDL_GetKeyboardNameForID", "SDL_GetKeyboardState",
    "SDL_GetKeyboards", "SDL_GetLogOutputFunction", "SDL_GetLogPriority", "SDL_GetMasksForPixelFormat",
    "SDL_GetMemoryFunctions", "SDL_GetMice", "SDL_GetModState", "SDL_GetMouseFocus",
    "SDL_GetMouseNameForID", "SDL_GetMouseState", "SDL_GetNaturalDisplayOrientation", "SDL_GetNumAllocations",
    "SDL_GetNumVideoDrivers", "SDL_GetNumberProperty", "SDL_GetOriginalMemoryFunctions", "SDL_GetPerformanceCounter",
    "SDL_GetPerformanceFrequency", "SDL_GetPixelFormatDetails", "SDL_GetPixelFormatForMasks", "SDL_GetPixelFormatName",
    "SDL_GetPlatform", "SDL_GetPointerProperty", "SDL_GetPrimaryDisplay", "SDL_GetPrimarySelectionText",
    "SDL_GetPropertyType", "SDL_GetRGB", "SDL_GetRGBA", "SDL_GetRelativeMouseState",
    "SDL_GetScancodeFromKey", "SDL_GetScancodeFromName", "SDL_GetScancodeName", "SDL_GetStringProperty",
    "SDL_GetSurfaceAlphaMod", "SDL_GetSurfaceBlendMode", "SDL_GetSurfaceClipRect", "SDL_GetSurfaceColorKey",
    "SDL_GetSurfaceColorMod", "SDL_GetSurfaceColorspace", "SDL_GetSurfaceImages", "SDL_GetSurfacePalette",
    "SDL_GetSurfaceProperties", "SDL_GetSystemTheme", "SDL_GetTextInputArea", "SDL_GetTicks",
    "SDL_GetTicksNS", "SDL_GetVideoDriver", "SDL_GetWindowAspectRatio", "SDL_GetWindowBordersSize",
    "SDL_GetWindowDisplayScale", "SDL_GetWindowFlags", "SDL_GetWindowFromEvent", "SDL_GetWindowFromID",
    "SDL_GetWindowFullscreenMode", "SDL_GetWindowICCProfile", "SDL_GetWindowID", "SDL_GetWindowKeyboardGrab",
    "SDL_GetWindowMaximumSize", "SDL_GetWindowMinimumSize", "SDL_GetWindowMouseGrab", "SDL_GetWindowMouseRect",
    "SDL_GetWindowOpacity", "SDL_GetWindowParent", "SDL_GetWindowPixelDensity", "SDL_GetWindowPixelFormat",
    "SDL_GetWindowPosition", "SDL_GetWindowProgressState", "SDL_GetWindowProgressValue", "SDL_GetWindowProperties",
    "SDL_GetWindowRelativeMouseMode", "SDL_GetWindowSafeArea", "SDL_GetWindowSize", "SDL_GetWindowSizeInPixels",
    "SDL_GetWindowSurface", "SDL_GetWindowSurfaceVSync", "SDL_GetWindowTitle", "SDL_GetWindows",
    "SDL_HasClipboardData", "SDL_HasClipboardText", "SDL_HasEvent", "SDL_HasEvents",
    "SDL_HasKeyboard", "SDL_HasMouse", "SDL_HasPrimarySelectionText", "SDL_HasProperty",
    "SDL_HasScreenKeyboardSupport", "SDL_HideCursor", "SDL_HideWindow", "SDL_Init",
    "SDL_InitSubSystem", "SDL_IsMainThread", "SDL_LoadBMP", "SDL_LoadBMP_IO",
    "SDL_LoadPNG", "SDL_LoadPNG_IO", "SDL_LoadSurface", "SDL_LoadSurface_IO",
    "SDL_LockProperties", "SDL_LockSurface", "SDL_Log", "SDL_LogCritical",
    "SDL_LogDebug", "SDL_LogError", "SDL_LogInfo", "SDL_LogMessage",
    "SDL_LogMessageV", "SDL_LogTrace", "SDL_LogVerbose", "SDL_LogWarn",
    "SDL_MapRGB", "SDL_MapRGBA", "SDL_MapSurfaceRGB", "SDL_MapSurfaceRGBA",
    "SDL_MaximizeWindow", "SDL_MinimizeWindow", "SDL_OpenURL", "SDL_OutOfMemory",
    "SDL_PeepEvents", "SDL_PollEvent", "SDL_PremultiplyAlpha", "SDL_PremultiplySurfaceAlpha",
    "SDL_PumpEvents", "SDL_PushEvent", "SDL_Quit", "SDL_QuitSubSystem",
    "SDL_RaiseWindow", "SDL_ReadSurfacePixel", "SDL_ReadSurfacePixelFloat", "SDL_RegisterEvents",
    "SDL_RemoveEventWatch", "SDL_RemoveHintCallback", "SDL_RemoveSurfaceAlternateImages", "SDL_RemoveTimer",
    "SDL_ResetHint", "SDL_ResetHints", "SDL_ResetKeyboard", "SDL_ResetLogPriorities",
    "SDL_RestoreWindow", "SDL_RotateSurface", "SDL_RunOnMainThread", "SDL_SaveBMP",
    "SDL_SaveBMP_IO", "SDL_SavePNG", "SDL_SavePNG_IO", "SDL_ScaleSurface",
    "SDL_ScreenKeyboardShown", "SDL_ScreenSaverEnabled", "SDL_SetAppMetadata", "SDL_SetAppMetadataProperty",
    "SDL_SetBooleanProperty", "SDL_SetClipboardData", "SDL_SetClipboardText", "SDL_SetCursor",
    "SDL_SetEnvironmentVariable", "SDL_SetError", "SDL_SetErrorV", "SDL_SetEventEnabled",
    "SDL_SetEventFilter", "SDL_SetFloatProperty", "SDL_SetHint", "SDL_SetHintWithPriority",
    "SDL_SetLogOutputFunction", "SDL_SetLogPriorities", "SDL_SetLogPriority", "SDL_SetLogPriorityPrefix",
    "SDL_SetMemoryFunctions", "SDL_SetModState", "SDL_SetNumberProperty", "SDL_SetPaletteColors",
    "SDL_SetPointerProperty", "SDL_SetPointerPropertyWithCleanup", "SDL_SetPrimarySelectionText", "SDL_SetRelativeMouseTransform",
    "SDL_SetScancodeName", "SDL_SetStringProperty", "SDL_SetSurfaceAlphaMod", "SDL_SetSurfaceBlendMode",
    "SDL_SetSurfaceClipRect", "SDL_SetSurfaceColorKey", "SDL_SetSurfaceColorMod", "SDL_SetSurfaceColorspace",
    "SDL_SetSurfacePalette", "SDL_SetSurfaceRLE", "SDL_SetTextInputArea", "SDL_SetWindowAlwaysOnTop",
    "SDL_SetWindowAspectRatio", "SDL_SetWindowBordered", "SDL_SetWindowFillDocument", "SDL_SetWindowFocusable",
    "SDL_SetWindowFullscreen", "SDL_SetWindowFullscreenMode", "SDL_SetWindowHitTest", "SDL_SetWindowIcon",
    "SDL_SetWindowKeyboardGrab", "SDL_SetWindowMaximumSize", "SDL_SetWindowMinimumSize", "SDL_SetWindowModal",
    "SDL_SetWindowMouseGrab", "SDL_SetWindowMouseRect", "SDL_SetWindowOpacity", "SDL_SetWindowParent",
    "SDL_SetWindowPosition", "SDL_SetWindowProgressState", "SDL_SetWindowProgressValue", "SDL_SetWindowRelativeMouseMode",
    "SDL_SetWindowResizable", "SDL_SetWindowShape", "SDL_SetWindowSize", "SDL_SetWindowSurfaceVSync",
    "SDL_SetWindowTitle", "SDL_ShowCursor", "SDL_ShowMessageBox", "SDL_ShowSimpleMessageBox",
    "SDL_ShowWindow", "SDL_ShowWindowSystemMenu", "SDL_StartTextInput", "SDL_StartTextInputWithProperties",
    "SDL_StopTextInput", "SDL_StretchSurface", "SDL_SurfaceHasAlternateImages", "SDL_SurfaceHasColorKey",
    "SDL_SurfaceHasRLE", "SDL_SyncWindow", "SDL_TextInputActive", "SDL_UnlockProperties",
    "SDL_UnlockSurface", "SDL_UnsetEnvironmentVariable", "SDL_UpdateWindowSurface", "SDL_UpdateWindowSurfaceRects",
    "SDL_Vulkan_CreateSurface", "SDL_Vulkan_DestroySurface", "SDL_Vulkan_GetInstanceExtensions", "SDL_Vulkan_GetPresentationSupport",
    "SDL_Vulkan_GetVkGetInstanceProcAddr", "SDL_Vulkan_LoadLibrary", "SDL_Vulkan_UnloadLibrary", "SDL_WaitEvent",
    "SDL_WaitEventTimeout", "SDL_WarpMouseGlobal", "SDL_WarpMouseInWindow", "SDL_WasInit",
    "SDL_WindowHasSurface", "SDL_WriteSurfacePixel", "SDL_WriteSurfacePixelFloat", "SDL_aligned_alloc",
    "SDL_aligned_free", "SDL_bsearch", "SDL_bsearch_r", "SDL_calloc",
    "SDL_crc16", "SDL_crc32", "SDL_free", "SDL_getenv",
    "SDL_getenv_unsafe", "SDL_malloc", "SDL_memcmp", "SDL_memset4",
    "SDL_murmur3_32", "SDL_qsort", "SDL_qsort_r", "SDL_rand",
    "SDL_rand_bits", "SDL_rand_bits_r", "SDL_rand_r", "SDL_randf",
    "SDL_randf_r", "SDL_realloc", "SDL_setenv_unsafe", "SDL_srand",
    "SDL_unsetenv_unsafe",
};

#undef OFF

static void test_struct_layouts(void) {
    CHECK_EQ(sizeof(SDL_Event), 128, "sizeof(SDL_Event)");
    CHECK_EQ(sizeof(SDL_CommonEvent), 16, "sizeof(SDL_CommonEvent)");
    CHECK_EQ(sizeof(SDL_WindowEvent), 32, "sizeof(SDL_WindowEvent)");
    CHECK_EQ(sizeof(SDL_DisplayEvent), 32, "sizeof(SDL_DisplayEvent)");
    CHECK_EQ(sizeof(SDL_KeyboardEvent), 40, "sizeof(SDL_KeyboardEvent)");
    CHECK_EQ(sizeof(SDL_MouseMotionEvent), 48, "sizeof(SDL_MouseMotionEvent)");
    CHECK_EQ(sizeof(SDL_MouseButtonEvent), 40, "sizeof(SDL_MouseButtonEvent)");
    CHECK_EQ(sizeof(SDL_MouseWheelEvent), 56, "sizeof(SDL_MouseWheelEvent)");
    CHECK_EQ(sizeof(SDL_TextInputEvent), 32, "sizeof(SDL_TextInputEvent)");
    CHECK_EQ(sizeof(SDL_TextEditingEvent), 40, "sizeof(SDL_TextEditingEvent)");
    CHECK_EQ(sizeof(SDL_DropEvent), 48, "sizeof(SDL_DropEvent)");
    CHECK_EQ(sizeof(SDL_DisplayMode), 40, "sizeof(SDL_DisplayMode)");
    CHECK_EQ(sizeof(SDL_Rect), 16, "sizeof(SDL_Rect)");
    CHECK_EQ(sizeof(SDL_Surface), 48, "sizeof(SDL_Surface)");
    CHECK_EQ(sizeof(SDL_PixelFormatDetails), 32, "sizeof(SDL_PixelFormatDetails)");

    // Every SDL_Event union member must start at offset 0.
    CHECK_EQ(offsetof(SDL_Event, type), 0, "SDL_Event.type offset");
    CHECK_EQ(offsetof(SDL_Event, common), 0, "SDL_Event.common offset");
    CHECK_EQ(offsetof(SDL_Event, display), 0, "SDL_Event.display offset");
    CHECK_EQ(offsetof(SDL_Event, window), 0, "SDL_Event.window offset");
    CHECK_EQ(offsetof(SDL_Event, kdevice), 0, "SDL_Event.kdevice offset");
    CHECK_EQ(offsetof(SDL_Event, key), 0, "SDL_Event.key offset");
    CHECK_EQ(offsetof(SDL_Event, edit), 0, "SDL_Event.edit offset");
    CHECK_EQ(offsetof(SDL_Event, edit_candidates), 0, "SDL_Event.edit_candidates offset");
    CHECK_EQ(offsetof(SDL_Event, text), 0, "SDL_Event.text offset");
    CHECK_EQ(offsetof(SDL_Event, mdevice), 0, "SDL_Event.mdevice offset");
    CHECK_EQ(offsetof(SDL_Event, motion), 0, "SDL_Event.motion offset");
    CHECK_EQ(offsetof(SDL_Event, button), 0, "SDL_Event.button offset");
    CHECK_EQ(offsetof(SDL_Event, wheel), 0, "SDL_Event.wheel offset");
    CHECK_EQ(offsetof(SDL_Event, jdevice), 0, "SDL_Event.jdevice offset");
    CHECK_EQ(offsetof(SDL_Event, jaxis), 0, "SDL_Event.jaxis offset");
    CHECK_EQ(offsetof(SDL_Event, jball), 0, "SDL_Event.jball offset");
    CHECK_EQ(offsetof(SDL_Event, jhat), 0, "SDL_Event.jhat offset");
    CHECK_EQ(offsetof(SDL_Event, jbutton), 0, "SDL_Event.jbutton offset");
    CHECK_EQ(offsetof(SDL_Event, jbattery), 0, "SDL_Event.jbattery offset");
    CHECK_EQ(offsetof(SDL_Event, gdevice), 0, "SDL_Event.gdevice offset");
    CHECK_EQ(offsetof(SDL_Event, gaxis), 0, "SDL_Event.gaxis offset");
    CHECK_EQ(offsetof(SDL_Event, gbutton), 0, "SDL_Event.gbutton offset");
    CHECK_EQ(offsetof(SDL_Event, gtouchpad), 0, "SDL_Event.gtouchpad offset");
    CHECK_EQ(offsetof(SDL_Event, gsensor), 0, "SDL_Event.gsensor offset");
    CHECK_EQ(offsetof(SDL_Event, adevice), 0, "SDL_Event.adevice offset");
    CHECK_EQ(offsetof(SDL_Event, cdevice), 0, "SDL_Event.cdevice offset");
    CHECK_EQ(offsetof(SDL_Event, sensor), 0, "SDL_Event.sensor offset");
    CHECK_EQ(offsetof(SDL_Event, quit), 0, "SDL_Event.quit offset");
    CHECK_EQ(offsetof(SDL_Event, user), 0, "SDL_Event.user offset");
    CHECK_EQ(offsetof(SDL_Event, tfinger), 0, "SDL_Event.tfinger offset");
    CHECK_EQ(offsetof(SDL_Event, pinch), 0, "SDL_Event.pinch offset");
    CHECK_EQ(offsetof(SDL_Event, pproximity), 0, "SDL_Event.pproximity offset");
    CHECK_EQ(offsetof(SDL_Event, ptouch), 0, "SDL_Event.ptouch offset");
    CHECK_EQ(offsetof(SDL_Event, pmotion), 0, "SDL_Event.pmotion offset");
    CHECK_EQ(offsetof(SDL_Event, pbutton), 0, "SDL_Event.pbutton offset");
    CHECK_EQ(offsetof(SDL_Event, paxis), 0, "SDL_Event.paxis offset");
    CHECK_EQ(offsetof(SDL_Event, render), 0, "SDL_Event.render offset");
    CHECK_EQ(offsetof(SDL_Event, drop), 0, "SDL_Event.drop offset");
    CHECK_EQ(offsetof(SDL_Event, clipboard), 0, "SDL_Event.clipboard offset");
    CHECK_EQ(offsetof(SDL_Event, padding), 0, "SDL_Event.padding offset");

    // Common event.
    CHECK_EQ(offsetof(SDL_CommonEvent, type), 0, "CommonEvent.type");
    CHECK_EQ(offsetof(SDL_CommonEvent, reserved), 4, "CommonEvent.reserved");
    CHECK_EQ(offsetof(SDL_CommonEvent, timestamp), 8, "CommonEvent.timestamp");

    // Window/display events.
    CHECK_EQ(offsetof(SDL_WindowEvent, windowID), 16, "WindowEvent.windowID");
    CHECK_EQ(offsetof(SDL_WindowEvent, data1), 20, "WindowEvent.data1");
    CHECK_EQ(offsetof(SDL_WindowEvent, data2), 24, "WindowEvent.data2");
    CHECK_EQ(offsetof(SDL_DisplayEvent, displayID), 16, "DisplayEvent.displayID");
    CHECK_EQ(offsetof(SDL_DisplayEvent, data1), 20, "DisplayEvent.data1");
    CHECK_EQ(offsetof(SDL_DisplayEvent, data2), 24, "DisplayEvent.data2");

    // Keyboard event.
    CHECK_EQ(offsetof(SDL_KeyboardEvent, windowID), 16, "KeyboardEvent.windowID");
    CHECK_EQ(offsetof(SDL_KeyboardEvent, which), 20, "KeyboardEvent.which");
    CHECK_EQ(offsetof(SDL_KeyboardEvent, scancode), 24, "KeyboardEvent.scancode");
    CHECK_EQ(offsetof(SDL_KeyboardEvent, key), 28, "KeyboardEvent.key");
    CHECK_EQ(offsetof(SDL_KeyboardEvent, mod), 32, "KeyboardEvent.mod");
    CHECK_EQ(offsetof(SDL_KeyboardEvent, raw), 34, "KeyboardEvent.raw");
    CHECK_EQ(offsetof(SDL_KeyboardEvent, down), 36, "KeyboardEvent.down");
    CHECK_EQ(offsetof(SDL_KeyboardEvent, repeat), 37, "KeyboardEvent.repeat");

    // Mouse events.
    CHECK_EQ(offsetof(SDL_MouseMotionEvent, windowID), 16, "MouseMotionEvent.windowID");
    CHECK_EQ(offsetof(SDL_MouseMotionEvent, which), 20, "MouseMotionEvent.which");
    CHECK_EQ(offsetof(SDL_MouseMotionEvent, state), 24, "MouseMotionEvent.state");
    CHECK_EQ(offsetof(SDL_MouseMotionEvent, x), 28, "MouseMotionEvent.x");
    CHECK_EQ(offsetof(SDL_MouseMotionEvent, y), 32, "MouseMotionEvent.y");
    CHECK_EQ(offsetof(SDL_MouseMotionEvent, xrel), 36, "MouseMotionEvent.xrel");
    CHECK_EQ(offsetof(SDL_MouseMotionEvent, yrel), 40, "MouseMotionEvent.yrel");

    CHECK_EQ(offsetof(SDL_MouseButtonEvent, windowID), 16, "MouseButtonEvent.windowID");
    CHECK_EQ(offsetof(SDL_MouseButtonEvent, which), 20, "MouseButtonEvent.which");
    CHECK_EQ(offsetof(SDL_MouseButtonEvent, button), 24, "MouseButtonEvent.button");
    CHECK_EQ(offsetof(SDL_MouseButtonEvent, down), 25, "MouseButtonEvent.down");
    CHECK_EQ(offsetof(SDL_MouseButtonEvent, clicks), 26, "MouseButtonEvent.clicks");
    CHECK_EQ(offsetof(SDL_MouseButtonEvent, padding), 27, "MouseButtonEvent.padding");
    CHECK_EQ(offsetof(SDL_MouseButtonEvent, x), 28, "MouseButtonEvent.x");
    CHECK_EQ(offsetof(SDL_MouseButtonEvent, y), 32, "MouseButtonEvent.y");

    CHECK_EQ(offsetof(SDL_MouseWheelEvent, windowID), 16, "MouseWheelEvent.windowID");
    CHECK_EQ(offsetof(SDL_MouseWheelEvent, which), 20, "MouseWheelEvent.which");
    CHECK_EQ(offsetof(SDL_MouseWheelEvent, x), 24, "MouseWheelEvent.x");
    CHECK_EQ(offsetof(SDL_MouseWheelEvent, y), 28, "MouseWheelEvent.y");
    CHECK_EQ(offsetof(SDL_MouseWheelEvent, direction), 32, "MouseWheelEvent.direction");
    CHECK_EQ(offsetof(SDL_MouseWheelEvent, mouse_x), 36, "MouseWheelEvent.mouse_x");
    CHECK_EQ(offsetof(SDL_MouseWheelEvent, mouse_y), 40, "MouseWheelEvent.mouse_y");
    CHECK_EQ(offsetof(SDL_MouseWheelEvent, integer_x), 44, "MouseWheelEvent.integer_x");
    CHECK_EQ(offsetof(SDL_MouseWheelEvent, integer_y), 48, "MouseWheelEvent.integer_y");

    // Text and drop events.
    CHECK_EQ(offsetof(SDL_TextInputEvent, windowID), 16, "TextInputEvent.windowID");
    CHECK_EQ(offsetof(SDL_TextInputEvent, text), 24, "TextInputEvent.text");
    CHECK_EQ(offsetof(SDL_TextEditingEvent, windowID), 16, "TextEditingEvent.windowID");
    CHECK_EQ(offsetof(SDL_TextEditingEvent, text), 24, "TextEditingEvent.text");
    CHECK_EQ(offsetof(SDL_TextEditingEvent, start), 32, "TextEditingEvent.start");
    CHECK_EQ(offsetof(SDL_TextEditingEvent, length), 36, "TextEditingEvent.length");

    CHECK_EQ(offsetof(SDL_DropEvent, windowID), 16, "DropEvent.windowID");
    CHECK_EQ(offsetof(SDL_DropEvent, x), 20, "DropEvent.x");
    CHECK_EQ(offsetof(SDL_DropEvent, y), 24, "DropEvent.y");
    CHECK_EQ(offsetof(SDL_DropEvent, source), 32, "DropEvent.source");
    CHECK_EQ(offsetof(SDL_DropEvent, data), 40, "DropEvent.data");

    // Display mode, rect, surface, pixel format details.
    CHECK_EQ(offsetof(SDL_DisplayMode, displayID), 0, "DisplayMode.displayID");
    CHECK_EQ(offsetof(SDL_DisplayMode, format), 4, "DisplayMode.format");
    CHECK_EQ(offsetof(SDL_DisplayMode, w), 8, "DisplayMode.w");
    CHECK_EQ(offsetof(SDL_DisplayMode, h), 12, "DisplayMode.h");
    CHECK_EQ(offsetof(SDL_DisplayMode, pixel_density), 16, "DisplayMode.pixel_density");
    CHECK_EQ(offsetof(SDL_DisplayMode, refresh_rate), 20, "DisplayMode.refresh_rate");
    CHECK_EQ(offsetof(SDL_DisplayMode, refresh_rate_numerator), 24, "DisplayMode.refresh_rate_numerator");
    CHECK_EQ(offsetof(SDL_DisplayMode, refresh_rate_denominator), 28, "DisplayMode.refresh_rate_denominator");
    CHECK_EQ(offsetof(SDL_DisplayMode, internal), 32, "DisplayMode.internal");

    CHECK_EQ(offsetof(SDL_Rect, x), 0, "Rect.x");
    CHECK_EQ(offsetof(SDL_Rect, y), 4, "Rect.y");
    CHECK_EQ(offsetof(SDL_Rect, w), 8, "Rect.w");
    CHECK_EQ(offsetof(SDL_Rect, h), 12, "Rect.h");

    CHECK_EQ(offsetof(SDL_Surface, flags), 0, "Surface.flags");
    CHECK_EQ(offsetof(SDL_Surface, format), 4, "Surface.format");
    CHECK_EQ(offsetof(SDL_Surface, w), 8, "Surface.w");
    CHECK_EQ(offsetof(SDL_Surface, h), 12, "Surface.h");
    CHECK_EQ(offsetof(SDL_Surface, pitch), 16, "Surface.pitch");
    CHECK_EQ(offsetof(SDL_Surface, pixels), 24, "Surface.pixels");
    CHECK_EQ(offsetof(SDL_Surface, refcount), 32, "Surface.refcount");
    CHECK_EQ(offsetof(SDL_Surface, reserved), 40, "Surface.reserved");

    CHECK_EQ(offsetof(SDL_PixelFormatDetails, format), 0, "PixelFormatDetails.format");
    CHECK_EQ(offsetof(SDL_PixelFormatDetails, bits_per_pixel), 4, "PixelFormatDetails.bits_per_pixel");
    CHECK_EQ(offsetof(SDL_PixelFormatDetails, bytes_per_pixel), 5, "PixelFormatDetails.bytes_per_pixel");
    CHECK_EQ(offsetof(SDL_PixelFormatDetails, padding), 6, "PixelFormatDetails.padding");
    CHECK_EQ(offsetof(SDL_PixelFormatDetails, Rmask), 8, "PixelFormatDetails.Rmask");
    CHECK_EQ(offsetof(SDL_PixelFormatDetails, Gmask), 12, "PixelFormatDetails.Gmask");
    CHECK_EQ(offsetof(SDL_PixelFormatDetails, Bmask), 16, "PixelFormatDetails.Bmask");
    CHECK_EQ(offsetof(SDL_PixelFormatDetails, Amask), 20, "PixelFormatDetails.Amask");
    CHECK_EQ(offsetof(SDL_PixelFormatDetails, Rbits), 24, "PixelFormatDetails.Rbits");
    CHECK_EQ(offsetof(SDL_PixelFormatDetails, Gbits), 25, "PixelFormatDetails.Gbits");
    CHECK_EQ(offsetof(SDL_PixelFormatDetails, Bbits), 26, "PixelFormatDetails.Bbits");
    CHECK_EQ(offsetof(SDL_PixelFormatDetails, Abits), 27, "PixelFormatDetails.Abits");
    CHECK_EQ(offsetof(SDL_PixelFormatDetails, Rshift), 28, "PixelFormatDetails.Rshift");
    CHECK_EQ(offsetof(SDL_PixelFormatDetails, Gshift), 29, "PixelFormatDetails.Gshift");
    CHECK_EQ(offsetof(SDL_PixelFormatDetails, Bshift), 30, "PixelFormatDetails.Bshift");
    CHECK_EQ(offsetof(SDL_PixelFormatDetails, Ashift), 31, "PixelFormatDetails.Ashift");
}

static void test_constants(void) {
    CHECK_EQ(SDL_EVENT_QUIT, 256, "EVENT_QUIT");
    CHECK_EQ(SDL_EVENT_DISPLAY_ADDED, 338, "EVENT_DISPLAY_ADDED");
    CHECK_EQ(SDL_EVENT_WINDOW_MOVED, 517, "EVENT_WINDOW_MOVED");
    CHECK_EQ(SDL_EVENT_WINDOW_RESIZED, 518, "EVENT_WINDOW_RESIZED");
    CHECK_EQ(SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED, 519, "EVENT_WINDOW_PIXEL_SIZE_CHANGED");
    CHECK_EQ(SDL_EVENT_WINDOW_MINIMIZED, 521, "EVENT_WINDOW_MINIMIZED");
    CHECK_EQ(SDL_EVENT_WINDOW_RESTORED, 523, "EVENT_WINDOW_RESTORED");
    CHECK_EQ(SDL_EVENT_WINDOW_FOCUS_GAINED, 526, "EVENT_WINDOW_FOCUS_GAINED");
    CHECK_EQ(SDL_EVENT_WINDOW_FOCUS_LOST, 527, "EVENT_WINDOW_FOCUS_LOST");
    CHECK_EQ(SDL_EVENT_WINDOW_CLOSE_REQUESTED, 528, "EVENT_WINDOW_CLOSE_REQUESTED");
    CHECK_EQ(SDL_EVENT_WINDOW_DISPLAY_CHANGED, 531, "EVENT_WINDOW_DISPLAY_CHANGED");
    CHECK_EQ(SDL_EVENT_WINDOW_ENTER_FULLSCREEN, 535, "EVENT_WINDOW_ENTER_FULLSCREEN");
    CHECK_EQ(SDL_EVENT_WINDOW_LEAVE_FULLSCREEN, 536, "EVENT_WINDOW_LEAVE_FULLSCREEN");
    CHECK_EQ(SDL_EVENT_KEY_DOWN, 768, "EVENT_KEY_DOWN");
    CHECK_EQ(SDL_EVENT_KEY_UP, 769, "EVENT_KEY_UP");
    CHECK_EQ(SDL_EVENT_TEXT_EDITING, 770, "EVENT_TEXT_EDITING");
    CHECK_EQ(SDL_EVENT_TEXT_INPUT, 771, "EVENT_TEXT_INPUT");
    CHECK_EQ(SDL_EVENT_MOUSE_MOTION, 1024, "EVENT_MOUSE_MOTION");
    CHECK_EQ(SDL_EVENT_MOUSE_BUTTON_DOWN, 1025, "EVENT_MOUSE_BUTTON_DOWN");
    CHECK_EQ(SDL_EVENT_MOUSE_BUTTON_UP, 1026, "EVENT_MOUSE_BUTTON_UP");
    CHECK_EQ(SDL_EVENT_MOUSE_WHEEL, 1027, "EVENT_MOUSE_WHEEL");
    CHECK_EQ(SDL_EVENT_DROP_FILE, 4096, "EVENT_DROP_FILE");
    CHECK_EQ(SDL_EVENT_DROP_TEXT, 4097, "EVENT_DROP_TEXT");

    CHECK_EQ(SDL_WINDOW_FULLSCREEN, 1ULL, "WINDOW_FULLSCREEN");
    CHECK_EQ(SDL_WINDOW_OPENGL, 2ULL, "WINDOW_OPENGL");
    CHECK_EQ(SDL_WINDOW_HIDDEN, 8ULL, "WINDOW_HIDDEN");
    CHECK_EQ(SDL_WINDOW_RESIZABLE, 32ULL, "WINDOW_RESIZABLE");
    CHECK_EQ(SDL_WINDOW_HIGH_PIXEL_DENSITY, 8192ULL, "WINDOW_HIGH_PIXEL_DENSITY");
    CHECK_EQ(SDL_WINDOW_MOUSE_RELATIVE_MODE, 32768ULL, "WINDOW_MOUSE_RELATIVE_MODE");
    CHECK_EQ((8232ULL | SDL_WINDOW_OPENGL), 8234ULL, "Minecraft window flags");

    CHECK_EQ(SDL_GL_CONTEXT_MAJOR_VERSION, 17, "GL_CONTEXT_MAJOR_VERSION");
    CHECK_EQ(SDL_GL_CONTEXT_MINOR_VERSION, 18, "GL_CONTEXT_MINOR_VERSION");
    CHECK_EQ(SDL_GL_CONTEXT_FLAGS, 19, "GL_CONTEXT_FLAGS");
    CHECK_EQ(SDL_GL_CONTEXT_PROFILE_MASK, 20, "GL_CONTEXT_PROFILE_MASK");
    CHECK_EQ(SDL_GL_FRAMEBUFFER_SRGB_CAPABLE, 22, "GL_FRAMEBUFFER_SRGB_CAPABLE");
    CHECK_EQ(SDL_GL_CONTEXT_PROFILE_CORE, 1, "GL_CONTEXT_PROFILE_CORE");
    CHECK_EQ(SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG, 2, "GL_CONTEXT_FORWARD_COMPATIBLE_FLAG");

    CHECK_EQ(SDL_SCANCODE_A, 4, "SCANCODE_A");
    CHECK_EQ(SDL_SCANCODE_Z, 29, "SCANCODE_Z");
    CHECK_EQ(SDL_SCANCODE_1, 30, "SCANCODE_1");
    CHECK_EQ(SDL_SCANCODE_RETURN, 40, "SCANCODE_RETURN");
    CHECK_EQ(SDL_SCANCODE_ESCAPE, 41, "SCANCODE_ESCAPE");
    CHECK_EQ(SDL_SCANCODE_F1, 58, "SCANCODE_F1");
    CHECK_EQ(SDL_SCANCODE_F12, 69, "SCANCODE_F12");
    CHECK_EQ(SDL_SCANCODE_RIGHT, 79, "SCANCODE_RIGHT");
    CHECK_EQ(SDL_SCANCODE_UP, 82, "SCANCODE_UP");
    CHECK_EQ(SDL_SCANCODE_LCTRL, 224, "SCANCODE_LCTRL");
    CHECK_EQ(SDL_SCANCODE_RGUI, 231, "SCANCODE_RGUI");
    CHECK_EQ(SDL_SCANCODE_COUNT, 512, "SCANCODE_COUNT");

    CHECK_EQ(SDLK_A, 97, "SDLK_A");
    CHECK_EQ(SDLK_RETURN, 13, "SDLK_RETURN");
    CHECK_EQ(SDLK_ESCAPE, 27, "SDLK_ESCAPE");
    CHECK_EQ(SDLK_DELETE, 127, "SDLK_DELETE");
    CHECK_EQ(SDLK_SCANCODE_MASK, 1073741824, "SDLK_SCANCODE_MASK");
    CHECK_EQ(SDLK_UP, 1073741906, "SDLK_UP");
    CHECK_EQ(SDLK_LSHIFT, 1073742049, "SDLK_LSHIFT");

    CHECK_EQ(SDL_KMOD_LSHIFT, 1, "KMOD_LSHIFT");
    CHECK_EQ(SDL_KMOD_RSHIFT, 2, "KMOD_RSHIFT");
    CHECK_EQ(SDL_KMOD_LCTRL, 64, "KMOD_LCTRL");
    CHECK_EQ(SDL_KMOD_RCTRL, 128, "KMOD_RCTRL");
    CHECK_EQ(SDL_KMOD_SHIFT, 3, "KMOD_SHIFT");
    CHECK_EQ(SDL_KMOD_CTRL, 192, "KMOD_CTRL");

    CHECK_EQ(SDL_BUTTON_LEFT, 1, "BUTTON_LEFT");
    CHECK_EQ(SDL_BUTTON_MIDDLE, 2, "BUTTON_MIDDLE");
    CHECK_EQ(SDL_BUTTON_RIGHT, 3, "BUTTON_RIGHT");
    CHECK_EQ(SDL_BUTTON_LMASK, 1, "BUTTON_LMASK");
    CHECK_EQ(SDL_BUTTON_MMASK, 2, "BUTTON_MMASK");
    CHECK_EQ(SDL_BUTTON_RMASK, 4, "BUTTON_RMASK");
    CHECK_EQ(SDL_BUTTON_MASK(3), 4, "BUTTON_MASK(3)");

    CHECK_EQ(SDL_PIXELFORMAT_XRGB8888, 0x16161804, "PIXELFORMAT_XRGB8888");
    CHECK_EQ(SDL_PIXELFORMAT_ARGB8888, 0x16362004, "PIXELFORMAT_ARGB8888");
    CHECK_EQ(SDL_PIXELFORMAT_ABGR8888, 0x16762004, "PIXELFORMAT_ABGR8888");
    CHECK_EQ(SDL_PIXELFORMAT_BGRA8888, 0x16862004, "PIXELFORMAT_BGRA8888");

    CHECK_EQ(SDL_INIT_VIDEO, 32, "INIT_VIDEO");
    CHECK_EQ(SDL_INIT_EVENTS, 16384, "INIT_EVENTS");
    CHECK_EQ(SDL_LOG_PRIORITY_DEBUG, 3, "LOG_PRIORITY_DEBUG");
    CHECK_EQ(SDL_LOG_PRIORITY_INFO, 4, "LOG_PRIORITY_INFO");
}

static void test_symbols(void) {
    CHECK(lx_sdl3_sym(NULL) == NULL, "NULL symbol returns NULL");
    CHECK(lx_sdl3_sym("SDL_DefinitelyNotAFunction") == NULL, "unknown symbol returns NULL");
    CHECK(lx_sdl3_sym("SDL_GL_LoadLibary") == NULL, "misspelled symbol returns NULL");
    int miss = 0;
    for (size_t i = 0; i < sizeof minecraft_functions / sizeof *minecraft_functions; i++) {
        if (!lx_sdl3_sym(minecraft_functions[i])) {
            printf("FAIL: missing Minecraft 26.4.1 SDL symbol %s\n", minecraft_functions[i]);
            miss++;
        }
    }
    CHECK_EQ(miss, 0, "all Minecraft 26.4.1 SDL functions resolve");
    miss = 0;
    for (size_t i = 0; i < sizeof used_module_functions / sizeof *used_module_functions; i++) {
        if (!lx_sdl3_sym(used_module_functions[i])) {
            printf("FAIL: missing used lwjgl-sdl module symbol %s\n", used_module_functions[i]);
            miss++;
        }
    }
    CHECK_EQ(miss, 0, "all 389 eagerly resolved lwjgl-sdl functions resolve");
}

static void test_behavior(void) {
    const char *(*get_platform)(void) = lx_sdl3_sym("SDL_GetPlatform");
    const char *(*get_driver)(void) = lx_sdl3_sym("SDL_GetCurrentVideoDriver");
    bool (*init_fn)(uint32_t) = lx_sdl3_sym("SDL_Init");
    void (*quit_fn)(void) = lx_sdl3_sym("SDL_Quit");
    SDL_Window *(*create_window)(const char *, int, int, uint64_t) = lx_sdl3_sym("SDL_CreateWindow");
    void (*destroy_window)(SDL_Window *) = lx_sdl3_sym("SDL_DestroyWindow");
    bool (*show_window)(SDL_Window *) = lx_sdl3_sym("SDL_ShowWindow");
    bool (*set_fullscreen)(SDL_Window *, bool) = lx_sdl3_sym("SDL_SetWindowFullscreen");
    uint64_t (*get_window_flags)(SDL_Window *) = lx_sdl3_sym("SDL_GetWindowFlags");
    bool (*get_window_position)(SDL_Window *, int *, int *) = lx_sdl3_sym("SDL_GetWindowPosition");
    bool (*get_window_size_px)(SDL_Window *, int *, int *) = lx_sdl3_sym("SDL_GetWindowSizeInPixels");
    float (*get_pixel_density)(SDL_Window *) = lx_sdl3_sym("SDL_GetWindowPixelDensity");
    SDL_Window *(*get_window_from_event)(const SDL_Event *) = lx_sdl3_sym("SDL_GetWindowFromEvent");
    uint32_t (*get_primary_display)(void) = lx_sdl3_sym("SDL_GetPrimaryDisplay");
    uint32_t *(*get_displays)(int *) = lx_sdl3_sym("SDL_GetDisplays");
    uint32_t (*get_display_for_window)(SDL_Window *) = lx_sdl3_sym("SDL_GetDisplayForWindow");
    const char *(*get_display_name)(uint32_t) = lx_sdl3_sym("SDL_GetDisplayName");
    bool (*get_display_bounds)(uint32_t, SDL_Rect *) = lx_sdl3_sym("SDL_GetDisplayBounds");
    const SDL_DisplayMode *(*get_current_mode)(uint32_t) = lx_sdl3_sym("SDL_GetCurrentDisplayMode");
    const SDL_DisplayMode *(*get_desktop_mode)(uint32_t) = lx_sdl3_sym("SDL_GetDesktopDisplayMode");
    SDL_DisplayMode **(*get_fullscreen_modes)(uint32_t, int *) = lx_sdl3_sym("SDL_GetFullscreenDisplayModes");
    bool (*get_closest_mode)(uint32_t, int, int, float, bool, SDL_DisplayMode *) =
        lx_sdl3_sym("SDL_GetClosestFullscreenDisplayMode");
    const SDL_PixelFormatDetails *(*get_format_details)(int) = lx_sdl3_sym("SDL_GetPixelFormatDetails");
    void (*free_fn)(void *) = lx_sdl3_sym("SDL_free");

    bool (*gl_load)(const char *) = lx_sdl3_sym("SDL_GL_LoadLibrary");
    bool (*gl_set_attr)(int, int) = lx_sdl3_sym("SDL_GL_SetAttribute");
    bool (*gl_get_attr)(int, int *) = lx_sdl3_sym("SDL_GL_GetAttribute");
    void *(*gl_create_context)(SDL_Window *) = lx_sdl3_sym("SDL_GL_CreateContext");
    bool (*gl_make_current)(SDL_Window *, void *) = lx_sdl3_sym("SDL_GL_MakeCurrent");
    bool (*gl_set_swap)(int) = lx_sdl3_sym("SDL_GL_SetSwapInterval");
    bool (*gl_swap)(SDL_Window *) = lx_sdl3_sym("SDL_GL_SwapWindow");
    bool (*gl_destroy_context)(void *) = lx_sdl3_sym("SDL_GL_DestroyContext");
    void *(*gl_get_proc)(const char *) = lx_sdl3_sym("SDL_GL_GetProcAddress");

    bool (*vk_load)(const char *) = lx_sdl3_sym("SDL_Vulkan_LoadLibrary");
    const char *const *(*vk_exts)(uint32_t *) = lx_sdl3_sym("SDL_Vulkan_GetInstanceExtensions");
    bool (*vk_create_surface)(SDL_Window *, void *, const void *, uint64_t *) = lx_sdl3_sym("SDL_Vulkan_CreateSurface");
    bool (*vk_present_support)(void *, void *, uint32_t) = lx_sdl3_sym("SDL_Vulkan_GetPresentationSupport");
    const char *(*get_error)(void) = lx_sdl3_sym("SDL_GetError");
    bool (*clear_error)(void) = lx_sdl3_sym("SDL_ClearError");

    bool (*push_event)(const SDL_Event *) = lx_sdl3_sym("SDL_PushEvent");
    bool (*poll_event)(SDL_Event *) = lx_sdl3_sym("SDL_PollEvent");
    bool (*has_event)(uint32_t) = lx_sdl3_sym("SDL_HasEvent");
    void (*flush_events)(uint32_t, uint32_t) = lx_sdl3_sym("SDL_FlushEvents");
    void (*flush_event)(uint32_t) = lx_sdl3_sym("SDL_FlushEvent");
    void (*pump_events)(void) = lx_sdl3_sym("SDL_PumpEvents");

    uint32_t (*get_key_from_scancode)(int, uint16_t, bool) = lx_sdl3_sym("SDL_GetKeyFromScancode");
    uint16_t (*get_mod_state)(void) = lx_sdl3_sym("SDL_GetModState");
    const char *(*get_key_name)(uint32_t) = lx_sdl3_sym("SDL_GetKeyName");
    const bool *(*get_keyboard_state)(int *) = lx_sdl3_sym("SDL_GetKeyboardState");
    uint32_t (*get_mouse_state)(float *, float *) = lx_sdl3_sym("SDL_GetMouseState");
    uint32_t (*get_global_mouse_state)(float *, float *) = lx_sdl3_sym("SDL_GetGlobalMouseState");
    bool (*show_cursor)(void) = lx_sdl3_sym("SDL_ShowCursor");
    bool (*hide_cursor)(void) = lx_sdl3_sym("SDL_HideCursor");
    bool (*cursor_visible)(void) = lx_sdl3_sym("SDL_CursorVisible");
    void *(*create_system_cursor)(int) = lx_sdl3_sym("SDL_CreateSystemCursor");
    void *(*get_default_cursor)(void) = lx_sdl3_sym("SDL_GetDefaultCursor");
    bool (*set_cursor)(void *) = lx_sdl3_sym("SDL_SetCursor");
    bool (*set_window_relative_mouse)(SDL_Window *, bool) = lx_sdl3_sym("SDL_SetWindowRelativeMouseMode");
    void (*warp_mouse)(SDL_Window *, float, float) = lx_sdl3_sym("SDL_WarpMouseInWindow");

    bool (*set_clipboard)(const char *) = lx_sdl3_sym("SDL_SetClipboardText");
    char *(*get_clipboard)(void) = lx_sdl3_sym("SDL_GetClipboardText");
    SDL_Surface *(*create_surface)(int, int, int, void *, int) = lx_sdl3_sym("SDL_CreateSurfaceFrom");
    void (*destroy_surface)(SDL_Surface *) = lx_sdl3_sym("SDL_DestroySurface");
    bool (*add_alt_image)(SDL_Surface *, SDL_Surface *) = lx_sdl3_sym("SDL_AddSurfaceAlternateImage");
    uint64_t (*get_ticks_ns)(void) = lx_sdl3_sym("SDL_GetTicksNS");

    CHECK(get_platform && get_driver && init_fn && quit_fn, "core function pointers");
    CHECK_EQ(strcmp(get_platform(), "Linux"), 0, "SDL_GetPlatform");
    CHECK_EQ(strcmp(get_driver(), "horizon"), 0, "SDL_GetCurrentVideoDriver");

    CHECK(init_fn(SDL_INIT_VIDEO), "SDL_Init");
    // Displays.
    CHECK_EQ(get_primary_display(), 1u, "primary display");
    int display_count = 0;
    uint32_t *displays = get_displays(&display_count);
    CHECK(displays != NULL, "SDL_GetDisplays allocates");
    CHECK_EQ(display_count, 1, "SDL_GetDisplays count");
    CHECK_EQ(displays && displays[0], 1u, "SDL_GetDisplays id");
    free_fn(displays);
    CHECK_EQ(strcmp(get_display_name(1), "Switch Display"), 0, "SDL_GetDisplayName");
    CHECK(get_display_name(99) == NULL, "invalid display name fails");
    SDL_Rect bounds = {0};
    CHECK(get_display_bounds(1, &bounds), "SDL_GetDisplayBounds");
    CHECK(bounds.w > 0 && bounds.h > 0, "display bounds positive");
    const SDL_DisplayMode *cm = get_current_mode(1);
    const SDL_DisplayMode *dm = get_desktop_mode(1);
    CHECK(cm && dm, "current/desktop display mode");
    if (cm) CHECK_EQ(cm->format, SDL_PIXELFORMAT_XRGB8888, "display mode format");
    const SDL_PixelFormatDetails *fd = get_format_details(cm->format);
    CHECK(fd != NULL, "SDL_GetPixelFormatDetails");
    if (fd) {
        CHECK_EQ(fd->bits_per_pixel, 32, "format bits per pixel");
        CHECK_EQ(fd->bytes_per_pixel, 4, "format bytes per pixel");
        CHECK(fd->Rbits >= 8 && fd->Gbits >= 8 && fd->Bbits >= 8, "format RGB bits");
    }
    int mode_count = 0;
    SDL_DisplayMode **modes = get_fullscreen_modes(1, &mode_count);
    CHECK(modes != NULL && mode_count == 1 && modes[0] != NULL &&
          modes[0]->format == SDL_PIXELFORMAT_XRGB8888 && modes[0]->w > 0 && modes[0]->h > 0,
          "SDL_GetFullscreenDisplayModes");
    free_fn(modes);
    SDL_DisplayMode closest = {0};
    CHECK(get_closest_mode(1, 1920, 1080, 60.0f, true, &closest), "closest fullscreen mode");
    CHECK_EQ(closest.format, SDL_PIXELFORMAT_XRGB8888, "closest mode format");

    // Window and GL context.
    SDL_Window *win = create_window("host-test", 640, 360, SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_OPENGL);
    CHECK(win != NULL, "SDL_CreateWindow");
    CHECK(show_window(win), "SDL_ShowWindow");
    CHECK_EQ(get_window_flags(win) & SDL_WINDOW_HIDDEN, 0ULL, "ShowWindow clears hidden");
    CHECK_EQ(get_window_flags(win) & SDL_WINDOW_OPENGL, SDL_WINDOW_OPENGL, "window has OPENGL flag");
    CHECK_EQ(get_window_flags(win) & SDL_WINDOW_FULLSCREEN, 0ULL, "window initially windowed");
    CHECK(set_fullscreen(win, true), "enter fullscreen");
    CHECK_EQ(get_window_flags(win) & SDL_WINDOW_FULLSCREEN, SDL_WINDOW_FULLSCREEN, "fullscreen flag set");
    CHECK(set_fullscreen(win, false), "leave fullscreen");
    CHECK_EQ(get_window_flags(win) & SDL_WINDOW_FULLSCREEN, 0ULL, "fullscreen flag cleared");
    int wx = -1, wy = -1, ww = 0, wh = 0;
    CHECK(get_window_position(win, &wx, &wy), "SDL_GetWindowPosition succeeds");
    CHECK_EQ(wx, 0, "window x");
    CHECK_EQ(wy, 0, "window y");
    CHECK(get_window_size_px(win, &ww, &wh), "SDL_GetWindowSizeInPixels");
    CHECK_EQ(ww, 640, "window pixel width");
    CHECK_EQ(wh, 360, "window pixel height");
    CHECK(get_pixel_density(win) == 1.0f, "SDL_GetWindowPixelDensity");
    CHECK_EQ(get_display_for_window(win), 1u, "SDL_GetDisplayForWindow");
    SDL_Event wev;
    memset(&wev, 0, sizeof wev);
    wev.type = SDL_EVENT_WINDOW_RESIZED;
    wev.window.type = SDL_EVENT_WINDOW_RESIZED;
    wev.window.windowID = 1;
    CHECK(get_window_from_event(&wev) == win, "SDL_GetWindowFromEvent");

    CHECK(gl_load(NULL), "SDL_GL_LoadLibrary");
    CHECK(gl_set_attr(17, 3), "set GL major");
    CHECK(gl_set_attr(18, 3), "set GL minor");
    CHECK(gl_set_attr(20, 1), "set GL profile core");
    CHECK(gl_set_attr(19, 2), "set GL forward-compatible");
    CHECK(gl_set_attr(22, 1), "set GL srgb capable");
    int gv = 0;
    CHECK(gl_get_attr(17, &gv) && gv == 3, "GL major attribute");
    CHECK(gl_get_attr(18, &gv) && gv == 3, "GL minor attribute");
    CHECK(gl_get_attr(20, &gv) && gv == 1, "GL profile attribute");
    CHECK(gl_get_proc(NULL) == NULL, "GL proc NULL");
    void *ctx = gl_create_context(win);
    CHECK(ctx != NULL, "SDL_GL_CreateContext");
    CHECK(gl_make_current(win, ctx), "SDL_GL_MakeCurrent");
    CHECK(gl_set_swap(1), "SDL_GL_SetSwapInterval");
    CHECK(gl_swap(win), "SDL_GL_SwapWindow");
    CHECK(gl_destroy_context(ctx), "SDL_GL_DestroyContext");

    // Vulkan must probe as unavailable so Minecraft falls back to OpenGL.
    CHECK(!vk_load(NULL), "Vulkan LoadLibrary reports unavailable");
    CHECK(strstr(get_error(), "Vulkan WSI disabled") != NULL, "Vulkan error text");
    uint32_t vk_ext_count = 0;
    CHECK(vk_exts(&vk_ext_count) == NULL && vk_ext_count == 0, "Vulkan instance extensions NULL");
    uint64_t surface = 99;
    CHECK(!vk_create_surface(win, NULL, NULL, &surface) && surface == 0, "Vulkan CreateSurface fails");
    CHECK(!vk_present_support(NULL, NULL, 0), "Vulkan presentation support false");
    clear_error();
    CHECK_EQ(get_error()[0], 0, "SDL_ClearError clears error");

    // Input helpers.
    CHECK_EQ(get_key_from_scancode(SDL_SCANCODE_A, 0, false), (uint32_t)SDLK_A, "KeyFromScancode A");
    CHECK_EQ(get_key_from_scancode(SDL_SCANCODE_RETURN, 0, false), (uint32_t)SDLK_RETURN, "KeyFromScancode Return");
    CHECK_EQ(get_key_from_scancode(SDL_SCANCODE_F1, 0, false), (uint32_t)SDLK_F1, "KeyFromScancode F1");
    CHECK_EQ(get_mod_state(), 0, "initial mod state");
    CHECK_EQ(strcmp(get_key_name(SDLK_A), "A"), 0, "GetKeyName A");
    CHECK_EQ(strcmp(get_key_name(SDLK_RETURN), "Return"), 0, "GetKeyName Return");
    int numkeys = 0;
    const bool *keys = get_keyboard_state(&numkeys);
    CHECK(keys != NULL && numkeys == SDL_SCANCODE_COUNT, "SDL_GetKeyboardState");
    float mx = 0, my = 0;
    CHECK_EQ(get_mouse_state(&mx, &my), 0u, "initial mouse state");
    CHECK_EQ(get_global_mouse_state(&mx, &my), 0u, "initial global mouse state");
    CHECK(show_cursor() && cursor_visible(), "ShowCursor");
    CHECK(hide_cursor() && !cursor_visible(), "HideCursor");
    CHECK(show_cursor(), "ShowCursor again");
    void *cur = create_system_cursor(0);
    CHECK(cur != NULL, "SDL_CreateSystemCursor");
    CHECK(get_default_cursor() != NULL, "SDL_GetDefaultCursor");
    CHECK(set_cursor(cur), "SDL_SetCursor");
    CHECK(set_window_relative_mouse(win, true), "relative mouse mode on");
    CHECK_EQ(get_window_flags(win) & SDL_WINDOW_MOUSE_RELATIVE_MODE, SDL_WINDOW_MOUSE_RELATIVE_MODE, "relative mouse flag");
    CHECK(set_window_relative_mouse(win, false), "relative mouse mode off");
    warp_mouse(win, 12.5f, 34.5f);
    get_mouse_state(&mx, &my);
    CHECK(mx == 12.5f && my == 34.5f, "SDL_WarpMouseInWindow updates position");

    // Drain the window shown/focus events emitted by SDL_ShowWindow above.
    flush_events(SDL_EVENT_WINDOW_SHOWN, SDL_EVENT_WINDOW_FOCUS_GAINED);

    // Event queue.
    SDL_Event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = SDL_EVENT_KEY_DOWN;
    ev.key.type = SDL_EVENT_KEY_DOWN;
    ev.key.scancode = SDL_SCANCODE_A;
    ev.key.key = SDLK_A;
    ev.key.down = 1;
    CHECK(push_event(&ev), "push key event");
    CHECK(has_event(SDL_EVENT_KEY_DOWN), "SDL_HasEvent");
    SDL_Event out;
    memset(&out, 0, sizeof out);
    CHECK(poll_event(&out), "SDL_PollEvent");
    CHECK_EQ(out.type, SDL_EVENT_KEY_DOWN, "polled key event type");
    CHECK_EQ(out.key.scancode, SDL_SCANCODE_A, "polled key scancode");
    CHECK_EQ(out.key.key, SDLK_A, "polled key code");
    CHECK(!poll_event(&out), "queue empty after poll");

    char dynamic_text[32];
    snprintf(dynamic_text, sizeof dynamic_text, "%s", "hello");
    memset(&ev, 0, sizeof ev);
    ev.type = SDL_EVENT_TEXT_INPUT;
    ev.text.type = SDL_EVENT_TEXT_INPUT;
    ev.text.text = dynamic_text;
    CHECK(push_event(&ev), "push text input event");
    memset(dynamic_text, 0, sizeof dynamic_text);
    CHECK(poll_event(&out), "poll text input event");
    CHECK_EQ(out.type, SDL_EVENT_TEXT_INPUT, "text event type");
    CHECK(out.text.text != NULL && strcmp(out.text.text, "hello") == 0, "text event copied payload");
    CHECK(out.text.text != dynamic_text, "text event uses internal copy");

    memset(&ev, 0, sizeof ev);
    ev.type = SDL_EVENT_MOUSE_MOTION;
    ev.motion.type = SDL_EVENT_MOUSE_MOTION;
    push_event(&ev);
    ev.type = SDL_EVENT_KEY_DOWN;
    push_event(&ev);
    ev.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    push_event(&ev);
    flush_events(SDL_EVENT_MOUSE_MOTION, SDL_EVENT_MOUSE_MOTION);
    CHECK(!has_event(SDL_EVENT_MOUSE_MOTION), "SDL_FlushEvents removes range");
    CHECK(has_event(SDL_EVENT_KEY_DOWN) && has_event(SDL_EVENT_MOUSE_BUTTON_DOWN), "flush keeps other events");
    flush_event(SDL_EVENT_KEY_DOWN);
    CHECK(!has_event(SDL_EVENT_KEY_DOWN), "SDL_FlushEvent removes one type");
    pump_events();
    CHECK(poll_event(&out) && out.type == SDL_EVENT_MOUSE_BUTTON_DOWN, "poll remaining event");
    CHECK(!poll_event(&out), "queue drained");
    CHECK(!push_event(NULL), "push NULL event rejected");

    // Clipboard.
    CHECK(set_clipboard("horizon-clip"), "SDL_SetClipboardText");
    char *c1 = get_clipboard();
    char *c2 = get_clipboard();
    CHECK(c1 != NULL && c2 != NULL && strcmp(c1, "horizon-clip") == 0, "SDL_GetClipboardText");
    CHECK(c1 != c2, "clipboard returns fresh allocations");
    free_fn(c1);
    free_fn(c2);

    // Surfaces.
    uint32_t pixels[4] = {0};
    SDL_Surface *surf = create_surface(2, 2, SDL_PIXELFORMAT_XRGB8888, pixels, 8);
    CHECK(surf != NULL, "SDL_CreateSurfaceFrom");
    if (surf) {
        CHECK_EQ(surf->w, 2, "surface width");
        CHECK_EQ(surf->h, 2, "surface height");
        CHECK_EQ(surf->pitch, 8, "surface pitch");
        CHECK_EQ(surf->format, SDL_PIXELFORMAT_XRGB8888, "surface format");
        CHECK(surf->pixels == pixels, "surface pixels");
        CHECK_EQ(surf->refcount, 1, "surface refcount");
        CHECK(add_alt_image(surf, surf), "SDL_AddSurfaceAlternateImage");
        destroy_surface(surf);
    }

    uint64_t t1 = get_ticks_ns();
    uint64_t t2 = get_ticks_ns();
    CHECK(t2 >= t1 && t1 != 0, "SDL_GetTicksNS monotonic");

    destroy_window(win);
    quit_fn();
}

static void test_renderpearl_multi_window(void) {
    bool (*init_fn)(uint32_t) = lx_sdl3_sym("SDL_Init");
    void (*quit_fn)(void) = lx_sdl3_sym("SDL_Quit");
    SDL_Window *(*create_window)(const char *, int, int, uint64_t) = lx_sdl3_sym("SDL_CreateWindow");
    void (*destroy_window)(SDL_Window *) = lx_sdl3_sym("SDL_DestroyWindow");
    uint64_t (*get_window_flags)(SDL_Window *) = lx_sdl3_sym("SDL_GetWindowFlags");
    void *(*gl_create_context)(SDL_Window *) = lx_sdl3_sym("SDL_GL_CreateContext");
    bool (*gl_make_current)(SDL_Window *, void *) = lx_sdl3_sym("SDL_GL_MakeCurrent");
    bool (*gl_swap)(SDL_Window *) = lx_sdl3_sym("SDL_GL_SwapWindow");
    bool (*gl_destroy_context)(void *) = lx_sdl3_sym("SDL_GL_DestroyContext");

    CHECK(init_fn && quit_fn && create_window && destroy_window && get_window_flags &&
          gl_create_context && gl_make_current && gl_swap && gl_destroy_context,
          "multi-window SDL symbols");
    CHECK(init_fn(SDL_INIT_VIDEO), "multi-window SDL_Init");

    SDL_Window *w1 = create_window("Hidden Utility", 320, 480, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    void *c1 = gl_create_context(w1);
    SDL_Window *w2 = create_window("Hidden Test", 320, 480, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    void *c2 = gl_create_context(w2);
    CHECK(w1 != NULL && w2 != NULL && w1 != w2 && c1 != NULL && c2 != NULL && c1 != c2,
          "RenderPearl hidden utility/test windows and GL contexts are distinct");
    CHECK_EQ(get_window_flags(w1) & SDL_WINDOW_HIDDEN, SDL_WINDOW_HIDDEN, "hidden utility stays hidden");
    CHECK_EQ(get_window_flags(w1) & SDL_WINDOW_INPUT_FOCUS, 0ULL, "hidden window has no input focus");
    CHECK_EQ(get_window_flags(w2) & SDL_WINDOW_INPUT_FOCUS, 0ULL, "hidden test window has no input focus");

    CHECK(gl_destroy_context(c2), "destroy hidden test GL context");
    destroy_window(w2);

    SDL_Window *w3 = create_window("Minecraft 26.4.1", 1280, 720, SDL_WINDOW_OPENGL);
    void *c3 = gl_create_context(w3);
    CHECK(w3 != NULL && c3 != NULL && c3 != c1, "main window gets a fresh GL context handle");
    CHECK_EQ(get_window_flags(w3) & SDL_WINDOW_HIDDEN, 0ULL, "main window is visible");
    CHECK_EQ(get_window_flags(w3) & (SDL_WINDOW_OPENGL | SDL_WINDOW_INPUT_FOCUS | SDL_WINDOW_MOUSE_FOCUS),
             SDL_WINDOW_OPENGL | SDL_WINDOW_INPUT_FOCUS | SDL_WINDOW_MOUSE_FOCUS,
             "visible window exposes OpenGL and focus flags");
    CHECK_EQ(gl_make_current(w3, c3), true, "SDL_GL_MakeCurrent(w3, c3)");
    CHECK_EQ(gl_swap(w3), true, "SDL_GL_SwapWindow(w3)");
    CHECK_EQ(gl_make_current(w3, NULL), true, "SDL_GL_MakeCurrent(w3, NULL) keeps singleton");

    destroy_window(w3);
    CHECK(gl_destroy_context(c3), "destroy main GL context");
    CHECK(gl_destroy_context(c1), "destroy utility GL context");
    destroy_window(w1);
    quit_fn();
}

static bool (*sdl3_test_push_event)(const SDL_Event *);
static int sdl3_test_pump_calls;

static void sdl3_test_pump_motion(void) {
    sdl3_test_pump_calls++;
    SDL_Event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = SDL_EVENT_MOUSE_MOTION;
    ev.motion.type = SDL_EVENT_MOUSE_MOTION;
    if (sdl3_test_push_event) sdl3_test_push_event(&ev);
}

static void test_poll_event_pump_cycle(void) {
    bool (*init_fn)(uint32_t) = lx_sdl3_sym("SDL_Init");
    void (*quit_fn)(void) = lx_sdl3_sym("SDL_Quit");
    bool (*poll_event)(SDL_Event *) = lx_sdl3_sym("SDL_PollEvent");
    bool (*push_event)(const SDL_Event *) = lx_sdl3_sym("SDL_PushEvent");

    CHECK(init_fn && quit_fn && poll_event && push_event, "pump-cycle SDL symbols");
    CHECK(init_fn(SDL_INIT_VIDEO), "pump-cycle SDL_Init");

    sdl3_test_push_event = push_event;
    sdl3_test_pump_calls = 0;
    lx_sdl3_host_set_pump_callback(sdl3_test_pump_motion);

    SDL_Event ev;
    int iterations = 0, motions = 0;
    while (poll_event(&ev)) {
        if (ev.type == SDL_EVENT_MOUSE_MOTION) motions++;
        if (++iterations > 16) {
            CHECK(false, "while (SDL_PollEvent) terminated after draining one pump");
            break;
        }
    }
    CHECK_EQ(motions, 1, "one pump produced one motion event");
    CHECK_EQ(sdl3_test_pump_calls, 1, "first poll loop pumped exactly once");

    // Next frame must be allowed to pump again.
    CHECK(poll_event(&ev), "next frame SDL_PollEvent pumps again");
    CHECK_EQ(ev.type, SDL_EVENT_MOUSE_MOTION, "next frame motion event type");
    CHECK_EQ(sdl3_test_pump_calls, 2, "next frame pumped exactly once more");
    CHECK(!poll_event(&ev), "next frame drained after one pump");
    CHECK_EQ(sdl3_test_pump_calls, 2, "drained frame does not pump again");

    lx_sdl3_host_set_pump_callback(NULL);
    sdl3_test_push_event = NULL;
    quit_fn();
}

int main(void) {
    test_struct_layouts();
    test_constants();
    test_symbols();
    test_behavior();
    test_renderpearl_multi_window();
    test_poll_event_pump_cycle();
    if (failures) {
        printf("test_sdl3_abi: %d FAILURE(S)\n", failures);
        return 1;
    }
    printf("test_sdl3_abi: PASS\n");
    return 0;
}
