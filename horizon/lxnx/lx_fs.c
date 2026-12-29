// Files: Linux fds over newlib fds / DIR handles. Linux "/" is LX_ROOT on the SD card; /proc and /sys don't exist
// (SVM and the JDK fall back when they're missing); /dev/null and /dev/(u)random are emulated.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include "lx.h"
#include "lx_tarfs.h"

enum { FD_FREE, FD_FILE, FD_DIR, FD_LOG, FD_NULL, FD_ZERO, FD_RANDOM, FD_TAR, FD_TARDIR, FD_MEM, FD_DSP, FD_EVENT, FD_PIPER, FD_PIPEW, FD_EPOLL, FD_SOCK };

typedef struct {
    int kind, nfd, flags;
    DIR *dir;
    char *path;                 // Linux path (dirs: for *at() lookups)
    uint64_t path_hash;         // FNV-1a of path for read-only pread cache lookups
    struct dirent *pending;     // entry that didn't fit in the last getdents64 buffer
    TarNode *tn, *titer;        // FD_TAR / FD_TARDIR: archive node, next child to list
    uint64_t pos;               // FD_TAR / FD_MEM position
    char *mem; size_t memlen;   // FD_MEM: generated file contents (/proc/self/maps)
    void *dsp; int dsp_channels; // FD_DSP: audout playback (lx_alsa.c)
    struct PollObj *po;         // FD_EVENT / FD_PIPER / FD_PIPEW / FD_EPOLL: shared state (see the poll section)
    Mutex lock;                 // pread/pwrite = lseek + read under this
    struct Shared *sh;          // FD_FILE: native handle shared with other fds (see do_open)
} Fd;
// Horizon refuses a second open of a file that is open for writing; Linux allows it (SQLite opens a database once per
// connection). Such opens share the first fd's native handle: one refcount and one lock for the lseek+read/write pairs.
struct Shared { int refs; Mutex lock; };
#define FDLOCK(f) ((f)->sh ? &(f)->sh->lock : &(f)->lock)

#define MAXFD 1024
static Fd fds[MAXFD];
static char cwd[1024] = "/";
static Mutex fd_lock;

static int linux_errno(int e) {  // newlib errno -> Linux errno (positive)
    switch (e) {
    case EPERM: return LX_EPERM; case ENOENT: return LX_ENOENT; case EINTR: return LX_EINTR;
    case EIO: return LX_EIO; case EBADF: return LX_EBADF; case EAGAIN: return LX_EAGAIN;   // EWOULDBLOCK == EAGAIN
    case ENOMEM: return LX_ENOMEM; case EACCES: return LX_EACCES; case EFAULT: return LX_EFAULT;
    case EEXIST: return LX_EEXIST; case ENOTDIR: return LX_ENOTDIR; case EISDIR: return LX_EISDIR;
    case EINVAL: return LX_EINVAL; case EMFILE: return LX_EMFILE; case ENOTTY: return LX_ENOTTY;
    case ENOSPC: return LX_ENOSPC; case ESPIPE: return LX_ESPIPE; case EPIPE: return LX_EPIPE;
    case ERANGE: return LX_ERANGE; case ENOSYS: return LX_ENOSYS; case ENOTEMPTY: return LX_ENOTEMPTY;
    case ENOTSOCK: return LX_ENOTSOCK; case EDESTADDRREQ: return LX_EDESTADDRREQ; case EMSGSIZE: return LX_EMSGSIZE;
    case EPROTOTYPE: return LX_EPROTOTYPE; case ENOPROTOOPT: return LX_ENOPROTOOPT;
    case EPROTONOSUPPORT: return LX_EPROTONOSUPPORT; case EAFNOSUPPORT: return LX_EAFNOSUPPORT;
    case EADDRINUSE: return LX_EADDRINUSE; case EADDRNOTAVAIL: return LX_EADDRNOTAVAIL;
    case ENETDOWN: return LX_ENETDOWN; case ENETUNREACH: return LX_ENETUNREACH;
    case ECONNABORTED: return LX_ECONNABORTED; case ECONNRESET: return LX_ECONNRESET;
    case ENOBUFS: return LX_ENOBUFS; case EISCONN: return LX_EISCONN; case ENOTCONN: return LX_ENOTCONN;
    case ETIMEDOUT: return LX_ETIMEDOUT; case ECONNREFUSED: return LX_ECONNREFUSED;
    case EHOSTUNREACH: return LX_EHOSTUNREACH; case EALREADY: return LX_EALREADY;
    case EINPROGRESS: return LX_EINPROGRESS; case EOPNOTSUPP: return LX_EOPNOTSUPP;
    case ENETRESET: return LX_ECONNRESET; case ENOTSUP: return LX_EOPNOTSUPP;
    default: return LX_EIO;
    }
}
static int lx_err(void) { return -linux_errno(errno); }

void lx_fs_init(void) {
    for (int i = 0; i < 3; i++) fds[i].kind = i == 0 ? FD_NULL : FD_LOG;
    mkdir(LX_ROOT, 0777);
    lx_tarfs_init();
}

static int alloc_fd(int kind) {
    mutexLock(&fd_lock);
    for (int i = 3; i < MAXFD; i++)
        if (fds[i].kind == FD_FREE) { memset(&fds[i], 0, sizeof fds[i]); fds[i].kind = kind; mutexUnlock(&fd_lock); return i; }
    mutexUnlock(&fd_lock);
    return -LX_EMFILE;
}

static Fd *get(long fd) { return fd >= 0 && fd < MAXFD && fds[fd].kind != FD_FREE ? &fds[fd] : NULL; }

static uint64_t path_hash_fn(const char *lp) {
    uint64_t h = 1469598103934665603ull;
    for (const unsigned char *c = (const unsigned char *)lp; *c; c++) h = (h ^ *c) * 1099511628211ull;
    return h;
}

// Linux path (relative to dirfd) -> normalized absolute Linux path in out
static int resolve(long dirfd, const char *p, char *out, size_t cap) {
    if (p[0] == '/' && strstr(p, "//") == NULL && strstr(p, "/.") == NULL) {
        size_t len = strlen(p);
        if (len >= cap) return -LX_ERANGE;
        memcpy(out, p, len + 1);
        if (len > 1 && out[len - 1] == '/') out[len - 1] = '\0';
        return 0;
    }
    char tmp[2048];
    if (p[0] == '/') snprintf(tmp, sizeof tmp, "%s", p);
    else {
        const char *base = cwd;
        if (dirfd != LX_AT_FDCWD) { Fd *d = get(dirfd); if (!d || !d->path) return -LX_EBADF; base = d->path; }
        snprintf(tmp, sizeof tmp, "%s/%s", base, p);
    }
    // normalize: split on '/', handle . and ..
    size_t n = 0; out[0] = 0;
    char *save;
    for (char *s = strtok_r(tmp, "/", &save); s; s = strtok_r(NULL, "/", &save)) {
        if (!strcmp(s, ".")) continue;
        if (!strcmp(s, "..")) { while (n && out[n - 1] != '/') n--; if (n) n--; out[n] = 0; continue; }
        if (n + strlen(s) + 2 > cap) return -LX_ERANGE;
        out[n++] = '/'; strcpy(out + n, s); n += strlen(s);
    }
    if (!n) strcpy(out, "/");
    return 0;
}

static void host(const char *lp, char *out, size_t cap) { snprintf(out, cap, "%s%s", LX_ROOT, strcmp(lp, "/") ? lp : ""); }

size_t lx_proc_maps(char *buf, size_t cap);
static int special(const char *lp) {
    if (!strcmp(lp, "/proc/self/maps") || !strcmp(lp, "/proc/cpuinfo") ||
        !strcmp(lp, "/etc/hosts") || !strcmp(lp, "/etc/resolv.conf")) return FD_MEM;
    if (!strcmp(lp, "/dev/null")) return FD_NULL;
    if (!strcmp(lp, "/dev/zero")) return FD_ZERO;
    if (!strcmp(lp, "/dev/urandom") || !strcmp(lp, "/dev/random")) return FD_RANDOM;
    if (!strcmp(lp, "/dev/dsp")) return FD_DSP;   // OSS playback (openal-soft)
    if (!strncmp(lp, "/proc", 5) || !strncmp(lp, "/sys", 4) || !strncmp(lp, "/dev", 4)) return -1;
    return 0;
}

static void to_lx_stat(const struct stat *s, struct lx_stat *o, const char *lp) {
    memset(o, 0, sizeof *o);
    o->st_dev = 1; o->st_ino = path_hash_fn(lp); o->st_nlink = 1;
    o->st_mode = S_ISDIR(s->st_mode) ? (LX_S_IFDIR | 0777) : (LX_S_IFREG | 0666);
    o->st_size = s->st_size; o->st_blksize = 4096; o->st_blocks = (s->st_size + 511) / 512;
    o->st_atime_sec = s->st_atime; o->st_mtime_sec = s->st_mtime; o->st_ctime_sec = s->st_ctime;
}

static void tar_stat(const TarNode *t, struct lx_stat *o, const char *lp) {
    struct stat st; memset(&st, 0, sizeof st);
    st.st_mode = t->is_dir ? S_IFDIR : S_IFREG; st.st_size = t->size;
    to_lx_stat(&st, o, lp);
}

// fsdev fails a read at or past the end of file (EIO) where POSIX returns 0
static ssize_t file_read(int nfd, void *buf, size_t n) {
    ssize_t r = read(nfd, buf, n);
    if (r < 0 && errno == EIO) {
        struct stat st;
        if (!fstat(nfd, &st) && lseek(nfd, 0, SEEK_CUR) >= st.st_size) return 0;
        errno = EIO;
    }
    return r;
}

// Read-only 1 MiB (32 x 32 KiB) LRU block cache for small pread64 calls (Java ZipFile/classloading and .mca chunks).
#define RCACHE_SLOTS 32
#define RCACHE_SHIFT 15
#define RCACHE_BSIZE (1u << RCACHE_SHIFT)
typedef struct {
    uint64_t path_hash;
    uint64_t blk;
    size_t valid;
    uint64_t stamp;
    uint8_t *data;
} RCacheEntry;
static RCacheEntry rcache[RCACHE_SLOTS];
static uint8_t *rcache_slab;
static uint64_t rcache_clock;
static Mutex rcache_lock;
static uint8_t rcache_io_buf[RCACHE_BSIZE];
static Mutex rcache_io_lock;

static void rcache_invalidate_hash(uint64_t h) {
    mutexLock(&rcache_lock);
    for (int i = 0; i < RCACHE_SLOTS; i++) {
        if (rcache[i].valid && rcache[i].path_hash == h) {
            rcache[i].valid = 0;
            rcache[i].path_hash = 0;
            rcache[i].blk = 0;
        }
    }
    mutexUnlock(&rcache_lock);
}

static void rcache_invalidate_path(const char *lp) {
    if (lp) rcache_invalidate_hash(path_hash_fn(lp));
}

static int rcache_init_slab_locked(void) {
    if (rcache_slab) return 1;
    rcache_slab = malloc((size_t)RCACHE_SLOTS * RCACHE_BSIZE);
    if (!rcache_slab) return 0;
    for (int i = 0; i < RCACHE_SLOTS; i++)
        rcache[i].data = rcache_slab + (size_t)i * RCACHE_BSIZE;
    return 1;
}

static long fd_pread_direct(Fd *f, void *buf, size_t n, int64_t off) {
    mutexLock(FDLOCK(f));
    off_t old = lseek(f->nfd, 0, SEEK_CUR);
    lseek(f->nfd, off, SEEK_SET);
    ssize_t r = file_read(f->nfd, buf, n);
    int e = errno;
    lseek(f->nfd, old, SEEK_SET);
    mutexUnlock(FDLOCK(f));
    errno = e;
    return r < 0 ? lx_err() : r;
}

