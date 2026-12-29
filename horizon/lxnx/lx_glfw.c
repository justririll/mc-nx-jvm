// GLFW 3.4 (LWJGL's flavour) on libnx + Mesa EGL, resolved by the Java side through lxh_dlsym().
// One window = the default NWindow; desktop GL 4.3 compatibility context (what the game's GLSL 110-430 mix needs).
// Input: controller -> GLFW gamepad/joystick 0, touchscreen -> mouse, USB keyboard -> keys/chars.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include <sys/stat.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include "lx.h"
#include "lx_glfw.h"
#include "lx_sdl3.h"
#include "lx_renderpearl.h"

typedef void (*GLFWfn)(void);
typedef struct { int width, height, redBits, greenBits, blueBits, refreshRate; } GLFWvidmode;

enum {
    GLFW_PRESS = 1, GLFW_RELEASE = 0, GLFW_FOCUSED = 0x20001, GLFW_ICONIFIED = 0x20002, GLFW_VISIBLE = 0x20004,
    GLFW_HOVERED = 0x2000B, GLFW_CLIENT_API = 0x22001, GLFW_CONTEXT_VERSION_MAJOR = 0x22002,
    GLFW_CONTEXT_VERSION_MINOR = 0x22003, GLFW_CURSOR = 0x33001, GLFW_CURSOR_NORMAL = 0x34001, GLFW_CURSOR_DISABLED = 0x34003,
    GLFW_PLATFORM_NULL = 0x60005,
};

static int W = 1280, H = 720;
int lx_game_height = 720;
static GLFWvidmode mode = { 1280, 720, 8, 8, 8, 60 };
static double mouse_x, mouse_y;
static int cursor_mode = GLFW_CURSOR_NORMAL;
static int cursor_visible = 1;
static int size_sent, fbsize_sent;

// --- EGL window/context ---
typedef struct { EGLSurface surf; EGLContext ctx; int should_close; void *user; } Win;
static EGLDisplay dpy;
static Win win;
static int inited;

static struct {
    void (*key)(Win *, int, int, int, int);
    void (*chr)(Win *, unsigned);
    void (*button)(Win *, int, int, int);
    void (*cursor)(Win *, double, double);
    void (*scroll)(Win *, double, double);
    void (*size)(Win *, int, int);
    void (*fbsize)(Win *, int, int);
    void (*focus)(Win *, int);
    void (*close)(Win *);
    void (*joystick)(int, int);
    void (*error)(int, const char *);
} cb;

static int padkbm = 1;   // controller -> KBM+Gyro (default ON for Minecraft; sdmc:/mc/nopadkbm disables)
int lx_padkbm_enabled = 1;
int lx_gyro_enabled = 1;
float lx_gyro_sens = 2.0f;
int lx_glthread_enabled;
int lx_gyro_invert_y;
int lx_padkbm_mode;      // 0 = Auto, 1 = Force On, 2 = Force Off
int lx_padpos_enabled;   // 0 = Nintendo labels, 1 = Xbox positional
int lx_vsync_mode;       // 0 = Game Default, 1 = Force OFF, 2 = Force 60Hz, 3 = Half 30Hz
int lx_dxt_mode;         // 0 = Auto, 1 = Always On, 2 = Off
int lx_dxt_auto_enabled = 1;
int lx_gl_driver;        // 0 = NVC0 (Native), 1 = Zink (NVK)

static int vsync_effective_interval(int requested) {
    switch (lx_vsync_mode) {
    case 1: return 0;
    case 2: return 1;
    case 3: return 2;
    default: return requested;
    }
}

static int gldebug = -1;
static int gl_debug_enabled(void) {
    if (gldebug < 0) gldebug = access(LX_ROOT "/gldebug", F_OK) == 0;
    return gldebug;
}

static HidSixAxisSensorHandle gyro_hh, gyro_pro, gyro_dual[2];
static int gyro_ready;
static void init_gyro_sensors(void) {
    if (gyro_ready) return;
    gyro_ready = 1;
    if (R_SUCCEEDED(hidGetSixAxisSensorHandles(&gyro_hh, 1, HidNpadIdType_Handheld, HidNpadStyleTag_NpadHandheld)))
        hidStartSixAxisSensor(gyro_hh);
    if (R_SUCCEEDED(hidGetSixAxisSensorHandles(&gyro_pro, 1, HidNpadIdType_No1, HidNpadStyleTag_NpadFullKey)))
        hidStartSixAxisSensor(gyro_pro);
    if (R_SUCCEEDED(hidGetSixAxisSensorHandles(gyro_dual, 2, HidNpadIdType_No1, HidNpadStyleTag_NpadJoyDual))) {
        hidStartSixAxisSensor(gyro_dual[0]);
        hidStartSixAxisSensor(gyro_dual[1]);
    }
}

static int glfwInit(void) {
    if (inited) return 1;
    padConfigureInput(4, HidNpadStyleSet_NpadStandard);   // NPADS
    padkbm = lx_padkbm_mode == 1 ? 1 : lx_padkbm_mode == 2 ? 0 : lx_padkbm_enabled;
    FILE *npk = fopen(LX_ROOT "/nopadkbm", "r");
    if (npk) { fclose(npk); padkbm = 0; }
    FILE *pk = fopen(LX_ROOT "/padkbm", "r");
    if (pk) { fclose(pk); padkbm = 1; }
    hidInitializeTouchScreen();
    hidInitializeKeyboard();
    init_gyro_sensors();
    inited = 1;
    lx_logf("glfw: init (padkbm=%d gyro=%d sens=%.2f)\n", padkbm, lx_gyro_enabled, lx_gyro_sens);
    return 1;
}
static void glfwTerminate(void) {
    if (dpy) { eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT); eglTerminate(dpy); dpy = NULL; }
    inited = 0;
}

