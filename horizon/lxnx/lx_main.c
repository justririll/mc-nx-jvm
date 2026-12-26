// Process entry and syscall dispatch. main() builds what a Linux kernel would hand a static executable
// (argv/envp/auxv with program headers describing the TLS segment) and starts the Java side on this thread,
// on a big stack of its own.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <malloc.h>
#include <elf.h>
#include <sys/stat.h>
#include <unistd.h>
#include "lx.h"
#include "lx_guard_logic.h"
#include "lx_modules.h"
#include "lx_diag.h"


FILE *lx_log;
uintptr_t lx_main_stack_lo, lx_main_stack_hi;
static Mutex log_lock;

// Lines collect in memory and go to the file in one open/append/close (the debug service can read it while we run: an
// open file is locked). The watchdog flushes every 100 ms and before it traps, the fatal paths flush; a hard crash
// loses at most the last 100 ms. Opening the file per line cost ~6 ms a line, a third of startup with chatty mods.
static char log_buf[64 << 10];
static size_t log_len;
static void log_flush_locked(void) {
    if (!log_len) return;
    FILE *f = fopen(LX_ROOT "/lx.log", "ab");
    if (f) { fwrite(log_buf, 1, log_len, f); fclose(f); }
    log_len = 0;
}
// never block for long: a thread that dies or overflows its stack while logging would otherwise freeze every logger,
// the watchdog and its hang detector included (seen with Minecraft's server thread)
static int log_lock_try(void) {
    for (int i = 0; i < 200; i++) { if (mutexTryLock(&log_lock)) return 1; svcSleepThread(1000000); }
    return 0;
}
void lx_log_flush(void) {
    if (!lx_log || !log_lock_try()) return;
    log_flush_locked();
    mutexUnlock(&log_lock);
}
// Periodic flush helper: only flush when forced (timed tick) or the buffer is worth an SD write.
static void lx_log_flush_if_needed(int force) {
    if (force || __atomic_load_n(&log_len, __ATOMIC_RELAXED) >= 16384) lx_log_flush();
}
void lx_log_write(const void *buf, size_t n) {
    if (!lx_log || !log_lock_try()) return;
    if (log_len + n > sizeof log_buf) log_flush_locked();
    if (n > sizeof log_buf) { FILE *f = fopen(LX_ROOT "/lx.log", "ab"); if (f) { fwrite(buf, 1, n, f); fclose(f); } }
    else { memcpy(log_buf + log_len, buf, n); log_len += n; }
    mutexUnlock(&log_lock);
}

void lx_logf(const char *fmt, ...) {
    if (!lx_log) return;
    char line[1024];
    va_list ap; va_start(ap, fmt);
    int k = snprintf(line, sizeof line, "[%8.3f] ", armTicksToNs(armGetSystemTick()) / 1e9);
    vsnprintf(line + k, sizeof line - k, fmt, ap);
    va_end(ap);
    lx_log_write(line, strlen(line));
}


// Mandatory Album-mode guard. Runs before lx_fs_init, networking, log rotation, SDL, downloads or JVM setup.
// Only AppletType_LibraryApplet (Album) is blocked; Title Override (SystemApplication) and Application work.
static int lx_album_warning_screen(void) {
    PrintConsole *con = consoleInit(NULL);
    if (con) {
        consoleClear();
        consoleSetWindow(con, 22, 22, 40, 2);
        con->flags |= CONSOLE_COLOR_BOLD;
        printf("\x1b[1mMinecraft cannot run in Applet Mode.\x1b[0m\n");
        consoleUpdate(con);
    }
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
        if (con) consoleUpdate(con);
        svcSleepThread(16666666ll);
    }
    if (con) consoleExit(con);
    return 0;
}

static void lx_log_system_state(const char *tag) {
    u64 used = 0, total = 0;
    svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
    svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
    int applet_type = (int)appletGetAppletType();
    int op_mode = (int)appletGetOperationMode();
    lx_logf("diag %s: applet_type=%d operation_mode=%d memory_used=%llu MiB memory_total=%llu MiB\n",
            tag, applet_type, op_mode, (unsigned long long)(used >> 20), (unsigned long long)(total >> 20));
    if (total && total < (2800ull << 20))
        lx_logf("diag %s: low-memory applet context detected; launch via Title Override for full memory\n", tag);
    lx_log_flush();
}