static long rcache_pread(Fd *f, void *buf, size_t n, int64_t off) {
    uint64_t h = f->path_hash;
    uint8_t *out = (uint8_t *)buf;
    size_t done = 0;
    uint64_t first = (uint64_t)off >> RCACHE_SHIFT;
    uint64_t last = ((uint64_t)off + n - 1) >> RCACHE_SHIFT;
    for (uint64_t blk = first; blk <= last && done < n; blk++) {
        uint64_t blk_off = blk << RCACHE_SHIFT;
        size_t in_blk = (size_t)((uint64_t)off + done - blk_off);
        size_t want = n - done;
        if (want > RCACHE_BSIZE - in_blk) want = RCACHE_BSIZE - in_blk;
        size_t got = 0;
        int hit = 0;
        mutexLock(&rcache_lock);
        if (!rcache_init_slab_locked()) {
            mutexUnlock(&rcache_lock);
            long rest = fd_pread_direct(f, out + done, n - done, off + (int64_t)done);
            return rest < 0 ? (done ? (long)done : rest) : (long)done + rest;
        }
        for (int i = 0; i < RCACHE_SLOTS; i++) {
            RCacheEntry *e = &rcache[i];
            if (e->valid && e->path_hash == h && e->blk == blk) {
                if (in_blk < e->valid) {
                    got = e->valid - in_blk;
                    if (got > want) got = want;
                    memcpy(out + done, e->data + in_blk, got);
                }
                e->stamp = ++rcache_clock;
                hit = 1;
                break;
            }
        }
        mutexUnlock(&rcache_lock);
        if (!hit) {
            mutexLock(&rcache_io_lock);
            uint8_t *tmp = rcache_io_buf;
            mutexLock(FDLOCK(f));
            off_t old = lseek(f->nfd, 0, SEEK_CUR);
            int io_err = 0;
            if (lseek(f->nfd, (off_t)blk_off, SEEK_SET) < 0) {
                io_err = errno;
            } else {
                size_t total = 0;
                while (total < RCACHE_BSIZE) {
                    ssize_t r = file_read(f->nfd, tmp + total, RCACHE_BSIZE - total);
                    if (r < 0) { io_err = errno; break; }
                    if (r == 0) break;
                    total += (size_t)r;
                }
                got = total;
            }
            if (old >= 0) lseek(f->nfd, old, SEEK_SET);
            mutexUnlock(FDLOCK(f));
            if (io_err) {
                mutexUnlock(&rcache_io_lock);
                if (done) return (long)done;
                errno = io_err;
                return lx_err();
            }
            size_t copied = 0;
            if (got > 0 && in_blk < got) {
                copied = got - in_blk;
                if (copied > want) copied = want;
                memcpy(out + done, tmp + in_blk, copied);
            }
            mutexLock(&rcache_lock);
            int victim = -1;
            uint64_t oldest = ~0ull;
            for (int i = 0; i < RCACHE_SLOTS; i++) {
                if (!rcache[i].valid) { victim = i; break; }
                if (rcache[i].stamp < oldest) { oldest = rcache[i].stamp; victim = i; }
            }
            if (got > 0 && victim >= 0) {
                RCacheEntry *e = &rcache[victim];
                e->path_hash = h;
                e->blk = blk;
                e->valid = got;
                e->stamp = ++rcache_clock;
                memcpy(e->data, tmp, got);
            }
            mutexUnlock(&rcache_lock);
            mutexUnlock(&rcache_io_lock);
            if (copied == 0) break;
            got = copied;
        } else if (got == 0) {
            break;
        }
        done += got;
        if (got < want) break;
    }
    return (long)done;
}

long lx_fd_pread(int fd, void *buf, size_t n, int64_t off) {
    Fd *f = get(fd);
    if (f && f->kind == FD_TAR) return lx_tarfs_pread(f->tn, buf, n, off);
    if (!f || f->kind != FD_FILE) return -LX_EBADF;
    if ((f->flags & LX_O_ACCMODE) == 0 && !f->sh && f->path && off >= 0 && n > 0 && n <= RCACHE_BSIZE)
        return rcache_pread(f, buf, n, off);
    return fd_pread_direct(f, buf, n, off);
}

static size_t resolv_append(char *buf, size_t cap, size_t n, u32 dns) {
    if (n >= cap) return n;
    char line[32];
    int k = snprintf(line, sizeof line, "nameserver %u.%u.%u.%u\n", (unsigned)(dns & 0xff),
                     (unsigned)((dns >> 8) & 0xff), (unsigned)((dns >> 16) & 0xff), (unsigned)(dns >> 24));
    if (k <= 0) return n;
    size_t l = (size_t)k;
    if (n + l > cap) l = cap - n;
    memcpy(buf + n, line, l);
    return n + l;
}

static size_t build_resolv_conf(char *buf, size_t cap) {
    static Mutex resolv_lock;
    static char cache[128];
    static size_t cache_len;
    static u64 cache_tick;
    static int cache_valid;
    mutexLock(&resolv_lock);
    u64 now = armGetSystemTick();
    if (cache_valid && armTicksToNs(now - cache_tick) < 30000000000ull) {
        size_t l = cache_len < cap ? cache_len : cap;
        memcpy(buf, cache, l);
        mutexUnlock(&resolv_lock);
        return l;
    }
    u32 ip = 0, mask = 0, gw = 0, dns1 = 0, dns2 = 0;
    int ok = 0;
    if (R_SUCCEEDED(nifmInitialize(NifmServiceType_User))) {
        if (R_SUCCEEDED(nifmGetCurrentIpConfigInfo(&ip, &mask, &gw, &dns1, &dns2))) ok = 1;
        nifmExit();
    }
    // Horizon nifm returns IPv4 addresses as network-order bytes in a u32 (struct in_addr).
    size_t n = 0;
    if (ok && dns1) n = resolv_append(cache, sizeof cache, n, dns1);
    if (ok && dns2) n = resolv_append(cache, sizeof cache, n, dns2);
    if (!n) {
        static const char fallback[] = "nameserver 1.1.1.1\nnameserver 8.8.8.8\n";
        size_t l = sizeof fallback - 1;
        if (l > sizeof cache) l = sizeof cache;
        memcpy(cache, fallback, l);
        n = l;
    }
    cache_len = n;
    cache_tick = armGetSystemTick();
    cache_valid = 1;
    size_t outn = n < cap ? n : cap;
    memcpy(buf, cache, outn);
    mutexUnlock(&resolv_lock);
    return outn;
}

static long do_open(long dirfd, const char *p, int flags, int mode) {
    char lp[1024], hp[1100];
    int rc = resolve(dirfd, p, lp, sizeof lp);
    if (rc) return rc;
    int sp = special(lp);
    if (sp < 0) return -LX_ENOENT;
    if (sp == FD_MEM) {
        char *mem = malloc(65536);
        if (!mem) return -LX_ENOMEM;
        size_t len = 0;
        if (!strcmp(lp, "/proc/cpuinfo")) {   // three application Cortex-A57 cores (matches sched_getaffinity 0x7)
            for (int c = 0; c < 3; c++)
                len += snprintf(mem + len, 65536 - len, "processor\t: %d\nBogoMIPS\t: 38.40\nFeatures\t: fp asimd evtstrm aes pmull sha1 sha2 crc32\n"
                                "CPU implementer\t: 0x41\nCPU architecture: 8\nCPU variant\t: 0x1\nCPU part\t: 0xd07\nCPU revision\t: 1\n\n", c);
        } else if (!strcmp(lp, "/etc/hosts")) {
            len = (size_t)snprintf(mem, 65536, "127.0.0.1 localhost switch\n");
        } else if (!strcmp(lp, "/etc/resolv.conf")) {
            len = build_resolv_conf(mem, 65536);
        } else len = (size_t)lx_proc_maps(mem, 65536);
        int fd = alloc_fd(FD_MEM);
        if (fd < 0) { free(mem); return fd; }
        fds[fd].mem = mem; fds[fd].memlen = len;
        return fd;
    }
    if (sp == FD_DSP) {
        void *lx_dsp_open(void);
        void *d = lx_dsp_open();
        if (!d) return -LX_EIO;
        int fd = alloc_fd(FD_DSP);
        if (fd < 0) return fd;
        fds[fd].dsp = d; fds[fd].dsp_channels = 2;
        return fd;
    }
    if (sp) { int fd = alloc_fd(sp); return fd; }
    TarNode *tn = lx_tarfs_lookup(lp);
    if (tn) {
        if ((flags & LX_O_ACCMODE) != 0 || (flags & (LX_O_CREAT | LX_O_TRUNC))) return -LX_EACCES;  // the archive is read-only
        if ((flags & LX_O_DIRECTORY) && !tn->is_dir) return -LX_ENOTDIR;
        int fd = alloc_fd(tn->is_dir ? FD_TARDIR : FD_TAR);
        if (fd < 0) return fd;
        fds[fd].tn = tn; fds[fd].titer = tn->child; fds[fd].path = strdup(lp); fds[fd].path_hash = path_hash_fn(lp); fds[fd].flags = flags;
        return fd;
    }
    host(lp, hp, sizeof hp);
    int nf = (flags & LX_O_ACCMODE) == 1 ? O_WRONLY : (flags & LX_O_ACCMODE) == 2 ? O_RDWR : O_RDONLY;
    if (flags & LX_O_CREAT) nf |= O_CREAT;
    if (flags & LX_O_TRUNC) nf |= O_TRUNC;
    if (flags & LX_O_APPEND) nf |= O_APPEND;
    struct stat st;
    int exists, h = -1, need_share = 0;
    if (!(flags & (LX_O_DIRECTORY | LX_O_EXCL))) {
        h = open(hp, nf, mode);   // fast path: one FS IPC for ordinary file opens
        if (h < 0) {
            int saved_open_err = errno;
            exists = stat(hp, &st) == 0;
            if (exists && S_ISDIR(st.st_mode)) {
                DIR *d = opendir(hp);
                if (!d) return lx_err();
                int fd = alloc_fd(FD_DIR);
                if (fd < 0) { closedir(d); return fd; }
                fds[fd].dir = d; fds[fd].path = strdup(lp); fds[fd].path_hash = path_hash_fn(lp); fds[fd].flags = flags;
                return fd;
            }
            errno = saved_open_err;
            need_share = 1;
        }
    } else {
        exists = stat(hp, &st) == 0;
        if (exists && (flags & LX_O_CREAT) && (flags & LX_O_EXCL)) return -LX_EEXIST;
        if ((exists && S_ISDIR(st.st_mode)) || (flags & LX_O_DIRECTORY)) {
            if (!exists) return -LX_ENOENT;
            if (!S_ISDIR(st.st_mode)) return -LX_ENOTDIR;
            DIR *d = opendir(hp);
            if (!d) return lx_err();
            int fd = alloc_fd(FD_DIR);
            if (fd < 0) { closedir(d); return fd; }
            fds[fd].dir = d; fds[fd].path = strdup(lp); fds[fd].path_hash = path_hash_fn(lp); fds[fd].flags = flags;
            return fd;
        }
        h = open(hp, nf, mode);
        if (h < 0) need_share = 1;
    }
    Fd *same = NULL;
    struct Shared *shared_sh = NULL;
    int shared_idx = -1;
    if (need_share) {
        int upgraded = 0, saved_err = 0;
        mutexLock(&fd_lock);
        for (int i = 3; i < MAXFD && !same; i++)
            if (fds[i].kind == FD_FILE && fds[i].path && !strcmp(fds[i].path, lp)) same = &fds[i];
        if (same) {
            if ((flags & LX_O_ACCMODE) != 0 && (same->flags & LX_O_ACCMODE) == 0) {
                off_t cur_pos = lseek(same->nfd, 0, SEEK_CUR);
                int old_nfd = same->nfd;
                close(old_nfd);
                int rwf = O_RDWR | ((flags & LX_O_CREAT) ? O_CREAT : 0) | ((flags & LX_O_TRUNC) ? O_TRUNC : 0) | ((flags & LX_O_APPEND) ? O_APPEND : 0);
                int rw = open(hp, rwf, mode);
                if (rw >= 0) {
                    if (!(flags & LX_O_TRUNC) && cur_pos > 0) lseek(rw, cur_pos, SEEK_SET);
                    for (int i = 3; i < MAXFD; i++) {
                        if (fds[i].kind == FD_FILE && fds[i].nfd == old_nfd) {
                            fds[i].nfd = rw;
                            fds[i].flags = (fds[i].flags & ~LX_O_ACCMODE) | 2;
                        }
                    }
                    upgraded = 1;
                    h = rw;
                } else {
                    saved_err = errno;
                    int ro = open(hp, O_RDONLY, mode);
                    if (ro >= 0) {
                        if (cur_pos > 0) lseek(ro, cur_pos, SEEK_SET);
                        for (int i = 3; i < MAXFD; i++)
                            if (fds[i].kind == FD_FILE && fds[i].nfd == old_nfd) fds[i].nfd = ro;
                    }
                    same = NULL;
                }
            }
            if (same) {
                if (!same->sh) {
                    struct Shared *ns = calloc(1, sizeof *ns);
                    if (!ns) { saved_err = ENOMEM; same = NULL; }
                    else { ns->refs = 1; same->sh = ns; }
                }
                if (same) {
                    shared_sh = same->sh;
                    shared_sh->refs++;
                    shared_idx = (int)(same - fds);
                    h = same->nfd;
                }
            }
        }
        mutexUnlock(&fd_lock);
        if (!shared_sh) { if (saved_err) errno = saved_err; return lx_err(); }
        if (!upgraded && (flags & LX_O_TRUNC)) ftruncate(h, 0);
    }
    if (h < 0) return lx_err();
    int fd = alloc_fd(FD_FILE);
    if (fd < 0) {
        if (shared_sh) {
            mutexLock(&fd_lock);
            int last = --shared_sh->refs == 0;
            mutexUnlock(&fd_lock);
            if (last) { close(h); free(shared_sh); }
        } else close(h);
        return fd;
    }
    fds[fd].nfd = h; fds[fd].path = strdup(lp); fds[fd].path_hash = path_hash_fn(lp); fds[fd].flags = flags; fds[fd].sh = shared_sh;
    if (shared_sh) lx_logf("open %s: shares fd %d's handle\n", lp, shared_idx);
    if (strstr(lp, ".db")) lx_logf("open %s flags %#x -> fd %d (nfd %d)\n", lp, flags, fd, h);   // debug
    return fd;
}

