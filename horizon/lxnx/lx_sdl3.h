// SDL3 ABI definitions and Horizon native shim (libSDL3.so.0) lookup entry point.
// Layouts and constants match lwjgl-sdl-3.4.3-mojang / Minecraft 26.3+.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef uint32_t SDL_DisplayID;
typedef uint32_t SDL_WindowID;
typedef uint32_t SDL_PropertiesID;
typedef uint64_t SDL_WindowFlags;
typedef uint32_t SDL_Keycode;
typedef uint16_t SDL_Keymod;
typedef uint32_t SDL_MouseButtonFlags;
typedef uint32_t SDL_InitFlags;
typedef int SDL_Scancode;
typedef int SDL_PixelFormat;
typedef int SDL_GLAttr;
typedef int SDL_SystemCursor;
typedef int SDL_LogPriority;
typedef void *SDL_GLContext;
typedef struct SDL_Window SDL_Window;
typedef struct SDL_Cursor SDL_Cursor;

// Event type constants.
enum {
    SDL_EVENT_QUIT = 256,
    SDL_EVENT_TERMINATING = 257,
    SDL_EVENT_LOW_MEMORY = 258,
    SDL_EVENT_WILL_ENTER_BACKGROUND = 259,
    SDL_EVENT_DID_ENTER_BACKGROUND = 260,
    SDL_EVENT_WILL_ENTER_FOREGROUND = 261,
    SDL_EVENT_DID_ENTER_FOREGROUND = 262,
    SDL_EVENT_LOCALE_CHANGED = 263,
    SDL_EVENT_SYSTEM_THEME_CHANGED = 264,
    SDL_EVENT_DISPLAY_ORIENTATION = 337,
    SDL_EVENT_DISPLAY_ADDED = 338,
    SDL_EVENT_DISPLAY_REMOVED = 339,
    SDL_EVENT_DISPLAY_MOVED = 340,
    SDL_EVENT_DISPLAY_DESKTOP_MODE_CHANGED = 341,
    SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED = 342,
    SDL_EVENT_DISPLAY_CONTENT_SCALE_CHANGED = 343,
    SDL_EVENT_DISPLAY_USABLE_BOUNDS_CHANGED = 344,
    SDL_EVENT_WINDOW_SHOWN = 514,
    SDL_EVENT_WINDOW_HIDDEN = 515,
    SDL_EVENT_WINDOW_EXPOSED = 516,
    SDL_EVENT_WINDOW_MOVED = 517,
    SDL_EVENT_WINDOW_RESIZED = 518,
    SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED = 519,
    SDL_EVENT_WINDOW_METAL_VIEW_RESIZED = 520,
    SDL_EVENT_WINDOW_MINIMIZED = 521,
    SDL_EVENT_WINDOW_MAXIMIZED = 522,
    SDL_EVENT_WINDOW_RESTORED = 523,
    SDL_EVENT_WINDOW_MOUSE_ENTER = 524,
    SDL_EVENT_WINDOW_MOUSE_LEAVE = 525,
    SDL_EVENT_WINDOW_FOCUS_GAINED = 526,
    SDL_EVENT_WINDOW_FOCUS_LOST = 527,
    SDL_EVENT_WINDOW_CLOSE_REQUESTED = 528,
    SDL_EVENT_WINDOW_HIT_TEST = 529,
    SDL_EVENT_WINDOW_ICCPROF_CHANGED = 530,
    SDL_EVENT_WINDOW_DISPLAY_CHANGED = 531,
    SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED = 532,
    SDL_EVENT_WINDOW_SAFE_AREA_CHANGED = 533,
    SDL_EVENT_WINDOW_OCCLUDED = 534,
    SDL_EVENT_WINDOW_ENTER_FULLSCREEN = 535,
    SDL_EVENT_WINDOW_LEAVE_FULLSCREEN = 536,
    SDL_EVENT_WINDOW_DESTROYED = 537,
    SDL_EVENT_WINDOW_HDR_STATE_CHANGED = 538,
    SDL_EVENT_KEY_DOWN = 768,
    SDL_EVENT_KEY_UP = 769,
    SDL_EVENT_TEXT_EDITING = 770,
    SDL_EVENT_TEXT_INPUT = 771,
    SDL_EVENT_KEYMAP_CHANGED = 772,
    SDL_EVENT_KEYBOARD_ADDED = 773,
    SDL_EVENT_KEYBOARD_REMOVED = 774,
    SDL_EVENT_TEXT_EDITING_CANDIDATES = 775,
    SDL_EVENT_SCREEN_KEYBOARD_SHOWN = 776,
    SDL_EVENT_SCREEN_KEYBOARD_HIDDEN = 777,
    SDL_EVENT_MOUSE_MOTION = 1024,
    SDL_EVENT_MOUSE_BUTTON_DOWN = 1025,
    SDL_EVENT_MOUSE_BUTTON_UP = 1026,
    SDL_EVENT_MOUSE_WHEEL = 1027,
    SDL_EVENT_MOUSE_ADDED = 1028,
    SDL_EVENT_MOUSE_REMOVED = 1029,
    SDL_EVENT_JOYSTICK_AXIS_MOTION = 1536,
    SDL_EVENT_JOYSTICK_BALL_MOTION = 1537,
    SDL_EVENT_JOYSTICK_HAT_MOTION = 1538,
    SDL_EVENT_JOYSTICK_BUTTON_DOWN = 1539,
    SDL_EVENT_JOYSTICK_BUTTON_UP = 1540,
    SDL_EVENT_JOYSTICK_ADDED = 1541,
    SDL_EVENT_JOYSTICK_REMOVED = 1542,
    SDL_EVENT_GAMEPAD_AXIS_MOTION = 1616,
    SDL_EVENT_GAMEPAD_BUTTON_DOWN = 1617,
    SDL_EVENT_GAMEPAD_BUTTON_UP = 1618,
    SDL_EVENT_GAMEPAD_ADDED = 1619,
    SDL_EVENT_GAMEPAD_REMOVED = 1620,
    SDL_EVENT_FINGER_DOWN = 1792,
    SDL_EVENT_FINGER_UP = 1793,
    SDL_EVENT_FINGER_MOTION = 1794,
    SDL_EVENT_FINGER_CANCELED = 1795,
    SDL_EVENT_CLIPBOARD_UPDATE = 2304,
    SDL_EVENT_DROP_FILE = 4096,
    SDL_EVENT_DROP_TEXT = 4097,
    SDL_EVENT_DROP_BEGIN = 4098,
    SDL_EVENT_DROP_COMPLETE = 4099,
    SDL_EVENT_DROP_POSITION = 4100,
    SDL_EVENT_USER = 32768
};