static int lx_show_startup_error(const char *message) {
    PrintConsole *con = consoleInit(NULL);
    if (con) {
        consoleClear();
        consoleSetWindow(con, 4, 20, 72, 6);
        printf("ERROR: %s\n", message);
        consoleUpdate(con);
    }
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
        if (con) consoleUpdate(con);
        svcSleepThread(16666666ll);
    }
    if (con) consoleExit(con);
    return 1;
}

_Noreturn void lx_fatal(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    char line[1024];
    vsnprintf(line, sizeof line, fmt, ap);
    lx_log_write("FATAL: ", 7); lx_log_write(line, strlen(line));
    va_end(ap);
    lx_log_flush();
    exit(1);
}

extern char __start__[];
// newlib's abort() (Mesa asserts, libstdc++) quits silently; log who called it, then trap for a crash report with a stack
_Noreturn void abort(void) {
    lx_logf("abort() from pz+%#lx\n", (uintptr_t)__builtin_return_address(0) - (uintptr_t)__start__);
    lx_log_flush();
    __builtin_trap();
}

// Linked with --wrap=fatalThrow,--wrap=diagAbortWithResult: Mesa's Switch winsys calls these when the display queue
// fails, which takes the whole console down until a reboot. Log the result and caller, then crash just this app so
// Atmosphere writes a report with every thread's stack.
static _Noreturn void app_fatal(const char *what, Result rc, void *caller) {
    lx_logf("%s(%#x = %u-%04u) from pz+%#lx\n", what, rc, 2000 + R_MODULE(rc), R_DESCRIPTION(rc), (uintptr_t)caller - (uintptr_t)__start__);
    lx_log_flush();
    svcBreak(BreakReason_Panic, 0, 0);
    for (;;) svcSleepThread(1000000000ll);
}
void __wrap_fatalThrow(Result rc) { app_fatal("fatalThrow", rc, __builtin_return_address(0)); }
void __wrap_diagAbortWithResult(Result rc) { app_fatal("diagAbortWithResult", rc, __builtin_return_address(0)); }

// Horizon CPU/GPU boost mode (FastLoad boosts CPU and throttles GPU during loading).
static int cpu_boost;
static int jvm_started;
void lx_set_cpu_boost(int fast_load) {
    fast_load = fast_load != 0;
    if (cpu_boost == fast_load) return;
    ApmCpuBoostMode mode = fast_load ? ApmCpuBoostMode_FastLoad : ApmCpuBoostMode_Normal;
    Result rc = appletSetCpuBoostMode(mode);
    if (R_FAILED(rc)) {
        lx_logf("cpu boost: %s failed (%#x)\n", fast_load ? "FastLoad" : "Normal", rc);
        return;
    }
    cpu_boost = fast_load;
    lx_logf("cpu boost: %s\n", fast_load ? "FastLoad" : "Normal");
}

static int socket_inited;
static void at_exit(void) {
    lx_logf("atexit: process exiting\n");
    if (socket_inited) { socketExit(); socket_inited = 0; }
    lx_set_cpu_boost(0);
    lx_log_flush();
}

_Noreturn void lx_exit_process(int code) {
    lx_logf("exit(%d)\n", code);
    lx_set_cpu_boost(0);
    lx_log_flush();
    if (code != 0) {
        FILE *ef = fopen(LX_ROOT "/last_exit", "w");
        if (ef) { fprintf(ef, "%d\n", code); fclose(ef); }
    } else {
        remove(LX_ROOT "/last_exit");
    }
    // libnx's exit returns to the loader with the main thread's saved context; after the JVM starts, live
    // watchdog/statlog/JVM threads and the switched stack would crash Atmosphère/hbl, so leave directly.
    if (jvm_started || threadGetCurHandle() != envGetMainThreadHandle()) svcExitProcess();
    exit(code);
}

