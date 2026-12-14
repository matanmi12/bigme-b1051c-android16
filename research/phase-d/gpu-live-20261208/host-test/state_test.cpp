// GPU live mode, host test of the cache state machine (DESIGN.md section 4).
// Compiles the REAL colour block (host/build/color_core.inc) and the REAL cache / pass block (host/build/apply_core.inc: map_dmabuf, COUT buffers,
// color_apply_inc, lv_invalidate_cpu_caches) of hwcshim.cpp, with file-backed fds for the dma-bufs. A sequence of commits, each "GPU" (the GPU
// converted it: the CPU caches are not touched except lv_invalidate_cpu_caches(), exactly what hook_mtk_commit does) or "CPU" (color_apply_inc), with
// adversarial frames. Every CPU commit's buffer must equal an independent from-scratch conversion of that frame, for all three rotating buffers.
#define main harness_main
#include "host/harness.cpp"
#undef main
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <poll.h>
#include <pthread.h>
#include <vector>
#include <set>

// ---- stubs for what the apply block references outside itself (types copied from hwcshim.cpp) ----
struct dma_buf_sync { uint64_t flags; };
#define DMA_BUF_SYNC_READ (1 << 0)
#define DMA_BUF_SYNC_WRITE (2 << 0)
#define DMA_BUF_SYNC_START (0 << 2)
#define DMA_BUF_SYNC_END (1 << 2)
#define DMA_BUF_IOCTL_SYNC 0x40086200UL
struct BufInfo { bool valid; int32_t w, h, stride, vstride, alloc_size, format, usage, q17, ion_fd; uint32_t sf_info[8]; };
static BufInfo g_ct_buf;
struct CtRef { int fd; int fence; uint64_t seq; const void* h; ino_t ino; };
struct CtPick { uint64_t seq, newest; const void* h; int idx; bool fallback, unfinished; ino_t ino; };
struct CtVal { bool ok, found, reapp; int dist, distinct; uint64_t newest; };
static int g_ct_snap, g_ct_fp; static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static int g_pixel_interp, g_ink_mode, g_commit_waiting, g_log = 1;
static uint8_t g_thumb[(2480 / 8) * (1860 / 8)]; static bool g_thumb_valid;
struct Limiter { uint64_t n; uint32_t burst, every; };
static bool lim(Limiter&) { return false; }
struct SnapPass { bool on, ring, valid, reapp; int scans, retries, dpick, dend, distinct; uint32_t scan_us, conv_us; int fp; uint32_t fp_us; };
static SnapPass g_snc;
struct SnapWin { uint32_t passes, scans, retries, unval, noring, fp_n, fp_changed, reapp_end, d0, d1, d2, d3p, de0, de1, de2, de3p; uint64_t scan_us, conv_us, scan_max, conv_max; };
static SnapWin g_snw;
static uint64_t g_snl_passes, g_snl_scans, g_snl_retries, g_snl_unval, g_snl_fp_n, g_snl_fp_changed;
static uint64_t g_cstat_te_us_unused;
static int ct_pick(int, CtPick* = nullptr) { return -1; }   // never called: the test passes no pick (track = false)
static CtVal ct_validate_locked(uint64_t, ino_t) { return CtVal{}; }
static int dmabuf_alloc(size_t len, uint32_t) {   // file-backed stand-in for an ION dma-buf (map_dmabuf: fstat / lseek / mmap work on it)
    char nm[] = "/tmp/state_test_XXXXXX";
    int fd = mkstemp(nm);
    if (fd < 0) return -1;
    unlink(nm);
    if (ftruncate(fd, (off_t)len) != 0) { close(fd); return -1; }
    return fd;
}
#define DMA_BUF_SYNC_KEEP 0
#include "host/build/apply_core.inc"

static const int W = 2480, H = 1860;
static const size_t pitch = (size_t)W * 4;
static uint32_t rs = 777;
static uint32_t rnd() { rs = rs * 1664525u + 1013904223u; return rs >> 8; }

static uint64_t fnv(const uint8_t* p, size_t n) { uint64_t h = 1469598103934665603ull; for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ull; } return h; }

// independent from-scratch conversion of a whole frame (no cache involved)
static void reference(const uint8_t* frame, uint8_t* out, bool tetra, int text) {
    TeScratch ts; te_begin(&ts);
    for (int y = 0; y < H; y++) {
        const uint8_t* src = frame + (size_t)y * pitch;
        if (text > 0) { te_row(&ts, frame, pitch, W, H, y, text); conv_lookup(ts.f, (uint32_t*)(out + (size_t)y * pitch), W, tetra); }
        else { static uint32_t in[2560]; memcpy(in, src, pitch); conv_lookup(in, (uint32_t*)(out + (size_t)y * pitch), W, tetra); }
    }
}

