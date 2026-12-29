// Native SDL3 shim for Horizon OS on top of the GLFW/EGL and Switch input backend.
// Minecraft 26.3+ resolves SDL_* through lwjgl-sdl and dlopen("libglfw.so") forwarding into lxh_dlsym().
#include "lx_sdl3.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>

#if defined(LX_SDL3_HOST_TEST) || !defined(__SWITCH__)
#define SDL3_HOST 1
#else
#define SDL3_HOST 0
#include "lx.h"
#include "lx_glfw.h"
#endif

#define SDL3_EVENT_CAPACITY 256
#define SDL3_TEXT_CAPACITY 64
#define SDL3_WINDOW_ID 1u
#define SDL3_DISPLAY_ID 1u
#define SDL3_MAX_WINDOWS 8
#define SDL3_MAX_GL_CONTEXTS 8
#define SDL3_TITLE_CAPACITY 128

struct SDL_Window {
    int in_use;
    uint32_t id;
    uint64_t order;
    char title[SDL3_TITLE_CAPACITY];
    int width;
    int height;
    SDL_WindowFlags flags;
    int fullscreen;
    int exclusive_mode;
    SDL_DisplayMode fullscreen_mode;
    int mouse_grab;
    int relative_mouse;
    int cursor_visible;
    int text_input;
    SDL_Rect text_input_area;
};

typedef struct {
    int active;
    SDL_Window *window;
} Sdl3GLContext;

typedef struct {
    SDL_Event ev;
    char text[SDL3_TEXT_CAPACITY];
} Sdl3EventSlot;

static SDL_Window sdl3_windows[SDL3_MAX_WINDOWS];
static Sdl3GLContext sdl3_gl_contexts[SDL3_MAX_GL_CONTEXTS];
static SDL_Window *sdl3_primary_window;
static uint32_t sdl3_next_window_id = 1;
static uint64_t sdl3_next_window_order = 1;
static int sdl3_initialized;
static char sdl3_error[512];
static bool sdl3_keys[SDL_SCANCODE_COUNT];
static float sdl3_mouse_x, sdl3_mouse_y;
static float sdl3_last_motion_x, sdl3_last_motion_y;
static SDL_MouseButtonFlags sdl3_mouse_mask;
static int sdl3_close_sent;
static int sdl3_pumped_cycle;
static int sdl3_cursor_shown = 1;
static char sdl3_cursor_handles[20];
static void *sdl3_current_cursor;
#if !SDL3_HOST
static void *sdl3_backend_window;
static int sdl3_backend_ready;
#else
static void (*sdl3_host_pump_callback)(void);
void lx_sdl3_host_set_pump_callback(void (*fn)(void)) { sdl3_host_pump_callback = fn; }
#endif
static char *sdl3_clipboard;
static void *sdl3_log_output;
static void *sdl3_log_userdata;
static int sdl3_log_priority = SDL_LOG_PRIORITY_INFO;
static int sdl3_gl_attrs[32] = {
    [SDL_GL_RED_SIZE] = 8, [SDL_GL_GREEN_SIZE] = 8, [SDL_GL_BLUE_SIZE] = 8,
    [SDL_GL_ALPHA_SIZE] = 8, [SDL_GL_DOUBLEBUFFER] = 1, [SDL_GL_DEPTH_SIZE] = 24,
    [SDL_GL_STENCIL_SIZE] = 8, [SDL_GL_CONTEXT_MAJOR_VERSION] = 3,
    [SDL_GL_CONTEXT_MINOR_VERSION] = 3
};

static Sdl3EventSlot sdl3_queue[SDL3_EVENT_CAPACITY];
static Sdl3EventSlot sdl3_scratch[SDL3_EVENT_CAPACITY];
static int sdl3_queue_head, sdl3_queue_tail, sdl3_queue_count;
#if !SDL3_HOST
static Mutex sdl3_queue_mu;
static inline void sdl3_q_lock(void) { mutexLock(&sdl3_queue_mu); }
static inline void sdl3_q_unlock(void) { mutexUnlock(&sdl3_queue_mu); }
#else
static inline void sdl3_q_lock(void) {}
static inline void sdl3_q_unlock(void) {}
#endif

static SDL_DisplayMode sdl3_fullscreen_mode = {
    .displayID = SDL3_DISPLAY_ID,
    .format = SDL_PIXELFORMAT_XRGB8888,
    .w = 1280,
    .h = 720,
    .pixel_density = 1.0f,
    .refresh_rate = 60.0f,
    .refresh_rate_numerator = 60,
    .refresh_rate_denominator = 1,
    .internal = NULL
};
static SDL_DisplayMode sdl3_current_mode = {
    .displayID = SDL3_DISPLAY_ID,
    .format = SDL_PIXELFORMAT_XRGB8888,
    .w = 1280,
    .h = 720,
    .pixel_density = 1.0f,
    .refresh_rate = 60.0f,
    .refresh_rate_numerator = 60,
    .refresh_rate_denominator = 1,
    .internal = NULL
};
static SDL_DisplayMode sdl3_desktop_mode = {
    .displayID = SDL3_DISPLAY_ID,
    .format = SDL_PIXELFORMAT_XRGB8888,
    .w = 1280,
    .h = 720,
    .pixel_density = 1.0f,
    .refresh_rate = 60.0f,
    .refresh_rate_numerator = 60,
    .refresh_rate_denominator = 1,
    .internal = NULL
};

static SDL_PixelFormatDetails sdl3_pixel_formats[8];
static int sdl3_pixel_formats_ready;

static void sdl3_log(const char *fmt, ...) {
#if SDL3_HOST
    (void)fmt;
#else
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    lx_logf("sdl3: %s", buf);
#endif
}

static void sdl3_set_error(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(sdl3_error, sizeof sdl3_error, fmt, ap);
    va_end(ap);
}

static void sdl3_clear_error(void) { sdl3_error[0] = 0; }

static uint64_t sdl3_ticks_ns(void) {
#if SDL3_HOST
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
#else
    return armTicksToNs(armGetSystemTick());
#endif
}

static char *sdl3_strdup(const char *s) {
    size_t n = strlen(s ? s : "") + 1;
    char *p = malloc(n);
    if (p) memcpy(p, s ? s : "", n);
    return p;
}

static void sdl3_text_pointer_set(SDL_Event *ev, const char *text) {
    if (ev->type == SDL_EVENT_TEXT_INPUT || ev->type == SDL_EVENT_TEXT_EDITING) {
        char **slot = (char **)((char *)ev + offsetof(SDL_TextInputEvent, text));
        *slot = (char *)text;
    }
}

static void sdl3_slot_copy(Sdl3EventSlot *dst, const Sdl3EventSlot *src) {
    memcpy(dst, src, sizeof *dst);
    if (dst->ev.type == SDL_EVENT_TEXT_INPUT || dst->ev.type == SDL_EVENT_TEXT_EDITING) {
        dst->text[sizeof dst->text - 1] = 0;
        sdl3_text_pointer_set(&dst->ev, dst->text);
    }
}

static bool sdl3_push_event_slot(const SDL_Event *ev, const char *text) {
    sdl3_q_lock();
    if (sdl3_queue_count >= SDL3_EVENT_CAPACITY) { sdl3_q_unlock(); return false; }
    Sdl3EventSlot *slot = &sdl3_queue[sdl3_queue_tail];
    memset(slot, 0, sizeof *slot);
    slot->ev = *ev;
    if (slot->ev.type == SDL_EVENT_TEXT_INPUT || slot->ev.type == SDL_EVENT_TEXT_EDITING) {
        const char *src = text;
        if (!src) {
            const char *const *p = (const char *const *)((const char *)ev + offsetof(SDL_TextInputEvent, text));
            src = *p;
        }
        if (src) {
            snprintf(slot->text, sizeof slot->text, "%s", src);
        } else {
            slot->text[0] = 0;
        }
        sdl3_text_pointer_set(&slot->ev, slot->text);
    }
    sdl3_queue_tail = (sdl3_queue_tail + 1) % SDL3_EVENT_CAPACITY;
    sdl3_queue_count++;
    sdl3_q_unlock();
    return true;
}

static bool sdl3_pop_event(SDL_Event *out) {
    sdl3_q_lock();
    if (sdl3_queue_count == 0) { sdl3_q_unlock(); return false; }
    Sdl3EventSlot *slot = &sdl3_queue[sdl3_queue_head];
    if (out) *out = slot->ev;
    sdl3_queue_head = (sdl3_queue_head + 1) % SDL3_EVENT_CAPACITY;
    sdl3_queue_count--;
    sdl3_q_unlock();
    return true;
}

static void sdl3_clear_events(void) {
    sdl3_q_lock();
    sdl3_queue_head = sdl3_queue_tail = sdl3_queue_count = 0;
    sdl3_q_unlock();
}