static Win *glfwCreateWindow(int w, int h, const char *title, void *monitor, void *share) {
    (void)w; (void)h; (void)monitor; (void)share;
    NWindow *nw = nwindowGetDefault();
    if (lx_game_height == 0)
        H = (appletGetOperationMode() == AppletOperationMode_Console) ? 720 : 540;
    else
        H = lx_game_height;
    W = H * 16 / 9;
    Result rc = nwindowSetDimensions(nw, W, H);
    if (R_FAILED(rc)) {
        u32 width, height;
        if (R_FAILED(nwindowGetDimensions(nw, &width, &height))) return NULL;
        lx_logf("glfw: could not set %dx%d (%#x), using %ux%u\n", W, H, rc, width, height);
        W = width;
        H = height;
    }
    mode.width = W;
    mode.height = H;
    lx_logf("glfw: create window '%s' %dx%d (using %dx%d)\n", title ? title : "", w, h, W, H);
    int debug = gl_debug_enabled();
    mkdir(LX_ROOT "/shader_cache", 0777);
    setenv("MESA_SHADER_CACHE_DIR", LX_ROOT "/shader_cache", 1);
    if (!debug) setenv("MESA_NO_ERROR", "1", 0);
    int want_glthread = lx_glthread_enabled || access(LX_ROOT "/glthread", F_OK) == 0;
    setenv("MESA_SWITCH_GLTHREAD", want_glthread ? "1" : "0", 1);
    setenv("mesa_glthread", want_glthread ? "true" : "false", 1);
    if (want_glthread) {
        setenv("GALLIUM_THREAD", "1", 1);
        lx_logf("glfw: Mesa GLThread enabled\n");
    } else {
        unsetenv("GALLIUM_THREAD");
        lx_logf("glfw: Mesa GLThread disabled\n");
    }
    int want_zink = (lx_gl_driver == 1) || (access(LX_ROOT "/zink", F_OK) == 0);
    if (want_zink) {
        setenv("MESA_SWITCH_GL_DRIVER", "zink", 1);
        setenv("MESA_LOADER_DRIVER_OVERRIDE", "zink", 1);
        lx_logf("glfw: requesting Zink (NVK) GL driver\n");
    } else {
        setenv("MESA_SWITCH_GL_DRIVER", "nvc0", 1);
        unsetenv("MESA_LOADER_DRIVER_OVERRIDE");
    }
    dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (!dpy || !eglInitialize(dpy, NULL, NULL)) {
        EGLint err = eglGetError();
        if (want_zink) {
            lx_logf("glfw: Zink (NVK) eglInitialize failed (%#x), falling back to NVC0\n", err);
            setenv("MESA_SWITCH_GL_DRIVER", "nvc0", 1);
            unsetenv("MESA_LOADER_DRIVER_OVERRIDE");
            dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
            if (!dpy || !eglInitialize(dpy, NULL, NULL)) {
                lx_logf("glfw: eglInitialize NVC0 fallback failed %#x\n", eglGetError());
                return NULL;
            }
        } else {
            lx_logf("glfw: eglInitialize failed %#x\n", err);
            return NULL;
        }
    }
    eglBindAPI(EGL_OPENGL_API);
    EGLConfig cfg; EGLint n;
    static const EGLint attrs[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
                                    EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_STENCIL_SIZE, 8, EGL_NONE };
    if (!eglChooseConfig(dpy, attrs, &cfg, 1, &n) || !n) { lx_logf("glfw: no EGL config %#x\n", eglGetError()); return NULL; }
    win.surf = eglCreateWindowSurface(dpy, cfg, nw, NULL);
    if (!win.surf) { lx_logf("glfw: eglCreateWindowSurface %#x\n", eglGetError()); return NULL; }
    static const EGLint ctxattrs[] = { EGL_CONTEXT_MAJOR_VERSION, 4, EGL_CONTEXT_MINOR_VERSION, 3,
        EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_COMPATIBILITY_PROFILE_BIT, EGL_NONE };
    static const EGLint ctxattrs_noerr[] = { EGL_CONTEXT_MAJOR_VERSION, 4, EGL_CONTEXT_MINOR_VERSION, 3,
        EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_COMPATIBILITY_PROFILE_BIT,
        0x31B3, EGL_TRUE, EGL_NONE };   // EGL_CONTEXT_OPENGL_NO_ERROR_KHR
    if (!debug) {
        win.ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ctxattrs_noerr);
        if (!win.ctx) lx_logf("glfw: 4.3 compat+NO_ERROR refused (%#x), trying plain compat\n", eglGetError());
    }
    if (!win.ctx) win.ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ctxattrs);
    if (!win.ctx) {  // no explicit compat-profile support: the default desktop context is the highest compat version anyway
        lx_logf("glfw: 4.3 compat context refused (%#x), trying default\n", eglGetError());
        win.ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, NULL);
    }
    if (!win.ctx) { lx_logf("glfw: eglCreateContext %#x\n", eglGetError()); return NULL; }
    lx_logf("milestone: GL context created (%dx%d)\n", W, H);
    lx_log_flush();
    win.should_close = 0;
    mouse_x = W / 2.0;
    mouse_y = H / 2.0;
    return &win;
}
static void glfwDestroyWindow(Win *w) {
    if (!w || !dpy) return;
    eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (w->ctx && w->ctx != EGL_NO_CONTEXT) { eglDestroyContext(dpy, w->ctx); w->ctx = EGL_NO_CONTEXT; }
    if (w->surf && w->surf != EGL_NO_SURFACE) { eglDestroySurface(dpy, w->surf); w->surf = EGL_NO_SURFACE; }
}
static __thread Win *current;
// GL debug output (debug; on when <root>/gldebug exists): Mesa's error messages name the failing call and argument
static void gl_debug_cb(unsigned src, unsigned type, unsigned id, unsigned sev, int len, const char *msg, const void *u) {
    static int n;
    (void)src; (void)id; (void)sev; (void)len; (void)u;
    if (type == 0x824C && n++ < 300) lx_logf("gl error: %s\n", msg);   // GL_DEBUG_TYPE_ERROR
}
static void gl_debug_on(void) {
    static int done;
    if (done++) return;
    if (!gl_debug_enabled()) return;
    void (*enable)(unsigned) = (void *)eglGetProcAddress("glEnable");
    void (*cb)(void *, const void *) = (void *)eglGetProcAddress("glDebugMessageCallback");
    if (!enable || !cb) return;
    enable(0x92E0); enable(0x8242);   // GL_DEBUG_OUTPUT, GL_DEBUG_OUTPUT_SYNCHRONOUS
    cb((void *)gl_debug_cb, NULL);
    lx_logf("glfw: GL debug output on\n");
}
static void glfwMakeContextCurrent(Win *w) {
    current = w;
    if (!dpy) return;
    if (!eglMakeCurrent(dpy, w ? w->surf : EGL_NO_SURFACE, w ? w->surf : EGL_NO_SURFACE, w ? w->ctx : EGL_NO_CONTEXT))
        lx_logf("glfw: eglMakeCurrent %#x\n", eglGetError());
    else if (w) {
        lx_mark_render_thread();
        gl_debug_on();
        static int gl_info_logged;
        if (!gl_info_logged) {
            gl_info_logged = 1;
            const unsigned char *(*getstr)(unsigned) = (void *)eglGetProcAddress("glGetString");
            if (getstr) {
                const unsigned char *rend = getstr(0x1F01);
                const unsigned char *vers = getstr(0x1F02);
                lx_logf("glfw: GL_RENDERER %s | GL_VERSION %s\n",
                        rend ? (const char *)rend : "?", vers ? (const char *)vers : "?");
            }
        }
        if (lx_vsync_mode >= 1 && lx_vsync_mode <= 3) {
            int iv = vsync_effective_interval(0);
            if (!eglSwapInterval(dpy, iv))
                lx_logf("glfw: initial EGL swap interval %d failed (%#x)\n", iv, eglGetError());
        }
    }
}
static Win *glfwGetCurrentContext(void) { return current; }
static int tracing, ntrace;   // defined with the GL tracer below
static void (*shared_getiv)(unsigned, int *);
static void (*get_gl_getiv(void))(unsigned, int *) {
    if (!shared_getiv) shared_getiv = (void *)eglGetProcAddress("glGetIntegerv");
    return shared_getiv;
}
static void cursor_clear_rect(void (*scissor)(int, int, int, int), void (*clear_gl)(unsigned),
                              int x, int y, int w, int h) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > W) w = W - x;
    if (y + h > H) h = H - y;
    if (w > 0 && h > 0) { scissor(x, y, w, h); clear_gl(0x4000); }
}
static void draw_menu_cursor(void) {
    if (!padkbm || cursor_mode == GLFW_CURSOR_DISABLED || !cursor_visible) return;
    static int gl_resolved;
    static void (*p_getiv)(unsigned, int *);
    static void (*p_getfv)(unsigned, float *);
    static void (*p_getbv)(unsigned, unsigned char *);
    static unsigned char (*p_isenabled)(unsigned);
    static void (*p_enable)(unsigned);
    static void (*p_disable)(unsigned);
    static void (*p_scissor)(int, int, int, int);
    static void (*p_clearcolor)(float, float, float, float);
    static void (*p_clear)(unsigned);
    static void (*p_colormask)(unsigned char, unsigned char, unsigned char, unsigned char);
    static void (*p_bindfbo)(unsigned, unsigned);
    if (!gl_resolved) {
        gl_resolved = 1;
        p_getiv      = get_gl_getiv();
        p_getfv      = (void *)eglGetProcAddress("glGetFloatv");
        p_getbv      = (void *)eglGetProcAddress("glGetBooleanv");
        p_isenabled  = (void *)eglGetProcAddress("glIsEnabled");
        p_enable     = (void *)eglGetProcAddress("glEnable");
        p_disable    = (void *)eglGetProcAddress("glDisable");
        p_scissor    = (void *)eglGetProcAddress("glScissor");
        p_clearcolor = (void *)eglGetProcAddress("glClearColor");
        p_clear      = (void *)eglGetProcAddress("glClear");
        p_colormask  = (void *)eglGetProcAddress("glColorMask");
        p_bindfbo    = (void *)eglGetProcAddress("glBindFramebuffer");
    }
    if (!p_getiv || !p_getfv || !p_getbv || !p_isenabled || !p_enable || !p_disable ||
        !p_scissor || !p_clearcolor || !p_clear || !p_colormask)
        return;

    int prev_fbo = 0, prev_scbox[4] = {0};
    float prev_cc[4] = {0};
    unsigned char prev_mask[4] = {1, 1, 1, 1};
    unsigned char prev_scissor = p_isenabled(0x0C11); // GL_SCISSOR_TEST
    p_getiv(0x8CA6, &prev_fbo);    // GL_DRAW_FRAMEBUFFER_BINDING
    p_getiv(0x0C10, prev_scbox);   // GL_SCISSOR_BOX
    p_getfv(0x0C22, prev_cc);      // GL_COLOR_CLEAR_VALUE
    p_getbv(0x0C23, prev_mask);    // GL_COLOR_WRITEMASK

    if (p_bindfbo && prev_fbo != 0) p_bindfbo(0x8CA9, 0); // GL_DRAW_FRAMEBUFFER
    p_colormask(1, 1, 1, 1);
    if (!prev_scissor) p_enable(0x0C11);

    double s = H / 720.0;
    if (s < 0.5) s = 0.5;
    int ix = (int)mouse_x, iy = H - 1 - (int)mouse_y;
    int len = (int)(10.0 * s + 0.5);
    if (len < 4) len = 4;
    int half = (int)(2.0 * s + 0.5);
    if (half < 1) half = 1;
    int bw = 2 * len + 1, bh = 2 * half + 1;
    int core = (int)(3.0 * s + 0.5);
    if (core < 1) core = 1;

    p_clearcolor(0.0f, 0.0f, 0.0f, 1.0f);
    cursor_clear_rect(p_scissor, p_clear, ix - len - 1, iy - half - 1, bw + 2, bh + 2);
    cursor_clear_rect(p_scissor, p_clear, ix - half - 1, iy - len - 1, bh + 2, bw + 2);
    p_clearcolor(1.0f, 1.0f, 1.0f, 1.0f);
    cursor_clear_rect(p_scissor, p_clear, ix - len, iy - half, bw, bh);
    cursor_clear_rect(p_scissor, p_clear, ix - half, iy - len, bh, bw);
    cursor_clear_rect(p_scissor, p_clear, ix - core / 2, iy - core / 2, core, core);

    p_clearcolor(prev_cc[0], prev_cc[1], prev_cc[2], prev_cc[3]);
    p_colormask(prev_mask[0], prev_mask[1], prev_mask[2], prev_mask[3]);
    p_scissor(prev_scbox[0], prev_scbox[1], prev_scbox[2], prev_scbox[3]);
    if (!prev_scissor) p_disable(0x0C11);
    if (p_bindfbo && prev_fbo != 0) p_bindfbo(0x8CA9, (unsigned)prev_fbo);
}
static void glfwSwapBuffers(Win *w) {
    if (!dpy || !w) return;
    static unsigned swaps;
    if (tracing > 0 && (swaps < 5 || swaps % 300 == 0)) lx_logf("glfw: swap %u (%d GL functions traced)\n", swaps, ntrace);
    swaps++;
    if (swaps == 30) lx_set_cpu_boost(0);   // boot is done: restore full GPU clocks for gameplay
    draw_menu_cursor();
    u64 start = armGetSystemTick();
    extern volatile u64 lx_last_swap; if (swaps > 30) lx_last_swap = start;   // armed once frames flow
    eglSwapBuffers(dpy, w->surf);
    lx_record_swap(start, armGetSystemTick());
    if (swaps == 1) {
        lx_logf("milestone: first frame presented (%dx%d, swap 1)\n", W, H);
        lx_log_flush();
    }
}
static int set_swap_interval_shared(int i) {
    if (!dpy) return 0;
    int iv = vsync_effective_interval(i);
    if (eglSwapInterval(dpy, iv)) {
        lx_logf("glfw: EGL swap interval %d requested\n", iv);
        return 1;
    }
    lx_logf("glfw: EGL swap interval %d failed (%#x)\n", iv, eglGetError());
    return 0;
}
static void glfwSwapInterval(int i) { (void)set_swap_interval_shared(i); }
// GL tracing (debug; on when sdmc:/pz/gltrace exists): every GL function handed out goes through a stub in lx_gltrace.s
// and its first call is logged, so a silent kill still shows the last new GL entry point the game reached.
#define NTRACE 4096
volatile u64 lx_gl_last_tick;
volatile int lx_gl_armed;
extern char lx_gltrace_stubs[];
static int tracing = -1, ntrace;
static const char *trace_name[NTRACE];
static void *trace_fn[NTRACE];
static unsigned char trace_seen[NTRACE];
void *lx_gltrace(long i) {
    static int calls;   // every call for the first 5000, then only first calls
    if (!trace_seen[i] || calls < 5000) { trace_seen[i] = 1; lx_logf("gl: %s\n", trace_name[i]); }
    calls++;
    // debug: after PZ's 256 glGenBuffers the process gets killed; let the watchdog snapshot every thread once GL goes quiet
    static int gens;
    lx_gl_last_tick = armGetSystemTick();
    (void)gens;   // arm with: if (!strcmp(trace_name[i], "glGenBuffers") && ++gens == 256) lx_gl_armed = 1;
    return trace_fn[i];
}
// Texture upload accounting, printed by the watchdog: how much image data goes to the GPU (all of it lives in the
// shared heap here), split into uncompressed and compressed uploads.
typedef unsigned int GLenum_; typedef int GLint_; typedef int GLsizei_;
static void (*real_teximage2d)(GLenum_, GLint_, GLint_, GLsizei_, GLsizei_, GLint_, GLenum_, GLenum_, const void *);
static void (*real_compressed2d)(GLenum_, GLint_, GLenum_, GLsizei_, GLsizei_, GLint_, GLsizei_, const void *);
static volatile unsigned long tex_raw, tex_dxt, tex_count;
typedef struct { unsigned tex; GLsizei_ w, h; GLint_ dxt_fmt; } DxtSlot;
static DxtSlot dxt_slots[32];
static unsigned dxt_next;
static int dxt_active_count;
static DxtSlot *dxt_find(unsigned tex) {
    for (int i = 0; i < 32; i++)
        if (dxt_slots[i].tex == tex && dxt_slots[i].dxt_fmt) return &dxt_slots[i];
    return NULL;
}
static void dxt_clear(DxtSlot *slot) {
    if (slot && slot->dxt_fmt) {
        slot->w = slot->h = 0;
        slot->dxt_fmt = 0;
        dxt_active_count--;
    }
}
static DxtSlot *dxt_alloc(unsigned tex) {
    DxtSlot *slot = dxt_find(tex);
    if (!slot) {
        slot = &dxt_slots[dxt_next++ & 31];
        if (slot->dxt_fmt) dxt_active_count--;
        memset(slot, 0, sizeof *slot);
        slot->tex = tex;
    }
    return slot;
}
static void teximage2d(GLenum_ t, GLint_ lvl, GLint_ ifmt, GLsizei_ w, GLsizei_ h, GLint_ b, GLenum_ fmt, GLenum_ ty, const void *px) {
    static int seen[16], nseen;   // debug: each internal format once
    int k = 0; while (k < nseen && seen[k] != ifmt) k++;
    if (k == nseen && nseen < 16) { seen[nseen++] = ifmt; lx_logf("gl: glTexImage2D internal format %#x (%dx%d)\n", ifmt, w, h); }
    // PZ's "texture compression" asks for generic GL_COMPRESSED_RGB(A), which Mesa stores uncompressed; name the S3TC
    // format instead so the driver really compresses - textures are most of the memory here
    int auto_dxt = lx_dxt_mode == 1 ? 1 : lx_dxt_mode == 2 ? 0 : lx_dxt_auto_enabled;
    if (ifmt == 0x84EE) ifmt = 0x83F3;        // GL_COMPRESSED_RGBA -> COMPRESSED_RGBA_S3TC_DXT5
    else if (ifmt == 0x84ED) ifmt = 0x83F0;   // GL_COMPRESSED_RGB -> COMPRESSED_RGB_S3TC_DXT1
    else if (auto_dxt && t == 0x0DE1) {
        int big = 0, rgba = 0, rgb = 0;
        if (lvl == 0) {
            // Safely compress large static 2D uploads (+ matching mip levels): RGBA8 -> DXT5, opaque RGB8 -> DXT1.
            big = px != NULL && w >= 64 && h >= 64 && (w & 3) == 0 && (h & 3) == 0;
            rgba = big && (ifmt == 0x8058 || ifmt == 0x1908) && fmt == 0x1908 && ty == 0x1401;
            rgb = big && (ifmt == 0x1907 || ifmt == 0x8051) && fmt == 0x1907 && ty == 0x1401;
        }
        if ((lvl == 0 && (rgba || rgb)) || dxt_active_count > 0) {
            int pbo = 0, bound_tex = 0;
            void (*getiv)(unsigned, int *) = get_gl_getiv();
            if (getiv) { getiv(0x88EF, &pbo); getiv(0x8069, &bound_tex); }
            if (pbo != 0) {
                if (lvl == 0) dxt_clear(dxt_find((unsigned)bound_tex));
            } else if (lvl == 0) {
                if (rgba || rgb) {
                    ifmt = rgb ? 0x83F0 : 0x83F3;
                    DxtSlot *slot = dxt_alloc((unsigned)bound_tex);
                    if (slot->dxt_fmt == 0) dxt_active_count++;
                    slot->w = w; slot->h = h; slot->dxt_fmt = ifmt;
                } else {
                    dxt_clear(dxt_find((unsigned)bound_tex));
                }
            } else {
                DxtSlot *slot = dxt_find((unsigned)bound_tex);
                if (slot && slot->w > 0) {
                    GLsizei_ ew = slot->w >> lvl; if (ew < 1) ew = 1;
                    GLsizei_ eh = slot->h >> lvl; if (eh < 1) eh = 1;
                    if (w == ew && h == eh) ifmt = slot->dxt_fmt;
                }
            }
        }
    }
    // compressed internal formats (S3TC, sRGB S3TC) get compressed by the driver
    if (t != 0x8064) {   // GL_PROXY_TEXTURE_2D: size probes, not real allocations
        int dxt = (ifmt >= 0x83F0 && ifmt <= 0x83F3) || (ifmt >= 0x8C4C && ifmt <= 0x8C4F);
        if (dxt) {
            int bpp4 = ifmt == 0x83F0 || ifmt == 0x83F1 || ifmt == 0x8C4C || ifmt == 0x8C4D;
            tex_dxt += (unsigned long)w * h / (bpp4 ? 2 : 1);
        } else tex_raw += (unsigned long)w * h * 4;
        tex_count++;
    }
    real_teximage2d(t, lvl, ifmt, w, h, b, fmt, ty, px);
}
static void compressed2d(GLenum_ t, GLint_ lvl, GLenum_ ifmt, GLsizei_ w, GLsizei_ h, GLint_ b, GLsizei_ size, const void *d) {
    tex_dxt += size; tex_count++;
    real_compressed2d(t, lvl, ifmt, w, h, b, size, d);
}
void lx_gl_stats(char *out, size_t cap) {
    snprintf(out, cap, "%lu uploads, %lu MiB uncompressed, %lu MiB compressed", tex_count, tex_raw >> 20, tex_dxt >> 20);
}