// Window flags.
enum {
    SDL_WINDOW_FULLSCREEN = 1ULL,
    SDL_WINDOW_OPENGL = 2ULL,
    SDL_WINDOW_OCCLUDED = 4ULL,
    SDL_WINDOW_HIDDEN = 8ULL,
    SDL_WINDOW_BORDERLESS = 16ULL,
    SDL_WINDOW_RESIZABLE = 32ULL,
    SDL_WINDOW_MINIMIZED = 64ULL,
    SDL_WINDOW_MAXIMIZED = 128ULL,
    SDL_WINDOW_MOUSE_GRABBED = 256ULL,
    SDL_WINDOW_INPUT_FOCUS = 512ULL,
    SDL_WINDOW_MOUSE_FOCUS = 1024ULL,
    SDL_WINDOW_EXTERNAL = 2048ULL,
    SDL_WINDOW_MODAL = 4096ULL,
    SDL_WINDOW_HIGH_PIXEL_DENSITY = 8192ULL,
    SDL_WINDOW_MOUSE_CAPTURE = 16384ULL,
    SDL_WINDOW_MOUSE_RELATIVE_MODE = 32768ULL,
    SDL_WINDOW_ALWAYS_ON_TOP = 65536ULL,
    SDL_WINDOW_UTILITY = 131072ULL,
    SDL_WINDOW_TOOLTIP = 262144ULL,
    SDL_WINDOW_POPUP_MENU = 524288ULL,
    SDL_WINDOW_KEYBOARD_GRABBED = 1048576ULL,
    SDL_WINDOW_FILL_DOCUMENT = 2097152ULL,
    SDL_WINDOW_VULKAN = 268435456ULL,
    SDL_WINDOW_METAL = 536870912ULL,
    SDL_WINDOW_TRANSPARENT = 1073741824ULL,
    SDL_WINDOW_NOT_FOCUSABLE = 2147483648ULL,
};