static void sdl3_flush_events_range(uint32_t min_type, uint32_t max_type) {
    if (min_type > max_type) return;
    sdl3_q_lock();
    int out = 0;
    for (int i = 0; i < sdl3_queue_count; i++) {
        Sdl3EventSlot *slot = &sdl3_queue[(sdl3_queue_head + i) % SDL3_EVENT_CAPACITY];
        if (slot->ev.type < min_type || slot->ev.type > max_type)
            sdl3_slot_copy(&sdl3_scratch[out++], slot);
    }
    for (int i = 0; i < out; i++)
        sdl3_slot_copy(&sdl3_queue[i], &sdl3_scratch[i]);
    sdl3_queue_head = 0;
    sdl3_queue_tail = out % SDL3_EVENT_CAPACITY;
    sdl3_queue_count = out;
    sdl3_q_unlock();
}

static uint32_t sdl3_primary_window_id(void) {
    return sdl3_primary_window ? sdl3_primary_window->id : SDL3_WINDOW_ID;
}

static void sdl3_push_window_event(uint32_t type, SDL_Window *window) {
    SDL_Event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = type;
    ev.window.type = type;
    ev.window.timestamp = sdl3_ticks_ns();
    ev.window.windowID = window ? window->id : sdl3_primary_window_id();
    sdl3_push_event_slot(&ev, NULL);
}

static void sdl3_push_window_size_events(SDL_Window *window, int width, int height) {
    SDL_Event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = SDL_EVENT_WINDOW_RESIZED;
    ev.window.type = ev.type;
    ev.window.timestamp = sdl3_ticks_ns();
    ev.window.windowID = window ? window->id : sdl3_primary_window_id();
    ev.window.data1 = width;
    ev.window.data2 = height;
    sdl3_push_event_slot(&ev, NULL);
    memset(&ev, 0, sizeof ev);
    ev.type = SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED;
    ev.window.type = ev.type;
    ev.window.timestamp = sdl3_ticks_ns();
    ev.window.windowID = window ? window->id : sdl3_primary_window_id();
    ev.window.data1 = width;
    ev.window.data2 = height;
    sdl3_push_event_slot(&ev, NULL);
}

static void sdl3_recompute_primary_window(void) {
    SDL_Window *visible = NULL;
    SDL_Window *any = NULL;
    for (int i = 0; i < SDL3_MAX_WINDOWS; i++) {
        SDL_Window *window = &sdl3_windows[i];
        if (!window->in_use) continue;
        if (!any || window->order > any->order) any = window;
        if (!(window->flags & SDL_WINDOW_HIDDEN) && (!visible || window->order > visible->order))
            visible = window;
    }
    sdl3_primary_window = visible ? visible : any;
}

static Sdl3GLContext *sdl3_context_slot(SDL_GLContext context) {
    if (!context) return NULL;
    for (int i = 0; i < SDL3_MAX_GL_CONTEXTS; i++) {
        if ((SDL_GLContext)&sdl3_gl_contexts[i] == context)
            return &sdl3_gl_contexts[i];
    }
    return NULL;
}

#if !SDL3_HOST
static size_t sdl3_utf8_encode(uint32_t cp, char out[5]) {
    if (cp < 0x80) {
        out[0] = (char)cp; out[1] = 0; return 1;
    }
    if (cp < 0x800) {
        out[0] = (char)(0xC0 | (cp >> 6));
        out[1] = (char)(0x80 | (cp & 0x3F));
        out[2] = 0; return 2;
    }
    if (cp < 0x10000) {
        out[0] = (char)(0xE0 | (cp >> 12));
        out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (char)(0x80 | (cp & 0x3F));
        out[3] = 0; return 3;
    }
    if (cp > 0x10FFFF) cp = 0xFFFD;
    out[0] = (char)(0xF0 | (cp >> 18));
    out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[3] = (char)(0x80 | (cp & 0x3F));
    out[4] = 0; return 4;
}

static int sdl3_scancode_from_glfw_key(int key) {
    if (key >= 65 && key <= 90) return SDL_SCANCODE_A + (key - 65);
    if (key >= 49 && key <= 57) return SDL_SCANCODE_1 + (key - 49);
    if (key == 48) return SDL_SCANCODE_0;
    if (key >= 290 && key <= 301) return SDL_SCANCODE_F1 + (key - 290);
    switch (key) {
    case 32: return SDL_SCANCODE_SPACE;
    case 256: return SDL_SCANCODE_ESCAPE;
    case 257: return SDL_SCANCODE_RETURN;
    case 258: return SDL_SCANCODE_TAB;
    case 259: return SDL_SCANCODE_BACKSPACE;
    case 260: return SDL_SCANCODE_INSERT;
    case 261: return SDL_SCANCODE_DELETE;
    case 262: return SDL_SCANCODE_RIGHT;
    case 263: return SDL_SCANCODE_LEFT;
    case 264: return SDL_SCANCODE_DOWN;
    case 265: return SDL_SCANCODE_UP;
    case 266: return SDL_SCANCODE_PAGEUP;
    case 267: return SDL_SCANCODE_PAGEDOWN;
    case 268: return SDL_SCANCODE_HOME;
    case 269: return SDL_SCANCODE_END;
    case 280: return SDL_SCANCODE_CAPSLOCK;
    case 282: return 83;   // SDL_SCANCODE_NUMLOCKCLEAR
    case 283: return SDL_SCANCODE_PRINTSCREEN;
    case 284: return SDL_SCANCODE_PAUSE;
    case 340: return SDL_SCANCODE_LSHIFT;
    case 341: return SDL_SCANCODE_LCTRL;
    case 342: return SDL_SCANCODE_LALT;
    case 343: return SDL_SCANCODE_LGUI;
    case 344: return SDL_SCANCODE_RSHIFT;
    case 345: return SDL_SCANCODE_RCTRL;
    case 346: return SDL_SCANCODE_RALT;
    case 347: return SDL_SCANCODE_RGUI;
    case 45: return SDL_SCANCODE_MINUS;
    case 61: return SDL_SCANCODE_EQUALS;
    case 91: return SDL_SCANCODE_LEFTBRACKET;
    case 93: return SDL_SCANCODE_RIGHTBRACKET;
    case 92: return SDL_SCANCODE_BACKSLASH;
    case 59: return SDL_SCANCODE_SEMICOLON;
    case 39: return SDL_SCANCODE_APOSTROPHE;
    case 96: return SDL_SCANCODE_GRAVE;
    case 44: return SDL_SCANCODE_COMMA;
    case 46: return SDL_SCANCODE_PERIOD;
    case 47: return SDL_SCANCODE_SLASH;
    default: return 0;
    }
}
#endif

static uint32_t sdl3_keycode_from_scancode(int scancode) {
    if (scancode <= 0 || scancode >= SDL_SCANCODE_COUNT) return SDLK_UNKNOWN;
    if (scancode >= SDL_SCANCODE_A && scancode <= SDL_SCANCODE_Z)
        return (uint32_t)(SDLK_A + (scancode - SDL_SCANCODE_A));
    if (scancode >= SDL_SCANCODE_1 && scancode <= SDL_SCANCODE_9)
        return (uint32_t)('1' + (scancode - SDL_SCANCODE_1));
    if (scancode == SDL_SCANCODE_0) return '0';
    switch (scancode) {
    case SDL_SCANCODE_RETURN: return SDLK_RETURN;
    case SDL_SCANCODE_ESCAPE: return SDLK_ESCAPE;
    case SDL_SCANCODE_BACKSPACE: return SDLK_BACKSPACE;
    case SDL_SCANCODE_TAB: return SDLK_TAB;
    case SDL_SCANCODE_SPACE: return SDLK_SPACE;
    case SDL_SCANCODE_MINUS: return '-';
    case SDL_SCANCODE_EQUALS: return '=';
    case SDL_SCANCODE_LEFTBRACKET: return '[';
    case SDL_SCANCODE_RIGHTBRACKET: return ']';
    case SDL_SCANCODE_BACKSLASH: return '\\';
    case SDL_SCANCODE_SEMICOLON: return ';';
    case SDL_SCANCODE_APOSTROPHE: return '\'';
    case SDL_SCANCODE_GRAVE: return '`';
    case SDL_SCANCODE_COMMA: return ',';
    case SDL_SCANCODE_PERIOD: return '.';
    case SDL_SCANCODE_SLASH: return '/';
    case SDL_SCANCODE_DELETE: return SDLK_DELETE;
    default: return (uint32_t)scancode | (uint32_t)SDLK_SCANCODE_MASK;
    }
}

static uint16_t sdl3_mod_state(void) {
    uint16_t mod = 0;
    if (sdl3_keys[SDL_SCANCODE_LSHIFT]) mod |= SDL_KMOD_LSHIFT;
    if (sdl3_keys[SDL_SCANCODE_RSHIFT]) mod |= SDL_KMOD_RSHIFT;
    if (sdl3_keys[SDL_SCANCODE_LCTRL]) mod |= SDL_KMOD_LCTRL;
    if (sdl3_keys[SDL_SCANCODE_RCTRL]) mod |= SDL_KMOD_RCTRL;
    if (sdl3_keys[SDL_SCANCODE_LALT]) mod |= SDL_KMOD_LALT;
    if (sdl3_keys[SDL_SCANCODE_RALT]) mod |= SDL_KMOD_RALT;
    if (sdl3_keys[SDL_SCANCODE_LGUI]) mod |= SDL_KMOD_LGUI;
    if (sdl3_keys[SDL_SCANCODE_RGUI]) mod |= SDL_KMOD_RGUI;
    if (sdl3_keys[SDL_SCANCODE_CAPSLOCK]) mod |= SDL_KMOD_CAPS;
    return mod;
}

