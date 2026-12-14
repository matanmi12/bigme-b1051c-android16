// Host harness 0.1.64: the real colour block (0.1.63 = namespace orig, wip = namespace opt) driven at color_apply_inc level.
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <math.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <string>
#include <cmath>
#include <thread>
#include <vector>
#include <algorithm>
#include <atomic>
#include <arm_neon.h>

static int g_quiet = 1;
#define LOGI(...) do { if (!g_quiet) { fprintf(stderr, "[LOGI] "); fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); } } while (0)
#define LOGW(...) do { if (!g_quiet) { fprintf(stderr, "[LOGW] "); fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); } } while (0)
static uint64_t now_ns() { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (uint64_t)ts.tv_sec * 1000000000ull + ts.tv_nsec; }
static int prop_int(const char*, int def) { return def; }
struct dma_buf_sync { uint64_t flags; };
#define DMA_BUF_IOCTL_SYNC 0
#define DMA_BUF_SYNC_START 0
#define DMA_BUF_SYNC_END 1
#define DMA_BUF_SYNC_READ 2
#define DMA_BUF_SYNC_WRITE 4
#define ioctl(...) 0
#define PROP_VALUE_MAX 92
static std::string g_lut_dir = "/private/tmp/claude-501/s/497387657035/scratchpad/host-0164/build/lutfiles";
static inline int harness_open(const char* path, int flags) {
    const char* lp = "/data/vendor/b1051c/color/g_c00";
    if (strncmp(path, lp, strlen(lp)) == 0) { std::string r = g_lut_dir + "/g_c00" + path[strlen(lp)] + ".rgb"; return open(r.c_str(), flags); }
    return open(path, 0);   // cal.lut etc: whatever
}
#define open harness_open
static int harness_alloc_fd(size_t len) {
    static int ctr = 0;
    char name[64]; snprintf(name, sizeof name, "/h164_%d_%d", (int)getpid(), ctr++);
    int fd = shm_open(name, O_RDWR | O_CREAT | O_EXCL, 0600);
    if (fd < 0) { perror("shm_open"); exit(3); }
    shm_unlink(name);
    if (ftruncate(fd, (off_t)len) != 0) { perror("ftruncate"); exit(3); }
    return fd;
}

namespace orig {
#ifndef ORIG_PARAMS
#define ORIG_PARAMS "build_orig/color_params.inc"
#define ORIG_CORE "build_orig/color_core.inc"
#endif
#ifndef ORIG_HAS_HDR
#define NO_MASK_HDR
#endif
#define BLK_PARAMS ORIG_PARAMS
#define BLK_CORE ORIG_CORE
#include "ns_body.inc"
#undef BLK_PARAMS
#undef BLK_CORE
#undef NO_MASK_HDR
}
namespace opt {
#ifndef OPT_PARAMS
#define OPT_PARAMS "build_opt/color_params.inc"
#define OPT_CORE "build_opt/color_core.inc"
#endif
#define BLK_PARAMS OPT_PARAMS
#define BLK_CORE OPT_CORE
#ifndef OPT_HAS_HDR
#define NO_MASK_HDR
#endif
#include "ns_body.inc"
#undef NO_MASK_HDR
#undef BLK_PARAMS
#undef BLK_CORE
}
#undef open