// ---- IPv4 BSD sockets over libnx bsd:u (Linux aarch64 ABI <-> newlib/FreeBSD ABI) ----
typedef struct {
    uint16_t sin_family, sin_port;
    uint32_t sin_addr;
    uint8_t sin_zero[8];
} LxSockaddrIn;   // Linux aarch64 struct sockaddr_in (16 bytes)
typedef struct {
    void *msg_name;
    uint32_t msg_namelen;
    void *msg_iov;
    uint64_t msg_iovlen;
    void *msg_control;
    uint64_t msg_controllen;
    int32_t msg_flags;
} LxMsghdr;       // Linux aarch64 struct msghdr (56 bytes)
_Static_assert(sizeof(LxSockaddrIn) == 16, "Linux sockaddr_in layout");
_Static_assert(sizeof(LxMsghdr) == 56, "Linux msghdr layout");

enum {
    L_SOL_SOCKET = 1,
    L_SO_REUSEADDR = 2, L_SO_TYPE = 3, L_SO_ERROR = 4, L_SO_DONTROUTE = 5, L_SO_BROADCAST = 6,
    L_SO_SNDBUF = 7, L_SO_RCVBUF = 8, L_SO_KEEPALIVE = 9, L_SO_OOBINLINE = 10, L_SO_LINGER = 13,
    L_SO_REUSEPORT = 15, L_SO_RCVLOWAT = 18, L_SO_SNDLOWAT = 19, L_SO_RCVTIMEO = 20,
    L_SO_SNDTIMEO = 21, L_SO_ACCEPTCONN = 30,
    L_IP_TOS = 1, L_IP_TTL = 2, L_IP_MULTICAST_IF = 32, L_IP_MULTICAST_TTL = 33,
    L_IP_MULTICAST_LOOP = 34, L_IP_ADD_MEMBERSHIP = 35, L_IP_DROP_MEMBERSHIP = 36,
};

static int sock_of(long lfd) {
    Fd *f = get(lfd);
    if (!f) return -LX_EBADF;
    return f->kind == FD_SOCK ? f->nfd : -LX_ENOTSOCK;
}

static int sa_linux_to_host(const void *lsa, uint32_t llen, struct sockaddr_in *ha) {
    memset(ha, 0, sizeof *ha);
    if (!lsa) return -LX_EFAULT;
    if (llen < 2) return -LX_EINVAL;
    LxSockaddrIn l;
    memset(&l, 0, sizeof l);
    memcpy(&l, lsa, llen < sizeof l ? llen : sizeof l);
    if (l.sin_family != 2) return -LX_EAFNOSUPPORT;
    if (llen < sizeof l) return -LX_EINVAL;
    ha->sin_len = (uint8_t)sizeof *ha;
    ha->sin_family = AF_INET;
    ha->sin_port = l.sin_port;
    ha->sin_addr.s_addr = l.sin_addr;
    return 0;
}

static void sa_host_to_linux(const struct sockaddr_in *ha, void *lsa, uint32_t *llen) {
    if (!lsa || !llen) return;
    LxSockaddrIn l;
    memset(&l, 0, sizeof l);
    if (ha->sin_family == AF_INET) {
        l.sin_family = 2;
        l.sin_port = ha->sin_port;
        l.sin_addr = ha->sin_addr.s_addr;
    }
    uint32_t cap = *llen;
    *llen = (uint32_t)sizeof l;
    if (cap) {
        if (cap > sizeof l) cap = sizeof l;
        memcpy(lsa, &l, cap);
    }
}

static int msg_flags_to_host(int lf) {
    int hf = 0;
    if (lf & 0x1) hf |= MSG_OOB;
    if (lf & 0x2) hf |= MSG_PEEK;
    if (lf & 0x4) hf |= MSG_DONTROUTE;
    if (lf & 0x8) hf |= MSG_CTRUNC;      // Linux MSG_CTRUNC 0x8 -> newlib 0x20
    if (lf & 0x20) hf |= MSG_TRUNC;      // Linux MSG_TRUNC 0x20 -> newlib 0x10
    if (lf & 0x40) hf |= MSG_DONTWAIT;   // Linux MSG_DONTWAIT 0x40 -> newlib 0x80
    if (lf & 0x80) hf |= MSG_EOR;        // Linux MSG_EOR 0x80 -> newlib 0x8
    if (lf & 0x100) hf |= MSG_WAITALL;   // Linux MSG_WAITALL 0x100 -> newlib 0x40
    if (lf & 0x40000000) hf |= MSG_CMSG_CLOEXEC;
    // Linux MSG_NOSIGNAL (0x4000) is stripped: libnx/Horizon has no SIGPIPE.
    return hf;
}

static int msg_flags_from_host(int hf) {
    int lf = 0;
    if (hf & MSG_OOB) lf |= 0x1;
    if (hf & MSG_PEEK) lf |= 0x2;
    if (hf & MSG_DONTROUTE) lf |= 0x4;
    if (hf & MSG_CTRUNC) lf |= 0x8;
    if (hf & MSG_TRUNC) lf |= 0x20;
    if (hf & MSG_DONTWAIT) lf |= 0x40;
    if (hf & MSG_EOR) lf |= 0x80;
    if (hf & MSG_WAITALL) lf |= 0x100;
    return lf;
}

static int so_opt_to_host(int o) {
    switch (o) {
    case L_SO_REUSEADDR: return SO_REUSEADDR;
    case L_SO_TYPE: return SO_TYPE;
    case L_SO_ERROR: return SO_ERROR;
    case L_SO_DONTROUTE: return SO_DONTROUTE;
    case L_SO_BROADCAST: return SO_BROADCAST;
    case L_SO_SNDBUF: return SO_SNDBUF;
    case L_SO_RCVBUF: return SO_RCVBUF;
    case L_SO_KEEPALIVE: return SO_KEEPALIVE;
    case L_SO_OOBINLINE: return SO_OOBINLINE;
    case L_SO_LINGER: return SO_LINGER;
    case L_SO_REUSEPORT: return SO_REUSEPORT;
    case L_SO_RCVLOWAT: return SO_RCVLOWAT;
    case L_SO_SNDLOWAT: return SO_SNDLOWAT;
    case L_SO_RCVTIMEO: return SO_RCVTIMEO;
    case L_SO_SNDTIMEO: return SO_SNDTIMEO;
    case L_SO_ACCEPTCONN: return SO_ACCEPTCONN;
    default: return -1;
    }
}

static int ip_opt_to_host(int o) {
    switch (o) {
    case L_IP_TOS: return IP_TOS;
    case L_IP_TTL: return IP_TTL;
    case L_IP_MULTICAST_IF: return IP_MULTICAST_IF;
    case L_IP_MULTICAST_TTL: return IP_MULTICAST_TTL;
    case L_IP_MULTICAST_LOOP: return IP_MULTICAST_LOOP;
    case L_IP_ADD_MEMBERSHIP: return IP_ADD_MEMBERSHIP;
    case L_IP_DROP_MEMBERSHIP: return IP_DROP_MEMBERSHIP;
    default: return -1;
    }
}

static long do_socket(int domain, int type, int protocol) {
    if (domain != 2) return -LX_EAFNOSUPPORT;   // AF_INET only; Java runs with preferIPv4Stack=true
    int nonblock = (type & LX_O_NONBLOCK) != 0;
    int stype = type & 0xf;
    if (stype != 1 && stype != 2) return -LX_EPROTONOSUPPORT;
    int sfd = socket(AF_INET, stype, protocol);
    if (sfd < 0) return lx_err();
    if (nonblock && fcntl(sfd, F_SETFL, O_NONBLOCK) < 0) {
        int e = lx_err();
        close(sfd);
        return e;
    }
    int fd = alloc_fd(FD_SOCK);
    if (fd < 0) { close(sfd); return fd; }
    fds[fd].nfd = sfd;
    fds[fd].flags = nonblock ? LX_O_NONBLOCK : 0;
    return fd;
}

static long do_bind(long lfd, const void *addr, uint32_t len) {
    int s = sock_of(lfd);
    if (s < 0) return s;
    struct sockaddr_in ha;
    int rc = sa_linux_to_host(addr, len, &ha);
    if (rc) return rc;
    return bind(s, (const struct sockaddr *)&ha, sizeof ha) < 0 ? lx_err() : 0;
}

static long do_listen(long lfd, int backlog) {
    int s = sock_of(lfd);
    if (s < 0) return s;
    return listen(s, backlog) < 0 ? lx_err() : 0;
}

static long do_accept(long lfd, void *addr, uint32_t *llen, int flags) {
    int s = sock_of(lfd);
    if (s < 0) return s;
    if (addr && !llen) return -LX_EFAULT;
    int nonblock = (flags & LX_O_NONBLOCK) != 0;
    struct sockaddr_in ha;
    socklen_t hlen = sizeof ha;
    int ns = accept(s, addr ? (struct sockaddr *)&ha : NULL, addr ? &hlen : NULL);
    if (ns < 0) return lx_err();
    if (addr) sa_host_to_linux(&ha, addr, llen);
    if (nonblock && fcntl(ns, F_SETFL, O_NONBLOCK) < 0) {
        int e = lx_err();
        close(ns);
        return e;
    }
    int fd = alloc_fd(FD_SOCK);
    if (fd < 0) { close(ns); return fd; }
    fds[fd].nfd = ns;
    fds[fd].flags = nonblock ? LX_O_NONBLOCK : 0;
    return fd;
}

static long do_connect(long lfd, const void *addr, uint32_t len) {
    int s = sock_of(lfd);
    if (s < 0) return s;
    struct sockaddr_in ha;
    int rc = sa_linux_to_host(addr, len, &ha);
    if (rc) return rc;
    return connect(s, (const struct sockaddr *)&ha, sizeof ha) < 0 ? lx_err() : 0;
}