static char sdl3_ascii_names[128][2];

static const char *sdl3_key_name(uint32_t key) {
    switch (key) {
    case SDLK_RETURN: return "Return";
    case SDLK_ESCAPE: return "Escape";
    case SDLK_BACKSPACE: return "Backspace";
    case SDLK_TAB: return "Tab";
    case SDLK_SPACE: return "Space";
    case SDLK_DELETE: return "Delete";
    case SDLK_CAPSLOCK: return "CapsLock";
    case SDLK_F1: return "F1";
    case SDLK_F2: return "F2";
    case SDLK_F3: return "F3";
    case SDLK_F4: return "F4";
    case SDLK_F5: return "F5";
    case SDLK_F6: return "F6";
    case SDLK_F7: return "F7";
    case SDLK_F8: return "F8";
    case SDLK_F9: return "F9";
    case SDLK_F10: return "F10";
    case SDLK_F11: return "F11";
    case SDLK_F12: return "F12";
    case SDLK_PRINTSCREEN: return "PrintScreen";
    case SDLK_SCROLLLOCK: return "ScrollLock";
    case SDLK_PAUSE: return "Pause";
    case SDLK_INSERT: return "Insert";
    case SDLK_HOME: return "Home";
    case SDLK_PAGEUP: return "PageUp";
    case SDLK_END: return "End";
    case SDLK_PAGEDOWN: return "PageDown";
    case SDLK_RIGHT: return "Right";
    case SDLK_LEFT: return "Left";
    case SDLK_DOWN: return "Down";
    case SDLK_UP: return "Up";
    case SDLK_LCTRL: return "Left Ctrl";
    case SDLK_LSHIFT: return "Left Shift";
    case SDLK_LALT: return "Left Alt";
    case SDLK_LGUI: return "Left GUI";
    case SDLK_RCTRL: return "Right Ctrl";
    case SDLK_RSHIFT: return "Right Shift";
    case SDLK_RALT: return "Right Alt";
    case SDLK_RGUI: return "Right GUI";
    default: break;
    }
    if (key >= 'a' && key <= 'z') key -= 32;
    if (key >= 32 && key < 127) {
        sdl3_ascii_names[key][0] = (char)key;
        sdl3_ascii_names[key][1] = 0;
        return sdl3_ascii_names[key];
    }
    return "Unknown";
}

static void sdl3_init_pixel_formats(void) {
    if (sdl3_pixel_formats_ready) return;
    struct { int format; uint32_t r, g, b, a; } specs[8] = {
        { SDL_PIXELFORMAT_XRGB8888, 0x00FF0000u, 0x0000FF00u, 0x000000FFu, 0x00000000u },
        { SDL_PIXELFORMAT_RGBX8888, 0xFF000000u, 0x00FF0000u, 0x0000FF00u, 0x00000000u },
        { SDL_PIXELFORMAT_ARGB8888, 0x00FF0000u, 0x0000FF00u, 0x000000FFu, 0xFF000000u },
        { SDL_PIXELFORMAT_RGBA8888, 0xFF000000u, 0x00FF0000u, 0x0000FF00u, 0x000000FFu },
        { SDL_PIXELFORMAT_XBGR8888, 0x000000FFu, 0x0000FF00u, 0x00FF0000u, 0x00000000u },
        { SDL_PIXELFORMAT_BGRX8888, 0x0000FF00u, 0x00FF0000u, 0xFF000000u, 0x00000000u },
        { SDL_PIXELFORMAT_ABGR8888, 0x000000FFu, 0x0000FF00u, 0x00FF0000u, 0xFF000000u },
        { SDL_PIXELFORMAT_BGRA8888, 0x0000FF00u, 0x00FF0000u, 0xFF000000u, 0x000000FFu }
    };
    for (int i = 0; i < 8; i++) {
        SDL_PixelFormatDetails *d = &sdl3_pixel_formats[i];
        memset(d, 0, sizeof *d);
        d->format = specs[i].format;
        d->bits_per_pixel = 32;
        d->bytes_per_pixel = 4;
        d->Rmask = specs[i].r;
        d->Gmask = specs[i].g;
        d->Bmask = specs[i].b;
        d->Amask = specs[i].a;
        d->Rshift = specs[i].r ? (uint8_t)__builtin_ctz(specs[i].r) : 0;
        d->Gshift = specs[i].g ? (uint8_t)__builtin_ctz(specs[i].g) : 0;
        d->Bshift = specs[i].b ? (uint8_t)__builtin_ctz(specs[i].b) : 0;
        d->Ashift = specs[i].a ? (uint8_t)__builtin_ctz(specs[i].a) : 0;
        uint32_t masks[4] = { specs[i].r, specs[i].g, specs[i].b, specs[i].a };
        uint8_t *bits[4] = { &d->Rbits, &d->Gbits, &d->Bbits, &d->Abits };
        for (int k = 0; k < 4; k++) {
            uint32_t m = masks[k];
            uint8_t n = 0;
            while (m) { n += (uint8_t)(m & 1u); m >>= 1; }
            *bits[k] = n;
        }
    }
    sdl3_pixel_formats_ready = 1;
}

static const SDL_PixelFormatDetails *sdl3_pixel_format_details(int format) {
    sdl3_init_pixel_formats();
    for (int i = 0; i < 8; i++)
        if (sdl3_pixel_formats[i].format == format) return &sdl3_pixel_formats[i];
    return NULL;
}

#if !SDL3_HOST
static void sdl3_key_callback(void *win, int key, int scancode, int action, int mods) {
    (void)win; (void)mods;
    int sc = (scancode > 0 && scancode < SDL_SCANCODE_COUNT)
             ? scancode : sdl3_scancode_from_glfw_key(key);
    if (sc <= 0 || sc >= SDL_SCANCODE_COUNT) return;
    bool down = action != 0;
    sdl3_keys[sc] = down;
    SDL_Event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    ev.key.type = ev.type;
    ev.key.timestamp = sdl3_ticks_ns();
    ev.key.windowID = sdl3_primary_window_id();
    ev.key.which = 1;
    ev.key.scancode = sc;
    ev.key.key = (int)sdl3_keycode_from_scancode(sc);
    ev.key.mod = sdl3_mod_state();
    ev.key.raw = (uint16_t)(scancode > 0 ? scancode : 0);
    ev.key.down = down ? 1 : 0;
    ev.key.repeat = 0;
    sdl3_push_event_slot(&ev, NULL);
}

static void sdl3_char_callback(void *win, unsigned codepoint) {
    (void)win;
    if (!sdl3_primary_window || !sdl3_primary_window->text_input) return;
    char utf8[5];
    sdl3_utf8_encode(codepoint, utf8);
    SDL_Event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = SDL_EVENT_TEXT_INPUT;
    ev.text.type = ev.type;
    ev.text.timestamp = sdl3_ticks_ns();
    ev.text.windowID = sdl3_primary_window_id();
    sdl3_push_event_slot(&ev, utf8);
}

static int sdl3_translate_mouse_button(int glfw_button) {
    if (glfw_button == 0) return SDL_BUTTON_LEFT;
    if (glfw_button == 1) return SDL_BUTTON_RIGHT;
    if (glfw_button == 2) return SDL_BUTTON_MIDDLE;
    return glfw_button + 1;
}

static void sdl3_mouse_button_callback(void *win, int button, int action, int mods) {
    (void)win; (void)mods;
    int sdl_button = sdl3_translate_mouse_button(button);
    if (sdl_button < 1 || sdl_button > 5) sdl_button = SDL_BUTTON_LEFT;
    bool down = action != 0;
    uint32_t mask = SDL_BUTTON_MASK(sdl_button);
    if (down) sdl3_mouse_mask |= mask;
    else sdl3_mouse_mask &= ~mask;
    SDL_Event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    ev.button.type = ev.type;
    ev.button.timestamp = sdl3_ticks_ns();
    ev.button.windowID = sdl3_primary_window_id();
    ev.button.which = 1;
    ev.button.button = (uint8_t)sdl_button;
    ev.button.down = down ? 1 : 0;
    ev.button.clicks = down ? 1 : 0;
    ev.button.x = sdl3_mouse_x;
    ev.button.y = sdl3_mouse_y;
    sdl3_push_event_slot(&ev, NULL);
}

static void sdl3_cursor_callback(void *win, double x, double y) {
    (void)win;
    float fx = (float)x, fy = (float)y;
    float dx = fx - sdl3_last_motion_x;
    float dy = fy - sdl3_last_motion_y;
    sdl3_mouse_x = fx; sdl3_mouse_y = fy;
    sdl3_last_motion_x = fx; sdl3_last_motion_y = fy;
    SDL_Event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = SDL_EVENT_MOUSE_MOTION;
    ev.motion.type = ev.type;
    ev.motion.timestamp = sdl3_ticks_ns();
    ev.motion.windowID = sdl3_primary_window_id();
    ev.motion.which = 1;
    ev.motion.state = sdl3_mouse_mask;
    ev.motion.x = fx;
    ev.motion.y = fy;
    ev.motion.xrel = dx;
    ev.motion.yrel = dy;
    sdl3_push_event_slot(&ev, NULL);
}