static void *gl_proc(const char *n) {
    void *p = (void *)eglGetProcAddress(n);
    if (p && !strcmp(n, "glTexImage2D")) { real_teximage2d = p; p = (void *)teximage2d; }
    if (p && !strcmp(n, "glCompressedTexImage2D")) { real_compressed2d = p; p = (void *)compressed2d; }
    if (tracing < 0) { FILE *f = fopen(LX_ROOT "/gltrace", "r"); tracing = f != NULL; if (f) fclose(f); }
    if (!tracing || !p || ntrace == NTRACE) return p;
    trace_name[ntrace] = strdup(n); trace_fn[ntrace] = p;
    return lx_gltrace_stubs + 8 * ntrace++;
}
static void *glfwGetProcAddress(const char *n) { return gl_proc(n); }
static int glfwExtensionSupported(const char *n) { (void)n; return 0; }

static int glfwWindowShouldClose(Win *w) { return w ? w->should_close : 0; }
static void glfwSetWindowShouldClose(Win *w, int v) { if (w) w->should_close = v; }
static void glfwGetWindowSize(Win *w, int *x, int *y) { (void)w; if (x) *x = W; if (y) *y = H; }
static void glfwGetFramebufferSize(Win *w, int *x, int *y) { (void)w; if (x) *x = W; if (y) *y = H; }
static void glfwGetWindowPos(Win *w, int *x, int *y) { (void)w; if (x) *x = 0; if (y) *y = 0; }
static void glfwGetWindowFrameSize(Win *w, int *l, int *t, int *r, int *b) { (void)w; if (l) *l = 0; if (t) *t = 0; if (r) *r = 0; if (b) *b = 0; }
static void glfwGetWindowContentScale(Win *w, float *x, float *y) { (void)w; if (x) *x = 1; if (y) *y = 1; }
static int glfwGetWindowAttrib(Win *w, int a) { (void)w; return a == GLFW_FOCUSED || a == GLFW_VISIBLE || a == GLFW_HOVERED; }
static void glfwSetWindowUserPointer(Win *w, void *p) { if (w) w->user = p; }
static void *glfwGetWindowUserPointer(Win *w) { return w ? w->user : NULL; }
static float glfwGetWindowOpacity(Win *w) { (void)w; return 1; }
static const char *glfwGetWindowTitle(Win *w) { (void)w; return "Minecraft"; }
static void *glfwGetWindowMonitor(Win *w) { (void)w; return NULL; }