static long do_getname(long lfd, void *addr, uint32_t *llen, int peer) {
    int s = sock_of(lfd);
    if (s < 0) return s;
    if (!addr || !llen) return -LX_EFAULT;
    struct sockaddr_in ha;
    socklen_t hlen = sizeof ha;
    int r = peer ? getpeername(s, (struct sockaddr *)&ha, &hlen)
                 : getsockname(s, (struct sockaddr *)&ha, &hlen);
    if (r < 0) return lx_err();
    sa_host_to_linux(&ha, addr, llen);
    return 0;
}

static long do_shutdown(long lfd, int how) {
    int s = sock_of(lfd);
    if (s < 0) return s;
    if (how < 0 || how > 2) return -LX_EINVAL;
    return shutdown(s, how) < 0 ? lx_err() : 0;
}

static long do_sendto(long lfd, const void *buf, size_t len, int flags,
                      const void *addr, uint32_t alen) {
    int s = sock_of(lfd);
    if (s < 0) return s;
    int hflags = msg_flags_to_host(flags);
    struct sockaddr_in ha;
    const struct sockaddr *sa = NULL;
    socklen_t sl = 0;
    if (addr) {
        int rc = sa_linux_to_host(addr, alen, &ha);
        if (rc) return rc;
        sa = (const struct sockaddr *)&ha;
        sl = sizeof ha;
    }
    ssize_t r = sendto(s, buf, len, hflags, sa, sl);
    return r < 0 ? lx_err() : r;
}

static long do_recvfrom(long lfd, void *buf, size_t len, int flags, void *addr, uint32_t *llen) {
    int s = sock_of(lfd);
    if (s < 0) return s;
    if (addr && !llen) return -LX_EFAULT;
    int hflags = msg_flags_to_host(flags);
    struct sockaddr_in ha;
    socklen_t hlen = sizeof ha;
    ssize_t r = recvfrom(s, buf, len, hflags,
                         addr ? (struct sockaddr *)&ha : NULL, addr ? &hlen : NULL);
    if (r < 0) return lx_err();
    if (addr) sa_host_to_linux(&ha, addr, llen);
    return r;
}

static long do_sendmsg(long lfd, const void *lmp, int flags) {
    int s = sock_of(lfd);
    if (s < 0) return s;
    LxMsghdr l;
    memcpy(&l, lmp, sizeof l);
    if (l.msg_iovlen > 1024) return -LX_EINVAL;
    struct msghdr h;
    memset(&h, 0, sizeof h);
    struct sockaddr_in ha;
    if (l.msg_name && l.msg_namelen) {
        int rc = sa_linux_to_host(l.msg_name, l.msg_namelen, &ha);
        if (rc) return rc;
        h.msg_name = &ha;
        h.msg_namelen = sizeof ha;
    }
    h.msg_iov = (struct iovec *)l.msg_iov;
    h.msg_iovlen = (int)l.msg_iovlen;
    h.msg_control = l.msg_control;
    h.msg_controllen = (socklen_t)l.msg_controllen;
    ssize_t r = sendmsg(s, &h, msg_flags_to_host(flags));
    return r < 0 ? lx_err() : r;
}

static long do_recvmsg(long lfd, void *lmp, int flags) {
    int s = sock_of(lfd);
    if (s < 0) return s;
    LxMsghdr l;
    memcpy(&l, lmp, sizeof l);
    if (l.msg_iovlen > 1024) return -LX_EINVAL;
    struct msghdr h;
    memset(&h, 0, sizeof h);
    struct sockaddr_in ha;
    memset(&ha, 0, sizeof ha);
    uint32_t name_cap = l.msg_namelen;
    h.msg_name = l.msg_name ? &ha : NULL;
    h.msg_namelen = l.msg_name ? sizeof ha : 0;
    h.msg_iov = (struct iovec *)l.msg_iov;
    h.msg_iovlen = (int)l.msg_iovlen;
    h.msg_control = l.msg_control;
    h.msg_controllen = (socklen_t)l.msg_controllen;
    ssize_t r = recvmsg(s, &h, msg_flags_to_host(flags));
    if (r < 0) return lx_err();
    l.msg_flags = msg_flags_from_host(h.msg_flags);
    l.msg_controllen = h.msg_controllen;
    if (l.msg_name) {
        if (h.msg_namelen > 0) {
            uint32_t out_len = name_cap;
            sa_host_to_linux(&ha, l.msg_name, &out_len);
            l.msg_namelen = out_len;
        } else l.msg_namelen = 0;
    }
    memcpy(lmp, &l, sizeof l);
    return r;
}

static long do_setsockopt(long lfd, int level, int optname, const void *optval, uint32_t optlen) {
    int s = sock_of(lfd);
    if (s < 0) return s;
    if (!optval) return -LX_EFAULT;
    int hlevel = -1, hopt = -1;
    if (level == L_SOL_SOCKET) { hlevel = SOL_SOCKET; hopt = so_opt_to_host(optname); }
    else if (level == 0) { hlevel = IPPROTO_IP; hopt = ip_opt_to_host(optname); }
    else if (level == IPPROTO_TCP) {
        hlevel = IPPROTO_TCP;
        if (optname == 1 || optname == 2) hopt = optname;   // TCP_NODELAY, TCP_MAXSEG
    }
    if (hopt < 0) return 0;   // unsupported/unknown options (e.g. SO_REUSEPORT, IPv6): pretend success
    if (level == L_SOL_SOCKET && (optname == L_SO_RCVTIMEO || optname == L_SO_SNDTIMEO)) {
        if (optlen < 16) return -LX_EINVAL;
        int64_t sec, usec;
        memcpy(&sec, optval, 8);
        memcpy(&usec, (const char *)optval + 8, 8);
        struct timeval tv = { (time_t)sec, (suseconds_t)usec };
        if (setsockopt(s, hlevel, hopt, &tv, sizeof tv) < 0) return lx_err();
        return 0;
    }
    if (level == 0 && (optname == L_IP_MULTICAST_TTL || optname == L_IP_MULTICAST_LOOP)) {
        u_char uc;
        if (optlen >= 4) {
            int32_t v;
            memcpy(&v, optval, 4);
            uc = (u_char)v;
        } else if (optlen >= 1) uc = *(const u_char *)optval;
        else return -LX_EINVAL;
        if (setsockopt(s, hlevel, hopt, &uc, sizeof uc) < 0) {
            int e = lx_err();
            if (e == -LX_EOPNOTSUPP || e == -LX_ENOPROTOOPT) return 0;
            return e;
        }
        return 0;
    }
    if (setsockopt(s, hlevel, hopt, optval, (socklen_t)optlen) < 0) {
        int e = lx_err();
        if (e == -LX_EOPNOTSUPP || e == -LX_ENOPROTOOPT) return 0;
        return e;
    }
    return 0;
}

static long do_getsockopt(long lfd, int level, int optname, void *optval, uint32_t *optlen) {
    int s = sock_of(lfd);
    if (s < 0) return s;
    if (!optlen) return -LX_EFAULT;
    uint32_t cap = *optlen;
    if (!optval && cap) return -LX_EFAULT;
    int hlevel = -1, hopt = -1;
    if (level == L_SOL_SOCKET) { hlevel = SOL_SOCKET; hopt = so_opt_to_host(optname); }
    else if (level == 0) { hlevel = IPPROTO_IP; hopt = ip_opt_to_host(optname); }
    else if (level == IPPROTO_TCP) {
        hlevel = IPPROTO_TCP;
        if (optname == 1 || optname == 2) hopt = optname;
    }
    if (hopt < 0) return -LX_ENOPROTOOPT;
    if (level == L_SOL_SOCKET && (optname == L_SO_RCVTIMEO || optname == L_SO_SNDTIMEO)) {
        if (cap < 16) return -LX_EINVAL;
        struct timeval tv;
        socklen_t sl = sizeof tv;
        if (getsockopt(s, hlevel, hopt, &tv, &sl) < 0) return lx_err();
        int64_t sec = (int64_t)tv.tv_sec, usec = (int64_t)tv.tv_usec;
        memcpy(optval, &sec, 8);
        memcpy((char *)optval + 8, &usec, 8);
        *optlen = 16;
        return 0;
    }
    if (level == 0 && (optname == L_IP_MULTICAST_TTL || optname == L_IP_MULTICAST_LOOP)) {
        u_char uc = 0;
        socklen_t sl = sizeof uc;
        if (getsockopt(s, hlevel, hopt, &uc, &sl) < 0) {
            int e = lx_err();
            return e == -LX_EOPNOTSUPP ? -LX_ENOPROTOOPT : e;
        }
        if (cap >= 4) {
            int32_t v = uc;
            memcpy(optval, &v, 4);
            *optlen = 4;
        } else if (cap >= 1) {
            *(u_char *)optval = uc;
            *optlen = 1;
        } else return -LX_EINVAL;
        return 0;
    }
    socklen_t sl = (socklen_t)cap;
    if (getsockopt(s, hlevel, hopt, optval, &sl) < 0) {
        int e = lx_err();
        return e == -LX_EOPNOTSUPP ? -LX_ENOPROTOOPT : e;
    }
    if (level == L_SOL_SOCKET && optname == L_SO_ERROR && cap >= sizeof(int) && sl >= sizeof(int)) {
        int v;
        memcpy(&v, optval, sizeof v);
        if (v) {
            v = linux_errno(v);
            memcpy(optval, &v, sizeof v);
        }
    }
    *optlen = sl;
    return 0;
}