static void sdl3_scroll_callback(void *win, double xoff, double yoff) {
    (void)win;
    SDL_Event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = SDL_EVENT_MOUSE_WHEEL;
    ev.wheel.type = ev.type;
    ev.wheel.timestamp = sdl3_ticks_ns();
    ev.wheel.windowID = sdl3_primary_window_id();
    ev.wheel.which = 1;
    ev.wheel.x = (float)xoff;
    ev.wheel.y = (float)yoff;
    ev.wheel.direction = 0;
    ev.wheel.mouse_x = sdl3_mouse_x;
    ev.wheel.mouse_y = sdl3_mouse_y;
    ev.wheel.integer_x = (int32_t)xoff;
    ev.wheel.integer_y = (int32_t)yoff;
    sdl3_push_event_slot(&ev, NULL);
}

static void sdl3_size_callback(void *win, int width, int height) {
    (void)win;
    SDL_Window *primary = sdl3_primary_window;
    if (primary) {
        primary->width = width;
        primary->height = height;
    }
    SDL_Event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = SDL_EVENT_WINDOW_RESIZED;
    ev.window.type = ev.type;
    ev.window.timestamp = sdl3_ticks_ns();
    ev.window.windowID = primary ? primary->id : SDL3_WINDOW_ID;
    ev.window.data1 = width;
    ev.window.data2 = height;
    sdl3_push_event_slot(&ev, NULL);
}

static void sdl3_fbsize_callback(void *win, int width, int height) {
    (void)win;
    SDL_Event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED;
    ev.window.type = ev.type;
    ev.window.timestamp = sdl3_ticks_ns();
    ev.window.windowID = sdl3_primary_window_id();
    ev.window.data1 = width;
    ev.window.data2 = height;
    sdl3_push_event_slot(&ev, NULL);
}

static void sdl3_focus_callback(void *win, int focused) {
    (void)win;
    SDL_Window *primary = sdl3_primary_window;
    if (primary) {
        if (focused) primary->flags |= SDL_WINDOW_INPUT_FOCUS | SDL_WINDOW_MOUSE_FOCUS;
        else primary->flags &= ~(SDL_WINDOW_INPUT_FOCUS | SDL_WINDOW_MOUSE_FOCUS);
    }
    SDL_Event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = focused ? SDL_EVENT_WINDOW_FOCUS_GAINED : SDL_EVENT_WINDOW_FOCUS_LOST;
    ev.window.type = ev.type;
    ev.window.timestamp = sdl3_ticks_ns();
    ev.window.windowID = primary ? primary->id : SDL3_WINDOW_ID;
    sdl3_push_event_slot(&ev, NULL);
}

static void sdl3_close_callback(void *win) {
    (void)win;
    if (sdl3_close_sent) return;
    sdl3_close_sent = 1;
    SDL_Event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    ev.window.type = ev.type;
    ev.window.timestamp = sdl3_ticks_ns();
    ev.window.windowID = sdl3_primary_window_id();
    sdl3_push_event_slot(&ev, NULL);
}

static void sdl3_register_callbacks(void) {
    static const LxGlfwCallbacks callbacks = {
        .key = sdl3_key_callback,
        .chr = sdl3_char_callback,
        .button = sdl3_mouse_button_callback,
        .cursor = sdl3_cursor_callback,
        .scroll = sdl3_scroll_callback,
        .size = sdl3_size_callback,
        .fbsize = sdl3_fbsize_callback,
        .focus = sdl3_focus_callback,
        .close = sdl3_close_callback,
    };
    lx_glfw_backend_set_callbacks(&callbacks);
}
#endif

static void sdl3_reset_state(void) {
    memset(sdl3_windows, 0, sizeof sdl3_windows);
    memset(sdl3_gl_contexts, 0, sizeof sdl3_gl_contexts);
    sdl3_primary_window = NULL;
    sdl3_next_window_id = 1;
    sdl3_next_window_order = 1;
    sdl3_cursor_shown = 1;
    sdl3_mouse_x = sdl3_mouse_y = 0;
    sdl3_last_motion_x = sdl3_last_motion_y = 0;
    sdl3_mouse_mask = 0;
    sdl3_close_sent = 0;
    sdl3_pumped_cycle = 0;
    sdl3_current_cursor = NULL;
    memset(sdl3_keys, 0, sizeof sdl3_keys);
#if !SDL3_HOST
    sdl3_backend_window = NULL;
    sdl3_backend_ready = 0;
#endif
}

// --- Init / lifecycle / error / hints / timer ---
static bool sdl3_init(uint32_t flags) {
    (void)flags;
    if (!sdl3_initialized) {
#if !SDL3_HOST
        if (!lx_glfw_backend_init()) {
            sdl3_set_error("Failed to initialize Horizon graphics backend");
            return false;
        }
        sdl3_register_callbacks();
#endif
        sdl3_initialized = 1;
        sdl3_pumped_cycle = 0;
        if (!sdl3_clipboard) sdl3_clipboard = sdl3_strdup("");
    }
    sdl3_clear_error();
    return true;
}

static void sdl3_quit(void) {
    if (!sdl3_initialized) return;
#if !SDL3_HOST
    if (sdl3_backend_window)
        lx_glfw_backend_destroy_window(sdl3_backend_window);
    sdl3_backend_window = NULL;
    sdl3_backend_ready = 0;
    lx_glfw_backend_terminate();
#endif
    sdl3_reset_state();
    sdl3_clear_events();
    free(sdl3_clipboard);
    sdl3_clipboard = NULL;
    sdl3_initialized = 0;
}

static const char *sdl3_get_error(void) { return sdl3_error; }
static bool sdl3_clear_error_fn(void) { sdl3_clear_error(); return true; }

static bool sdl3_set_hint(const char *name, const char *value) {
    (void)name; (void)value;
    return true;
}
static bool sdl3_set_app_metadata_property(const char *name, const char *value) {
    (void)name; (void)value;
    return true;
}
static const char *sdl3_get_platform(void) { return "Linux"; }
static const char *sdl3_get_current_video_driver(void) { return "horizon"; }

static void sdl3_set_log_output_function(void *callback, void *userdata) {
    sdl3_log_output = callback;
    sdl3_log_userdata = userdata;
    (void)sdl3_log_output; (void)sdl3_log_userdata;
}
static void sdl3_set_log_priorities(int priority) { sdl3_log_priority = priority; (void)sdl3_log_priority; }

static uint64_t sdl3_get_ticks_ns(void) { return sdl3_ticks_ns(); }
static uint64_t sdl3_get_ticks(void) { return sdl3_ticks_ns() / 1000000ull; }

static void sdl3_free(void *mem) { free(mem); }

static bool sdl3_open_url(const char *url) {
    sdl3_log("OpenURL not supported: %s\n", url ? url : "(null)");
    sdl3_set_error("Opening URLs is not supported on Horizon");
    return false;
}

static bool sdl3_show_message_box(const void *data, int *buttonid) {
    (void)data; (void)buttonid;
    sdl3_log("Message box requested (not shown)\n");
    sdl3_set_error("Message boxes are not available on Horizon");
    return false;
}

static bool sdl3_show_simple_message_box(uint32_t flags, const char *title, const char *message, SDL_Window *window) {
    (void)flags; (void)window;
    sdl3_log("Message box: %s: %s\n", title ? title : "", message ? message : "");
    sdl3_set_error("Message boxes are not available on Horizon");
    return false;
}

// --- Displays and properties ---
static SDL_DisplayID sdl3_get_primary_display(void) { return SDL3_DISPLAY_ID; }

static SDL_DisplayID *sdl3_get_displays(int *count) {
    SDL_DisplayID *ids = calloc(2, sizeof *ids);
    if (!ids) {
        sdl3_set_error("Out of memory");
        if (count) *count = 0;
        return NULL;
    }
    ids[0] = SDL3_DISPLAY_ID;
    ids[1] = 0;
    if (count) *count = 1;
    return ids;
}

static SDL_DisplayID sdl3_get_display_for_window(SDL_Window *window) {
    return window ? SDL3_DISPLAY_ID : 0;
}

static const char *sdl3_get_display_name(SDL_DisplayID displayID) {
    if (displayID != SDL3_DISPLAY_ID) {
        sdl3_set_error("Invalid display ID %u", displayID);
        return NULL;
    }
    return "Switch Display";
}

static int sdl3_window_width(void) {
    return sdl3_primary_window && sdl3_primary_window->width > 0 ? sdl3_primary_window->width : 1280;
}
static int sdl3_window_height(void) {
    return sdl3_primary_window && sdl3_primary_window->height > 0 ? sdl3_primary_window->height : 720;
}