// SDL_GLAttr values.
enum {
    SDL_GL_RED_SIZE = 0,
    SDL_GL_GREEN_SIZE = 1,
    SDL_GL_BLUE_SIZE = 2,
    SDL_GL_ALPHA_SIZE = 3,
    SDL_GL_BUFFER_SIZE = 4,
    SDL_GL_DOUBLEBUFFER = 5,
    SDL_GL_DEPTH_SIZE = 6,
    SDL_GL_STENCIL_SIZE = 7,
    SDL_GL_ACCUM_RED_SIZE = 8,
    SDL_GL_ACCUM_GREEN_SIZE = 9,
    SDL_GL_ACCUM_BLUE_SIZE = 10,
    SDL_GL_ACCUM_ALPHA_SIZE = 11,
    SDL_GL_STEREO = 12,
    SDL_GL_MULTISAMPLEBUFFERS = 13,
    SDL_GL_MULTISAMPLESAMPLES = 14,
    SDL_GL_ACCELERATED_VISUAL = 15,
    SDL_GL_RETAINED_BACKING = 16,
    SDL_GL_CONTEXT_MAJOR_VERSION = 17,
    SDL_GL_CONTEXT_MINOR_VERSION = 18,
    SDL_GL_CONTEXT_FLAGS = 19,
    SDL_GL_CONTEXT_PROFILE_MASK = 20,
    SDL_GL_SHARE_WITH_CURRENT_CONTEXT = 21,
    SDL_GL_FRAMEBUFFER_SRGB_CAPABLE = 22,
    SDL_GL_CONTEXT_RELEASE_BEHAVIOR = 23,
    SDL_GL_CONTEXT_RESET_NOTIFICATION = 24,
    SDL_GL_CONTEXT_NO_ERROR = 25,
    SDL_GL_FLOATBUFFERS = 26,
    SDL_GL_EGL_PLATFORM = 27,
    SDL_GL_CONTEXT_PROFILE_CORE = 1,
    SDL_GL_CONTEXT_PROFILE_COMPATIBILITY = 2,
    SDL_GL_CONTEXT_PROFILE_ES = 4,
    SDL_GL_CONTEXT_DEBUG_FLAG = 1,
    SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG = 2,
    SDL_GL_CONTEXT_ROBUST_ACCESS_FLAG = 4,
    SDL_GL_CONTEXT_RESET_ISOLATION_FLAG = 8,
    SDL_GL_CONTEXT_RELEASE_BEHAVIOR_NONE = 0,
    SDL_GL_CONTEXT_RELEASE_BEHAVIOR_FLUSH = 1,
    SDL_GL_CONTEXT_RESET_NO_NOTIFICATION = 0,
    SDL_GL_CONTEXT_RESET_LOSE_CONTEXT = 1
};