// ---- eventfd, pipes, epoll, ppoll: what Java NIO selectors (netty's event loops, Minecraft's integrated server)
// need. In-process only: readiness of eventfds and pipes is real, every other fd counts as always ready. One lock and
// one condition variable for all of it; any state change wakes every waiter.
#define PIPE_CAP 65536
#define MAX_WATCH 64
typedef struct PollObj {
    int refs;
    uint64_t count;                                     // eventfd
    int semaphore;
    char *buf; size_t head, len; int readers, writers;  // pipe ring
    struct { int fd; uint32_t events; uint64_t data; } w[MAX_WATCH];   // epoll interest list
    int nw;
} PollObj;
static Mutex poll_lock;
static CondVar poll_cv;
static void poll_wake(void) { condvarWakeAll(&poll_cv); }
// wait on the condition with a deadline (ns since boot; 0 = none); returns 0 on timeout
static int poll_wait(u64 deadline) {
    if (!deadline) { condvarWait(&poll_cv, &poll_lock); return 1; }
    u64 now = armTicksToNs(armGetSystemTick());
    if (now >= deadline) return 0;
    condvarWaitTimeout(&poll_cv, &poll_lock, deadline - now);
    return 1;
}
enum { L_POLLIN = 1, L_POLLPRI = 2, L_POLLOUT = 4, L_POLLERR = 8, L_POLLHUP = 0x10, L_POLLNVAL = 0x20 };
static short l_to_host_poll(short ev) {
    short h = 0;
    if (ev & L_POLLIN) h |= POLLIN;
    if (ev & L_POLLPRI) h |= POLLPRI;
    if (ev & L_POLLOUT) h |= POLLOUT;
    if (ev & L_POLLERR) h |= POLLERR;
    if (ev & L_POLLHUP) h |= POLLHUP;
    if (ev & L_POLLNVAL) h |= POLLNVAL;
    return h;
}
static short host_to_l_poll(short ev) {
    short l = 0;
    if (ev & POLLIN) l |= L_POLLIN;
    if (ev & POLLPRI) l |= L_POLLPRI;
    if (ev & POLLOUT) l |= L_POLLOUT;
    if (ev & POLLERR) l |= L_POLLERR;
    if (ev & POLLHUP) l |= L_POLLHUP;
    if (ev & POLLNVAL) l |= L_POLLNVAL;
    return l;
}
static unsigned sock_poll_one(int nfd, unsigned ev) {
    struct pollfd p;
    p.fd = nfd;
    p.events = l_to_host_poll((short)(ev & (L_POLLIN | L_POLLPRI | L_POLLOUT | L_POLLERR | L_POLLHUP | L_POLLNVAL)));
    p.revents = 0;
    if (poll(&p, 1, 0) <= 0) return 0;
    return (unsigned)host_to_l_poll(p.revents);
}
static unsigned readiness(int fd) {   // under poll_lock
    Fd *f = fd >= 0 && fd < MAXFD && fds[fd].kind != FD_FREE ? &fds[fd] : NULL;
    if (!f) return L_POLLNVAL;
    switch (f->kind) {
    case FD_EVENT: return (f->po->count ? L_POLLIN : 0) | L_POLLOUT;
    case FD_PIPER: return (f->po->len ? L_POLLIN : 0) | (f->po->writers ? 0 : L_POLLHUP);
    case FD_PIPEW: return (f->po->len < PIPE_CAP ? L_POLLOUT : 0) | (f->po->readers ? 0 : L_POLLERR);
    case FD_EPOLL: return 0;
    case FD_SOCK: return sock_poll_one(f->nfd, L_POLLIN | L_POLLOUT);
    default: return L_POLLIN | L_POLLOUT;
    }
}
static PollObj *pobj_new(void) { PollObj *o = calloc(1, sizeof *o); o->refs = 1; return o; }
static void pobj_unref(Fd *f) {   // close of an FD_EVENT/PIPE/EPOLL
    mutexLock(&poll_lock);
    PollObj *o = f->po;
    if (f->kind == FD_PIPER) o->readers--;
    if (f->kind == FD_PIPEW) o->writers--;
    if (--o->refs == 0) { free(o->buf); free(o); }
    f->po = NULL;
    poll_wake();
    mutexUnlock(&poll_lock);
}
static u64 deadline_ms(long ms) { return ms < 0 ? 0 : armTicksToNs(armGetSystemTick()) + (u64)ms * 1000000ull + (ms == 0); }
static long pobj_rw(Fd *f, void *buf, size_t n, int write_) {
    long r;
    int nb = (f->flags & LX_O_NONBLOCK) != 0;
    mutexLock(&poll_lock);
    PollObj *o = f->po;
    if (f->kind == FD_EVENT) {
        if (n < 8) r = -LX_EINVAL;
        else if (write_) { o->count += *(uint64_t *)buf; poll_wake(); r = 8; }
        else {
            while (!o->count && !nb) poll_wait(0);
            if (!o->count) r = -LX_EAGAIN;
            else { uint64_t v = o->semaphore ? 1 : o->count; o->count -= v; *(uint64_t *)buf = v; poll_wake(); r = 8; }
        }
    } else if (f->kind == FD_PIPER && !write_) {
        while (!o->len && o->writers && !nb) poll_wait(0);
        if (!o->len) r = o->writers ? -LX_EAGAIN : 0;
        else {
            size_t k = n < o->len ? n : o->len;
            size_t first = PIPE_CAP - o->head;
            if (first > k) first = k;
            memcpy(buf, o->buf + o->head, first);
            if (k > first) memcpy((char *)buf + first, o->buf, k - first);
            o->head = (o->head + k) % PIPE_CAP; o->len -= k; r = k; poll_wake();
        }
    } else if (f->kind == FD_PIPEW && write_) {
        size_t done = 0;
        r = 0;
        while (done < n) {
            if (!o->readers) { r = done ? (long)done : -32; break; }   // EPIPE
            if (o->len == PIPE_CAP) { if (nb) { r = done ? (long)done : -LX_EAGAIN; break; } poll_wait(0); continue; }
            size_t k = n - done < PIPE_CAP - o->len ? n - done : PIPE_CAP - o->len;
            size_t tail = o->head + o->len;
            if (tail >= PIPE_CAP) tail -= PIPE_CAP;
            size_t first = PIPE_CAP - tail;
            if (first > k) first = k;
            memcpy(o->buf + tail, (const char *)buf + done, first);
            if (k > first) memcpy(o->buf, (const char *)buf + done + first, k - first);
            o->len += k; done += k; r = done; poll_wake();
        }
    } else r = -LX_EBADF;
    mutexUnlock(&poll_lock);
    return r;
}
// timeout slice for host socket poll: short slices when in-process fds can also wake the waiter
static int poll_timeout_slice(u64 dl, int has_inproc, int *expired) {
    *expired = 0;
    if (!dl) return has_inproc ? 5 : -1;
    u64 now = armTicksToNs(armGetSystemTick());
    if (now >= dl) { *expired = 1; return 0; }
    u64 rem_ms = (dl - now + 999999ull) / 1000000ull;
    if (!rem_ms) rem_ms = 1;
    if (has_inproc && rem_ms > 5) rem_ms = 5;
    if (rem_ms > 0x7fffffffull) rem_ms = 0x7fffffffull;
    return (int)rem_ms;
}
static long sys_epoll_pwait(int epfd, uint8_t *evs, int max, long timeout) {
    Fd *e0 = get(epfd);
    if (!e0 || e0->kind != FD_EPOLL || max <= 0) return -LX_EINVAL;
    u64 dl = deadline_ms(timeout);
    int ebdf_retry = 0;
    for (;;) {
        struct { int fd; uint32_t events; uint64_t data; } w[MAX_WATCH];
        struct pollfd sp[MAX_WATCH];
        int smap[MAX_WATCH];
        unsigned res[MAX_WATCH];
        int nw = 0, ns = 0, has_inproc = 0;
        mutexLock(&poll_lock);
        Fd *ec = get(epfd);
        if (!ec || ec->kind != FD_EPOLL) { mutexUnlock(&poll_lock); return -LX_EBADF; }
        PollObj *o = ec->po;
        nw = o->nw;
        for (int i = 0; i < nw; i++) {
            w[i].fd = o->w[i].fd;
            w[i].events = o->w[i].events;
            w[i].data = o->w[i].data;
        }
        for (int i = 0; i < nw; i++) {
            res[i] = 0;
            Fd *wf = get(w[i].fd);
            if (wf && wf->kind == FD_SOCK) {
                sp[ns].fd = wf->nfd;
                sp[ns].events = l_to_host_poll((short)(w[i].events & (L_POLLIN | L_POLLPRI | L_POLLOUT | L_POLLERR | L_POLLHUP)));
                sp[ns].revents = 0;
                smap[ns++] = i;
            } else {
                res[i] = readiness(w[i].fd) & (w[i].events | L_POLLERR | L_POLLHUP);
                if (wf && (wf->kind == FD_EVENT || wf->kind == FD_PIPER || wf->kind == FD_PIPEW))
                    has_inproc = 1;
            }
        }
        if (!ns) {
            long n = 0;
            for (int i = 0; i < nw && n < max; i++) {
                if (!res[i]) continue;
                *(uint32_t *)(evs + n * 16) = res[i];
                *(uint64_t *)(evs + n * 16 + 8) = w[i].data;   // aarch64: 16-byte epoll_event
                n++;
            }
            if (n || timeout == 0) { mutexUnlock(&poll_lock); return n; }
            if (!poll_wait(dl)) { mutexUnlock(&poll_lock); return 0; }
            mutexUnlock(&poll_lock);
            continue;
        }
        mutexUnlock(&poll_lock);
        int pr = poll(sp, (nfds_t)ns, 0);
        if (pr < 0 && errno == EBADF) {
            if (++ebdf_retry > 8) return -LX_EBADF;
            continue;
        }
        if (pr >= 0) ebdf_retry = 0;
        if (pr < 0 && errno != EINTR) return lx_err();
        if (pr > 0) {
            for (int j = 0; j < ns; j++) {
                if (!sp[j].revents) continue;
                int idx = smap[j];
                res[idx] = (unsigned)host_to_l_poll(sp[j].revents) & (w[idx].events | L_POLLERR | L_POLLHUP);
            }
        }
        long n = 0;
        for (int i = 0; i < nw && n < max; i++) {
            if (!res[i]) continue;
            *(uint32_t *)(evs + n * 16) = res[i];
            *(uint64_t *)(evs + n * 16 + 8) = w[i].data;
            n++;
        }
        if (n || timeout == 0) return n;
        int expired = 0;
        int slice = poll_timeout_slice(dl, has_inproc, &expired);
        if (expired) return 0;
        for (int j = 0; j < ns; j++) sp[j].revents = 0;
        int pr2 = poll(sp, (nfds_t)ns, slice);
        if (pr2 < 0 && errno == EBADF) {
            if (++ebdf_retry > 8) return -LX_EBADF;
            continue;
        }
        if (pr2 >= 0) ebdf_retry = 0;
        if (pr2 < 0 && errno != EINTR) return lx_err();
    }
}
static long sys_ppoll(uint8_t *pfds, long nfds, const int64_t *ts) {
    if (nfds < 0) return -LX_EINVAL;
    if (ts && (ts[0] < 0 || ts[1] < 0 || ts[1] >= 1000000000ll)) return -LX_EINVAL;
    u64 dl = ts ? armTicksToNs(armGetSystemTick()) + (u64)ts[0] * 1000000000ull + (u64)ts[1] + 1 : 0;
    int zero_timeout = ts && ts[0] == 0 && ts[1] == 0;
    if (nfds == 0) {
        if (zero_timeout) return 0;
        mutexLock(&poll_lock);
        poll_wait(dl);
        mutexUnlock(&poll_lock);
        return 0;
    }
    struct pollfd *sp = calloc((size_t)nfds, sizeof *sp);
    int *smap = malloc((size_t)nfds * sizeof *smap);
    short *srev = calloc((size_t)nfds, sizeof *srev);
    short *sev = calloc((size_t)nfds, sizeof *sev);
    if (!sp || !smap || !srev || !sev) {
        free(sp); free(smap); free(srev); free(sev);
        return -LX_ENOMEM;
    }
    long ret;
    int ebdf_retry = 0;
    for (;;) {
        int ns = 0, has_inproc = 0;
        mutexLock(&poll_lock);
        for (long i = 0; i < nfds; i++) {
            int fd = *(int *)(pfds + i * 8);
            short ev = *(short *)(pfds + i * 8 + 4);
            sev[i] = ev;
            srev[i] = 0;
            if (fd < 0) continue;
            Fd *f = get(fd);
            if (f && f->kind == FD_SOCK) {
                sp[ns].fd = f->nfd;
                sp[ns].events = l_to_host_poll((short)(ev & (L_POLLIN | L_POLLPRI | L_POLLOUT | L_POLLERR | L_POLLHUP)));
                sp[ns].revents = 0;
                smap[ns++] = (int)i;
            } else {
                srev[i] = (short)(readiness(fd) & (ev | L_POLLERR | L_POLLHUP | L_POLLNVAL));
                if (f && (f->kind == FD_EVENT || f->kind == FD_PIPER || f->kind == FD_PIPEW))
                    has_inproc = 1;
            }
        }
        if (!ns) {
            long n = 0;
            for (long i = 0; i < nfds; i++) {
                *(short *)(pfds + i * 8 + 6) = srev[i];
                if (srev[i]) n++;
            }
            if (n || zero_timeout) { mutexUnlock(&poll_lock); ret = n; break; }
            if (!poll_wait(dl)) { mutexUnlock(&poll_lock); ret = 0; break; }
            mutexUnlock(&poll_lock);
            continue;
        }
        mutexUnlock(&poll_lock);
        int pr = poll(sp, (nfds_t)ns, 0);
        if (pr < 0 && errno == EBADF) {
            if (++ebdf_retry > 8) { ret = -LX_EBADF; break; }
            continue;
        }
        if (pr >= 0) ebdf_retry = 0;
        if (pr < 0 && errno != EINTR) { ret = lx_err(); break; }
        if (pr > 0) {
            for (int j = 0; j < ns; j++) {
                if (!sp[j].revents) continue;
                int idx = smap[j];
                srev[idx] = (short)(host_to_l_poll(sp[j].revents) & (sev[idx] | L_POLLERR | L_POLLHUP | L_POLLNVAL));
            }
        }
        long n = 0;
        for (long i = 0; i < nfds; i++) {
            *(short *)(pfds + i * 8 + 6) = srev[i];
            if (srev[i]) n++;
        }
        if (n || zero_timeout) { ret = n; break; }
        int expired = 0;
        int slice = poll_timeout_slice(dl, has_inproc, &expired);
        if (expired) { ret = 0; break; }
        for (int j = 0; j < ns; j++) sp[j].revents = 0;
        int pr2 = poll(sp, (nfds_t)ns, slice);
        if (pr2 < 0 && errno == EBADF) {
            if (++ebdf_retry > 8) { ret = -LX_EBADF; break; }
            continue;
        }
        if (pr2 >= 0) ebdf_retry = 0;
        if (pr2 < 0 && errno != EINTR) { ret = lx_err(); break; }
    }
    free(sp); free(smap); free(srev); free(sev);
    return ret;
}