static bool sdl3_get_display_bounds(SDL_DisplayID displayID, SDL_Rect *rect) {
    if (!rect) return false;
    if (displayID != SDL3_DISPLAY_ID) {
        sdl3_set_error("Invalid display ID %u", displayID);
        return false;
    }
    rect->x = 0;
    rect->y = 0;
    rect->w = sdl3_window_width();
    rect->h = sdl3_window_height();
    return true;
}

static const SDL_DisplayMode *sdl3_get_current_display_mode(SDL_DisplayID displayID) {
    if (displayID != SDL3_DISPLAY_ID) {
        sdl3_set_error("Invalid display ID %u", displayID);
        return NULL;
    }
    return &sdl3_current_mode;
}

static const SDL_DisplayMode *sdl3_get_desktop_display_mode(SDL_DisplayID displayID) {
    if (displayID != SDL3_DISPLAY_ID) {
        sdl3_set_error("Invalid display ID %u", displayID);
        return NULL;
    }
    return &sdl3_desktop_mode;
}

static SDL_DisplayMode **sdl3_get_fullscreen_display_modes(SDL_DisplayID displayID, int *count) {
    if (count) *count = 0;
    if (displayID != SDL3_DISPLAY_ID) {
        sdl3_set_error("Invalid display ID %u", displayID);
        return NULL;
    }
    SDL_DisplayMode **modes = calloc(2, sizeof *modes);
    if (!modes) {
        sdl3_set_error("Out of memory");
        return NULL;
    }
    modes[0] = &sdl3_fullscreen_mode;
    modes[1] = NULL;
    if (count) *count = 1;
    return modes;
}

static bool sdl3_get_closest_fullscreen_display_mode(SDL_DisplayID displayID, int w, int h, float refresh_rate,
                                                     bool high_density, SDL_DisplayMode *closest) {
    (void)w; (void)h; (void)refresh_rate; (void)high_density;
    if (!closest) return false;
    if (displayID != SDL3_DISPLAY_ID) {
        sdl3_set_error("Invalid display ID %u", displayID);
        return false;
    }
    *closest = sdl3_fullscreen_mode;
    return true;
}

static uint32_t sdl3_get_window_properties(SDL_Window *window) {
    (void)window;
    return 1;
}

static void *sdl3_get_pointer_property(uint32_t props, const char *name, void *default_value) {
    (void)props; (void)name;
    return default_value;
}

// --- Window management ---
static SDL_Window *sdl3_create_window(const char *title, int w, int h, SDL_WindowFlags flags) {
    if (!sdl3_initialized && !sdl3_init(0)) return NULL;
    int slot = -1;
    for (int i = 0; i < SDL3_MAX_WINDOWS; i++) {
        if (!sdl3_windows[i].in_use) { slot = i; break; }
    }
    if (slot < 0) {
        sdl3_set_error("Too many SDL windows (max %d)", SDL3_MAX_WINDOWS);
        return NULL;
    }
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    SDL_Window *window = &sdl3_windows[slot];
    memset(window, 0, sizeof *window);
    window->in_use = 1;
    snprintf(window->title, sizeof window->title, "%s", title ? title : "");
#if SDL3_HOST
    window->width = w;
    window->height = h;
#else
    if (!sdl3_backend_ready) {
        void *backend = lx_glfw_backend_create_window(w, h, title ? title : "");
        if (!backend) {
            memset(window, 0, sizeof *window);
            sdl3_set_error("Failed to create Horizon window");
            return NULL;
        }
        sdl3_backend_window = backend;
        sdl3_backend_ready = 1;
    }
    int actual_w = lx_glfw_backend_width();
    int actual_h = lx_glfw_backend_height();
    if (actual_w <= 0 || actual_h <= 0) {
        int query_w = 0, query_h = 0;
        lx_glfw_backend_get_window_size(sdl3_backend_window, &query_w, &query_h);
        if (actual_w <= 0) actual_w = query_w;
        if (actual_h <= 0) actual_h = query_h;
    }
    window->width = actual_w > 0 ? actual_w : w;
    window->height = actual_h > 0 ? actual_h : h;
#endif
    window->id = sdl3_next_window_id++;
    window->order = sdl3_next_window_order++;
    window->flags = (flags & ~(SDL_WINDOW_INPUT_FOCUS | SDL_WINDOW_MOUSE_FOCUS)) | SDL_WINDOW_OPENGL;
    window->fullscreen = (flags & SDL_WINDOW_FULLSCREEN) ? 1 : 0;
    if (!(flags & SDL_WINDOW_HIDDEN)) {
        window->flags |= SDL_WINDOW_INPUT_FOCUS | SDL_WINDOW_MOUSE_FOCUS;
        sdl3_primary_window = window;
    } else if (!sdl3_primary_window) {
        sdl3_primary_window = window;
    }
    if (window->id == 1) {
        sdl3_mouse_x = sdl3_last_motion_x = (float)window->width / 2.0f;
        sdl3_mouse_y = sdl3_last_motion_y = (float)window->height / 2.0f;
    }
    window->fullscreen_mode = sdl3_fullscreen_mode;
    window->cursor_visible = sdl3_cursor_shown;
    sdl3_log("create window '%s' %dx%d (using %dx%d)\n", title ? title : "", w, h,
             window->width, window->height);
    return window;
}

static void sdl3_destroy_window(SDL_Window *window) {
    if (!window) return;
    int slot = -1;
    for (int i = 0; i < SDL3_MAX_WINDOWS; i++) {
        if (&sdl3_windows[i] == window) { slot = i; break; }
    }
    if (slot < 0 || !sdl3_windows[slot].in_use) return;
    for (int i = 0; i < SDL3_MAX_GL_CONTEXTS; i++) {
        if (sdl3_gl_contexts[i].active && sdl3_gl_contexts[i].window == window)
            sdl3_gl_contexts[i].window = NULL;
    }
    int was_primary = (sdl3_primary_window == window);
    memset(window, 0, sizeof *window);
    if (was_primary) {
        sdl3_primary_window = NULL;
        sdl3_recompute_primary_window();
    }
    // The Horizon EGL backend is a singleton and stays alive until SDL_Quit().
}

static bool sdl3_show_window(SDL_Window *window) {
    if (!window || !window->in_use) return false;
    bool was_hidden = (window->flags & SDL_WINDOW_HIDDEN) != 0;
    SDL_Window *previous = sdl3_primary_window;
    window->flags &= ~SDL_WINDOW_HIDDEN;
    window->flags |= SDL_WINDOW_OPENGL | SDL_WINDOW_INPUT_FOCUS | SDL_WINDOW_MOUSE_FOCUS;
    if (previous && previous != window)
        previous->flags &= ~(SDL_WINDOW_INPUT_FOCUS | SDL_WINDOW_MOUSE_FOCUS);
    window->order = sdl3_next_window_order++;
    sdl3_primary_window = window;
    if (was_hidden)
        sdl3_push_window_event(SDL_EVENT_WINDOW_SHOWN, window);
    if (was_hidden || previous != window)
        sdl3_push_window_event(SDL_EVENT_WINDOW_FOCUS_GAINED, window);
    return true;
}

static bool sdl3_restore_window(SDL_Window *window) {
    if (!window) return false;
    window->flags &= ~(SDL_WINDOW_MINIMIZED | SDL_WINDOW_MAXIMIZED);
    return true;
}

static bool sdl3_sync_window(SDL_Window *window) { return window != NULL; }

static bool sdl3_set_window_title(SDL_Window *window, const char *title) {
    if (!window || !window->in_use) return false;
    snprintf(window->title, sizeof window->title, "%s", title ? title : "");
    return true;
}

static bool sdl3_set_window_size(SDL_Window *window, int w, int h) {
    if (!window || !window->in_use) return false;
#if SDL3_HOST
    int new_w = w > 0 ? w : window->width;
    int new_h = h > 0 ? h : window->height;
#else
    int new_w = lx_glfw_backend_width();
    int new_h = lx_glfw_backend_height();
    if (new_w <= 0 || new_h <= 0) {
        new_w = w > 0 ? w : window->width;
        new_h = h > 0 ? h : window->height;
    }
#endif
    if (new_w != window->width || new_h != window->height) {
        window->width = new_w;
        window->height = new_h;
        sdl3_push_window_size_events(window, new_w, new_h);
    }
    return true;
}

static bool sdl3_set_window_position(SDL_Window *window, int x, int y) {
    (void)x; (void)y;
    return window != NULL;
}

static bool sdl3_get_window_position(SDL_Window *window, int *x, int *y) {
    if (!window) return false;
    if (x) *x = 0;
    if (y) *y = 0;
    return true;
}

static bool sdl3_get_window_size_in_pixels(SDL_Window *window, int *w, int *h) {
    if (!window) return false;
#if SDL3_HOST
    int width = window->width;
    int height = window->height;
#else
    int width = lx_glfw_backend_width();
    int height = lx_glfw_backend_height();
    if (width <= 0 || height <= 0) {
        width = window->width;
        height = window->height;
    } else {
        window->width = width;
        window->height = height;
    }
#endif
    if (w) *w = width;
    if (h) *h = height;
    return true;
}