volatile int lx_sys_trace = 0;   // debug: log every syscall (but futex/yield/clock) once set
long __lx_syscall(long n, long a, long b, long c, long d, long e, long f) {
    int handled;
    static int nfut=0; if (lx_sys_trace && (n != 98 || nfut++ < 25) && n != 124 && n != 113) lx_logf("sys %ld(%lx, %lx, %lx, %lx)\n", n, a, b, c, d);
    // HotSpot and musl hit these frequently across threads. They do not use the FS or memory map.
    switch (n) {
    case LX_clock_gettime: case LX_clock_nanosleep: case LX_nanosleep:
    case LX_gettimeofday: case LX_gettid:
    case LX_futex: case LX_sched_yield:
        return lx_sys_thread(n, a, b, c, d, e, f, &handled);
    }
    long r = lx_sys_fs(n, a, b, c, d, e, f, &handled);
    if (!handled) r = lx_sys_thread(n, a, b, c, d, e, f, &handled);
    if (!handled) r = lx_sys_mem(n, a, b, c, d, e, f, &handled);
    if (!handled) { lx_logf("unimplemented syscall %ld (%lx, %lx, %lx)\n", n, a, b, c); r = -LX_ENOSYS; }
    return r;
}

extern char __tdata_lma[], __tdata_lma_end[], __tls_start[], __tls_end[];
extern const uint64_t __tls_align[];
void lx_fs_init(void);
void lx_thread_init_main(void);
int lx_java_entry(long *block);
_Noreturn void lx_call_on_stack(void *arg, int (*fn)(void *), void *stack_top, uintptr_t *save_sp);

static Elf64_Phdr phdrs[2];
static uint8_t at_random[16];

// Debug aid for hangs: creating sdmc:/pz/crashnow makes us crash on purpose, so Atmosphère writes a report with
// every thread's backtrace.
volatile u64 lx_last_swap;   // hang detector: no frame for a minute once frames started -> crash report with every stack
extern volatile u64 lx_gl_last_tick;
extern volatile int lx_gl_armed;
// The watchdog takes no locks (no malloc, no log, no newlib FILE): a thread stuck holding newlib's heap lock froze
// it once, hang detector included. It breaks first; the statistics line lives in its own thread (statlog).
static void watchdog(void *arg) {
    (void)arg;
    u64 prev = armGetSystemTick();
    for (int n = 0;; n++) {
        svcSleepThread(100000000ll);
        lx_log_flush_if_needed(n % 10 == 0);
        // The system tick keeps running while the console sleeps (or we sit suspended behind the HOME menu), and all
        // our threads stop. Back from that, the time since the last frame says nothing: start counting again.
        u64 now = armGetSystemTick();
        if ((s64)(now - prev) > (s64)armNsToTicks(2000000000ull)) {
            if (lx_last_swap) lx_last_swap = now;
            lx_gl_last_tick = now;
        }
        prev = now;
        if (lx_gl_armed && (s64)(armGetSystemTick() - lx_gl_last_tick) > (s64)armNsToTicks(400000000ull))
            svcBreak(BreakReason_Panic, 0, 0);   // debug trap armed by the GL tracer
        if (lx_last_swap && (s64)(armGetSystemTick() - lx_last_swap) > (s64)armNsToTicks(180000000000ull))
            svcBreak(BreakReason_Panic, 0, 0);   // no frame for 3 min: crash report with every thread's stack (loading mods on a slow SD card can take over 30 s without one)
        struct stat st;
        if (n % 20 == 0 && stat(LX_ROOT "/crashnow", &st) == 0) { unlink(LX_ROOT "/crashnow"); svcBreak(BreakReason_Panic, 0, 0); }
    }
}

int lx_perf_enabled;
static atomic_ulong frames, frame_max_ticks, swap_max_ticks;
static atomic_ulong swap_total_ticks, slow_frames;

static void record_max(atomic_ulong *maximum, unsigned long ticks) {
    unsigned long previous = atomic_load_explicit(maximum, memory_order_relaxed);
    while (previous < ticks &&
           !atomic_compare_exchange_weak_explicit(maximum, &previous, ticks,
                                                  memory_order_relaxed, memory_order_relaxed)) {}
}

void lx_record_swap(u64 start, u64 end) {
    static u64 last_end;
    if (last_end) {
        u64 frame_ticks = end - last_end;
        record_max(&frame_max_ticks, frame_ticks);
        if (frame_ticks > armNsToTicks(33333333))
            atomic_fetch_add_explicit(&slow_frames, 1, memory_order_relaxed);
    }
    last_end = end;
    record_max(&swap_max_ticks, end - start);
    atomic_fetch_add_explicit(&swap_total_ticks, end - start, memory_order_relaxed);
    atomic_fetch_add_explicit(&frames, 1, memory_order_relaxed);
}