// --- monitors ---
static int the_monitor;
static void *monitors[1] = { &the_monitor };
static void **glfwGetMonitors(int *n) { *n = 1; return monitors; }
static void *glfwGetPrimaryMonitor(void) { return &the_monitor; }
static const GLFWvidmode *glfwGetVideoMode(void *m) { (void)m; return &mode; }
static const GLFWvidmode *glfwGetVideoModes(void *m, int *n) { (void)m; *n = 1; return &mode; }
static void glfwGetMonitorPos(void *m, int *x, int *y) { (void)m; if (x) *x = 0; if (y) *y = 0; }
static void glfwGetMonitorWorkarea(void *m, int *x, int *y, int *w, int *h) { (void)m; if (x) *x = 0; if (y) *y = 0; if (w) *w = W; if (h) *h = H; }
static void glfwGetMonitorPhysicalSize(void *m, int *w, int *h) { (void)m; if (w) *w = 155; if (h) *h = 87; }
static void glfwGetMonitorContentScale(void *m, float *x, float *y) { (void)m; if (x) *x = 1; if (y) *y = 1; }
static const char *glfwGetMonitorName(void *m) { (void)m; return "Switch"; }

// --- time ---
static u64 t0;
static double glfwGetTime(void) { return armTicksToNs(armGetSystemTick() - t0) / 1e9; }
static void glfwSetTime(double t) { t0 = armGetSystemTick() - armNsToTicks((u64)(t * 1e9)); }
static u64 glfwGetTimerValue(void) { return armGetSystemTick(); }
static u64 glfwGetTimerFrequency(void) { return armGetSystemTickFreq(); }

// --- input ---
#define NPADS 4                      // GLFW joysticks 0..3 = controllers 1..4 (split screen); 0 is also the handheld
static PadState pads[NPADS];
static int pad_ready, pad_present[NPADS];
static unsigned char gp_buttons[NPADS][15];
static float gp_axes[NPADS][6];
static unsigned char gp_hat[NPADS][1];   // the D-pad as joystick hat 0 too, like GLFW (lwjglx reads its POV from it)
static int mouse_btn = -1;          // touch: button held (0 = one finger, 1 = two fingers = right click), -1 none
static int pad_buttons[3];          // mouse buttons from the controller (pad->kbm mode)
static unsigned char keys[512];       // what the game sees: USB keyboard OR controller
static unsigned char kb_keys[512], pad_keys[512];   // each source on its own, so one can't release the other's keys
// a source changed key k: report a press/release only when the combined state changes
static void key_update(int k, int scancode, int mods) {
    int down = kb_keys[k] | pad_keys[k];
    if (keys[k] == down) return;
    keys[k] = down;
    if (cb.key) cb.key(&win, k, scancode, down ? GLFW_PRESS : GLFW_RELEASE, mods);
}

