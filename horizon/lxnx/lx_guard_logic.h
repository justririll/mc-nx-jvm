// Pure Album-mode guard policy shared by the Horizon entry point and host tests.
#pragma once

// libnx AppletType values: 0=Application, 1=SystemApplet, 2=LibraryApplet,
// 3=OverlayApplet, 4=SystemApplication.
#define LX_APPLET_TYPE_APPLICATION 0
#define LX_APPLET_TYPE_LIBRARY_APPLET 2
#define LX_APPLET_TYPE_SYSTEM_APPLICATION 4

static inline int lx_album_guard_blocks(int applet_type) {
    return applet_type == LX_APPLET_TYPE_LIBRARY_APPLET;
}

static inline int lx_album_guard_should_wait(int applet_loop_alive, int plus_pressed) {
    return applet_loop_alive && !plus_pressed;
}