// OSS ioctls openal-soft's OSS backend issues; the device is fixed at 48 kHz s16 and four 1024-frame fragments
static long dsp_ioctl(Fd *f, unsigned long req, int *arg) {
    void lx_dsp_channels(void *, int);
    switch ((unsigned)req) {   // musl passes the request as an int: it arrives sign-extended
    case 0x5000: return 0;                                    // SNDCTL_DSP_RESET
    case 0xc0045002: *arg = 48000; return 0;                  // SNDCTL_DSP_SPEED
    case 0xc0045005: *arg = 0x10; return 0;                   // SNDCTL_DSP_SETFMT: AFMT_S16_LE only
    case 0xc0045006:                                          // SNDCTL_DSP_CHANNELS
        if (*arg < 1) *arg = 1;
        if (*arg > 2) *arg = 2;
        f->dsp_channels = *arg; lx_dsp_channels(f->dsp, *arg);
        return 0;
    case 0xc004500a: return 0;                                // SNDCTL_DSP_SETFRAGMENT: fixed fragments
    case 0x8010500c:                                          // SNDCTL_DSP_GETOSPACE: audio_buf_info
        arg[0] = 4; arg[1] = 4; arg[2] = 1024 * 2 * f->dsp_channels; arg[3] = arg[0] * arg[2];
        return 0;
    }
    return -LX_ENOTTY;
}

static long do_close(long fd) {
    if (fd < 0 || fd >= MAXFD) return -LX_EBADF;
    if (fd < 3) return 0;   // keep stdio descriptors intact
    mutexLock(&fd_lock);
    Fd *f = &fds[fd];
    if (f->kind == FD_FREE) { mutexUnlock(&fd_lock); return -LX_EBADF; }
    Fd c = *f;
    int last = 1;
    if (c.kind == FD_FILE) {
        last = !c.sh || --c.sh->refs == 0;
        if (c.sh && last) free(c.sh);
    } else if (c.kind == FD_SOCK && c.sh) {
        last = --c.sh->refs == 0;
        if (last) free(c.sh);
    }
    memset(f, 0, sizeof *f);   // detach atomically so alloc_fd can reuse the slot safely
    mutexUnlock(&fd_lock);
    mutexLock(&poll_lock);
    int woke = 0;
    for (int i = 0; i < MAXFD; i++) {
        if (fds[i].kind != FD_EPOLL || !fds[i].po) continue;
        PollObj *o = fds[i].po;
        for (int j = 0; j < o->nw; ) {
            if (o->w[j].fd == fd) {
                o->w[j] = o->w[--o->nw];
                woke = 1;
            } else {
                j++;
            }
        }
    }
    if (woke) poll_wake();
    mutexUnlock(&poll_lock);
    if (c.path && strstr(c.path, ".db")) lx_logf("close(%ld) %s\n", fd, c.path);   // debug
    if (c.kind == FD_FILE && last) close(c.nfd);
    if (c.kind == FD_SOCK && last) close(c.nfd);
    if (c.kind == FD_DIR) closedir(c.dir);
    if (c.kind == FD_MEM) free(c.mem);
    if (c.kind == FD_DSP) { void lx_dsp_close(void *); lx_dsp_close(c.dsp); }
    if (c.po) pobj_unref(&c);
    free(c.path);
    return 0;
}

static int dup_into_slot(Fd *fp, int nfd) {
    if (fp->kind == FD_DSP) return -LX_EINVAL;
    char *pathcopy = fp->path ? strdup(fp->path) : NULL;
    if (fp->path && !pathcopy) return -LX_ENOMEM;
    char *memcopy = NULL;
    if (fp->kind == FD_MEM && fp->mem && fp->memlen) {
        memcopy = malloc(fp->memlen);
        if (!memcopy) { free(pathcopy); return -LX_ENOMEM; }
        memcpy(memcopy, fp->mem, fp->memlen);
    }
    DIR *dircopy = NULL;
    if (fp->kind == FD_DIR) {
        if (!fp->path) { free(pathcopy); free(memcopy); return -LX_EBADF; }
        char hp[1100];
        host(fp->path, hp, sizeof hp);
        dircopy = opendir(hp);
        if (!dircopy) {
            int e = lx_err();
            free(pathcopy); free(memcopy);
            return (int)e;
        }
    }
    mutexLock(&fd_lock);
    Fd *g = &fds[nfd];
    struct Shared *sh = NULL;
    if (fp->kind == FD_FILE || fp->kind == FD_SOCK) {
        if (!fp->sh) {
            fp->sh = calloc(1, sizeof *fp->sh);
            if (fp->sh) fp->sh->refs = 1;
        }
        if (!fp->sh) {
            mutexUnlock(&fd_lock);
            free(pathcopy); free(memcopy);
            if (dircopy) closedir(dircopy);
            return -LX_ENOMEM;
        }
        if (!fp->sh->refs) fp->sh->refs = 1;
        fp->sh->refs++;
        sh = fp->sh;
    }
    memset(g, 0, sizeof *g);
    g->kind = fp->kind;
    g->flags = fp->flags;
    g->path = pathcopy;
    g->path_hash = fp->path_hash;
    g->tn = fp->tn;
    g->titer = fp->titer;
    g->pos = fp->pos;
    g->mem = memcopy;
    g->memlen = memcopy ? fp->memlen : 0;
    g->dir = dircopy;
    if (fp->kind == FD_FILE || fp->kind == FD_SOCK) {
        g->nfd = fp->nfd;
        g->sh = sh;
    }
    mutexUnlock(&fd_lock);
    if (fp->po) {
        mutexLock(&poll_lock);
        g->po = fp->po;
        g->po->refs++;
        if (fp->kind == FD_PIPER) g->po->readers++;
        if (fp->kind == FD_PIPEW) g->po->writers++;
        mutexUnlock(&poll_lock);
    }
    return 0;
}

static long do_dup3(long oldfd, long newfd, int flags) {
    if (flags & ~LX_O_CLOEXEC) return -LX_EINVAL;
    if (oldfd == newfd) return -LX_EINVAL;
    if (newfd < 0 || newfd >= MAXFD) return -LX_EBADF;
    Fd *fp = get(oldfd);
    if (!fp) return -LX_EBADF;
    if (newfd < 3) return newfd;
    mutexLock(&fd_lock);
    int busy = fds[newfd].kind != FD_FREE;
    mutexUnlock(&fd_lock);
    if (busy) {
        long rc = do_close(newfd);
        if (rc < 0) return rc;
    }
    mutexLock(&fd_lock);
    if (fds[newfd].kind != FD_FREE) { mutexUnlock(&fd_lock); return -LX_EBADF; }
    fds[newfd].kind = fp->kind;
    mutexUnlock(&fd_lock);
    int rc = dup_into_slot(fp, newfd);
    if (rc < 0) {
        mutexLock(&fd_lock);
        memset(&fds[newfd], 0, sizeof fds[newfd]);
        mutexUnlock(&fd_lock);
        return rc;
    }
    return newfd;
}

static long do_rw(long fd, void *buf, size_t n, int write_) {
    Fd *f = get(fd);
    if (!f) return -LX_EBADF;
    switch (f->kind) {
    case FD_LOG:
        if (write_) lx_log_write(buf, n);
        return write_ ? (long)n : 0;
    case FD_NULL: return write_ ? (long)n : 0;
    case FD_ZERO: if (!write_) memset(buf, 0, n); return (long)n;
    case FD_RANDOM: if (!write_) randomGet(buf, n); return n;
    case FD_EVENT: case FD_PIPER: case FD_PIPEW: return pobj_rw(f, buf, n, write_);
    case FD_DSP: { long lx_dsp_write(void *, const void *, size_t); return write_ ? lx_dsp_write(f->dsp, buf, n) : -LX_EINVAL; }
    case FD_DIR: case FD_TARDIR: return -LX_EISDIR;
    case FD_MEM: {
        if (write_) return -LX_EBADF;
        size_t k = f->pos < f->memlen ? f->memlen - f->pos : 0;
        if (k > n) k = n;
        memcpy(buf, f->mem + f->pos, k); f->pos += k;
        return k;
    }
    case FD_TAR: {
        if (write_) return -LX_EBADF;
        ssize_t r = lx_tarfs_pread(f->tn, buf, n, f->pos);
        if (r > 0) f->pos += r;
        return r;
    }
    case FD_SOCK: {
        ssize_t r = write_ ? send(f->nfd, buf, n, 0) : recv(f->nfd, buf, n, 0);
        return r < 0 ? lx_err() : r;
    }
    }
    if (write_ && f->kind == FD_FILE) rcache_invalidate_hash(f->path_hash);
    ssize_t r = write_ ? write(f->nfd, buf, n) : file_read(f->nfd, buf, n);
    return r < 0 ? lx_err() : r;
}

static long do_getdents(long fd, uint8_t *buf, size_t cap) {
    Fd *f = get(fd);
    if (f && f->kind == FD_TARDIR) {
        size_t off = 0;
        for (; f->titer; f->titer = f->titer->next) {
            size_t nl = strlen(f->titer->name), reclen = (19 + nl + 1 + 7) & ~7ul;
            if (off + reclen > cap) { if (!off) return -LX_EINVAL; break; }
            uint8_t *r = buf + off;
            uint64_t ino = 2 + off; int64_t doff = off + reclen;
            memcpy(r, &ino, 8); memcpy(r + 8, &doff, 8);
            r[16] = reclen & 0xff; r[17] = reclen >> 8;
            r[18] = f->titer->is_dir ? 4 : 8;
            memcpy(r + 19, f->titer->name, nl + 1);
            off += reclen;
        }
        return off;
    }
    if (!f || f->kind != FD_DIR) return -LX_EBADF;
    size_t off = 0;
    for (;;) {
        struct dirent *e = f->pending ? f->pending : readdir(f->dir);
        f->pending = NULL;
        if (!e) break;
        size_t nl = strlen(e->d_name), reclen = (19 + nl + 1 + 7) & ~7ul;
        if (off + reclen > cap) { f->pending = e; if (!off) return -LX_EINVAL; break; }
        uint8_t *r = buf + off;
        uint64_t ino = 2 + off; int64_t doff = off + reclen;
        memcpy(r, &ino, 8); memcpy(r + 8, &doff, 8);
        r[16] = reclen & 0xff; r[17] = reclen >> 8;
        r[18] = e->d_type == DT_DIR ? 4 : 8;   // DT_DIR / DT_REG
        memcpy(r + 19, e->d_name, nl + 1);
        off += reclen;
    }
    return off;
}

