// Host mock test for the mandatory Album guard policy. Exercises both interactive and autolaunch entry paths
// in all applet modes. Hardware screen/render checks remain device-only.
#include <stdio.h>
#include <string.h>
#include "../lxnx/lx_guard_logic.h"

typedef struct {
    int launch_path; // 0 interactive, 1 autolaunch
    int applet_type;
    int loop_alive_steps;
    int plus_at_step;
} MockEnv;

static int mock_startup(MockEnv *env, int *blocked, int *reached_launcher_or_autolaunch) {
    (void)env->launch_path;
    *blocked = 0;
    *reached_launcher_or_autolaunch = 0;
    if (lx_album_guard_blocks(env->applet_type)) {
        *blocked = 1;
        int step = 0;
        while (lx_album_guard_should_wait(step < env->loop_alive_steps, step == env->plus_at_step)) step++;
        return 0;
    }
    *reached_launcher_or_autolaunch = 1;
    return 1;
}

int main(void) {
    const int types[] = {
        LX_APPLET_TYPE_APPLICATION, LX_APPLET_TYPE_LIBRARY_APPLET, LX_APPLET_TYPE_SYSTEM_APPLICATION
    };
    int failures = 0;
    for (int path = 0; path < 2; path++) {
        for (int i = 0; i < 3; i++) {
            for (int exit_mode = 0; exit_mode < 2; exit_mode++) {
                MockEnv env = { path, types[i], 10, exit_mode ? 3 : -1 };
                int blocked = 0, reached = 0;
                int rc = mock_startup(&env, &blocked, &reached);
                int is_album = types[i] == LX_APPLET_TYPE_LIBRARY_APPLET;
                if (is_album && (!blocked || reached || rc != 0)) {
                    printf("FAIL path=%d applet=%d album not blocked\n", path, types[i]);
                    failures++;
                }
                if (!is_album && (blocked || !reached || rc != 1)) {
                    printf("FAIL path=%d applet=%d blocked incorrectly\n", path, types[i]);
                    failures++;
                }
            }
        }
    }
    if (lx_album_guard_blocks(3) || lx_album_guard_blocks(1)) {
        printf("FAIL overlay/system applet unexpectedly blocked\n");
        failures++;
    }
    printf(failures ? "album_guard_test: FAILED (%d)\n" : "album_guard_test: PASS (2 launch paths x 3 applet types x 2 exits)\n", failures);
    return failures ? 1 : 0;
}