enum Op { SAME, FEW, BACK, ALL, EDGE, HALF, ONE, N_OPS };
static void row_noise(uint8_t* f, int y) { for (int x = 0; x < W * 4; x++) f[(size_t)y * pitch + x] = (uint8_t)rnd(); }

struct Cfg { bool tetra; int text; int snap; bool invalidate; bool mutate; bool smooth; };   // mutate: negative control (a buggy GPU commit that copies the frame into g_craw without converting g_cproc, no forced pass)

static int run(const Cfg& c, int steps, uint32_t seed, std::vector<int>* buf_hits, int* gpu_n, int* cpu_n, int* forced_n, int* bad_out) {
    rs = seed;
    g_ct_snap = c.snap; g_pixel_interp = c.tetra ? 1 : 0; g_perf = 0;
    g_color_threads = 4;
    const size_t need = pitch * H;
    int src_fd = dmabuf_alloc(need, 0);
    uint8_t* frame = (uint8_t*)mmap(nullptr, need, PROT_READ | PROT_WRITE, MAP_SHARED, src_fd, 0);
    std::vector<uint8_t> ref(need);
    std::vector<std::vector<uint8_t>> hist;
    for (size_t i = 0; i < need; i++) frame[i] = (uint8_t)rnd();
    hist.push_back(std::vector<uint8_t>(frame, frame + need));
    // fresh state for this run (cout_prepare reallocates when geometry changed; reset what it keeps)
    cout_release(); g_craw_valid = false; g_lv_dirty = false; g_csm_valid = false;
    g_cseq = 0; g_cte_last = 0; g_csm_last = false; g_pi_applied = c.tetra ? 1 : 0; g_cout_next = 0;
    g_cp_built = ColorParams{-1, -1, -1, -1, -1, -1, -1, -1, -1, -2, -1, -1, -1};
    int bad = 0, gpu = 0, cpu = 0, forced = 0;
    if (buf_hits) buf_hits->assign(COUT_N, 0);
    int since_gpu = 0; bool dirty_model = false;
    for (int step = 0; step < steps; step++) {
        switch (rnd() % N_OPS) {
            case SAME: break;
            case FEW: for (int i = 0; i < 3; i++) row_noise(frame, (int)(rnd() % H)); break;
            case ONE: row_noise(frame, (int)(rnd() % H)); break;
            case BACK: { const std::vector<uint8_t>& h = hist[rnd() % hist.size()]; memcpy(frame, h.data(), need); break; }
            case ALL: for (int y = 0; y < H; y++) row_noise(frame, y); break;
            case EDGE: row_noise(frame, 0); row_noise(frame, H - 1); break;
            case HALF: for (int y = (int)(rnd() % 2); y < H; y += 2) row_noise(frame, y); break;
        }
        if (hist.size() < 8 || rnd() % 5 == 0) { if (hist.size() >= 12) hist.erase(hist.begin() + 1); hist.push_back(std::vector<uint8_t>(frame, frame + need)); }
        // GPU commit with probability ~50 %, in bursts of 1..4 (rotation offset of the CPU buffers is then every residue)
        const bool gpu_commit = (rnd() % 100) < 50;
        if (gpu_commit) {
            gpu++; since_gpu++;
            if (c.invalidate) { lv_invalidate_cpu_caches(); dirty_model = true; }   // what hook_mtk_commit does for a GPU frame handed to the kernel
            if (c.mutate && g_craw && g_craw_valid) memcpy(g_craw, frame, need);   // the bug the forced pass guards against: g_craw says "current", g_cproc / the buffers are old
            continue;
        }
        // CPU commit
        const int idx_before = g_cout_next;
        int fd = -1, rows = 0, copied = 0;
        g_lv_resync_pass = false;
        const bool ok = color_apply_inc(src_fd, W, H, &fd, &rows, &copied, c.smooth, c.text, false, nullptr, nullptr);
        cpu++;
        if (!ok) { printf("FAIL color_apply_inc returned false\n"); bad++; continue; }
        if (g_lv_resync_pass) forced++;
        if (c.invalidate && dirty_model && !g_lv_resync_pass) { printf("FAIL: first CPU pass after a GPU frame was not a forced pass (step %d)\n", step); bad++; }
        if (c.invalidate && dirty_model && rows != H) { printf("FAIL: forced pass converted %d rows, not all %d (step %d)\n", rows, H, step); bad++; }
        const bool dirty_model_prev = dirty_model;
        dirty_model = false;
        if (c.smooth) {   // HD256 smoothing keeps outputs of unchanged pixels (history), so only the pass right after GPU frames is a from-scratch pass: compare it with an immediate second from-scratch pass
            if (!(c.invalidate && dirty_model_prev)) continue;
            const uint8_t* got = g_cout[idx_before].map;
            std::vector<uint8_t> keep(got, got + need);
            g_craw_valid = false; g_csm_valid = false;
            int fd2 = -1, r2 = 0, c2 = 0;
            const int idx2 = g_cout_next;
            if (!color_apply_inc(src_fd, W, H, &fd2, &r2, &c2, true, c.text, false, nullptr, nullptr)) { printf("FAIL smooth reference pass failed\n"); bad++; continue; }
            if (memcmp(keep.data(), g_cout[idx2].map, need) != 0) { printf("FAIL smooth=1 step=%d: pass after GPU frames differs from a from-scratch smoothing pass\n", step); bad++; }
            if (buf_hits) (*buf_hits)[idx_before]++;
            since_gpu = 0; continue;
        }
        reference(frame, ref.data(), c.tetra, c.text);
        const int k = idx_before;
        if (g_cout[k].fd != fd) { printf("FAIL: buffer rotation: expected buffer %d fd %d, got fd %d\n", k, g_cout[k].fd, fd); bad++; }
        if (memcmp(g_cout[k].map, ref.data(), need) != 0) {
            int first = -1, nr = 0;
            for (int y = 0; y < H; y++) if (memcmp(g_cout[k].map + (size_t)y * pitch, ref.data() + (size_t)y * pitch, pitch) != 0) { if (first < 0) first = y; nr++; }
            printf("FAIL tetra=%d text=%d snap=%d inval=%d step=%d buffer=%d since_gpu=%d: %d rows stale/wrong (first row %d)\n", (int)c.tetra, c.text, c.snap, (int)c.invalidate, step, k, since_gpu, nr, first);
            bad++;
        }
        if (buf_hits) (*buf_hits)[k]++;
        since_gpu = 0;
    }
    munmap(frame, need); close(src_fd);
    *gpu_n += gpu; *cpu_n += cpu; *forced_n += forced; *bad_out += bad;
    return bad;
}

