// lab8: state test 2. Sequences that combine GPU frames (lv_invalidate_cpu_caches), smoothing-only mode flips (smooth false <-> true), forced
// passes (g_craw_valid = false) and ordinary CPU commits, with adversarial frames. The REAL color_apply_inc (apply_core.inc) is driven twice per
// sequence with identical inputs: opt = 1 (0.1.64 paths: soft force, NEON smoothing, chunks) and opt = 0 (the 0.1.63 paths). After every CPU
// commit both runs must agree on: the commit buffer used, g_cproc, g_craw, g_csm, row stamps and tags, g_csm_in, rows, copied. Independent oracles:
// a non-smoothing CPU commit must equal a from-scratch conversion; a smoothing commit with an invalid smoothing cache must equal an immediate
// from-scratch smoothing pass; a first CPU commit after GPU frames must be a hard pass (all rows converted, never soft).
#include "state_test_lib.cpp"

static uint64_t hsh(const void* p, size_t n) { const uint64_t* w = (const uint64_t*)p; uint64_t h = 1469598103934665603ull; for (size_t i = 0; i < n / 8; i++) { h ^= w[i]; h *= 1099511628211ull; h ^= h >> 31; } return h; }
struct Rec { uint64_t buf, proc, raw, sm, smin, seq, tag; int rows, copied; };

struct Cfg2 { bool tetra; int text; int snap; int threads; };
static int run2(const Cfg2& c, int steps, uint32_t seed, int opt, std::vector<Rec>* rec, bool check, int* soft_n, int* hard_after_gpu_n, int* smooth_cpu_n) {
    rs = seed;
    g_opt = opt;
    g_ct_snap = c.snap; g_pixel_interp = c.tetra ? 1 : 0; g_perf = 0;
    g_color_threads = c.threads;
    const size_t need = pitch * H;
    int src_fd = dmabuf_alloc(need, 0);
    uint8_t* frame = (uint8_t*)mmap(nullptr, need, PROT_READ | PROT_WRITE, MAP_SHARED, src_fd, 0);
    std::vector<uint8_t> ref(need);
    std::vector<std::vector<uint8_t>> hist;
    for (size_t i = 0; i < need; i++) frame[i] = (uint8_t)rnd();
    hist.push_back(std::vector<uint8_t>(frame, frame + need));
    cout_release(); g_craw_valid = false; g_lv_dirty = false; g_csm_valid = false;
    free(g_cproc); free(g_craw); free(g_crowseq); free(g_cchg); free(g_crowtet); free(g_csm); free(g_csm_in);   // identical start state for the opt=1 and opt=0 runs (the scribble below depends on which pointers exist)
    g_cproc = g_craw = g_cchg = g_crowtet = g_csm = g_csm_in = nullptr; g_crowseq = nullptr; g_csm_len = 0;
    g_cseq = 0; g_cte_last = 0; g_csm_last = false; g_pi_applied = c.tetra ? 1 : 0; g_cout_next = 0;
    g_cp_built = ColorParams{-1, -1, -1, -1, -1, -1, -1, -1, -1, -2, -1, -1, -1};
    int bad = 0; bool cur_smooth = false, dirty_model = false;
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
        const int act = (int)(rnd() % 100);
        if (act < 30) {                                                                      // GPU frame
            lv_invalidate_cpu_caches(); dirty_model = true;
            if (g_cproc && g_craw && rnd() % 2) {   // the caches are stale / unreliable after GPU frames (that is why the next CPU pass is forced): scribble on them
                for (int i = 0; i < 24; i++) { int y = (int)(rnd() % H); row_noise(g_cproc, y); if (rnd() % 2) row_noise(g_craw, y); }
                if (rnd() % 3 == 0) memcpy(g_craw, frame, need);
                if (g_crowtet) for (int i = 0; i < 12; i++) g_crowtet[rnd() % H] ^= 1;
            }
            continue;
        }
        bool forced_pass = false;
        if (act < 40) { g_craw_valid = false; forced_pass = true; }                          // forced pass (cache invalidation, as a knob change does)
        else if (act < 65) cur_smooth = !cur_smooth;                                         // smoothing-only mode flip (178 <-> 180/177)
        const bool smooth = cur_smooth;
        const bool fresh_sm = !g_csm_valid || !g_csm_last || g_lv_dirty;    // the smoothing cache cannot be reused (a plain forced pass keeps g_csm_valid: its result depends on the history)
        const bool was_dirty = dirty_model;
        const int idx = g_cout_next;
        int fd = -1, rows = 0, copied = 0;
        g_lv_resync_pass = false;
        const bool ok = color_apply_inc(src_fd, W, H, &fd, &rows, &copied, smooth, c.text, false, nullptr, nullptr);
        if (!ok) { printf("FAIL color_apply_inc false\n"); bad++; continue; }
        dirty_model = false;
        if (was_dirty) {
            if (!g_lv_resync_pass) { printf("FAIL step %d: pass after GPU frames not marked resync\n", step); bad++; }
            if (rows != H) { printf("FAIL step %d opt=%d: pass after GPU frames converted %d rows, not %d (soft force applied to a GPU resync?)\n", step, opt, rows, H); bad++; }
            if (opt) (*hard_after_gpu_n)++;
        }
        if (smooth) (*smooth_cpu_n)++;
        if (check) {
            if (!smooth) {
                reference(frame, ref.data(), c.tetra, c.text);
                if (memcmp(g_cout[idx].map, ref.data(), need) != 0) { printf("FAIL non-smoothing commit differs from from-scratch conversion: opt=%d step=%d dirty=%d forced=%d\n", opt, step, (int)was_dirty, (int)forced_pass); bad++; }
            } else if (fresh_sm) {
                std::vector<uint8_t> keep(g_cout[idx].map, g_cout[idx].map + need);
                g_craw_valid = false; g_csm_valid = false;
                int fd2 = -1, r2 = 0, c2 = 0; const int idx2 = g_cout_next;
                if (!color_apply_inc(src_fd, W, H, &fd2, &r2, &c2, true, c.text, false, nullptr, nullptr)) { printf("FAIL reference smoothing pass\n"); bad++; }
                else if (memcmp(keep.data(), g_cout[idx2].map, need) != 0) { printf("FAIL smoothing commit with invalid cache differs from from-scratch smoothing: opt=%d step=%d\n", opt, step); bad++; }
                g_lv_dirty = false;
            }
        }
        if (rec) {
            Rec r; r.buf = hsh(g_cout[idx].map, need); r.proc = hsh(g_cproc, need); r.raw = hsh(g_craw, need);
            r.sm = (smooth && g_csm) ? hsh(g_csm, need) : 0; r.smin = (smooth && g_csm_in) ? hsh(g_csm_in, need) : 0;
            r.seq = hsh(g_crowseq, (size_t)H * 4 / 8 * 8); r.tag = hsh(g_crowtet, (size_t)H / 8 * 8);
            r.rows = rows; r.copied = copied; rec->push_back(r);
        }
        if (opt && g_pfi.soft) (*soft_n)++;   // set unconditionally by color_apply_inc
    }
    munmap(frame, need); close(src_fd);
    return bad;
}