// Key modifiers.
enum {
    SDL_KMOD_NONE = 0,
    SDL_KMOD_LSHIFT = 1,
    SDL_KMOD_RSHIFT = 2,
    SDL_KMOD_LEVEL5 = 4,
    SDL_KMOD_LCTRL = 64,
    SDL_KMOD_RCTRL = 128,
    SDL_KMOD_LALT = 256,
    SDL_KMOD_RALT = 512,
    SDL_KMOD_LGUI = 1024,
    SDL_KMOD_RGUI = 2048,
    SDL_KMOD_NUM = 4096,
    SDL_KMOD_CAPS = 8192,
    SDL_KMOD_MODE = 16384,
    SDL_KMOD_SCROLL = 32768,
    SDL_KMOD_CTRL = 192,
    SDL_KMOD_SHIFT = 3,
    SDL_KMOD_ALT = 768,
    SDL_KMOD_GUI = 3072
};

// Mouse buttons and masks.
enum {
    SDL_BUTTON_LEFT = 1,
    SDL_BUTTON_MIDDLE = 2,
    SDL_BUTTON_RIGHT = 3,
    SDL_BUTTON_X1 = 4,
    SDL_BUTTON_X2 = 5,
    SDL_BUTTON_LMASK = 1u << 0,
    SDL_BUTTON_MMASK = 1u << 1,
    SDL_BUTTON_RMASK = 1u << 2,
    SDL_BUTTON_X1MASK = 1u << 3,
    SDL_BUTTON_X2MASK = 1u << 4
};
#define SDL_BUTTON_MASK(x) (1u << ((x) - 1))

// Pixel formats used by window icons and display modes.
enum {
    SDL_PIXELFORMAT_UNKNOWN = 0,
    SDL_PIXELFORMAT_XRGB8888 = 370546692,
    SDL_PIXELFORMAT_RGBX8888 = 371595268,
    SDL_PIXELFORMAT_ARGB8888 = 372645892,
    SDL_PIXELFORMAT_RGBA8888 = 373694468,
    SDL_PIXELFORMAT_XBGR8888 = 374740996,
    SDL_PIXELFORMAT_BGRX8888 = 375789572,
    SDL_PIXELFORMAT_ABGR8888 = 376840196,
    SDL_PIXELFORMAT_BGRA8888 = 377888772
};

// Init flags.
enum {
    SDL_INIT_AUDIO = 16,
    SDL_INIT_VIDEO = 32,
    SDL_INIT_JOYSTICK = 512,
    SDL_INIT_HAPTIC = 4096,
    SDL_INIT_GAMEPAD = 8192,
    SDL_INIT_EVENTS = 16384,
    SDL_INIT_SENSOR = 32768,
    SDL_INIT_CAMERA = 65536
};

// Log priorities / categories.
enum {
    SDL_LOG_PRIORITY_INVALID = 0,
    SDL_LOG_PRIORITY_TRACE = 1,
    SDL_LOG_PRIORITY_VERBOSE = 2,
    SDL_LOG_PRIORITY_DEBUG = 3,
    SDL_LOG_PRIORITY_INFO = 4,
    SDL_LOG_PRIORITY_WARN = 5,
    SDL_LOG_PRIORITY_ERROR = 6,
    SDL_LOG_PRIORITY_CRITICAL = 7
};