int main() {
    ColorParams p = {0, 0, 0, 0, 0, 0, 0, 20, 0, -1, 0, 0, 0}; p.sat = 40; p.con = 30; g_cp_want = p; g_cp_eff = p;
    for (int v = 0; v < 256; v++) g_q6[v] = (uint8_t)((v * 63 + 127) / 255);
    int bad = 0, gpu = 0, cpu = 0, forced = 0, runs = 0;
    std::vector<int> hits;
    int tot_hits[COUT_N] = {0, 0, 0};
    for (int inval = 1; inval >= 0; inval--)
        for (int tetra = 0; tetra < 2; tetra++) for (int snap = 0; snap < 2; snap++) for (int text : {0, 40}) {
            Cfg c = {tetra != 0, text, snap, inval != 0, false, false};
            int b0 = bad;
            for (uint32_t seed : {11u, 4242u}) { run(c, text ? 40 : 90, seed * 7919u + (uint32_t)(tetra * 3 + snap), &hits, &gpu, &cpu, &forced, &bad); runs++; for (int i = 0; i < COUT_N; i++) tot_hits[i] += hits[i]; }
            printf("config tetra=%d text=%d ct_snap=%d forced_resync=%d: %s\n", tetra, text, snap, inval, bad == b0 ? "ok" : "FAIL");
        }
    for (int tetra = 0; tetra < 2; tetra++) for (int text : {0, 40}) {   // HD256 smoothing (not a live mode, but a CPU commit after GPU frames can be one)
        Cfg c = {tetra != 0, text, 1, true, false, true};
        int b0 = bad;
        run(c, 60, 99u + (uint32_t)tetra, &hits, &gpu, &cpu, &forced, &bad); runs++;
        printf("config smooth=1 tetra=%d text=%d: pass after GPU frames == from-scratch smoothing pass: %s\n", tetra, text, bad == b0 ? "ok" : "FAIL");
    }
    {   // negative control: the same checks must catch a buggy state machine (otherwise the test proves nothing)
        int nb = 0, g2 = 0, c2 = 0, f2 = 0;
        Cfg m = {false, 0, 1, false, true, false};
        run(m, 90, 31337, &hits, &g2, &c2, &f2, &nb);
        printf("negative control (buggy GPU commit, no forced pass): %d failing CPU commits detected -> %s\n", nb, nb > 0 ? "the test can fail: ok" : "TEST IS BLIND");
        if (nb == 0) bad++;
    }
    printf("sequences=%d GPU commits=%d CPU commits=%d (first CPU pass after a GPU frame = forced pass: %d); verified CPU buffers per COUT index: %d %d %d\n", runs, gpu, cpu, forced, tot_hits[0], tot_hits[1], tot_hits[2]);
    printf("%s\n", bad ? "RESULT: FAIL" : "RESULT: ok, every CPU commit's buffer equals a from-scratch conversion (with the forced pass and, as a formal check, without it)");
    return bad ? 1 : 0;
}