static void update_pad(void) {
    if (!pad_ready) {
        padInitializeDefault(&pads[0]);   // controller 1 and the handheld controls
        for (int i = 1; i < NPADS; i++) padInitialize(&pads[i], HidNpadIdType_No1 + i);
        pad_ready = 1;
    }
    // GLFW gamepad slots A B X Y by label, Nintendo-style: the button marked A confirms (GLFW A), B goes back. With
    // sdmc:/<app>/padpos, by position instead (Xbox-style: the bottom button, Switch B, is GLFW A).
    static const u64 by_label[15] = { HidNpadButton_A, HidNpadButton_B, HidNpadButton_X, HidNpadButton_Y, HidNpadButton_L,
        HidNpadButton_R, HidNpadButton_Minus, HidNpadButton_Plus, 0, HidNpadButton_StickL, HidNpadButton_StickR,
        HidNpadButton_Up, HidNpadButton_Right, HidNpadButton_Down, HidNpadButton_Left };
    static const u64 by_position[15] = { HidNpadButton_B, HidNpadButton_A, HidNpadButton_Y, HidNpadButton_X, HidNpadButton_L,
        HidNpadButton_R, HidNpadButton_Minus, HidNpadButton_Plus, 0, HidNpadButton_StickL, HidNpadButton_StickR,
        HidNpadButton_Up, HidNpadButton_Right, HidNpadButton_Down, HidNpadButton_Left };
    static int positional = -1;
    if (positional < 0) {
        positional = lx_padpos_enabled ? 1 : 0;
        FILE *f = fopen(LX_ROOT "/padpos", "r");
        if (f) { fclose(f); positional = 1; }
    }
    const u64 *map = positional ? by_position : by_label;
    for (int i = 0; i < NPADS; i++) {
        padUpdate(&pads[i]);
        int was = pad_present[i];
        pad_present[i] = i == 0 || padIsConnected(&pads[i]);
        if (was != pad_present[i]) { lx_logf("pad %d %s\n", i + 1, pad_present[i] ? "connected" : "disconnected"); if (cb.joystick) cb.joystick(i, pad_present[i] ? 0x40001 : 0x40002); }
        if (i > 0 && !pad_present[i]) {
            if (was) {
                memset(gp_buttons[i], 0, sizeof gp_buttons[i]);
                memset(gp_axes[i], 0, sizeof gp_axes[i]);
                gp_hat[i][0] = 0;
            }
            continue;
        }
        u64 pb = pad_present[i] ? padGetButtons(&pads[i]) : 0;
        for (int k = 0; k < 15; k++) gp_buttons[i][k] = map[k] && (pb & map[k]) ? 1 : 0;
        HidAnalogStickState l = padGetStickPos(&pads[i], 0), r = padGetStickPos(&pads[i], 1);
        gp_axes[i][0] = l.x / 32767.f; gp_axes[i][1] = -l.y / 32767.f;
        gp_axes[i][2] = r.x / 32767.f; gp_axes[i][3] = -r.y / 32767.f;
        gp_axes[i][4] = (pb & HidNpadButton_ZL) ? 1.f : -1.f;
        gp_axes[i][5] = (pb & HidNpadButton_ZR) ? 1.f : -1.f;
        gp_hat[i][0] = ((pb & HidNpadButton_Up) ? 1 : 0) | ((pb & HidNpadButton_Right) ? 2 : 0) |   // GLFW_HAT_UP/RIGHT/DOWN/LEFT
                       ((pb & HidNpadButton_Down) ? 4 : 0) | ((pb & HidNpadButton_Left) ? 8 : 0);
    }
    u64 b = padGetButtons(&pads[0]);
    // Minus + Plus together: on-screen keyboard. Its text replaces the field's: Ctrl+A, Backspace, then the text, one key
    // per frame (the game takes one key event per frame and drops the rest)
    static u32 kb_text[512]; static int kb_len, kb_pos = -1, kb_back;
    const u64 both = HidNpadButton_Minus | HidNpadButton_Plus;
    if (kb_pos < 0 && (b & both) == both && (padGetButtonsDown(&pads[0]) & both) && cb.chr) {
        SwkbdConfig kbd; char out[512] = "";
        if (R_SUCCEEDED(swkbdCreate(&kbd, 0))) {
            swkbdConfigMakePresetDefault(&kbd);
            if (R_SUCCEEDED(swkbdShow(&kbd, out, sizeof out))) {
                kb_len = 0;
                for (const unsigned char *p = (const unsigned char *)out; *p && kb_len < 512;) {   // UTF-8 -> code points
                    u32 c; ssize_t n = decode_utf8(&c, p);
                    if (n <= 0) break;
                    kb_text[kb_len++] = c; p += n;
                }
                kb_pos = 0; kb_back = 0;
            }
            swkbdClose(&kbd);
        }
    } else if (kb_pos >= 0) {
        if (kb_back == 0) {   // Ctrl+A selects all existing text (Minecraft checks glfwGetKey(LEFT_CONTROL))
            kb_back = 1;
            pad_keys[341] = 1; key_update(341, 0, 2);
            pad_keys[65]  = 1; key_update(65,  0, 2);
            pad_keys[65]  = 0; key_update(65,  0, 2);
            pad_keys[341] = 0; key_update(341, 0, 0);
        } else if (kb_back == 1) {   // Backspace clears it
            kb_back = 2;
            pad_keys[259] = 1; key_update(259, 0, 0); pad_keys[259] = 0; key_update(259, 0, 0);
        } else if (kb_pos < kb_len) cb.chr(&win, kb_text[kb_pos++]);
        else kb_pos = -1;
    }
}

typedef struct { unsigned char buttons[15]; float axes[6]; } GLFWgamepadstate;
#define JOK(jid) ((jid) >= 0 && (jid) < NPADS && pad_present[jid])
static int glfwGetGamepadState(int jid, GLFWgamepadstate *s) {
    if (!JOK(jid)) return 0;
    memcpy(s->buttons, gp_buttons[jid], 15); memcpy(s->axes, gp_axes[jid], sizeof gp_axes[jid]);
    return 1;
}
static int glfwJoystickPresent(int jid) { return JOK(jid); }
static int glfwJoystickIsGamepad(int jid) { return JOK(jid); }
static const float *glfwGetJoystickAxes(int jid, int *n) { *n = JOK(jid) ? 6 : 0; return JOK(jid) ? gp_axes[jid] : NULL; }
static const unsigned char *glfwGetJoystickButtons(int jid, int *n) { *n = JOK(jid) ? 15 : 0; return JOK(jid) ? gp_buttons[jid] : NULL; }
static const unsigned char *glfwGetJoystickHats(int jid, int *n) { *n = JOK(jid) ? 1 : 0; return JOK(jid) ? gp_hat[jid] : NULL; }
static const char *glfwGetJoystickName(int jid) { return JOK(jid) ? "Nintendo Switch Controller" : NULL; }
static const char *glfwGetGamepadName(int jid) { return JOK(jid) ? "Nintendo Switch Controller" : NULL; }
// the GUID differs per slot so the game keeps each player's bindings apart
static const char *glfwGetJoystickGUID(int jid) {
    static const char *g[NPADS] = { "030000007e0500000920000000000000", "030000007e0500000920000000000001",
                                    "030000007e0500000920000000000002", "030000007e0500000920000000000003" };
    return JOK(jid) ? g[jid] : NULL;
}
static int glfwUpdateGamepadMappings(const char *s) { (void)s; return 1; }

// USB keyboard: HID usage -> GLFW key
static int hid_to_glfw(int u) {
    if (u >= 0x04 && u <= 0x1d) return 65 + (u - 0x04);           // A-Z
    if (u >= 0x1e && u <= 0x26) return 49 + (u - 0x1e);           // 1-9
    if (u == 0x27) return 48;                                     // 0
    if (u >= 0x3a && u <= 0x45) return 290 + (u - 0x3a);          // F1-F12
    switch (u) {
    case 0x28: return 257; case 0x29: return 256; case 0x2a: return 259; case 0x2b: return 258; case 0x2c: return 32;
    case 0x2d: return 45; case 0x2e: return 61; case 0x2f: return 91; case 0x30: return 93; case 0x31: return 92;
    case 0x33: return 59; case 0x34: return 39; case 0x35: return 96; case 0x36: return 44; case 0x37: return 46;
    case 0x38: return 47; case 0x39: return 280; case 0x49: return 260; case 0x4a: return 268; case 0x4b: return 266;
    case 0x4c: return 261; case 0x4d: return 269; case 0x4e: return 267; case 0x4f: return 262; case 0x50: return 263;
    case 0x51: return 264; case 0x52: return 265; case 0xe0: return 341; case 0xe1: return 340; case 0xe2: return 342;
    case 0xe4: return 345; case 0xe5: return 344; case 0xe6: return 346;
    }
    return -1;
}
static int glfw_to_char(int k, int shift) {
    if (k >= 65 && k <= 90) return shift ? k : k + 32;
    if (k >= 48 && k <= 57) return shift ? ")!@#$%^&*("[k - 48] : k;
    if (k == 32) return 32;
    static const char *lo = "-=[]\\;'`,./", *hi = "_+{}|:\"~<>?";
    static const int ks[] = { 45, 61, 91, 93, 92, 59, 39, 96, 44, 46, 47 };
    for (int i = 0; i < 11; i++) if (ks[i] == k) return shift ? hi[i] : lo[i];
    return 0;
}

// pad->kbm: the controller drives keys and the mouse, for games that only know keyboard and mouse (Minecraft 1.12).
// Laid out by button label, Nintendo-style.
// In game (cursor disabled): left stick WASD, right stick looks, A jump, B sneak, ZR/ZL attack/use, X inventory, Y drop,
// L/R and D-pad left/right hotbar, + pause, - debug screen (F3), left-stick click sprint, right-stick click pick block,
// D-pad up camera view.
// In menus (cursor shown): sticks move the pointer, A (or ZR) clicks, Y right-clicks (split a stack), ZL held is Shift
// (A then quick-moves a stack), B is Escape, X closes the inventory.
enum { K_SPACE = 32, K_A = 65, K_D = 68, K_E = 69, K_F = 70, K_Q = 81, K_S = 83, K_T = 84, K_W = 87,
       K_ESC = 256, K_TAB = 258, K_RIGHT = 262, K_LEFT = 263, K_DOWN = 264, K_UP = 265,
       K_F1 = 290, K_F2 = 291, K_F3 = 292, K_F5 = 294, K_LSHIFT = 340, K_LCTRL = 341 };