// Scancode values (USB HID usage page 0x07 order).
enum {
    SDL_SCANCODE_UNKNOWN = 0,
    SDL_SCANCODE_A = 4, SDL_SCANCODE_B = 5, SDL_SCANCODE_C = 6, SDL_SCANCODE_D = 7,
    SDL_SCANCODE_E = 8, SDL_SCANCODE_F = 9, SDL_SCANCODE_G = 10, SDL_SCANCODE_H = 11,
    SDL_SCANCODE_I = 12, SDL_SCANCODE_J = 13, SDL_SCANCODE_K = 14, SDL_SCANCODE_L = 15,
    SDL_SCANCODE_M = 16, SDL_SCANCODE_N = 17, SDL_SCANCODE_O = 18, SDL_SCANCODE_P = 19,
    SDL_SCANCODE_Q = 20, SDL_SCANCODE_R = 21, SDL_SCANCODE_S = 22, SDL_SCANCODE_T = 23,
    SDL_SCANCODE_U = 24, SDL_SCANCODE_V = 25, SDL_SCANCODE_W = 26, SDL_SCANCODE_X = 27,
    SDL_SCANCODE_Y = 28, SDL_SCANCODE_Z = 29,
    SDL_SCANCODE_1 = 30, SDL_SCANCODE_2 = 31, SDL_SCANCODE_3 = 32, SDL_SCANCODE_4 = 33,
    SDL_SCANCODE_5 = 34, SDL_SCANCODE_6 = 35, SDL_SCANCODE_7 = 36, SDL_SCANCODE_8 = 37,
    SDL_SCANCODE_9 = 38, SDL_SCANCODE_0 = 39,
    SDL_SCANCODE_RETURN = 40, SDL_SCANCODE_ESCAPE = 41, SDL_SCANCODE_BACKSPACE = 42,
    SDL_SCANCODE_TAB = 43, SDL_SCANCODE_SPACE = 44, SDL_SCANCODE_MINUS = 45,
    SDL_SCANCODE_EQUALS = 46, SDL_SCANCODE_LEFTBRACKET = 47, SDL_SCANCODE_RIGHTBRACKET = 48,
    SDL_SCANCODE_BACKSLASH = 49, SDL_SCANCODE_NONUSHASH = 50, SDL_SCANCODE_SEMICOLON = 51,
    SDL_SCANCODE_APOSTROPHE = 52, SDL_SCANCODE_GRAVE = 53, SDL_SCANCODE_COMMA = 54,
    SDL_SCANCODE_PERIOD = 55, SDL_SCANCODE_SLASH = 56, SDL_SCANCODE_CAPSLOCK = 57,
    SDL_SCANCODE_F1 = 58, SDL_SCANCODE_F2 = 59, SDL_SCANCODE_F3 = 60, SDL_SCANCODE_F4 = 61,
    SDL_SCANCODE_F5 = 62, SDL_SCANCODE_F6 = 63, SDL_SCANCODE_F7 = 64, SDL_SCANCODE_F8 = 65,
    SDL_SCANCODE_F9 = 66, SDL_SCANCODE_F10 = 67, SDL_SCANCODE_F11 = 68, SDL_SCANCODE_F12 = 69,
    SDL_SCANCODE_PRINTSCREEN = 70, SDL_SCANCODE_SCROLLLOCK = 71, SDL_SCANCODE_PAUSE = 72,
    SDL_SCANCODE_INSERT = 73, SDL_SCANCODE_HOME = 74, SDL_SCANCODE_PAGEUP = 75,
    SDL_SCANCODE_DELETE = 76, SDL_SCANCODE_END = 77, SDL_SCANCODE_PAGEDOWN = 78,
    SDL_SCANCODE_RIGHT = 79, SDL_SCANCODE_LEFT = 80, SDL_SCANCODE_DOWN = 81,
    SDL_SCANCODE_UP = 82,
    SDL_SCANCODE_LCTRL = 224, SDL_SCANCODE_LSHIFT = 225, SDL_SCANCODE_LALT = 226,
    SDL_SCANCODE_LGUI = 227, SDL_SCANCODE_RCTRL = 228, SDL_SCANCODE_RSHIFT = 229,
    SDL_SCANCODE_RALT = 230, SDL_SCANCODE_RGUI = 231, SDL_SCANCODE_MODE = 257,
    SDL_SCANCODE_COUNT = 512
};