static bool sdl3_get_window_size(SDL_Window *window, int *w, int *h) {
    return sdl3_get_window_size_in_pixels(window, w, h);
}

static float sdl3_get_window_pixel_density(SDL_Window *window) {
    (void)window;
    return 1.0f;
}

static bool sdl3_set_window_minimum_size(SDL_Window *window, int w, int h) {
    (void)w; (void)h;
    return window != NULL;
}

static bool sdl3_set_window_maximum_size(SDL_Window *window, int w, int h) {
    (void)w; (void)h;
    return window != NULL;
}

static bool sdl3_set_window_bordered(SDL_Window *window, bool bordered) {
    if (!window) return false;
    if (bordered) window->flags &= ~SDL_WINDOW_BORDERLESS;
    else window->flags |= SDL_WINDOW_BORDERLESS;
    return true;
}

static bool sdl3_set_window_fullscreen(SDL_Window *window, bool fullscreen) {
    if (!window) return false;
    window->fullscreen = fullscreen ? 1 : 0;
    if (fullscreen) window->flags |= SDL_WINDOW_FULLSCREEN;
    else window->flags &= ~SDL_WINDOW_FULLSCREEN;
    return true;
}

static bool sdl3_set_window_fullscreen_mode(SDL_Window *window, const SDL_DisplayMode *mode) {
    if (!window) return false;
    if (!mode) {
        window->exclusive_mode = 0;
        return true;
    }
    window->fullscreen_mode = *mode;
    window->exclusive_mode = 1;
    return true;
}

static const SDL_DisplayMode *sdl3_get_window_fullscreen_mode(SDL_Window *window) {
    if (!window || !window->exclusive_mode) return NULL;
    return &window->fullscreen_mode;
}

static bool sdl3_set_window_icon(SDL_Window *window, SDL_Surface *icon) {
    (void)icon;
    return window != NULL;
}

static SDL_WindowFlags sdl3_get_window_flags(SDL_Window *window) {
    if (!window || !window->in_use) return 0;
    SDL_WindowFlags flags = window->flags | SDL_WINDOW_OPENGL;
    if (window->flags & SDL_WINDOW_HIDDEN)
        flags &= ~(SDL_WINDOW_INPUT_FOCUS | SDL_WINDOW_MOUSE_FOCUS);
    else
        flags |= SDL_WINDOW_INPUT_FOCUS | SDL_WINDOW_MOUSE_FOCUS;
    if (window->fullscreen) flags |= SDL_WINDOW_FULLSCREEN;
    else flags &= ~SDL_WINDOW_FULLSCREEN;
    if (window->mouse_grab) flags |= SDL_WINDOW_MOUSE_GRABBED;
    else flags &= ~SDL_WINDOW_MOUSE_GRABBED;
    if (window->relative_mouse) flags |= SDL_WINDOW_MOUSE_RELATIVE_MODE;
    else flags &= ~SDL_WINDOW_MOUSE_RELATIVE_MODE;
    return flags;
}

static uint32_t sdl3_get_window_id(SDL_Window *window) {
    return (window && window->in_use) ? window->id : 0;
}

static SDL_Window *sdl3_get_window_from_id(uint32_t id) {
    if (!id) return NULL;
    for (int i = 0; i < SDL3_MAX_WINDOWS; i++) {
        if (sdl3_windows[i].in_use && sdl3_windows[i].id == id)
            return &sdl3_windows[i];
    }
    return NULL;
}

static float sdl3_get_display_content_scale(SDL_DisplayID displayID) {
    return displayID == SDL3_DISPLAY_ID ? 1.0f : 0.0f;
}

static float sdl3_get_window_display_scale(SDL_Window *window) {
    return (window && window->in_use) ? 1.0f : 0.0f;
}

static float sdl3_get_float_property(uint32_t props, const char *name, float default_value) {
    (void)props; (void)name;
    return default_value;
}

static SDL_Window *sdl3_get_window_from_event(const SDL_Event *event) {
    if (!event) return NULL;
    uint32_t type = event->type;
    if (type == SDL_EVENT_QUIT || type == SDL_EVENT_TERMINATING) return NULL;
    if (type >= SDL_EVENT_DISPLAY_ORIENTATION && type <= 344) return NULL;
    uint32_t id = event->window.windowID;
    if (id) return sdl3_get_window_from_id(id);
    return NULL;
}

// --- OpenGL (Mesa EGL through shared GLFW backend) ---
static bool sdl3_gl_load_library(const char *path) {
    (void)path;
    return true;
}
static void sdl3_gl_unload_library(void) {}

static bool sdl3_gl_set_attribute(int attr, int value) {
    if (attr < 0 || attr >= (int)(sizeof sdl3_gl_attrs / sizeof sdl3_gl_attrs[0])) {
        sdl3_set_error("Invalid GL attribute %d", attr);
        return false;
    }
    sdl3_gl_attrs[attr] = value;
    return true;
}

static bool sdl3_gl_get_attribute(int attr, int *value) {
    if (attr < 0 || attr >= (int)(sizeof sdl3_gl_attrs / sizeof sdl3_gl_attrs[0]) || !value) {
        sdl3_set_error("Invalid GL attribute %d", attr);
        return false;
    }
    *value = sdl3_gl_attrs[attr];
    return true;
}

static void sdl3_gl_reset_attributes(void) {
    memset(sdl3_gl_attrs, 0, sizeof sdl3_gl_attrs);
    sdl3_gl_attrs[SDL_GL_RED_SIZE] = 8;
    sdl3_gl_attrs[SDL_GL_GREEN_SIZE] = 8;
    sdl3_gl_attrs[SDL_GL_BLUE_SIZE] = 8;
    sdl3_gl_attrs[SDL_GL_ALPHA_SIZE] = 8;
    sdl3_gl_attrs[SDL_GL_DOUBLEBUFFER] = 1;
    sdl3_gl_attrs[SDL_GL_DEPTH_SIZE] = 24;
    sdl3_gl_attrs[SDL_GL_STENCIL_SIZE] = 8;
    sdl3_gl_attrs[SDL_GL_CONTEXT_MAJOR_VERSION] = 3;
    sdl3_gl_attrs[SDL_GL_CONTEXT_MINOR_VERSION] = 3;
}

static SDL_GLContext sdl3_gl_create_context(SDL_Window *window) {
    if (!window || !window->in_use) {
        sdl3_set_error("No window for GL context");
        return NULL;
    }
    Sdl3GLContext *ctx = NULL;
    for (int i = 0; i < SDL3_MAX_GL_CONTEXTS; i++) {
        if (!sdl3_gl_contexts[i].active) { ctx = &sdl3_gl_contexts[i]; break; }
    }
    if (!ctx) {
        sdl3_set_error("Too many SDL GL contexts (max %d)", SDL3_MAX_GL_CONTEXTS);
        return NULL;
    }
#if !SDL3_HOST
    if (!sdl3_backend_window) {
        sdl3_set_error("No Horizon window for GL context");
        return NULL;
    }
    lx_glfw_backend_make_current(sdl3_backend_window);
#endif
    ctx->active = 1;
    ctx->window = window;
    return (SDL_GLContext)ctx;
}

static bool sdl3_gl_destroy_context(SDL_GLContext context) {
    Sdl3GLContext *ctx = sdl3_context_slot(context);
    if (!ctx || !ctx->active) return false;
    // Contexts are views onto the singleton EGL context; keep EGL alive until SDL_Quit().
    ctx->active = 0;
    ctx->window = NULL;
    return true;
}

static bool sdl3_gl_make_current(SDL_Window *window, SDL_GLContext context) {
    (void)window;
    if (!context) {
        // Do not tear down the singleton EGL context on MakeCurrent(NULL).
        return true;
    }
    Sdl3GLContext *ctx = sdl3_context_slot(context);
    if (ctx && ctx->active && window)
        ctx->window = window;
#if !SDL3_HOST
    if (sdl3_backend_window)
        lx_glfw_backend_make_current(sdl3_backend_window);
#endif
    return true;
}

static bool sdl3_gl_set_swap_interval(int interval) {
#if SDL3_HOST
    (void)interval;
    return true;
#else
    if (!sdl3_backend_window) return false;
    return lx_glfw_backend_set_swap_interval(interval) != 0;
#endif
}

static bool sdl3_gl_swap_window(SDL_Window *window) {
    if (!window || !window->in_use) return false;
    if ((window->flags & SDL_WINDOW_HIDDEN) && window != sdl3_primary_window)
        return true;
#if !SDL3_HOST
    if (!sdl3_backend_window) return false;
    lx_glfw_backend_swap_buffers(sdl3_backend_window);
#endif
    return true;
}

static void *sdl3_gl_get_proc_address(const char *name) {
    if (!name) return NULL;
#if SDL3_HOST
    return NULL;
#else
    return lx_glfw_backend_get_proc(name);
#endif
}