static void key_event(int k, int down) {   // from the controller
    if (pad_keys[k] == down) return;
    pad_keys[k] = down;
    key_update(k, 0, 0);
}
static void button_event(int b, int down) {
    if (pad_buttons[b] == down) return;
    pad_buttons[b] = down;
    if (cb.button) cb.button(&win, b, down, 0);
}
static double poll_gyro_dt_yaw_pitch(double dt, double *out_dyaw, double *out_dpitch) {
    *out_dyaw = 0; *out_dpitch = 0;
    if (!lx_gyro_enabled || dt <= 0) return 0;
    u32 style = padGetStyleSet(&pads[0]);
    HidSixAxisSensorHandle h = gyro_hh;
    static u64 prev_hh, prev_pro, prev_dual;
    u64 *prev_sample = &prev_hh;
    if (style & HidNpadStyleTag_NpadHandheld) { h = gyro_hh; prev_sample = &prev_hh; }
    else if (style & HidNpadStyleTag_NpadFullKey) { h = gyro_pro; prev_sample = &prev_pro; }
    else if (style & HidNpadStyleTag_NpadJoyDual) { h = gyro_dual[1]; prev_sample = &prev_dual; }
    HidSixAxisSensorState st[16];
    size_t n = hidGetSixAxisSensorStates(h, st, 16);
    if (!n || !(st[n - 1].attributes & HidSixAxisSensorAttribute_IsConnected)) return 0;

    double wx = 0, wy = 0, wz = 0, ax = 0, ay = -1, az = 0;
    int used = 0;
    for (size_t i = 0; i < n; i++) {
        if (st[i].sampling_number <= *prev_sample) continue;
        wx += st[i].angular_velocity.x;
        wy += st[i].angular_velocity.y;
        wz += st[i].angular_velocity.z;
        ax = st[i].acceleration.x;
        ay = st[i].acceleration.y;
        az = st[i].acceleration.z;
        *prev_sample = st[i].sampling_number;
        used++;
    }
    if (!used) return 0;
    wx /= used; wy /= used; wz /= used;

    // Project angular velocity onto player-space yaw (upright through tabletop hold) and pitch
    double g_yz = hypot(ay, az);
    double yaw_rate = (g_yz > 0.15) ? (wy * ay + wz * az) / g_yz : wz;
    double pitch_rate = -wx;
    if (lx_gyro_invert_y) pitch_rate = -pitch_rate;
    (void)ax;

    // Tiny stationary noise deadzone (turns/sec)
    if (fabs(yaw_rate) < 0.006) yaw_rate = 0;
    if (fabs(pitch_rate) < 0.006) pitch_rate = 0;
    if (cursor_mode == GLFW_CURSOR_DISABLED && (padGetButtons(&pads[0]) & HidNpadButton_Down)) return 0;

    // Switch angular_velocity is in turns/s; 2400 mouse units = 1 full 360-deg turn at MC 100% sensitivity
    double scale = dt * 2400.0 * (double)lx_gyro_sens;
    *out_dyaw = yaw_rate * scale;
    *out_dpitch = pitch_rate * scale;
    return fabs(*out_dyaw) + fabs(*out_dpitch);
}
static void pad_kbm(void) {
    static u64 last_tick;
    static int down_chord_used;
    static int was_ingame = -1;
    u64 now = armGetSystemTick();
    double dt = last_tick ? armTicksToNs(now - last_tick) / 1e9 : 0;
    if (dt > 0.1) dt = 0.1;
    last_tick = now;
    u64 b = padGetButtons(&pads[0]), down = padGetButtonsDown(&pads[0]);
    HidAnalogStickState l = padGetStickPos(&pads[0], 0), r = padGetStickPos(&pads[0], 1);
    double lx = l.x / 32767.0, ly = l.y / 32767.0, rx = r.x / 32767.0, ry = r.y / 32767.0;
    int ingame = cursor_mode == GLFW_CURSOR_DISABLED;
    int down_held = (b & HidNpadButton_Down) != 0;
    if (!down_held || !ingame) down_chord_used = 0;
    else if (b & (HidNpadButton_X | HidNpadButton_Y | HidNpadButton_A | HidNpadButton_B | HidNpadButton_Minus))
        down_chord_used = 1;
    static int first_in;
    if (!first_in && (b || fabs(lx) > 0.25 || fabs(ly) > 0.25 || fabs(rx) > 0.25 || fabs(ry) > 0.25)) {
        first_in = 1;
        lx_logf("pad_kbm: first input b=%#lx ingame=%d cb=(cur=%p btn=%p key=%p)\n",
                (unsigned long)b, ingame, (void *)cb.cursor, (void *)cb.button, (void *)cb.key);
    }
    if (down_held && (down & HidNpadButton_Minus)) {
        lx_gyro_enabled = !lx_gyro_enabled;
        lx_logf("gyro: %s\n", lx_gyro_enabled ? "ON" : "OFF");
    }
    if (ingame) {
        int chord = down_held;
        key_event(K_RIGHT, 0); key_event(K_LEFT, 0); key_event(K_DOWN, 0); key_event(K_UP, 0);
        key_event(K_W, ly > 0.4); key_event(K_S, ly < -0.4); key_event(K_A, lx < -0.4); key_event(K_D, lx > 0.4);
        key_event(K_SPACE, !chord && !!(b & HidNpadButton_A));
        key_event(K_LSHIFT, !chord && !!(b & HidNpadButton_B));
        key_event(K_Q, !chord && !!(b & HidNpadButton_Y));
        key_event(K_LCTRL, !!(b & HidNpadButton_StickL));
        key_event(K_F, chord && !!(b & HidNpadButton_X));   // D-Pad Down + X: offhand swap
        key_event(K_T, chord && !!(b & HidNpadButton_Y));   // D-Pad Down + Y: chat
        key_event(K_F2, chord && !!(b & HidNpadButton_A));  // D-Pad Down + A: screenshot
        key_event(K_F1, chord && !!(b & HidNpadButton_B));  // D-Pad Down + B: toggle HUD
        key_event(K_F5, !!(b & HidNpadButton_Up));
        key_event(K_TAB, chord && !down_chord_used);
        key_event(K_F3, !chord && !!(b & HidNpadButton_Minus));
        button_event(0, !!(b & HidNpadButton_ZR)); button_event(1, !!(b & HidNpadButton_ZL));
        button_event(2, !!(b & HidNpadButton_StickR));
        if (cb.scroll && (down & (HidNpadButton_L | HidNpadButton_Left))) cb.scroll(&win, 0, 1);
        if (cb.scroll && (down & (HidNpadButton_R | HidNpadButton_Right))) cb.scroll(&win, 0, -1);
        double dz = 0.12, speed = 900 * dt;   // look: pixels/s at full tilt, squared response for fine aim
        double mx = fabs(rx) > dz ? rx * fabs(rx) : 0, my = fabs(ry) > dz ? ry * fabs(ry) : 0;
        double dx = mx * speed, dy = -my * speed;
        double gy_yaw = 0, gy_pitch = 0;
        poll_gyro_dt_yaw_pitch(dt, &gy_yaw, &gy_pitch);
        dx += gy_yaw; dy += gy_pitch;
        if (dx != 0 || dy != 0) { mouse_x += dx; mouse_y += dy; if (cb.cursor) cb.cursor(&win, mouse_x, mouse_y); }
    } else {
        // nothing stays held into a menu, except keys that menus read too (re-pressing E while X is still down would
        // close the inventory X just opened, over and over)
        if (was_ingame != 0) {
            for (int k = 0; k < 512; k++) if (pad_keys[k] && k != K_ESC && k != K_LSHIFT && k != K_E) key_event(k, 0);
        }
        button_event(2, 0);
        double dz = 0.15, speed = 700.0 * ((double)H / 720.0) * dt;
        double mx = fabs(lx) > dz ? lx : fabs(rx) > dz ? rx : 0, my = fabs(ly) > dz ? ly : fabs(ry) > dz ? ry : 0;
        if (mx || my) {
            mouse_x += mx * speed; mouse_y -= my * speed;
            if (mouse_x < 0) mouse_x = 0;
            if (mouse_x > W - 1) mouse_x = W - 1;
            if (mouse_y < 0) mouse_y = 0;
            if (mouse_y > H - 1) mouse_y = H - 1;
            if (cb.cursor) cb.cursor(&win, mouse_x, mouse_y);
        }
        button_event(0, !!(b & (HidNpadButton_A | HidNpadButton_ZR)));
        button_event(1, !!(b & HidNpadButton_Y));
        key_event(K_LSHIFT, !!(b & HidNpadButton_ZL));
        key_event(K_ESC, !!(b & HidNpadButton_B));
        key_event(K_UP,    !!(b & HidNpadButton_Up));
        key_event(K_DOWN,  !!(b & HidNpadButton_Down));
        key_event(K_LEFT,  !!(b & HidNpadButton_Left));
        key_event(K_RIGHT, !!(b & HidNpadButton_Right));
    }
    key_event(K_E, !!(b & HidNpadButton_X) && !(ingame && down_held));
    if (ingame) key_event(K_ESC, !!(b & HidNpadButton_Plus));
    was_ingame = ingame;
}