static void statlog(void *arg) {
    (void)arg;
    unsigned long last_frames = 0, last_swap_total = 0, last_slow = 0;
    u64 last_tick = armGetSystemTick();
    for (;;) {
        int perf = lx_perf_enabled;
        svcSleepThread(perf ? 2000000000ll : 10000000000ll);
        u64 now = armGetSystemTick();
        unsigned long fr = atomic_load_explicit(&frames, memory_order_relaxed);
        unsigned long swap_total = atomic_load_explicit(&swap_total_ticks, memory_order_relaxed);
        unsigned long slow = atomic_load_explicit(&slow_frames, memory_order_relaxed);
        unsigned long frame_max = atomic_exchange_explicit(&frame_max_ticks, 0, memory_order_relaxed);
        unsigned long swap_max = atomic_exchange_explicit(&swap_max_ticks, 0, memory_order_relaxed);
        double seconds = armTicksToNs(now - last_tick) / 1e9;
        unsigned long frame_count = fr - last_frames;
        double mean_swap_ms = frame_count ? armTicksToNs(swap_total - last_swap_total) / (1e6 * frame_count) : 0;
        lx_logf("fps %.1f, frames >33.3 ms %lu, longest frame %.1f ms, EGL swap avg/max %.1f/%.1f ms\n",
                frame_count / seconds, slow - last_slow, armTicksToNs(frame_max) / 1e6,
                mean_swap_ms, armTicksToNs(swap_max) / 1e6);
        if (perf) lx_log_thread_cpu(now);
        last_frames = fr;
        last_swap_total = swap_total;
        last_slow = slow;
        last_tick = now;
        u64 used = 0, total = 0;
        svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
        svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
        char gl[128]; void lx_gl_stats(char *, size_t); lx_gl_stats(gl, sizeof gl);
        extern unsigned long lx_audio_appended, lx_audio_released, lx_audio_dropped;
        if (perf) {
            struct mallinfo mi = mallinfo();
            lx_logf("watchdog: memory %lu of %lu MiB, newlib heap %lu MiB in use; textures: %s; audio buffers %lu queued %lu back, %lu frames dropped\n",
                    used >> 20, total >> 20, (unsigned long)mi.uordblks >> 20, gl, lx_audio_appended, lx_audio_released, lx_audio_dropped);
        } else {
            lx_logf("watchdog: memory %lu of %lu MiB; textures: %s; audio buffers %lu queued %lu back, %lu frames dropped\n",
                    used >> 20, total >> 20, gl, lx_audio_appended, lx_audio_released, lx_audio_dropped);
        }
    }
}