static long do_stat(long dirfd, const char *p, struct lx_stat *o, int flags) {
    char lp[1024], hp[1100];
    struct stat st;
    if ((flags & LX_AT_EMPTY_PATH) && (!p || !*p)) {
        Fd *f = get(dirfd);
        if (!f) { lx_logf("fstat(%ld): not open\n", dirfd); return -LX_EBADF; }
        if (f->kind == FD_FILE) {
            if (fstat(f->nfd, &st)) {   // seen failing (EIO) on a just-created file; the path still answers
                int e = errno;
                host(f->path, hp, sizeof hp);
                if (stat(hp, &st)) { lx_logf("fstat(%ld) %s: nfd %d errno %d, stat errno %d\n", dirfd, f->path, f->nfd, e, errno); return lx_err(); }
            }
            to_lx_stat(&st, o, f->path);
            if (strstr(f->path, ".db")) lx_logf("fstat(%ld) %s: size %ld mode %o ino %lu\n", dirfd, f->path, (long)o->st_size, o->st_mode, (unsigned long)o->st_ino);   // debug
            return 0;
        }
        if (f->kind == FD_TAR || f->kind == FD_TARDIR) { tar_stat(f->tn, o, f->path); return 0; }
        if (f->kind == FD_DIR) { memset(&st, 0, sizeof st); st.st_mode = S_IFDIR; to_lx_stat(&st, o, f->path); return 0; }
        if (f->kind == FD_SOCK) { memset(o, 0, sizeof *o); o->st_mode = 0140777; o->st_nlink = 1; return 0; }   // S_IFSOCK | 0777
        if (f->kind == FD_MEM) { memset(o, 0, sizeof *o); o->st_mode = LX_S_IFREG | 0444; o->st_nlink = 1; return 0; }
        memset(o, 0, sizeof *o); o->st_mode = 0020666; return 0;   // character device
    }
    int rc = resolve(dirfd, p, lp, sizeof lp);
    if (rc) return rc;
    int sp = special(lp);
    if (sp < 0) return -LX_ENOENT;
    if (sp) {
        memset(o, 0, sizeof *o);
        o->st_mode = sp == FD_MEM ? (LX_S_IFREG | 0444) : 0020666;
        o->st_nlink = 1;
        return 0;
    }
    TarNode *tn = lx_tarfs_lookup(lp);
    if (tn) { tar_stat(tn, o, lp); return 0; }
    host(lp, hp, sizeof hp);
    if (!strcmp(lp, "/")) { memset(&st, 0, sizeof st); st.st_mode = S_IFDIR; to_lx_stat(&st, o, lp); return 0; }
    if (stat(hp, &st)) {   // fsdev opens the file for its size, which Horizon refuses (EIO) while we hold it open for writing
        int e = errno, ok = 0;
        mutexLock(&fd_lock);
        for (int i = 0; i < MAXFD && !ok; i++)
            if (fds[i].kind == FD_FILE && fds[i].path && !strcmp(fds[i].path, lp)) ok = !fstat(fds[i].nfd, &st);
        mutexUnlock(&fd_lock);
        if (!ok) { errno = e; return lx_err(); }
    }
    to_lx_stat(&st, o, lp);
    return 0;
}

// statx through do_stat: the JDK's NIO (Files.exists, newDirectoryStream filters) calls it directly
static long do_statx(long dirfd, const char *p, int flags, uint8_t *o) {
    struct lx_stat st;
    long rc = do_stat(dirfd, p, &st, flags);
    if (rc) return rc;
    memset(o, 0, 256);
    struct { uint32_t mask, blksize; uint64_t attributes; uint32_t nlink, uid, gid; uint16_t mode, pad; uint64_t ino, size, blocks, attributes_mask;
             struct { int64_t sec; uint32_t nsec; int32_t pad; } atime, btime, ctime, mtime; } x = {
        0x7ff, st.st_blksize, 0, st.st_nlink, st.st_uid, st.st_gid, st.st_mode, 0, st.st_ino, st.st_size, st.st_blocks, 0,
        { st.st_atime_sec, st.st_atime_nsec, 0 }, { 0, 0, 0 }, { st.st_ctime_sec, st.st_ctime_nsec, 0 }, { st.st_mtime_sec, st.st_mtime_nsec, 0 } };
    memcpy(o, &x, sizeof x);   // STATX_BASIC_STATS; dev/rdev left 0
    return 0;
}

static long path_op(long n, long dirfd, const char *p, long a2, long a3, long a4) {
    char lp[1024], hp[1100], lp2[1024], hp2[1100];
    int rc = resolve(dirfd, p, lp, sizeof lp);
    if (rc) return rc;
    if (n == LX_readlinkat && !strcmp(lp, "/proc/self/exe")) {   // native-image puts JDK libraries next to the executable
        const char *exe = "/jre/bin/java"; size_t el = strlen(exe); size_t k = (size_t)a3 < el ? (size_t)a3 : el;
        memcpy((char *)a2, exe, k);
        return k;
    }
    int is_access = n == LX_faccessat || n == LX_faccessat2;
    if (special(lp)) return is_access && special(lp) > 0 ? 0 : -LX_ENOENT;
    TarNode *tn = lx_tarfs_lookup(lp);
    if (tn && is_access) return 0;
    if (tn && n == LX_chdir) { if (!tn->is_dir) return -LX_ENOTDIR; snprintf(cwd, sizeof cwd, "%s", lp); return 0; }
    host(lp, hp, sizeof hp);
    struct stat st;
    switch (n) {
    case LX_faccessat: case LX_faccessat2: {
        if (stat(hp, &st) == 0) return 0;
        int e = errno, ok = 0;
        mutexLock(&fd_lock);
        for (int i = 0; i < MAXFD && !ok; i++)
            if (fds[i].kind == FD_FILE && fds[i].path && !strcmp(fds[i].path, lp) && !fstat(fds[i].nfd, &st)) ok = 1;
        mutexUnlock(&fd_lock);
        if (ok) return 0;
        errno = e;
        return lx_err();
    }
    case LX_mkdirat: return mkdir(hp, 0777) ? lx_err() : 0;
    case LX_unlinkat:
        rcache_invalidate_path(lp);
        return ((a2 & LX_AT_REMOVEDIR) ? rmdir(hp) : unlink(hp)) ? lx_err() : 0;
    case LX_renameat: case LX_renameat2: {
        if ((rc = resolve(a2, (const char *)a3, lp2, sizeof lp2))) return rc;
        host(lp2, hp2, sizeof hp2);
        rcache_invalidate_path(lp);
        rcache_invalidate_path(lp2);
        struct stat src_st, dst_st;
        if (stat(hp, &src_st) != 0) return lx_err();
        if (!strcmp(hp, hp2)) return 0;
        char bak[1200];
        int have_bak = 0;
        if (stat(hp2, &dst_st) == 0 && S_ISREG(dst_st.st_mode)) {
            snprintf(bak, sizeof bak, "%s.lxrenbak", hp2);
            unlink(bak);
            if (rename(hp2, bak) != 0) return lx_err();
            have_bak = 1;
        }
        if (rename(hp, hp2) != 0) {
            int e = lx_err();
            if (have_bak) rename(bak, hp2);   // keep the original target intact on failure
            return e;
        }
        if (have_bak) unlink(bak);
        return 0;
    }
    case LX_chdir:
        if (strcmp(lp, "/") && (stat(hp, &st) || !S_ISDIR(st.st_mode))) return -LX_ENOTDIR;
        snprintf(cwd, sizeof cwd, "%s", lp);
        return 0;
    case LX_readlinkat: return -LX_EINVAL;
    }
    (void)a4;
    return -LX_ENOSYS;
}

static int bitset_get(const uint64_t *set, long fd) {
    return set && ((set[fd >> 6] >> (fd & 63)) & 1ull);
}
static void bitset_set(uint64_t *set, long fd) {
    if (set) set[fd >> 6] |= 1ull << (fd & 63);
}

static long do_pselect6(long nfds, uint64_t *rfds, uint64_t *wfds, uint64_t *efds, const int64_t *ts) {
    int lx_dsp_wait(void *, u64);
    if (nfds < 0) return -LX_EINVAL;
    if (ts && (ts[0] < 0 || ts[1] < 0 || ts[1] >= 1000000000ll)) return -LX_EINVAL;
    if (nfds == 0 || (!rfds && !wfds && !efds)) return 0;
    size_t words = ((size_t)nfds + 63) / 64;
    uint64_t *rin = rfds ? malloc(words * 8) : NULL;
    uint64_t *win = wfds ? malloc(words * 8) : NULL;
    uint64_t *ein = efds ? malloc(words * 8) : NULL;
    struct pollfd *sp = calloc((size_t)nfds, sizeof *sp);
    long *sfd = malloc((size_t)nfds * sizeof *sfd);
    int *swant = malloc((size_t)nfds * sizeof *swant);
    if ((rfds && !rin) || (wfds && !win) || (efds && !ein) || !sp || !sfd || !swant) {
        free(rin); free(win); free(ein); free(sp); free(sfd); free(swant);
        return -LX_ENOMEM;
    }
    if (rin) memcpy(rin, rfds, words * 8);
    if (win) memcpy(win, wfds, words * 8);
    if (ein) memcpy(ein, efds, words * 8);
    u64 dl = ts ? armTicksToNs(armGetSystemTick()) + (u64)ts[0] * 1000000000ull + (u64)ts[1] + 1 : 0;
    long ready = 0, ret = 0;
    for (;;) {
        if (rfds) memset(rfds, 0, words * 8);
        if (wfds) memset(wfds, 0, words * 8);
        if (efds) memset(efds, 0, words * 8);
        int ns = 0, have_dsp = 0;
        void *dsp_ptr = NULL;
        for (long fd = 0; fd < nfds; fd++) {
            int wr = bitset_get(rin, fd), ww = bitset_get(win, fd), we = bitset_get(ein, fd);
            if (!wr && !ww && !we) continue;
            Fd *f = get(fd);
            if (f && f->kind == FD_SOCK) {
                short ev = 0;
                if (wr) ev |= L_POLLIN;
                if (ww) ev |= L_POLLOUT;
                if (we) ev |= L_POLLPRI;
                sp[ns].fd = f->nfd;
                sp[ns].events = l_to_host_poll(ev);
                sp[ns].revents = 0;
                sfd[ns] = fd;
                swant[ns] = (wr ? 1 : 0) | (ww ? 2 : 0) | (we ? 4 : 0);
                ns++;
            } else if (f && f->kind == FD_DSP && ww) {
                if (wr) bitset_set(rfds, fd);
                if (we) bitset_set(efds, fd);
                if (lx_dsp_wait(f->dsp, 0)) bitset_set(wfds, fd);
                else { have_dsp = 1; dsp_ptr = f->dsp; }
            } else {
                if (wr) bitset_set(rfds, fd);
                if (ww) bitset_set(wfds, fd);
                if (we) bitset_set(efds, fd);
            }
        }
        if (ns > 0) {
            int pr = poll(sp, (nfds_t)ns, 0);
            if (pr < 0 && errno != EINTR) { ret = lx_err(); goto done; }
            if (pr > 0) {
                for (int j = 0; j < ns; j++) {
                    if (!sp[j].revents) continue;
                    unsigned rl = (unsigned)host_to_l_poll(sp[j].revents);
                    long fd = sfd[j];
                    int want = swant[j];
                    if ((want & 1) && (rl & (L_POLLIN | L_POLLHUP | L_POLLERR))) bitset_set(rfds, fd);
                    if ((want & 2) && (rl & (L_POLLOUT | L_POLLHUP | L_POLLERR))) bitset_set(wfds, fd);
                    if ((want & 4) && (rl & (L_POLLPRI | L_POLLERR))) bitset_set(efds, fd);
                }
            }
        }
        ready = 0;
        for (long fd = 0; fd < nfds; fd++) {
            if (bitset_get(rfds, fd)) ready++;
            if (bitset_get(wfds, fd)) ready++;
            if (bitset_get(efds, fd)) ready++;
        }
        if (ready > 0 || (ts && ts[0] == 0 && ts[1] == 0)) break;
        if (dl) {
            u64 now = armTicksToNs(armGetSystemTick());
            if (now >= dl) break;
            if (have_dsp) {
                u64 wait_ns = dl - now;
                if (ns > 0 && wait_ns > 5000000ull) wait_ns = 5000000ull;
                lx_dsp_wait(dsp_ptr, wait_ns);
                continue;
            }
        } else if (have_dsp) {
            lx_dsp_wait(dsp_ptr, ns > 0 ? 5000000ull : 1000000000ull);
            continue;
        }
        if (ns > 0) {
            int expired = 0;
            int slice = poll_timeout_slice(dl, have_dsp, &expired);
            if (expired) break;
            for (int j = 0; j < ns; j++) sp[j].revents = 0;
            int pr = poll(sp, (nfds_t)ns, slice);
            if (pr < 0 && errno != EINTR) { ret = lx_err(); goto done; }
            continue;
        }
        break;
    }
    ret = ready;
done:
    free(rin); free(win); free(ein); free(sp); free(sfd); free(swant);
    return ret;
}