// --- Vulkan probes: report unavailable so Minecraft selects OpenGL ---
static bool sdl3_vulkan_load_library(const char *path) {
    (void)path;
    sdl3_set_error("Vulkan WSI disabled on Horizon; using OpenGL");
    return false;
}
static void sdl3_vulkan_unload_library(void) {}
static const char *const *sdl3_vulkan_get_instance_extensions(uint32_t *count) {
    if (count) *count = 0;
    sdl3_set_error("Vulkan WSI disabled on Horizon; using OpenGL");
    return NULL;
}
static bool sdl3_vulkan_create_surface(SDL_Window *window, void *instance, const void *allocator, uint64_t *surface) {
    (void)window; (void)instance; (void)allocator;
    if (surface) *surface = 0;
    sdl3_set_error("Vulkan WSI disabled on Horizon; using OpenGL");
    return false;
}
static void sdl3_vulkan_destroy_surface(void *instance, uint64_t surface, const void *allocator) {
    (void)instance; (void)surface; (void)allocator;
}
static bool sdl3_vulkan_get_presentation_support(void *instance, void *physical_device, uint32_t queue_family) {
    (void)instance; (void)physical_device; (void)queue_family;
    sdl3_set_error("Vulkan WSI disabled on Horizon; using OpenGL");
    return false;
}
static void *sdl3_vulkan_get_vk_get_instance_proc_addr(void) {
    sdl3_set_error("Vulkan WSI disabled on Horizon; using OpenGL");
    return NULL;
}

// --- Events and input ---
static void sdl3_pump_events(void) {
    sdl3_pumped_cycle = 1;
#if SDL3_HOST
    if (sdl3_host_pump_callback) sdl3_host_pump_callback();
#else
    if (sdl3_backend_window) lx_glfw_backend_poll_events();
#endif
}

static bool sdl3_poll_event(SDL_Event *event) {
    if (!event) {
        if (!sdl3_pumped_cycle) sdl3_pump_events();
        sdl3_q_lock();
        int has = sdl3_queue_count > 0;
        sdl3_q_unlock();
        if (!has) sdl3_pumped_cycle = 0;
        return has != 0;
    }
    sdl3_q_lock();
    int empty = sdl3_queue_count == 0;
    sdl3_q_unlock();
    if (empty) {
        if (!sdl3_pumped_cycle) sdl3_pump_events();
        sdl3_q_lock();
        empty = sdl3_queue_count == 0;
        sdl3_q_unlock();
        if (empty) {
            sdl3_pumped_cycle = 0;
            return false;
        }
    }
    return sdl3_pop_event(event);
}

static bool sdl3_push_event(const SDL_Event *event) {
    if (!event) return false;
    return sdl3_push_event_slot(event, NULL);
}

static void sdl3_flush_events(uint32_t min_type, uint32_t max_type) {
    sdl3_flush_events_range(min_type, max_type);
    sdl3_pumped_cycle = 0;
}

static bool sdl3_has_event(uint32_t type) {
    sdl3_q_lock();
    bool found = false;
    for (int i = 0; i < sdl3_queue_count; i++) {
        if (sdl3_queue[(sdl3_queue_head + i) % SDL3_EVENT_CAPACITY].ev.type == type) { found = true; break; }
    }
    sdl3_q_unlock();
    return found;
}

static bool sdl3_has_events(uint32_t min_type, uint32_t max_type) {
    sdl3_q_lock();
    bool found = false;
    for (int i = 0; i < sdl3_queue_count; i++) {
        uint32_t type = sdl3_queue[(sdl3_queue_head + i) % SDL3_EVENT_CAPACITY].ev.type;
        if (type >= min_type && type <= max_type) { found = true; break; }
    }
    sdl3_q_unlock();
    return found;
}

static void sdl3_flush_event(uint32_t type) { sdl3_flush_events_range(type, type); }

static bool sdl3_set_window_relative_mouse_mode(SDL_Window *window, bool enabled) {
    if (!window) return false;
    window->relative_mouse = enabled ? 1 : 0;
    if (enabled) window->flags |= SDL_WINDOW_MOUSE_RELATIVE_MODE;
    else window->flags &= ~SDL_WINDOW_MOUSE_RELATIVE_MODE;
#if !SDL3_HOST
    if (sdl3_backend_window) lx_glfw_backend_set_cursor_mode(sdl3_backend_window, enabled ? 1 : 0);
#endif
    return true;
}

static bool sdl3_get_window_relative_mouse_mode(SDL_Window *window) {
    return window ? window->relative_mouse != 0 : false;
}

static bool sdl3_set_window_mouse_grab(SDL_Window *window, bool grabbed) {
    if (!window) return false;
    window->mouse_grab = grabbed ? 1 : 0;
    if (grabbed) window->flags |= SDL_WINDOW_MOUSE_GRABBED;
    else window->flags &= ~SDL_WINDOW_MOUSE_GRABBED;
    return true;
}

static void sdl3_warp_mouse_in_window(SDL_Window *window, float x, float y) {
    (void)window;
    sdl3_mouse_x = x;
    sdl3_mouse_y = y;
    sdl3_last_motion_x = x;
    sdl3_last_motion_y = y;
#if !SDL3_HOST
    if (sdl3_backend_window) lx_glfw_backend_set_cursor_pos(sdl3_backend_window, x, y);
#endif
}

static SDL_MouseButtonFlags sdl3_get_mouse_state(float *x, float *y) {
    if (x) *x = sdl3_mouse_x;
    if (y) *y = sdl3_mouse_y;
    return sdl3_mouse_mask;
}

static SDL_MouseButtonFlags sdl3_get_global_mouse_state(float *x, float *y) {
    return sdl3_get_mouse_state(x, y);
}

static bool sdl3_show_cursor(void) {
    sdl3_cursor_shown = 1;
    if (sdl3_primary_window) sdl3_primary_window->cursor_visible = 1;
#if !SDL3_HOST
    lx_glfw_backend_set_cursor_visible(1);
#endif
    return true;
}

static bool sdl3_hide_cursor(void) {
    sdl3_cursor_shown = 0;
    if (sdl3_primary_window) sdl3_primary_window->cursor_visible = 0;
#if !SDL3_HOST
    lx_glfw_backend_set_cursor_visible(0);
#endif
    return true;
}

static bool sdl3_cursor_visible(void) { return sdl3_cursor_shown != 0; }

static SDL_Cursor *sdl3_create_system_cursor(int id) {
    if (id < 0 || id >= (int)sizeof sdl3_cursor_handles) return NULL;
    return (SDL_Cursor *)&sdl3_cursor_handles[id];
}

static SDL_Cursor *sdl3_get_default_cursor(void) {
    return (SDL_Cursor *)&sdl3_cursor_handles[0];
}

static SDL_Cursor *sdl3_get_cursor(void) {
    return (SDL_Cursor *)sdl3_current_cursor;
}

static bool sdl3_set_cursor(SDL_Cursor *cursor) {
    sdl3_current_cursor = cursor ? (void *)cursor : (void *)sdl3_get_default_cursor();
    return true;
}

static const bool *sdl3_get_keyboard_state(int *numkeys) {
    if (numkeys) *numkeys = SDL_SCANCODE_COUNT;
    return sdl3_keys;
}

static uint16_t sdl3_get_mod_state(void) { return sdl3_mod_state(); }

static uint32_t sdl3_get_key_from_scancode(int scancode, uint16_t modstate, bool key_event) {
    (void)modstate; (void)key_event;
    return sdl3_keycode_from_scancode(scancode);
}

static const char *sdl3_get_key_name(uint32_t key) { return sdl3_key_name(key); }

static bool sdl3_start_text_input(SDL_Window *window) {
    if (!window) return false;
    window->text_input = 1;
    return true;
}

static bool sdl3_stop_text_input(SDL_Window *window) {
    if (!window) return false;
    window->text_input = 0;
    return true;
}

static bool sdl3_clear_composition(SDL_Window *window) { return window != NULL; }

static bool sdl3_set_text_input_area(SDL_Window *window, const SDL_Rect *rect, int cursor) {
    (void)cursor;
    if (!window) return false;
    if (rect) window->text_input_area = *rect;
    return true;
}

static char *sdl3_get_clipboard_text(void) {
    char *out = sdl3_strdup(sdl3_clipboard ? sdl3_clipboard : "");
    if (!out) sdl3_set_error("Out of memory");
    return out;
}

static bool sdl3_set_clipboard_text(const char *text) {
    char *copy = sdl3_strdup(text ? text : "");
    if (!copy) {
        sdl3_set_error("Out of memory");
        return false;
    }
    free(sdl3_clipboard);
    sdl3_clipboard = copy;
    return true;
}

// --- Surfaces and pixels ---
static SDL_Surface *sdl3_create_surface_from(int w, int h, int format, void *pixels, int pitch) {
    SDL_Surface *surface = calloc(1, sizeof *surface);
    if (!surface) {
        sdl3_set_error("Out of memory");
        return NULL;
    }
    surface->flags = 0;
    surface->format = format;
    surface->w = w;
    surface->h = h;
    surface->pitch = pitch;
    surface->pixels = pixels;
    surface->refcount = 1;
    surface->reserved = NULL;
    return surface;
}

static void sdl3_destroy_surface(SDL_Surface *surface) { free(surface); }