int main() {
    ColorParams p = {0, 0, 0, 0, 0, 0, 0, 20, 0, -1, 0, 0, 0}; p.sat = 40; p.con = 30; g_cp_want = p; g_cp_eff = p;
    for (int v = 0; v < 256; v++) g_q6[v] = (uint8_t)((v * 63 + 127) / 255);
    int bad = 0, runs = 0, cmp = 0, diffs = 0, soft_n = 0, hag = 0, scpu = 0, tot_steps = 0;
    for (int tetra = 0; tetra < 2; tetra++) for (int snap = 0; snap < 2; snap++) for (int text : {0, 40}) for (int threads : {1, 4}) {
        Cfg2 c = {tetra != 0, text, snap, threads};
        for (uint32_t seed : {5u, 77u}) {
            std::vector<Rec> a, b;
            const int steps = text ? 28 : 40;
            int b0 = bad;
            bad += run2(c, steps, seed * 31u + (uint32_t)(tetra * 5 + snap * 3 + threads), 1, &a, true, &soft_n, &hag, &scpu);
            int dummy = 0;
            bad += run2(c, steps, seed * 31u + (uint32_t)(tetra * 5 + snap * 3 + threads), 0, &b, true, &soft_n, &dummy, &dummy);
            runs += 2; tot_steps += steps;
            if (a.size() != b.size()) { printf("FAIL record count %zu vs %zu\n", a.size(), b.size()); bad++; continue; }
            for (size_t i = 0; i < a.size(); i++) {
                cmp++;
                if (a[i].buf != b[i].buf || a[i].proc != b[i].proc || a[i].raw != b[i].raw || a[i].sm != b[i].sm || a[i].smin != b[i].smin || a[i].seq != b[i].seq || a[i].tag != b[i].tag || a[i].rows != b[i].rows || a[i].copied != b[i].copied) {
                    diffs++; bad++;
                    printf("FAIL opt1 vs opt0 differ at CPU commit %zu (tetra=%d snap=%d text=%d thr=%d): buf=%d proc=%d raw=%d sm=%d smin=%d seq=%d tag=%d rows=%d/%d copied=%d/%d\n", i, tetra, snap, text, threads,
                           a[i].buf == b[i].buf, a[i].proc == b[i].proc, a[i].raw == b[i].raw, a[i].sm == b[i].sm, a[i].smin == b[i].smin, a[i].seq == b[i].seq, a[i].tag == b[i].tag, a[i].rows, b[i].rows, a[i].copied, b[i].copied);
                    break;
                }
            }
            printf("config tetra=%d snap=%d text=%d threads=%d seed=%u: %s\n", tetra, snap, text, threads, seed, bad == b0 ? "ok" : "FAIL");
        }
    }
    printf("RESULT2: soft-force passes (opt1)=%d runs=%d (opt1+opt0 pairs=%d) steps/run-pair=%d total, CPU commits compared opt1 vs opt0=%d, differences=%d, smoothing CPU commits (opt1)=%d, first-commit-after-GPU checks (opt1)=%d, failures=%d\n", soft_n, runs, runs / 2, tot_steps, cmp, diffs, scpu, hag, bad);
    printf("%s\n", bad ? "RESULT2: FAIL" : "RESULT2: ok");
    return bad ? 1 : 0;
}