long lx_sys_fs(long n, long a, long b, long c, long d, long e, long f, int *handled) {
    (void)e; (void)f;
    *handled = 1;
    switch (n) {
    case LX_openat: return do_open(a, (const char *)b, c, d);
    case LX_close: return do_close(a);
    case LX_read: return do_rw(a, (void *)b, c, 0);
    case LX_write: return do_rw(a, (void *)b, c, 1);
    case LX_readv: case LX_writev: {
        long total = 0;
        const struct { void *base; size_t len; } *iov = (void *)b;
        for (int i = 0; i < c; i++) {
            if (iov[i].len == 0) continue;
            long r = do_rw(a, iov[i].base, iov[i].len, n == LX_writev);
            if (r < 0) return total ? total : r;
            total += r;
            if ((size_t)r < iov[i].len) break;
        }
        return total;
    }
    case LX_pread64: return lx_fd_pread(a, (void *)b, c, d);
    case LX_pwrite64: {
        Fd *fp = get(a);
        if (!fp || fp->kind != FD_FILE) return -LX_EBADF;
        if ((int64_t)d < 0) return -LX_EINVAL;
        rcache_invalidate_hash(fp->path_hash);
        mutexLock(FDLOCK(fp));
        off_t old = lseek(fp->nfd, 0, SEEK_CUR);
        if (old < 0) { int e = errno; mutexUnlock(FDLOCK(fp)); errno = e; return lx_err(); }
        if (lseek(fp->nfd, d, SEEK_SET) < 0) { int e = errno; mutexUnlock(FDLOCK(fp)); errno = e; return lx_err(); }
        ssize_t r = write(fp->nfd, (void *)b, c);
        int e = r < 0 ? errno : 0;
        lseek(fp->nfd, old, SEEK_SET);
        mutexUnlock(FDLOCK(fp));
        if (r < 0) { errno = e; return lx_err(); }
        return r;
    }
    case LX_lseek: {
        Fd *fp = get(a);
        if (!fp) return -LX_EBADF;
        if (fp->kind == FD_TAR) {
            int64_t np = c == 0 ? b : c == 1 ? (int64_t)fp->pos + b : (int64_t)fp->tn->size + b;
            if (np < 0) return -LX_EINVAL;
            return fp->pos = np;
        }
        if (fp->kind == FD_TARDIR) { if (b == 0) fp->titer = fp->tn->child; return 0; }
        if (fp->kind != FD_FILE) return fp->kind == FD_DIR ? 0 : -LX_ESPIPE;
        off_t r = lseek(fp->nfd, b, c);
        return r < 0 ? lx_err() : r;
    }
    case LX_getdents64: return do_getdents(a, (uint8_t *)b, c);
    case LX_fstat: return do_stat(a, "", (struct lx_stat *)b, LX_AT_EMPTY_PATH);
    case LX_newfstatat: return do_stat(a, (const char *)b, (struct lx_stat *)c, d);
    case LX_statx: return do_statx(a, (const char *)b, c, (uint8_t *)e);
    case LX_fchown: case LX_fchownat: return 0;   // one user   // musl falls back to fstatat
    case LX_ftruncate: {
        Fd *fp = get(a);
        if (!fp || fp->kind != FD_FILE) return -LX_EBADF;
        rcache_invalidate_hash(fp->path_hash);
        return ftruncate(fp->nfd, b) ? lx_err() : 0;
    }
    case LX_fsync: case LX_fdatasync: { Fd *fp = get(a); if (fp && fp->kind == FD_FILE) fsync(fp->nfd); return 0; }
    case LX_fcntl: {
        Fd *fp = get(a);
        if (!fp) return -LX_EBADF;
        switch (b) {
        case 0: case 1030: {  // F_DUPFD(_CLOEXEC)
            int nfd = alloc_fd(fp->kind);
            if (nfd < 0) return nfd;
            int rc = dup_into_slot(fp, nfd);
            if (rc < 0) {
                mutexLock(&fd_lock);
                memset(&fds[nfd], 0, sizeof fds[nfd]);
                mutexUnlock(&fd_lock);
                return rc;
            }
            return nfd;
        }
        case 3: return fp->flags;   // F_GETFL
        case 4: {                   // F_SETFL: O_NONBLOCK
            int nf = (fp->flags & ~LX_O_NONBLOCK) | (c & LX_O_NONBLOCK);
            if (fp->kind == FD_SOCK &&
                fcntl(fp->nfd, F_SETFL, (nf & LX_O_NONBLOCK) ? O_NONBLOCK : 0) < 0)
                return lx_err();
            fp->flags = nf;
            return 0;
        }
        default: return 0;          // F_GETFD/SETFD, locks: pretend
        }
    }
    case LX_dup: return lx_sys_fs(LX_fcntl, a, 0, 0, 0, 0, 0, handled);
    case LX_dup3: return do_dup3(a, b, (int)c);
    case LX_ioctl: {
        Fd *fp = get(a);
        if (!fp) return -LX_EBADF;
        if (fp->kind == FD_DSP) return dsp_ioctl(fp, b, (int *)c);
        if (fp->kind == FD_SOCK) {
            if ((unsigned)b == 0x541b) {   // FIONREAD
                int avail = 0;
                if (ioctl(fp->nfd, FIONREAD, &avail) < 0) return lx_err();
                if (c) *(int *)c = avail;
                return 0;
            }
            if ((unsigned)b == 0x5421) {   // FIONBIO
                int on = c && *(int *)c != 0;
                if (fcntl(fp->nfd, F_SETFL, on ? O_NONBLOCK : 0) < 0) return lx_err();
                fp->flags = (fp->flags & ~LX_O_NONBLOCK) | (on ? LX_O_NONBLOCK : 0);
                return 0;
            }
            return -LX_ENOTTY;
        }
        return -LX_ENOTTY;
    }
    case LX_pselect6:
        return do_pselect6(a, (uint64_t *)b, (uint64_t *)c, (uint64_t *)d, (const int64_t *)e);
    case LX_socket: return do_socket((int)a, (int)b, (int)c);
    case LX_bind: return do_bind(a, (const void *)b, (uint32_t)c);
    case LX_listen: return do_listen(a, (int)b);
    case LX_accept: return do_accept(a, (void *)b, (uint32_t *)c, 0);
    case LX_accept4: return do_accept(a, (void *)b, (uint32_t *)c, (int)d);
    case LX_connect: return do_connect(a, (const void *)b, (uint32_t)c);
    case LX_getsockname: return do_getname(a, (void *)b, (uint32_t *)c, 0);
    case LX_getpeername: return do_getname(a, (void *)b, (uint32_t *)c, 1);
    case LX_sendto: return do_sendto(a, (const void *)b, (size_t)c, (int)d, (const void *)e, (uint32_t)f);
    case LX_recvfrom: return do_recvfrom(a, (void *)b, (size_t)c, (int)d, (void *)e, (uint32_t *)f);
    case LX_setsockopt: return do_setsockopt(a, (int)b, (int)c, (const void *)d, (uint32_t)e);
    case LX_getsockopt: return do_getsockopt(a, (int)b, (int)c, (void *)d, (uint32_t *)e);
    case LX_shutdown: return do_shutdown(a, (int)b);
    case LX_sendmsg: return do_sendmsg(a, (const void *)b, (int)c);
    case LX_recvmsg: return do_recvmsg(a, (void *)b, (int)c);
    case LX_faccessat: case LX_faccessat2: case LX_mkdirat: case LX_chdir: case LX_readlinkat:
        return path_op(n, n == LX_chdir ? LX_AT_FDCWD : a, (const char *)(n == LX_chdir ? a : b), c, d, e);
    case LX_unlinkat: return path_op(n, a, (const char *)b, c, 0, 0);
    case LX_renameat: case LX_renameat2: return path_op(n, a, (const char *)b, c, d, e);
    case LX_getcwd: {
        size_t l = strlen(cwd) + 1;
        if ((size_t)b < l) return -LX_ERANGE;
        memcpy((void *)a, cwd, l);
        return l;
    }
    case LX_statfs: case LX_fstatfs: {
        if (n == LX_statfs && special((const char *)a) < 0) return -LX_ENOENT;
        uint64_t *s = (uint64_t *)b;
        memset(s, 0, 120);
        s[0] = 0x4d44; s[1] = 32768; s[2] = s[3] = s[4] = 1 << 20; s[5] = s[6] = 1 << 20; s[8] = 255; s[9] = 32768;
        return 0;
    }
    case LX_utimensat: case LX_fchmod: case LX_fchmodat: return 0;
    case LX_ppoll: return sys_ppoll((uint8_t *)a, b, (const int64_t *)c);
    case LX_pipe2: {
        int r = alloc_fd(FD_PIPER);
        if (r < 0) return r;
        int w = alloc_fd(FD_PIPEW);
        if (w < 0) { fds[r].kind = FD_FREE; return w; }
        PollObj *o = pobj_new();
        o->refs = 2; o->readers = 1; o->writers = 1; o->buf = malloc(PIPE_CAP);
        fds[r].po = fds[w].po = o;
        fds[r].flags = fds[w].flags = b & LX_O_NONBLOCK;
        ((int *)a)[0] = r; ((int *)a)[1] = w;
        return 0;
    }
    // inotify: Java's WatchService (the game's DebugFileWatcher) needs one to exist; it never reports a change
    case 26: {   // inotify_init1
        int fd = alloc_fd(FD_EVENT);
        if (fd < 0) return fd;
        fds[fd].po = pobj_new(); fds[fd].flags = a & LX_O_NONBLOCK;   // IN_NONBLOCK == O_NONBLOCK
        return fd;
    }
    case 27: { static int wd; return ++wd; }   // inotify_add_watch
    case 28: return 0;                          // inotify_rm_watch
    case 199: return lx_sys_fs(LX_pipe2, d, b & LX_O_NONBLOCK, 0, 0, 0, 0, handled);   // socketpair: WatchService's wakeup
                                                                                        // channel only needs sv[1] -> sv[0]
    case LX_eventfd2: {
        int fd = alloc_fd(FD_EVENT);
        if (fd < 0) return fd;
        fds[fd].po = pobj_new(); fds[fd].po->count = (unsigned)a; fds[fd].po->semaphore = b & 1;
        fds[fd].flags = b & LX_O_NONBLOCK;   // EFD_NONBLOCK == O_NONBLOCK
        return fd;
    }
    case LX_epoll_create1: {
        int fd = alloc_fd(FD_EPOLL);
        if (fd >= 0) fds[fd].po = pobj_new();
        return fd;
    }
    case LX_epoll_ctl: {
        Fd *e = get(a);
        if (!e || e->kind != FD_EPOLL || !get(c)) return -LX_EBADF;
        mutexLock(&poll_lock);
        PollObj *o = e->po;
        int i = 0;
        while (i < o->nw && o->w[i].fd != c) i++;
        long r = 0;
        uint32_t ev = d ? *(uint32_t *)d : 0; uint64_t data = d ? *(uint64_t *)(d + 8) : 0;
        if (b == 1) {        // EPOLL_CTL_ADD
            if (i < o->nw) r = -LX_EEXIST;
            else if (o->nw == MAX_WATCH) r = -LX_ENOMEM;
            else { o->w[o->nw].fd = c; o->w[o->nw].events = ev; o->w[o->nw].data = data; o->nw++; }
        } else if (i == o->nw) r = -LX_ENOENT;
        else if (b == 2) o->w[i] = o->w[--o->nw];               // EPOLL_CTL_DEL
        else { o->w[i].events = ev; o->w[i].data = data; }     // EPOLL_CTL_MOD
        poll_wake();
        mutexUnlock(&poll_lock);
        return r;
    }
    case LX_epoll_pwait: return sys_epoll_pwait(a, (uint8_t *)b, c, d);
    }
    *handled = 0;
    return 0;
}