// Keep the previous boot's logs for the crash/log viewer instead of truncating them away.
static void rotate_log(const char *path, const char *prev) {
    struct stat st;
    if (stat(path, &st) != 0 || st.st_size <= 0) return;
    unlink(prev);
    rename(path, prev);
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    if (lx_album_guard_blocks((int)appletGetAppletType()))
        return lx_album_warning_screen();
    setenv("NOUVEAU_HORIZON_BO_CACHE_MB", "32", 0);
    lx_fs_init();
    SocketInitConfig scfg = *socketGetDefaultInitConfig();
    if (scfg.num_bsd_sessions < 8) scfg.num_bsd_sessions = 8;
    if (scfg.tcp_tx_buf_max_size < 0x20000) scfg.tcp_tx_buf_max_size = 0x20000;
    if (scfg.tcp_rx_buf_max_size < 0x20000) scfg.tcp_rx_buf_max_size = 0x20000;
    Result sock_rc = socketInitialize(&scfg);
    if (R_FAILED(sock_rc)) sock_rc = socketInitializeDefault();
    socket_inited = R_SUCCEEDED(sock_rc);
    appletSetAutoSleepDisabled(true);   // long installs / play sessions without input must not suspend us
    appletSetMediaPlaybackState(true);
    rotate_log(LX_ROOT "/lx.log", LX_ROOT "/lx.prev.log");
    lx_log = fopen(LX_ROOT "/lx.log", "w");   // truncate; lx_log stays as the "logging on" marker
    if (lx_log) fclose(lx_log);
    s64 sd_free = 0, sd_total = 0;
    FsFileSystem *sd = fsdevGetDeviceFileSystem("sdmc");
    if (sd) { fsFsGetFreeSpace(sd, "/", &sd_free); fsFsGetTotalSpace(sd, "/", &sd_total); }
    rotate_log(LX_ROOT "/h.log", LX_ROOT "/h.prev.log");
    freopen(LX_ROOT "/h.log", "w", stderr);   // Horizon-side stderr (Mesa)
    setvbuf(stderr, NULL, _IONBF, 0);
    atexit(at_exit);
        lx_logf("lxnx start, SD %lld of %lld MiB free\n", (long long)(sd_free >> 20), (long long)(sd_total >> 20));
    if (!socket_inited) lx_logf("socketInitializeDefault failed (%#x)\n", sock_rc);
    lx_log_system_state("startup");

    mkdir(LX_ROOT "/tmp", 0777); mkdir(LX_ROOT "/home", 0777);
    mkdir(LX_ROOT "/jre", 0777); mkdir(LX_ROOT "/jre/bin", 0777);
    if (access(LX_ROOT "/jre/bin/java", F_OK) != 0) { FILE *jf = fopen(LX_ROOT "/jre/bin/java", "ab"); if (jf) fclose(jf); }
    mkdir(LX_ROOT "/jre/lib", 0777);
    mkdir(LX_ROOT "/jre/lib/zero", 0777); mkdir(LX_ROOT "/jre/lib/server", 0777);
    mkdir(LX_ROOT "/natives", 0777);
    static const char *jlibs[] = { "zero/libjvm.so", "server/libjvm.so", "libjvm.so", "libjava.so", "libjimage.so", "libzip.so", "libnio.so", "libnet.so",
        "libverify.so", "libprefs.so", "libextnet.so", "libmanagement.so", "libmanagement_ext.so",
        "libfallbackLinker.so", "libsyslookup.so", "libjsig.so", "libawt.so", "libawt_headless.so",
        "libfontmanager.so", "libfreetype.so", "liblwjgl.so", "liblwjgl_opengl.so", "liblwjgl_stb.so",
        "liblwjgl_tinyfd.so", "liblwjgl_freetype.so", "libglfw.so", "libSDL3.so", "libSDL3.so.0",
        "libopenal.so", "libopenal.so.1", NULL };
    for (int k = 0; jlibs[k]; k++) {
        char path[256]; snprintf(path, sizeof path, LX_ROOT "/jre/lib/%s", jlibs[k]);
        if (access(path, F_OK) != 0) { FILE *pf = fopen(path, "ab"); if (pf) fclose(pf); }
    }
    lx_recover_options();
    lx_load_launcher_config();
    lx_perf_enabled |= access(LX_ROOT "/perf", F_OK) == 0;   // keep perf_log from launcher.json OR'd with marker
    // Launch UI unless sdmc:/mc/autolaunch exists; otherwise read args.txt directly
    static char *args[256];
    int nargs = 0;
    struct stat al_st;
    int autolaunch = stat(LX_ROOT "/autolaunch", &al_st) == 0;
    if (autolaunch) {
        // Automatic install/repair of the JDK module image before autolaunch JVM startup.
        if (lx_jre_modules_ensure_auto() != 0) {
            const char *msg = "Java runtime modules could not be installed. Check free space and read sdmc:/mc/lx.log.";
            lx_logf("FATAL: autolaunch aborted before JVM startup: modules installation failed\n");
            lx_log_flush();
            return lx_show_startup_error(msg);
        }
    } else {
        int lx_launcher_run(char **out_argv, int max_args);
        nargs = lx_launcher_run(args, 255);
        if (nargs <= 0) return 0;
    }
    if (autolaunch) {
        FILE *af = fopen(LX_ROOT "/args.txt", "r");
        static char line[32768];
        while (af && nargs < 255 && fgets(line, sizeof line, af)) {
            line[strcspn(line, "\r\n")] = 0;
            if (!strncmp(line, "@cwd=", 5)) { int h; lx_sys_fs(LX_chdir, (long)(line + 5), 0, 0, 0, 0, 0, &h); continue; }
            if (*line && *line != '#') args[nargs++] = strdup(line);
        }
        if (af) fclose(af);
        if (!nargs) args[nargs++] = "/app";
    }
    // BOX64_CPU*: box64 would popen lscpu for them (no processes here)
    static char *envs[] = { "HOME=/home", "PATH=/bin", "LANG=en_US.UTF-8", "USER=switch", "TZ=UTC", "BOX64_CPUNAME=Cortex-A57", "BOX64_CPUMHZ=1785", NULL };

    phdrs[0] = (Elf64_Phdr){ .p_type = PT_PHDR, .p_vaddr = (uintptr_t)phdrs, .p_memsz = sizeof phdrs };
    phdrs[1] = (Elf64_Phdr){ .p_type = PT_TLS, .p_vaddr = (uintptr_t)__tdata_lma,
        .p_filesz = __tdata_lma_end - __tdata_lma, .p_memsz = __tls_end - __tls_start, .p_align = *__tls_align };
    randomGet(at_random, sizeof at_random);

    // block: argc, argv..., NULL, envp..., NULL, auxv pairs - at the top of the Java main stack, like a kernel
    // would put it (musl takes the main thread's stack top from the auxv address)
#ifdef LX_FAULT_TEST_STACK_ALLOC
    void *stack = NULL; // controlled fault-injection build for diagnostics only
#else
    void *stack = memalign(4096, LX_MAIN_STACK);
#endif
    if (!stack) {
        char heap_hint[64] = "unknown";
        for (int k = 0; k < nargs; k++) {
            if (!strncmp(args[k], "-Xmx", 4) && strlen(args[k]) < sizeof heap_hint)
                snprintf(heap_hint, sizeof heap_hint, "%s", args[k]);
        }
        u64 used_mib = 0, total_mib = 0;
        {
            u64 used = 0, total = 0;
            svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
            svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
            used_mib = used >> 20; total_mib = total >> 20;
        }
        char diag[512];
        if (lx_format_stack_failure(diag, sizeof diag, (unsigned)(LX_MAIN_STACK >> 20), heap_hint,
                                    (int)appletGetAppletType(), used_mib, total_mib) == 0) {
            lx_logf("%s\n", diag);
        } else {
            lx_logf("FATAL: main stack allocation failed; use Title Override or lower JVM RAM\n");
        }
        lx_log_system_state("stack_alloc_failed");
        lx_log_flush();
        return 1;
    }
    lx_main_stack_lo = (uintptr_t)stack;
    lx_main_stack_hi = lx_main_stack_lo + LX_MAIN_STACK;
    long *block = (long *)(lx_main_stack_hi - 4096);
    int i = 0;
    block[i++] = nargs;
    for (int k = 0; k < nargs; k++) block[i++] = (long)args[k];
    block[i++] = 0;
    for (int k = 0; envs[k]; k++) block[i++] = (long)envs[k];
    block[i++] = 0;
    long aux[][2] = {
        { AT_PHDR, (long)phdrs }, { AT_PHENT, sizeof(Elf64_Phdr) }, { AT_PHNUM, 2 }, { AT_PAGESZ, 4096 },
        { AT_HWCAP, 0xff },  // fp asimd evtstrm aes pmull sha1 sha2 crc32 (Cortex-A57)
        { AT_CLKTCK, 100 }, { AT_UID, 0 }, { AT_EUID, 0 }, { AT_GID, 0 }, { AT_EGID, 0 }, { AT_SECURE, 0 },
        { AT_RANDOM, (long)at_random }, { AT_EXECFN, (long)args[0] }, { AT_NULL, 0 },
    };
    for (size_t k = 0; k < sizeof aux / sizeof *aux; k++) { block[i++] = aux[k][0]; block[i++] = aux[k][1]; }

    lx_logf("java main: %d args, stack %p, tls %p+%#lx/%#lx align %lu\n", nargs, stack, __tdata_lma,
            (long)phdrs[1].p_filesz, (long)phdrs[1].p_memsz, (unsigned long)phdrs[1].p_align);
    lx_logf("milestone: transitioning to JVM initialization (autolaunch=%d, args=%d)\n", autolaunch, nargs);
    lx_log_system_state("jvm_start");
    lx_thread_init_main();
    jvm_started = 1;
    static Thread wd;
    if (R_SUCCEEDED(threadCreate(&wd, watchdog, NULL, NULL, 0x4000, 0x2B, -2))) threadStart(&wd);
    static Thread sl;
    if (R_SUCCEEDED(threadCreate(&sl, statlog, NULL, NULL, 0x4000, 0x35, -2))) threadStart(&sl);
    void lx_prof_start(void); lx_prof_start();
    lx_set_cpu_boost(1);   // FastLoad during JVM/Minecraft boot; glfwSwapBuffers restores Normal at frame 30
    static uintptr_t saved_sp;
    lx_call_on_stack(block, (int (*)(void *))lx_java_entry, (void *)block, &saved_sp);
}
