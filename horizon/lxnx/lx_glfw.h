// Internal backend interface used by the SDL3 shim to reuse the Horizon GLFW/EGL/input plumbing.
#pragma once

typedef struct {
    void (*key)(void *win, int key, int scancode, int action, int mods);
    void (*chr)(void *win, unsigned codepoint);
    void (*button)(void *win, int button, int action, int mods);
    void (*cursor)(void *win, double x, double y);
    void (*scroll)(void *win, double xoff, double yoff);
    void (*size)(void *win, int width, int height);
    void (*fbsize)(void *win, int width, int height);
    void (*focus)(void *win, int focused);
    void (*close)(void *win);
} LxGlfwCallbacks;

int lx_glfw_backend_init(void);
void lx_glfw_backend_terminate(void);
void *lx_glfw_backend_create_window(int width, int height, const char *title);
void lx_glfw_backend_destroy_window(void *win);
void lx_glfw_backend_make_current(void *win);
void lx_glfw_backend_swap_buffers(void *win);
int lx_glfw_backend_set_swap_interval(int interval);
void *lx_glfw_backend_get_proc(const char *name);
void lx_glfw_backend_poll_events(void);
void lx_glfw_backend_get_window_size(void *win, int *width, int *height);
int lx_glfw_backend_width(void);
int lx_glfw_backend_height(void);
void lx_glfw_backend_set_cursor_pos(void *win, double x, double y);
void lx_glfw_backend_set_cursor_mode(void *win, int disabled);
void lx_glfw_backend_set_cursor_visible(int visible);
void lx_glfw_backend_set_callbacks(const LxGlfwCallbacks *callbacks);