// Keycodes and scancode conversion mask.
enum {
    SDLK_UNKNOWN = 0,
    SDLK_RETURN = 13,
    SDLK_ESCAPE = 27,
    SDLK_BACKSPACE = 8,
    SDLK_TAB = 9,
    SDLK_SPACE = 32,
    SDLK_DELETE = 127,
    SDLK_A = 97, SDLK_B = 98, SDLK_C = 99, SDLK_D = 100, SDLK_E = 101,
    SDLK_F = 102, SDLK_G = 103, SDLK_H = 104, SDLK_I = 105, SDLK_J = 106,
    SDLK_K = 107, SDLK_L = 108, SDLK_M = 109, SDLK_N = 110, SDLK_O = 111,
    SDLK_P = 112, SDLK_Q = 113, SDLK_R = 114, SDLK_S = 115, SDLK_T = 116,
    SDLK_U = 117, SDLK_V = 118, SDLK_W = 119, SDLK_X = 120, SDLK_Y = 121, SDLK_Z = 122,
    SDLK_SCANCODE_MASK = 1073741824,
    SDLK_EXTENDED_MASK = 536870912,
    SDLK_CAPSLOCK = 1073741881,
    SDLK_F1 = 1073741882, SDLK_F2 = 1073741883, SDLK_F3 = 1073741884,
    SDLK_F4 = 1073741885, SDLK_F5 = 1073741886, SDLK_F6 = 1073741887,
    SDLK_F7 = 1073741888, SDLK_F8 = 1073741889, SDLK_F9 = 1073741890,
    SDLK_F10 = 1073741891, SDLK_F11 = 1073741892, SDLK_F12 = 1073741893,
    SDLK_PRINTSCREEN = 1073741894, SDLK_SCROLLLOCK = 1073741895,
    SDLK_PAUSE = 1073741896, SDLK_INSERT = 1073741897, SDLK_HOME = 1073741898,
    SDLK_PAGEUP = 1073741899, SDLK_END = 1073741901, SDLK_PAGEDOWN = 1073741902,
    SDLK_RIGHT = 1073741903, SDLK_LEFT = 1073741904, SDLK_DOWN = 1073741905,
    SDLK_UP = 1073741906,
    SDLK_LCTRL = 1073742048, SDLK_LSHIFT = 1073742049, SDLK_LALT = 1073742050,
    SDLK_LGUI = 1073742051, SDLK_RCTRL = 1073742052, SDLK_RSHIFT = 1073742053,
    SDLK_RALT = 1073742054, SDLK_RGUI = 1073742055
};

// Event structures (verified from lwjgl-sdl-3.4.3-mojang class initializers).
typedef struct {
    uint32_t type;
    uint32_t reserved;
    uint64_t timestamp;
} SDL_CommonEvent;

typedef struct {
    uint32_t type;
    uint32_t reserved;
    uint64_t timestamp;
    SDL_WindowID windowID;
    int32_t data1;
    int32_t data2;
} SDL_WindowEvent;

typedef struct {
    uint32_t type;
    uint32_t reserved;
    uint64_t timestamp;
    SDL_DisplayID displayID;
    int32_t data1;
    int32_t data2;
} SDL_DisplayEvent;

typedef struct {
    uint32_t type;
    uint32_t reserved;
    uint64_t timestamp;
    SDL_WindowID windowID;
    uint32_t which;
    int32_t scancode;
    int32_t key;
    uint16_t mod;
    uint16_t raw;
    uint8_t down;
    uint8_t repeat;
} SDL_KeyboardEvent;

typedef struct {
    uint32_t type;
    uint32_t reserved;
    uint64_t timestamp;
    SDL_WindowID windowID;
    uint32_t which;
    SDL_MouseButtonFlags state;
    float x;
    float y;
    float xrel;
    float yrel;
} SDL_MouseMotionEvent;

typedef struct {
    uint32_t type;
    uint32_t reserved;
    uint64_t timestamp;
    SDL_WindowID windowID;
    uint32_t which;
    uint8_t button;
    uint8_t down;
    uint8_t clicks;
    uint8_t padding;
    float x;
    float y;
} SDL_MouseButtonEvent;

typedef struct {
    uint32_t type;
    uint32_t reserved;
    uint64_t timestamp;
    SDL_WindowID windowID;
    uint32_t which;
    float x;
    float y;
    int32_t direction;
    float mouse_x;
    float mouse_y;
    int32_t integer_x;
    int32_t integer_y;
} SDL_MouseWheelEvent;