static void glfwPollEvents(void) {
    if (!appletMainLoop()) { win.should_close = 1; if (cb.close) cb.close(&win); }
    if (!size_sent && cb.size) { size_sent = 1; cb.size(&win, W, H); }
    if (!fbsize_sent && cb.fbsize) { fbsize_sent = 1; cb.fbsize(&win, W, H); }
    update_pad();
    if (padkbm) pad_kbm();
    else if (lx_gyro_enabled && cursor_mode == GLFW_CURSOR_DISABLED) {
        static u64 gyro_last_tick;
        u64 now = armGetSystemTick();
        double dt = gyro_last_tick ? armTicksToNs(now - gyro_last_tick) / 1e9 : 0;
        if (dt > 0.1) dt = 0.1;
        gyro_last_tick = now;
        double gy_yaw = 0, gy_pitch = 0;
        if (poll_gyro_dt_yaw_pitch(dt, &gy_yaw, &gy_pitch) > 0 && cb.cursor) {
            mouse_x += gy_yaw; mouse_y += gy_pitch;
            cb.cursor(&win, mouse_x, mouse_y);
        }
    }
    // touchscreen -> mouse: one finger = left button, two fingers = right button
    HidTouchScreenState ts;
    if (hidGetTouchScreenStates(&ts, 1)) {
        // A two-finger gesture stays the right button until every finger is up: lifting one finger first must not turn the
        // other into a left click (it dismissed the menu the right click had just opened) or move the cursor off the
        // row that was tapped.
        // Holding one finger still for a second is a right click too (it takes over from the left button and keeps the
        // cursor where it was, like the two-finger gesture).
        static int multi, held, moved;
        static u64 t0; static int x0, y0;
        if (ts.count >= 2) multi = 1;
        if (ts.count == 0) multi = held = moved = 0;
        else if (ts.count == 1 && !t0) { t0 = armGetSystemTick(); x0 = ts.touches[0].x; y0 = ts.touches[0].y; }
        if (ts.count == 0) t0 = 0;
        else if (!multi && !held && !moved) {
            int dx = (int)ts.touches[0].x - x0, dy = (int)ts.touches[0].y - y0;
            if (dx * dx + dy * dy > 20 * 20) moved = 1;
            else if (armTicksToNs(armGetSystemTick() - t0) >= 1000000000ull) held = 1;
        }
        int want = ts.count >= 2 || held ? 1 : multi ? -1 : ts.count - 1;
        if (ts.count && !multi && !held) {
            double x = ts.touches[0].x * W / 1280.0, y = ts.touches[0].y * H / 720.0;
            if (x != mouse_x || y != mouse_y) { mouse_x = x; mouse_y = y; if (cb.cursor) cb.cursor(&win, x, y); }
        }
        // The cursor moves at once but button changes are 3 polls late: the game's popup menus only take a click on the
        // item that was already highlighted, and a click in the same frame as the move needed a second tap.
        static int hist[4] = { -1, -1, -1, -1 };
        memmove(hist, hist + 1, 3 * sizeof hist[0]); hist[3] = want;
        want = hist[0];
        if (want != mouse_btn) {
            if (mouse_btn >= 0 && cb.button) cb.button(&win, mouse_btn, 0, 0);
            mouse_btn = want;
            if (want >= 0 && cb.button) cb.button(&win, want, 1, 0);
        }
    }
    // keyboard
    static int kb_any_down;
    HidKeyboardState ks;
    if (hidGetKeyboardStates(&ks, 1)) {
        u64 any = ks.keys[0] | ks.keys[1] | ks.keys[2] | ks.keys[3];
        if (any || kb_any_down) {
            int shift = (ks.modifiers & HidKeyboardModifier_Shift) != 0;
            for (int u = 0; u < 256; u++) {
                int k = hid_to_glfw(u);
                if (k < 0) continue;
                int down = (ks.keys[u / 64] >> (u % 64)) & 1;
                if (down == kb_keys[k]) continue;
                kb_keys[k] = down;
                key_update(k, u, shift);
                int c = glfw_to_char(k, shift);
                if (down && c && cb.chr) cb.chr(&win, c);
            }
            kb_any_down = (any != 0);
        }
    }
}
static void glfwWaitEvents(void) { glfwPollEvents(); }
static void glfwWaitEventsTimeout(double t) { (void)t; glfwPollEvents(); }
static void glfwPostEmptyEvent(void) {}
static int glfwGetKey(Win *w, int k) { (void)w; return k >= 0 && k < 512 ? keys[k] : 0; }
static int glfwGetMouseButton(Win *w, int b) { (void)w; return b >= 0 && b < 3 ? b == mouse_btn || pad_buttons[b] : 0; }
static void glfwGetCursorPos(Win *w, double *x, double *y) { (void)w; if (x) *x = mouse_x; if (y) *y = mouse_y; }
static void glfwSetCursorPos(Win *w, double x, double y) { (void)w; mouse_x = x; mouse_y = y; }
static int glfwGetInputMode(Win *w, int m) { (void)w; return m == GLFW_CURSOR ? cursor_mode : 0; }
static void glfwSetInputMode(Win *w, int m, int v) { (void)w; if (m == GLFW_CURSOR) cursor_mode = v; }
static const char *glfwGetKeyName(int k, int s) { (void)k; (void)s; return NULL; }
static int glfwGetKeyScancode(int k) { return k; }
static int glfwGetPlatform(void) { return GLFW_PLATFORM_NULL; }
static int glfwPlatformSupported(int p) { return p == GLFW_PLATFORM_NULL; }
static void glfwGetVersion(int *a, int *b, int *c) { if (a) *a = 3; if (b) *b = 4; if (c) *c = 0; }
static const char *glfwGetVersionString(void) { return "3.4.0 lxnx (libnx, EGL)"; }
static int glfwGetError(const char **d) { if (d) *d = NULL; return 0; }
static const char *glfwGetClipboardString(Win *w) { (void)w; return ""; }
static int glfwRawMouseMotionSupported(void) { return 0; }
static int glfwVulkanSupported(void) { return 0; }

#define SETCB(name, field) static void *name(void *w, void *f) { (void)w; void *o = (void *)cb.field; cb.field = f; return o; }
SETCB(glfwSetKeyCallback, key)
SETCB(glfwSetCharCallback, chr)
SETCB(glfwSetMouseButtonCallback, button)
SETCB(glfwSetCursorPosCallback, cursor)
SETCB(glfwSetScrollCallback, scroll)
static void *glfwSetWindowSizeCallback(void *w, void *f) { (void)w; void *o = (void *)cb.size; cb.size = f; if (f) size_sent = 0; return o; }
static void *glfwSetFramebufferSizeCallback(void *w, void *f) { (void)w; void *o = (void *)cb.fbsize; cb.fbsize = f; if (f) fbsize_sent = 0; return o; }
SETCB(glfwSetWindowFocusCallback, focus)
SETCB(glfwSetWindowCloseCallback, close)
static void *glfwSetErrorCallback(void *f) { void *o = (void *)cb.error; cb.error = f; return o; }
static void *glfwSetJoystickCallback(void *f) { void *o = (void *)cb.joystick; cb.joystick = f; return o; }

// everything else: accepted and ignored
static long glfw_noop(void) { return 0; }
static int dummy_cursor;
static void *glfwCreateCursor(void) { return &dummy_cursor; }   // no pointer on the Switch; the game only needs a handle