static bool sdl3_add_surface_alternate_image(SDL_Surface *surface, SDL_Surface *image) {
    (void)image;
    return surface != NULL;
}

static const SDL_PixelFormatDetails *sdl3_get_pixel_format_details(int format) {
    return sdl3_pixel_format_details(format);
}

// --- Function table ---
typedef void (*Sdl3Fn)(void);
static uint64_t sdl3_stub(void) { return 0; }

#define S(name, fn) { name, (Sdl3Fn)(fn) }
#define STUB(name) { name, (Sdl3Fn)sdl3_stub }
static const struct { const char *name; Sdl3Fn fn; } sdl3_table[] = {
    S("SDL_AddSurfaceAlternateImage", sdl3_add_surface_alternate_image),
    S("SDL_ClearComposition", sdl3_clear_composition),
    S("SDL_CreateSurfaceFrom", sdl3_create_surface_from),
    S("SDL_CreateSystemCursor", sdl3_create_system_cursor),
    S("SDL_CreateWindow", sdl3_create_window),
    S("SDL_DestroySurface", sdl3_destroy_surface),
    S("SDL_DestroyWindow", sdl3_destroy_window),
    S("SDL_FlushEvents", sdl3_flush_events),
    S("SDL_GL_CreateContext", sdl3_gl_create_context),
    S("SDL_GL_DestroyContext", sdl3_gl_destroy_context),
    S("SDL_GL_GetAttribute", sdl3_gl_get_attribute),
    S("SDL_GL_GetProcAddress", sdl3_gl_get_proc_address),
    S("SDL_GL_LoadLibrary", sdl3_gl_load_library),
    S("SDL_GL_MakeCurrent", sdl3_gl_make_current),
    S("SDL_GL_SetAttribute", sdl3_gl_set_attribute),
    S("SDL_GL_SetSwapInterval", sdl3_gl_set_swap_interval),
    S("SDL_GL_SwapWindow", sdl3_gl_swap_window),
    S("SDL_GL_UnloadLibrary", sdl3_gl_unload_library),
    S("SDL_GetClipboardText", sdl3_get_clipboard_text),
    S("SDL_GetClosestFullscreenDisplayMode", sdl3_get_closest_fullscreen_display_mode),
    S("SDL_GetCurrentDisplayMode", sdl3_get_current_display_mode),
    S("SDL_GetCurrentVideoDriver", sdl3_get_current_video_driver),
    S("SDL_GetDefaultCursor", sdl3_get_default_cursor),
    S("SDL_GetDesktopDisplayMode", sdl3_get_desktop_display_mode),
    S("SDL_GetDisplayBounds", sdl3_get_display_bounds),
    S("SDL_GetDisplayForWindow", sdl3_get_display_for_window),
    S("SDL_GetDisplayName", sdl3_get_display_name),
    S("SDL_GetDisplays", sdl3_get_displays),
    S("SDL_GetError", sdl3_get_error),
    S("SDL_GetFullscreenDisplayModes", sdl3_get_fullscreen_display_modes),
    S("SDL_GetGlobalMouseState", sdl3_get_global_mouse_state),
    S("SDL_GetKeyFromScancode", sdl3_get_key_from_scancode),
    S("SDL_GetKeyName", sdl3_get_key_name),
    S("SDL_GetKeyboardState", sdl3_get_keyboard_state),
    S("SDL_GetModState", sdl3_get_mod_state),
    S("SDL_GetMouseState", sdl3_get_mouse_state),
    S("SDL_GetPixelFormatDetails", sdl3_get_pixel_format_details),
    S("SDL_GetPlatform", sdl3_get_platform),
    S("SDL_GetPointerProperty", sdl3_get_pointer_property),
    S("SDL_GetPrimaryDisplay", sdl3_get_primary_display),
    S("SDL_GetTicksNS", sdl3_get_ticks_ns),
    S("SDL_GetWindowFlags", sdl3_get_window_flags),
    S("SDL_GetWindowFromEvent", sdl3_get_window_from_event),
    S("SDL_GetWindowFullscreenMode", sdl3_get_window_fullscreen_mode),
    S("SDL_GetWindowPixelDensity", sdl3_get_window_pixel_density),
    S("SDL_GetWindowPosition", sdl3_get_window_position),
    S("SDL_GetWindowProperties", sdl3_get_window_properties),
    S("SDL_GetWindowSizeInPixels", sdl3_get_window_size_in_pixels),
    S("SDL_HideCursor", sdl3_hide_cursor),
    S("SDL_Init", sdl3_init),
    S("SDL_OpenURL", sdl3_open_url),
    S("SDL_PollEvent", sdl3_poll_event),
    S("SDL_PumpEvents", sdl3_pump_events),
    S("SDL_Quit", sdl3_quit),
    S("SDL_RestoreWindow", sdl3_restore_window),
    S("SDL_SetAppMetadataProperty", sdl3_set_app_metadata_property),
    S("SDL_SetClipboardText", sdl3_set_clipboard_text),
    S("SDL_SetCursor", sdl3_set_cursor),
    S("SDL_SetHint", sdl3_set_hint),
    S("SDL_SetLogOutputFunction", sdl3_set_log_output_function),
    S("SDL_SetLogPriorities", sdl3_set_log_priorities),
    S("SDL_SetTextInputArea", sdl3_set_text_input_area),
    S("SDL_SetWindowBordered", sdl3_set_window_bordered),
    S("SDL_SetWindowFullscreen", sdl3_set_window_fullscreen),
    S("SDL_SetWindowFullscreenMode", sdl3_set_window_fullscreen_mode),
    S("SDL_SetWindowIcon", sdl3_set_window_icon),
    S("SDL_SetWindowMaximumSize", sdl3_set_window_maximum_size),
    S("SDL_SetWindowMinimumSize", sdl3_set_window_minimum_size),
    S("SDL_SetWindowMouseGrab", sdl3_set_window_mouse_grab),
    S("SDL_SetWindowPosition", sdl3_set_window_position),
    S("SDL_SetWindowRelativeMouseMode", sdl3_set_window_relative_mouse_mode),
    S("SDL_SetWindowSize", sdl3_set_window_size),
    S("SDL_SetWindowTitle", sdl3_set_window_title),
    S("SDL_ShowCursor", sdl3_show_cursor),
    S("SDL_ShowMessageBox", sdl3_show_message_box),
    S("SDL_ShowSimpleMessageBox", sdl3_show_simple_message_box),
    S("SDL_ShowWindow", sdl3_show_window),
    S("SDL_StartTextInput", sdl3_start_text_input),
    S("SDL_StopTextInput", sdl3_stop_text_input),
    S("SDL_SyncWindow", sdl3_sync_window),
    S("SDL_Vulkan_CreateSurface", sdl3_vulkan_create_surface),
    S("SDL_Vulkan_GetInstanceExtensions", sdl3_vulkan_get_instance_extensions),
    S("SDL_Vulkan_GetPresentationSupport", sdl3_vulkan_get_presentation_support),
    S("SDL_Vulkan_GetVkGetInstanceProcAddr", sdl3_vulkan_get_vk_get_instance_proc_addr),
    S("SDL_Vulkan_LoadLibrary", sdl3_vulkan_load_library),
    S("SDL_Vulkan_UnloadLibrary", sdl3_vulkan_unload_library),
    S("SDL_WarpMouseInWindow", sdl3_warp_mouse_in_window),
    S("SDL_free", sdl3_free),
    // Extra helpers used by host tests or optional SDL paths.
    S("SDL_ClearError", sdl3_clear_error_fn),
    S("SDL_GetTicks", sdl3_get_ticks),
    S("SDL_GetWindowRelativeMouseMode", sdl3_get_window_relative_mouse_mode),
    S("SDL_GetWindowSize", sdl3_get_window_size),
    S("SDL_GetCursor", sdl3_get_cursor),
    S("SDL_CursorVisible", sdl3_cursor_visible),
    S("SDL_GL_ResetAttributes", sdl3_gl_reset_attributes),
    S("SDL_HasEvent", sdl3_has_event),
    S("SDL_HasEvents", sdl3_has_events),
    S("SDL_FlushEvent", sdl3_flush_event),
    S("SDL_PushEvent", sdl3_push_event),
    S("SDL_GetDisplayContentScale", sdl3_get_display_content_scale),
    S("SDL_GetFloatProperty", sdl3_get_float_property),
    S("SDL_GetWindowDisplayScale", sdl3_get_window_display_scale),
    S("SDL_GetWindowFromID", sdl3_get_window_from_id),
    S("SDL_GetWindowID", sdl3_get_window_id),
    S("SDL_Vulkan_DestroySurface", sdl3_vulkan_destroy_surface),
    // Remaining lwjgl-sdl module functions are resolved eagerly by LWJGL's Functions classes.
#include "lx_sdl3_stub_names.inc"
};

#undef S
#undef STUB

void *lx_sdl3_sym(const char *name) {
    if (!name) return NULL;
    for (size_t i = 0; i < sizeof sdl3_table / sizeof *sdl3_table; i++) {
        if (!strcmp(sdl3_table[i].name, name))
            return (void *)sdl3_table[i].fn;
    }
    return NULL;
}