typedef struct {
    uint32_t type;
    uint32_t reserved;
    uint64_t timestamp;
    SDL_WindowID windowID;
    const char *text;
} SDL_TextInputEvent;

typedef struct {
    uint32_t type;
    uint32_t reserved;
    uint64_t timestamp;
    SDL_WindowID windowID;
    const char *text;
    int32_t start;
    int32_t length;
} SDL_TextEditingEvent;

typedef struct {
    uint32_t type;
    uint32_t reserved;
    uint64_t timestamp;
    SDL_WindowID windowID;
    float x;
    float y;
    const char *source;
    const char *data;
} SDL_DropEvent;

typedef struct {
    uint32_t type;
    uint32_t reserved;
    uint64_t timestamp;
} SDL_GenericEvent;

typedef struct {
    SDL_DisplayID displayID;
    int32_t format;
    int32_t w;
    int32_t h;
    float pixel_density;
    float refresh_rate;
    int32_t refresh_rate_numerator;
    int32_t refresh_rate_denominator;
    void *internal;
} SDL_DisplayMode;

typedef struct {
    int32_t x;
    int32_t y;
    int32_t w;
    int32_t h;
} SDL_Rect;

typedef struct SDL_Surface {
    uint32_t flags;
    int32_t format;
    int32_t w;
    int32_t h;
    int32_t pitch;
    void *pixels;
    int32_t refcount;
    void *reserved;
} SDL_Surface;

typedef struct {
    int32_t format;
    uint8_t bits_per_pixel;
    uint8_t bytes_per_pixel;
    uint8_t padding[2];
    uint32_t Rmask;
    uint32_t Gmask;
    uint32_t Bmask;
    uint32_t Amask;
    uint8_t Rbits;
    uint8_t Gbits;
    uint8_t Bbits;
    uint8_t Abits;
    uint8_t Rshift;
    uint8_t Gshift;
    uint8_t Bshift;
    uint8_t Ashift;
} SDL_PixelFormatDetails;

typedef union SDL_Event {
    uint32_t type;
    SDL_CommonEvent common;
    SDL_DisplayEvent display;
    SDL_WindowEvent window;
    SDL_GenericEvent kdevice;
    SDL_KeyboardEvent key;
    SDL_TextEditingEvent edit;
    SDL_GenericEvent edit_candidates;
    SDL_TextInputEvent text;
    SDL_GenericEvent mdevice;
    SDL_MouseMotionEvent motion;
    SDL_MouseButtonEvent button;
    SDL_MouseWheelEvent wheel;
    SDL_GenericEvent jdevice;
    SDL_GenericEvent jaxis;
    SDL_GenericEvent jball;
    SDL_GenericEvent jhat;
    SDL_GenericEvent jbutton;
    SDL_GenericEvent jbattery;
    SDL_GenericEvent gdevice;
    SDL_GenericEvent gaxis;
    SDL_GenericEvent gbutton;
    SDL_GenericEvent gtouchpad;
    SDL_GenericEvent gsensor;
    SDL_GenericEvent adevice;
    SDL_GenericEvent cdevice;
    SDL_GenericEvent sensor;
    SDL_CommonEvent quit;
    SDL_GenericEvent user;
    SDL_GenericEvent tfinger;
    SDL_GenericEvent pinch;
    SDL_GenericEvent pproximity;
    SDL_GenericEvent ptouch;
    SDL_GenericEvent pmotion;
    SDL_GenericEvent pbutton;
    SDL_GenericEvent paxis;
    SDL_GenericEvent render;
    SDL_DropEvent drop;
    SDL_GenericEvent clipboard;
    uint8_t padding[128];
} SDL_Event;

// Returns the native implementation for an SDL_* symbol, or NULL if unsupported.
void *lx_sdl3_sym(const char *name);

#if defined(LX_SDL3_HOST_TEST) || !defined(__SWITCH__)
void lx_sdl3_host_set_pump_callback(void (*fn)(void));
#endif