#define F(n) { #n, (GLFWfn)n }
#define N(n) { #n, (GLFWfn)glfw_noop }
static const struct { const char *name; GLFWfn fn; } glfw_table[] = {
    F(glfwInit), F(glfwTerminate), F(glfwCreateWindow), F(glfwDestroyWindow), F(glfwMakeContextCurrent),
    F(glfwGetCurrentContext), F(glfwSwapBuffers), F(glfwSwapInterval), F(glfwGetProcAddress), F(glfwExtensionSupported),
    F(glfwWindowShouldClose), F(glfwSetWindowShouldClose), F(glfwGetWindowSize), F(glfwGetFramebufferSize),
    F(glfwGetWindowPos), F(glfwGetWindowFrameSize), F(glfwGetWindowContentScale), F(glfwGetWindowAttrib),
    F(glfwSetWindowUserPointer), F(glfwGetWindowUserPointer), F(glfwGetWindowOpacity), F(glfwGetWindowTitle),
    F(glfwGetWindowMonitor), F(glfwGetMonitors), F(glfwGetPrimaryMonitor), F(glfwGetVideoMode), F(glfwGetVideoModes),
    F(glfwGetMonitorPos), F(glfwGetMonitorWorkarea), F(glfwGetMonitorPhysicalSize), F(glfwGetMonitorContentScale),
    F(glfwGetMonitorName), F(glfwGetTime), F(glfwSetTime), F(glfwGetTimerValue), F(glfwGetTimerFrequency),
    F(glfwGetGamepadState), F(glfwJoystickPresent), F(glfwJoystickIsGamepad), F(glfwGetJoystickAxes),
    F(glfwGetJoystickButtons), F(glfwGetJoystickHats), F(glfwGetJoystickName), F(glfwGetGamepadName),
    F(glfwGetJoystickGUID), F(glfwUpdateGamepadMappings), F(glfwPollEvents), F(glfwWaitEvents), F(glfwWaitEventsTimeout),
    F(glfwPostEmptyEvent), F(glfwGetKey), F(glfwGetMouseButton), F(glfwGetCursorPos), F(glfwSetCursorPos),
    F(glfwGetInputMode), F(glfwGetKeyName), F(glfwGetKeyScancode), F(glfwGetPlatform), F(glfwPlatformSupported),
    F(glfwGetVersion), F(glfwGetVersionString), F(glfwGetError), F(glfwGetClipboardString), F(glfwRawMouseMotionSupported), F(glfwVulkanSupported),
    F(glfwSetKeyCallback), F(glfwSetCharCallback), F(glfwSetMouseButtonCallback), F(glfwSetCursorPosCallback),
    F(glfwSetScrollCallback), F(glfwSetWindowSizeCallback), F(glfwSetFramebufferSizeCallback), F(glfwSetWindowFocusCallback),
    F(glfwSetWindowCloseCallback), F(glfwSetErrorCallback), F(glfwSetJoystickCallback),
    N(glfwInitHint), N(glfwInitAllocator), N(glfwSetMonitorUserPointer), N(glfwGetMonitorUserPointer), N(glfwSetMonitorCallback),
    N(glfwSetGamma), N(glfwGetGammaRamp), N(glfwSetGammaRamp), N(glfwDefaultWindowHints), N(glfwWindowHint),
    N(glfwWindowHintString), N(glfwSetWindowTitle), N(glfwSetWindowIcon), N(glfwSetWindowPos), N(glfwSetWindowSizeLimits),
    N(glfwSetWindowAspectRatio), N(glfwSetWindowSize), N(glfwSetWindowOpacity), N(glfwIconifyWindow), N(glfwRestoreWindow),
    N(glfwMaximizeWindow), N(glfwShowWindow), N(glfwHideWindow), N(glfwFocusWindow), N(glfwRequestWindowAttention),
    N(glfwSetWindowMonitor), N(glfwSetWindowAttrib), N(glfwSetWindowPosCallback), N(glfwSetWindowRefreshCallback),
    N(glfwSetWindowIconifyCallback), N(glfwSetWindowMaximizeCallback), N(glfwSetWindowContentScaleCallback),
    F(glfwSetInputMode), F(glfwCreateCursor), { "glfwCreateStandardCursor", (GLFWfn)glfwCreateCursor }, N(glfwDestroyCursor), N(glfwSetCursor),
    N(glfwGetPreeditCursorRectangle), N(glfwSetPreeditCursorRectangle), N(glfwResetPreeditText), N(glfwGetPreeditCandidate),
    N(glfwSetCharModsCallback), N(glfwSetPreeditCallback), N(glfwSetIMEStatusCallback), N(glfwSetPreeditCandidateCallback),
    N(glfwSetCursorEnterCallback), N(glfwSetDropCallback), N(glfwSetJoystickUserPointer), N(glfwGetJoystickUserPointer),
    N(glfwSetClipboardString),
};

static LxGlfwCallbacks ext_cb;
static void ext_key_cb(Win *w, int key, int scancode, int action, int mods) {
    if (ext_cb.key) ext_cb.key((void *)w, key, scancode, action, mods);
}
static void ext_chr_cb(Win *w, unsigned codepoint) {
    if (ext_cb.chr) ext_cb.chr((void *)w, codepoint);
}
static void ext_button_cb(Win *w, int button, int action, int mods) {
    if (ext_cb.button) ext_cb.button((void *)w, button, action, mods);
}
static void ext_cursor_cb(Win *w, double x, double y) {
    if (ext_cb.cursor) ext_cb.cursor((void *)w, x, y);
}
static void ext_scroll_cb(Win *w, double xoff, double yoff) {
    if (ext_cb.scroll) ext_cb.scroll((void *)w, xoff, yoff);
}
static void ext_size_cb(Win *w, int width, int height) {
    if (ext_cb.size) ext_cb.size((void *)w, width, height);
}
static void ext_fbsize_cb(Win *w, int width, int height) {
    if (ext_cb.fbsize) ext_cb.fbsize((void *)w, width, height);
}
static void ext_focus_cb(Win *w, int focused) {
    if (ext_cb.focus) ext_cb.focus((void *)w, focused);
}
static void ext_close_cb(Win *w) {
    if (ext_cb.close) ext_cb.close((void *)w);
}

void lx_glfw_backend_set_callbacks(const LxGlfwCallbacks *callbacks) {
    if (callbacks) ext_cb = *callbacks;
    else memset(&ext_cb, 0, sizeof ext_cb);
    cb.key = ext_cb.key ? ext_key_cb : NULL;
    cb.chr = ext_cb.chr ? ext_chr_cb : NULL;
    cb.button = ext_cb.button ? ext_button_cb : NULL;
    cb.cursor = ext_cb.cursor ? ext_cursor_cb : NULL;
    cb.scroll = ext_cb.scroll ? ext_scroll_cb : NULL;
    cb.size = ext_cb.size ? ext_size_cb : NULL;
    cb.fbsize = ext_cb.fbsize ? ext_fbsize_cb : NULL;
    cb.focus = ext_cb.focus ? ext_focus_cb : NULL;
    cb.close = ext_cb.close ? ext_close_cb : NULL;
    size_sent = 0;
    fbsize_sent = 0;
}

int lx_glfw_backend_init(void) { return glfwInit(); }
void lx_glfw_backend_terminate(void) { glfwTerminate(); }
void *lx_glfw_backend_create_window(int width, int height, const char *title) {
    return (void *)glfwCreateWindow(width, height, title, NULL, NULL);
}
void lx_glfw_backend_destroy_window(void *win) { glfwDestroyWindow((Win *)win); }
void lx_glfw_backend_make_current(void *win) { glfwMakeContextCurrent((Win *)win); }
void lx_glfw_backend_swap_buffers(void *win) { glfwSwapBuffers((Win *)win); }
int lx_glfw_backend_set_swap_interval(int interval) { return set_swap_interval_shared(interval); }
void *lx_glfw_backend_get_proc(const char *name) { return gl_proc(name); }
void lx_glfw_backend_poll_events(void) { glfwPollEvents(); }
void lx_glfw_backend_get_window_size(void *win, int *width, int *height) {
    glfwGetWindowSize((Win *)win, width, height);
}
int lx_glfw_backend_width(void) { return W; }
int lx_glfw_backend_height(void) { return H; }
void lx_glfw_backend_set_cursor_pos(void *win, double x, double y) {
    glfwSetCursorPos((Win *)win, x, y);
}
void lx_glfw_backend_set_cursor_mode(void *win, int disabled) {
    glfwSetInputMode((Win *)win, GLFW_CURSOR, disabled ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
}
void lx_glfw_backend_set_cursor_visible(int visible) { cursor_visible = visible ? 1 : 0; }

void *lx_alsa_sym(const char *name);

void *lx_jit_reserve(size_t size, intptr_t *delta);
void lx_jit_flush(void *rw, void *rx, size_t size);
int lx_can_read(uintptr_t p, size_t len);
void *lxh_dlsym(const char *lib, const char *name) {
    if (!strcmp(name, "lx_jit_reserve")) return (void *)lx_jit_reserve;
    if (!strcmp(name, "lx_jit_flush")) return (void *)lx_jit_flush;
    if (!strcmp(name, "lx_can_read")) return (void *)lx_can_read;
    if (lib && !strncmp(lib, "libasound", 9)) return lx_alsa_sym(name);
    if (!strncmp(name, "SDL_", 4)) {
        void *fn = lx_sdl3_sym(name);
        if (!fn) lx_logf("sdl3: missing %s\n", name);
        return fn;
    }
    if (!strncmp(name, "shaderc_", 8) || !strncmp(name, "spvc_", 5) ||
        !strncmp(name, "glslang_", 8) ||
        (!strncmp(name, "spv", 3) && name[3] >= 'A' && name[3] <= 'Z')) {
        return lx_renderpearl_sym(name);
    }
    if (!strncmp(name, "Java_", 5)) {
        void *fn = lx_jni_compat_sym(name);
        if (!fn) lx_logf("jni: missing %s\n", name);
        return fn;
    }
    if (!strncmp(name, "glfw", 4)) {
        for (size_t i = 0; i < sizeof glfw_table / sizeof *glfw_table; i++)
            if (!strcmp(glfw_table[i].name, name)) return (void *)glfw_table[i].fn;
        lx_logf("glfw: missing %s\n", name);
        return NULL;
    }
    if (!strncmp(name, "gl", 2)) return gl_proc(name);
    if (!strcmp(name, "eglGetProcAddress")) return (void *)gl_proc;   // LWJGL resolves GL through it (no GLX here)
    if (!strncmp(name, "egl", 3)) return (void *)eglGetProcAddress(name);
    (void)lib;
    return NULL;
}
