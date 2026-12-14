#include "h164.cpp"
#include "frames.inc"
#include <functional>
#include <map>
#include "convvar.inc"

struct CfgC { int sat, con, bri, cmode, oks, okn, tone, lut, cal, gamut, lint, conb6, vivid_fast, smooth, text, pi, snap, threads, lb, lw, gscan; };
struct CommitC { bool ok; int fd, rows, copied, used_fd, outidx; };
struct StateC { uint8_t *craw, *cproc, *csm, *csm_in, *crowtet, *cchg, *out[3]; uint32_t* crowseq; size_t len; int H; uint32_t cseq, synced[3]; int next, te_last, pi_applied, pi_last_rt;
                bool raw_valid, csm_valid; int csm_last; int built[16]; bool use3d; size_t csm_len; };
struct Impl {
    const char* name;
    void (*configure)(const CfgC&); void (*reset)(); CommitC (*commit)(int, int, bool, uint64_t); uint64_t* (*marks)(); StateC (*state)(); void (*rs)(int, int, uint64_t); void (*lut)();
};
#define MAKE_IMPL(NS) Impl{#NS, \
    [](const CfgC& c) { static_assert(sizeof(NS::Cfg) == sizeof(CfgC), "cfg"); NS::Cfg n; memcpy(&n, &c, sizeof n); NS::api_configure(n); }, \
    NS::api_reset, \
    [](int fd, int mode, bool sc, uint64_t ps) { auto r = NS::api_commit(fd, mode, sc, ps); return CommitC{r.ok, r.fd, r.rows, r.copied, r.used_fd, r.outidx}; }, \
    NS::api_marks, \
    []() { auto s = NS::api_state(); StateC c = {}; c.craw = s.craw; c.cproc = s.cproc; c.csm = s.csm; c.csm_in = s.csm_in; c.crowtet = s.crowtet; c.cchg = s.cchg; \
           for (int i = 0; i < 3; i++) { c.out[i] = s.out[i]; c.synced[i] = s.synced[i]; } c.crowseq = s.crowseq; c.len = s.len; c.H = s.H; c.cseq = s.cseq; c.next = s.next; \
           c.te_last = s.te_last; c.pi_applied = s.pi_applied; c.pi_last_rt = s.pi_last_rt; c.raw_valid = s.raw_valid; c.csm_valid = s.csm_valid; c.csm_last = s.csm_last; \
           static_assert(sizeof(s.built) <= sizeof(c.built), "built"); memcpy(c.built, &s.built, sizeof s.built); c.use3d = s.use3d; c.csm_len = s.csm_len; return c; }, \
    [](int fails, int altfd, uint64_t altseq) { NS::g_rs = {fails, altfd, altseq}; }, \
    NS::api_lut}
static Impl IMP_ORIG = MAKE_IMPL(orig), IMP_OPT = MAKE_IMPL(opt);

struct Frame { int fd; uint8_t* p; };
static Frame new_frame() {
    size_t n = FPITCH * FH; int fd = harness_alloc_fd(n);
    void* p = mmap(nullptr, n, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) { perror("mmap"); exit(3); }
    return {fd, (uint8_t*)p};
}
static CfgC default_cfg() {   // shipped production set (module post-fs-data), vendor settings: vivid 50 contrast 50 brightness 0
    CfgC c = {}; c.sat = 50; c.con = 50; c.bri = 0; c.cmode = 0; c.oks = 60; c.okn = 20; c.tone = 0; c.lut = -1; c.cal = 0; c.gamut = 1; c.lint = 1; c.conb6 = 1;
    c.vivid_fast = 1; c.smooth = 1; c.text = 0; c.pi = 2; c.snap = 1; c.threads = 4; return c;
}
static double ms_of(uint64_t ns) { return (double)ns / 1e6; }

// ------------------------------------------------------------------ benchmark
struct Stage { double tot, prep, rt, scan, conv, smooth, copy, end; int rows, copied; };
static Stage measure(Impl& I, int src_fd, int mode, bool scrolling) {
    uint64_t t0 = now_ns();
    CommitC r = I.commit(src_fd, mode, scrolling, 0);
    uint64_t t1 = now_ns();
    uint64_t* m = I.marks();
    Stage s = {};
    s.tot = ms_of(t1 - t0); s.rows = r.rows; s.copied = r.copied;
    if (!m[0]) return s;
    uint64_t m7 = m[7] ? m[7] : m[0], m1 = m[1] ? m[1] : m7, m2 = m[2] ? m[2] : m1, m3 = m[3] ? m[3] : m2, m4 = m[4] ? m[4] : m3, m5 = m[5] ? m[5] : m4, m6 = m[6] ? m[6] : m5;
    s.prep = ms_of(m7 - m[0]); s.rt = ms_of(m1 - m7); s.scan = ms_of(m2 - m1); s.conv = ms_of(m3 - m2); s.smooth = ms_of(m4 - m3); s.copy = ms_of(m5 - m4); s.end = ms_of(m6 - m5);
    return s;
}
static double med(std::vector<double> v) { if (v.empty()) return 0; std::sort(v.begin(), v.end()); return v[v.size() / 2]; }
struct Scn { const char* name; int n; std::function<void(uint8_t*, int)> gen; };

static void run_bench(Impl& I, const CfgC& base, int mode, bool scrolling, const Scn& sc, int reps, bool header, const char* tag) {
    static Frame ct = new_frame();
    CfgC c = base; I.configure(c);
    std::vector<double> tot, prep, rt, scan, conv, smooth, copy, end, rows, copied;
    for (int rep = 0; rep < reps; rep++) {
        I.reset(); I.configure(c);
        make_page(ct.p, 1, 1);
        // settle: two commits of the base page in the mode under test so the steady state is reached
        measure(I, ct.fd, mode, scrolling); measure(I, ct.fd, mode, scrolling);
        for (int i = 0; i < sc.n; i++) {
            if (sc.gen) sc.gen(ct.p, i);
            Stage s = measure(I, ct.fd, mode, scrolling);
            tot.push_back(s.tot); prep.push_back(s.prep); rt.push_back(s.rt); scan.push_back(s.scan); conv.push_back(s.conv); smooth.push_back(s.smooth);
            copy.push_back(s.copy); end.push_back(s.end); rows.push_back(s.rows); copied.push_back(s.copied);
        }
    }
    if (header) printf("%-22s %-5s %-4s thr snp pi sm tx | n  rows copied |  total  prep   rt  scan  conv smooth copy  end (median ms)\n", "scenario", "impl", "mode");
    printf("%-22s %-5s %-4d %d   %d   %d  %d  %-2d | %-3d %-5.0f %-5.0f | %6.2f %5.2f %5.2f %5.2f %5.2f %6.2f %5.2f %5.2f %s\n", sc.name, I.name, mode, c.threads, c.snap, c.pi, c.smooth, c.text,
           (int)tot.size(), med(rows), med(copied), med(tot), med(prep), med(rt), med(scan), med(conv), med(smooth), med(copy), med(end), tag);
    fflush(stdout);
}
static std::vector<Scn> scenarios() {
    static std::vector<uint8_t> pa(FPITCH * FH), pb(FPITCH * FH);
    static bool init = false;
    if (!init) { make_page(pa.data(), 2, 11); make_page(pb.data(), 3, 12); init = true; }
    std::vector<Scn> v;
    v.push_back({"identical", 6, nullptr});
    v.push_back({"typing(40 rows)", 8, [](uint8_t* f, int i) { text_band(f, 1000, 40, 160, 2300, 500 + i, CREAM); }});
    v.push_back({"scroll(600 rows)", 8, [](uint8_t* f, int i) { list_frame(f, 500, 1100, i * 61 + 7); }});
    v.push_back({"scroll(1200 rows)", 8, [](uint8_t* f, int i) { list_frame(f, 300, 1500, i * 61 + 7); }});
    v.push_back({"shade(1100 rows)", 8, [](uint8_t* f, int i) { if (i & 1) { make_page(f, 1, 1); } else shade_frame(f, 1100, 3 + i); }});
    v.push_back({"appswitch(full)", 8, [](uint8_t* f, int i) { memcpy(f, (i & 1) ? pa.data() : pb.data(), FPITCH * FH); }});
    return v;
}

// ------------------------------------------------------------------ equivalence test
static bool cmp_mem(const char* what, const void* a, const void* b, size_t n, long commit, uint64_t seed) {
    if (memcmp(a, b, n) == 0) return true;
    size_t i = 0; while (((const uint8_t*)a)[i] == ((const uint8_t*)b)[i]) i++;
    fprintf(stderr, "MISMATCH %s at byte %zu (row %zu) commit %ld seed %" PRIu64 "\n", what, i, i / FPITCH, commit, seed);
    return false;
}
static bool compare_states(const StateC& a, const StateC& b, const CommitC& ra, const CommitC& rb, long commit, uint64_t seed) {
    bool ok = true;
    if (ra.ok != rb.ok || ra.rows != rb.rows || ra.copied != rb.copied || ra.outidx != rb.outidx || ra.used_fd != rb.used_fd) {
        fprintf(stderr, "MISMATCH result ok %d/%d rows %d/%d copied %d/%d outidx %d/%d commit %ld seed %" PRIu64 "\n", ra.ok, rb.ok, ra.rows, rb.rows, ra.copied, rb.copied, ra.outidx, rb.outidx, commit, seed);
        ok = false;
    }
    if (a.cseq != b.cseq || a.next != b.next || a.te_last != b.te_last || a.pi_applied != b.pi_applied || a.pi_last_rt != b.pi_last_rt || a.raw_valid != b.raw_valid ||
        a.csm_valid != b.csm_valid || a.csm_last != b.csm_last || memcmp(a.built, b.built, 14 * sizeof(int)) || a.use3d != b.use3d || a.csm_len != b.csm_len || a.H != b.H || a.len != b.len ||
        memcmp(a.synced, b.synced, sizeof a.synced)) {
        fprintf(stderr, "MISMATCH scalars: cseq %u/%u next %d/%d te %d/%d pi %d/%d lastrt %d/%d rawvalid %d/%d csmvalid %d/%d csmlast %d/%d synced %u,%u,%u / %u,%u,%u commit %ld seed %" PRIu64 "\n",
                a.cseq, b.cseq, a.next, b.next, a.te_last, b.te_last, a.pi_applied, b.pi_applied, a.pi_last_rt, b.pi_last_rt, a.raw_valid, b.raw_valid, a.csm_valid, b.csm_valid, a.csm_last, b.csm_last,
                a.synced[0], a.synced[1], a.synced[2], b.synced[0], b.synced[1], b.synced[2], commit, seed);
        return false;
    }
    if (!a.len) return ok;
    ok &= cmp_mem("g_craw", a.craw, b.craw, a.len, commit, seed);
    ok &= cmp_mem("g_cproc", a.cproc, b.cproc, a.len, commit, seed);
    for (int i = 0; i < 3; i++) ok &= cmp_mem(i == 0 ? "out0" : i == 1 ? "out1" : "out2", a.out[i], b.out[i], a.len, commit, seed);
    if (a.csm_len) { ok &= cmp_mem("g_csm", a.csm, b.csm, a.csm_len, commit, seed); ok &= cmp_mem("g_csm_in", a.csm_in, b.csm_in, a.csm_len, commit, seed); }
    ok &= cmp_mem("g_crowseq", a.crowseq, b.crowseq, (size_t)a.H * 4, commit, seed);
    ok &= cmp_mem("g_crowtet", a.crowtet, b.crowtet, a.H, commit, seed);
    ok &= cmp_mem("g_cchg", a.cchg, b.cchg, a.H, commit, seed);
    return ok;
}
// random row styles
static void rand_row(uint32_t* r, Rng& rg, int style) {
    switch (style) {
        case 0: { uint32_t c = rg.next() | 0xff000000u; for (int x = 0; x < FW; x++) r[x] = c; break; }                 // flat random
        case 1: for (int x = 0; x < FW; x++) r[x] = rg.next(); break;                                                    // noise incl. alpha
        case 2: { for (int x = 0; x < FW; x++) { r[x] = px4(rg.range(16) * 17, rg.range(16) * 17, rg.range(16) * 17); } break; }   // exact levels
        case 3: { int a = rg.range(256), b = rg.range(256); for (int x = 0; x < FW; x++) r[x] = px4((a + x / 10) & 255, (b + x / 12) & 255, (x / 9) & 255); break; }   // gradient
        case 4: { uint32_t c1 = px4(rg.range(256), rg.range(256), rg.range(256)), c2 = px4(rg.range(256), rg.range(256), rg.range(256)); for (int x = 0; x < FW; x++) r[x] = ((x / 37) & 1) ? c1 : c2; break; }  // runs
        case 5: for (int x = 0; x < FW; x++) { int v = rg.range(3) == 0 ? 255 : 0; r[x] = px4(v, v, rg.range(2) ? v : 255 - v); } break;   // extremes
        case 6: for (int x = 0; x < FW; x++) r[x] = CREAM; break;
        default: for (int x = 0; x < FW; x++) { int v = rg.range(256); r[x] = px4(v, v, v); } break;                      // gray noise
    }
}
static void mutate(uint8_t* f, Rng& rg, int op, std::vector<uint8_t>& hist) {
    switch (op) {
        case 0: break;
        case 1: { int n = 1 + rg.range(rg.range(3) ? 80 : 700), y0 = rg.range(FH - n + 1); int st = rg.range(8); for (int y = y0; y < y0 + n; y++) rand_row(rowp(f, y), rg, rg.range(2) ? st : rg.range(8)); break; }
        case 2: { int k = 1 + rg.range(30); for (int i = 0; i < k; i++) rand_row(rowp(f, rg.range(FH)), rg, rg.range(8)); break; }
        case 3: { if (rg.range(2)) make_page(f, 1 + rg.range(3), rg.next()); else for (int y = 0; y < FH; y++) rand_row(rowp(f, y), rg, rg.range(8)); break; }
        case 4: { rand_row(rowp(f, 0), rg, rg.range(8)); rand_row(rowp(f, FH - 1), rg, rg.range(8)); if (rg.range(2)) rand_row(rowp(f, 1), rg, rg.range(8)); break; }
        case 5: { int n = 1 + rg.range(300), y0 = rg.range(FH - n + 1), x0 = rg.range(FW - 1), w = 1 + rg.range(FW - x0 > 400 ? 400 : FW - x0); for (int y = y0; y < y0 + n; y++) for (int x = x0; x < x0 + w; x++) rowp(f, y)[x] = rg.next(); break; }
        case 6: { int k = 1 + rg.range(5); for (int i = 0; i < k; i++) rowp(f, rg.range(FH))[rg.range(FW)] ^= 1u << rg.range(32); break; }
        case 7: { int n = 1 + rg.range(100), y0 = rg.range(FH - n + 1); for (int y = y0; y < y0 + n; y++) for (int x = 0; x < FW; x++) rowp(f, y)[x] = (rowp(f, y)[x] & 0x00ffffffu) | (rg.next() & 0xff000000u); break; }
        case 8: { int y0 = rg.range(800), h = 200 + rg.range(900); list_frame(f, y0, y0 + h, rg.range(5000)); break; }
        case 9: shade_frame(f, 300 + rg.range(1300), rg.next()); break;
        case 10: { if (hist.empty()) hist.assign(f, f + FPITCH * FH); else { std::swap_ranges(hist.begin(), hist.end(), f); } break; }   // revert / flip to the saved frame
        default: break;
    }
}
static int g_smk = 0;   // 0.1.65 host: SMK env, 0 = smooth 0/1 (equivalence against 0.1.64), 1 = random 0/1/2, 2 = mostly 2
static const int MODES[] = {178, 180, 177, 4, 180, 178, 177, 0x10, 2, 179, 180, 4};
static CfgC random_cfg(Rng& rg) {
    CfgC c = default_cfg();
    static const int THR[] = {1, 3, 4, 8, 4, 4, 2};
    c.threads = THR[rg.range(7)]; c.snap = rg.range(2); c.smooth = g_smk == 1 ? rg.range(3) : g_smk == 2 ? (rg.range(6) == 0 ? rg.range(2) : 2) : rg.range(3) != 0; c.text = rg.range(3) == 0 ? 40 : (rg.range(8) == 0 ? 100 : 0); c.pi = rg.range(3);
    c.vivid_fast = rg.range(4) != 0;
    int pk = rg.range(8);
    if (pk == 0) { c.sat = 0; c.oks = 0; c.con = 0; c.conb6 = 0; c.gamut = 0; c.lint = 0; c.lut = -1; c.bri = rg.range(2) * 20; if (rg.range(2)) c.con = 30; }   // 1D path / inactive
    else if (pk == 1) { c.gamut = 0; c.lint = 0; }
    else if (pk == 2) { c.sat = 30 + rg.range(70); c.con = rg.range(100); c.lb = rg.range(3) * 8; c.lw = rg.range(3) * 8; }
    return c;
}
static std::vector<Frame> g_frames;
static long g_commits_total = 0, g_seqs_total = 0, g_retry_total = 0, g_cov_soft = 0, g_cov_soft_text = 0, g_cov_soft_snap0 = 0, g_cov_reuse = 0, g_cov_hard = 0, g_cov_smooth = 0, g_cov_modes[4] = {0, 0, 0, 0};
// one random sequence; returns false on mismatch
static bool equiv_seq(uint64_t seed, int ncommits, bool verbose) {
    Rng rg(seed);
    static Frame src = new_frame(), alt = new_frame();
    static std::vector<uint8_t> hist;
    hist.clear();
    CfgC c = random_cfg(rg);
    IMP_ORIG.reset(); IMP_OPT.reset();
    IMP_ORIG.lut(); IMP_OPT.lut();
    IMP_ORIG.configure(c); IMP_OPT.configure(c);
    make_page(src.p, 1 + rg.range(3), rg.next());
    for (int i = 0; i < ncommits; i++) {
        // mid-sequence knob changes
        if (rg.range(9) == 0) {
            int w = rg.range(7);
            if (w == 0) c.smooth = g_smk ? (c.smooth + 1 + rg.range(2)) % 3 : !c.smooth; else if (w == 1) c.text = rg.range(2) ? 40 : 0; else if (w == 2) c.pi = rg.range(3);
            else if (w == 3) { static const int THR[] = {1, 3, 4, 8}; c.threads = THR[rg.range(4)]; } else if (w == 4) c.snap = !c.snap;
            else if (w == 5) { c.sat = rg.range(2) ? 50 : 20 + rg.range(60); } else c.vivid_fast = !c.vivid_fast;
            IMP_ORIG.configure(c); IMP_OPT.configure(c);
        }
        int nops = 1 + (rg.range(4) == 0);
        for (int k = 0; k < nops; k++) mutate(src.p, rg, rg.range(11), hist);
        int mode = MODES[rg.range(sizeof(MODES) / sizeof(MODES[0]))];
        bool scrolling = rg.range(3) == 0;
        uint64_t pick = 0; int fails = 0; bool retry = false;
        if (c.snap && rg.range(3) == 0) {
            pick = 100 + i; fails = rg.range(4);
            if (fails > 0) { retry = true; memcpy(alt.p, src.p, FPITCH * FH); mutate(alt.p, rg, rg.range(11), hist); }
        }
        IMP_ORIG.rs(fails, retry ? alt.fd : -1, pick + 1000); IMP_OPT.rs(fails, retry ? alt.fd : -1, pick + 1000);
        {   // coverage: which pass kinds the opt side is about to take
            StateC pre = IMP_OPT.state();
            const bool sm = c.smooth && (mode == 177 || mode == 180), tx = c.text > 0 && (mode == 177 || mode == 180 || mode == 4);
            const int txv = tx ? c.text : 0;
            const bool cand = pre.raw_valid && pre.csm_last != sm && txv == pre.te_last;
            if (cand) { g_cov_soft++; if (txv) g_cov_soft_text++; if (!c.snap) g_cov_soft_snap0++; }
            if (!pre.raw_valid || txv != pre.te_last) g_cov_hard++;
            if (sm) g_cov_smooth++;
            if (sm && pre.csm_valid && pre.csm_last) g_cov_reuse++;
            g_cov_modes[mode == 178 ? 0 : mode == 180 ? 1 : mode == 177 ? 2 : 3]++;
        }
        CommitC ra = IMP_ORIG.commit(src.fd, mode, scrolling, pick);
        CommitC rb = IMP_OPT.commit(src.fd, mode, scrolling, pick);
        if (retry) { memcpy(src.p, alt.p, FPITCH * FH); g_retry_total++; }
        g_commits_total++;
        if (verbose) printf("seed %" PRIu64 " commit %d mode %d scr %d rows %d copied %d thr %d snap %d pi %d sm %d tx %d\n", seed, i, mode, scrolling, ra.rows, ra.copied, c.threads, c.snap, c.pi, c.smooth, c.text);
        if (!compare_states(IMP_ORIG.state(), IMP_OPT.state(), ra, rb, i, seed)) { fprintf(stderr, "  (mode %d scrolling %d cfg thr %d snap %d pi %d sm %d tx %d vf %d)\n", mode, scrolling, c.threads, c.snap, c.pi, c.smooth, c.text, c.vivid_fast); return false; }
    }
    g_seqs_total++;
    return true;
}

int main(int argc, char** argv) {
    if (getenv("SMK")) g_smk = atoi(getenv("SMK"));
    std::string mode = argc > 1 ? argv[1] : "bench";
    if (mode == "equiv") {
        int nseq = argc > 2 ? atoi(argv[2]) : 20, ncm = argc > 3 ? atoi(argv[3]) : 40; uint64_t s0 = argc > 4 ? strtoull(argv[4], 0, 10) : 1;
        bool verbose = argc > 5;
        for (int i = 0; i < nseq; i++) if (!equiv_seq(s0 + i, ncm, verbose)) { printf("FAIL after %ld sequences, %ld commits\n", g_seqs_total, g_commits_total); return 1; }
        printf("equiv OK: %ld sequences, %ld commits compared (retry scripted: %ld)\n", g_seqs_total, g_commits_total, g_retry_total);
        printf("coverage (opt side, approx): soft-force candidates %ld (with text %ld, snap0 %ld), hard/invalid %ld, smoothing passes %ld (incremental/reuse %ld); modes 178:%ld 180:%ld 177:%ld other:%ld\n", g_cov_soft, g_cov_soft_text, g_cov_soft_snap0, g_cov_hard, g_cov_smooth, g_cov_reuse, g_cov_modes[0], g_cov_modes[1], g_cov_modes[2], g_cov_modes[3]);
        return 0;
    }
    if (mode == "fsprobe") {
        Frame ct = new_frame(); make_page(ct.p, 2, 5);
        CfgC c = default_cfg(); IMP_ORIG.configure(c); IMP_ORIG.reset();
        IMP_ORIG.commit(ct.fd, 180, false, 0); IMP_ORIG.commit(ct.fd, 180, false, 0);
        for (int nt : {1, 2, 4, 8}) for (int rep = 0; rep < 3; rep++) {
            orig::SmoothJob sj[8];
            for (int i = 0; i < 8; i++) sj[i] = {FPITCH, 2480 * i / 8, 2480 * (i + 1) / 8, 0, 1860, false};
            uint64_t t0 = now_ns();
            orig::pool_run(orig::smooth_strip_job, sj, sizeof(orig::SmoothJob), 8, nt);
            printf("nt %d smooth full frame %.2f ms\n", nt, ms_of(now_ns() - t0));
        }
        { orig::SmoothJob sj = {FPITCH, 0, 310, 0, 1860, false}; uint64_t t0 = now_ns(); orig::smooth_strip(&sj); printf("one strip serial %.2f ms\n", ms_of(now_ns() - t0)); }
        return 0;
    }
    if (mode == "convprobe") {
        Frame ct = new_frame(); make_page(ct.p, 2, 5);
        CfgC c = default_cfg(); IMP_ORIG.configure(c); IMP_ORIG.reset(); IMP_ORIG.commit(ct.fd, 178, true, 0);
        std::vector<uint32_t> o1(FW), o2(FW);
        struct K { const char* n; void (*f)(const uint32_t*, const uint8_t*, const uint32_t*, uint32_t*, int); } ks[] = {{"orig", cv_orig}, {"run", cv_run}, {"neon4", cv_neon4}, {"neon8", cv_neon8}, {"neon8b", cv_neon8b}};
        for (int kind = 1; kind <= 3; kind++) {
            make_page(ct.p, kind, 9);
            Frame nz = ct;
            if (kind == 3) {}
            for (auto& k : ks) {
                uint64_t t0 = now_ns(); uint32_t sink = 0;
                for (int rep = 0; rep < 5; rep++) for (int y = 0; y < FH; y++) {
                    const uint32_t* in = (const uint32_t*)(ct.p + (size_t)y * FPITCH);
                    k.f(orig::g_ctab, orig::g_q6, in, o1.data(), FW); sink += o1[y % FW];
                    if (k.f != cv_orig) { cv_orig(orig::g_ctab, orig::g_q6, in, o2.data(), FW); if (memcmp(o1.data(), o2.data(), FW * 4)) { printf("MISMATCH %s\n", k.n); return 1; } }
                }
                (void)sink; double ms = ms_of(now_ns() - t0);
                printf("page kind %d %-6s %.2f ms per frame-equivalent (includes verify for non-orig)\n", kind, k.n, ms / 5);
            }
            // timing without verify
            for (auto& k : ks) { uint64_t t0 = now_ns(); for (int rep = 0; rep < 10; rep++) for (int y = 0; y < FH; y++) k.f(orig::g_ctab, orig::g_q6, (const uint32_t*)(ct.p + (size_t)y * FPITCH), o1.data(), FW); printf("  kind %d %-6s pure %.2f ms/frame\n", kind, k.n, ms_of(now_ns() - t0) / 10); }
        }
        { Rng rg(3); for (size_t i = 0; i < FPITCH * FH; i += 4) *(uint32_t*)(ct.p + i) = rg.next(); for (auto& k : ks) { uint64_t t0 = now_ns(); for (int rep = 0; rep < 10; rep++) for (int y = 0; y < FH; y++) k.f(orig::g_ctab, orig::g_q6, (const uint32_t*)(ct.p + (size_t)y * FPITCH), o1.data(), FW); printf("  noise %-6s pure %.2f ms/frame\n", k.n, ms_of(now_ns() - t0) / 10); } }
        return 0;
    }
    if (mode == "smoothprobe") {   // smooth_strip unit test: orig scalar loop vs wip wavefront on arbitrary strip widths / row spans / flags
        const int PITCHW = 400, ROWS = 24; const size_t pitch = PITCHW * 4;
        int trials = argc > 2 ? atoi(argv[2]) : 3000; long bad = 0;
        std::vector<uint8_t> cp(pitch * ROWS), sc1(pitch * ROWS), sc2(pitch * ROWS), si1(pitch * ROWS), si2(pitch * ROWS), outb(pitch * ROWS), outexp(pitch * ROWS);
        std::vector<uint32_t> seq(ROWS);
        Rng rg(777);
        for (int tr = 0; tr < trials && !bad; tr++) {
            int w = 1 + rg.range(320), x0 = rg.range(PITCHW - w + 1), nrows = 1 + rg.range(ROWS), y0 = rg.range(ROWS - nrows + 1), y1 = y0 + nrows;
            bool reuse = rg.range(3) != 0; uint32_t cseq = 50 + rg.range(5), synced = 48 + rg.range(5);
            for (int y = 0; y < ROWS; y++) { uint32_t* r = (uint32_t*)&cp[y * pitch]; int st = rg.range(9); for (int x = 0; x < PITCHW; x++) { if (st < 8) { } } rand_row(r, rg, st); for (int x = PITCHW; x < FW; x++) {} seq[y] = rg.range(3) == 0 ? cseq : 40 + rg.range(12); }
            for (int y = 0; y < ROWS; y++) {
                uint32_t* ps = (uint32_t*)&si1[y * pitch]; const uint32_t* px = (const uint32_t*)&cp[y * pitch];
                bool marked = seq[y] == cseq;
                for (int x = 0; x < PITCHW; x++) ps[x] = (!reuse || !marked || rg.range(4) != 0) ? px[x] : rg.next();   // unmarked rows in reuse mode: ps == px (cache invariant)
                uint32_t* o = (uint32_t*)&sc1[y * pitch]; for (int x = 0; x < PITCHW; x++) o[x] = rg.next();
            }
            si2 = si1; sc2 = sc1; memset(outb.data(), 0xA5, outb.size()); outexp = outb;
            orig::g_cproc = cp.data(); orig::g_csm = sc1.data(); orig::g_csm_in = si1.data(); orig::g_crowseq = seq.data();
            opt::g_cproc = cp.data(); opt::g_csm = sc2.data(); opt::g_csm_in = si2.data(); opt::g_crowseq = seq.data();
            orig::SmoothJob jo = {pitch, x0, x0 + w, y0, y1, reuse};
            orig::smooth_strip(&jo);
            opt::SmoothJob jn = {pitch, x0, x0 + w, y0, y1, reuse, cseq};
            opt::smooth_strip(&jn);
            if (sc1 != sc2 || si1 != si2) { bad++; printf("smoothprobe MISMATCH trial %d w %d x0 %d rows %d..%d reuse %d\n", tr, w, x0, y0, y1, reuse); }
        }
        printf("smoothprobe: %d trials, %s\n", trials, bad ? "FAIL" : "OK");
        return bad != 0;
    }
    if (mode == "q6test") {   // exhaustive: the vector q6 of conv_nearest == (v*63+127)/255, and the gather index/table path == scalar for random pixel groups
        int bad = 0;
        for (int v = 0; v < 256; v++) { uint8_t b[8]; for (int k = 0; k < 8; k++) b[k] = (uint8_t)v; const uint16x8_t t = vmlaq_n_u16(vdupq_n_u16(128), vmovl_u8(vld1_u8(b)), 63); const uint16x8_t q = vshrq_n_u16(vsraq_n_u16(t, t, 8), 8); if (vgetq_lane_u16(q, 0) != (v * 63 + 127) / 255) bad++; }
        printf("q6 exhaustive: %s\n", bad ? "FAIL" : "OK (256/256)");
        // all 2^24 RGB values through conv_nearest vs the scalar index (alpha varied)
        Frame ct = new_frame(); CfgC c = default_cfg(); IMP_OPT.configure(c); IMP_OPT.reset(); make_page(ct.p, 1, 1); IMP_OPT.commit(ct.fd, 178, true, 0);
        std::vector<uint32_t> in(1 << 16), out(1 << 16); long mism = 0;
        for (uint32_t base = 0; base < (1u << 24); base += (1 << 16)) {
            for (uint32_t i = 0; i < (1u << 16); i++) in[i] = (base + i) | ((i * 2654435761u) & 0xff000000u);
            opt::conv_nearest(opt::g_ctab, in.data(), out.data(), 1 << 16);
            for (uint32_t i = 0; i < (1u << 16); i++) { uint32_t p = in[i]; uint32_t e = opt::g_ctab[(opt::g_q6[p & 0xff] << 12) | (opt::g_q6[(p >> 8) & 0xff] << 6) | opt::g_q6[(p >> 16) & 0xff]]; if (e != out[i]) mism++; }
        }
        printf("conv_nearest over all 2^24 RGB values (random alpha): %ld mismatches\n", mism);
        return bad || mism;
    }
    if (mode == "fsopt") {   // serial time of the whole-frame smoothing, wip implementation, variants of the job flags
        Frame ct = new_frame(); make_page(ct.p, argc > 2 ? atoi(argv[2]) : 2, 5);
        CfgC c = default_cfg(); IMP_OPT.configure(c); IMP_OPT.reset(); IMP_OPT.commit(ct.fd, 180, false, 0); IMP_OPT.commit(ct.fd, 180, false, 0);
        std::vector<uint8_t> outb(FPITCH * FH);
        for (int variant = 0; variant < 4; variant++) {
            double best = 1e9;
            for (int rep = 0; rep < 5; rep++) {
                bool reuse = variant & 1; uint8_t* out = (variant & 2) ? outb.data() : nullptr;
                uint64_t t0 = now_ns();
                for (int i = 0; i < 8; i++) { opt::SmoothJob sj = {FPITCH, 2480 * i / 8, 2480 * (i + 1) / 8, 0, 1860, reuse, opt::g_cseq}; opt::smooth_strip(&sj); }
                best = std::min(best, ms_of(now_ns() - t0));
            }
            printf("serial full-frame smoothing: reuse=%d fused-out=%d: %.2f ms\n", variant & 1, (variant >> 1) & 1, best);
        }
        { double best = 1e9; for (int rep = 0; rep < 5; rep++) { uint64_t t0 = now_ns(); for (int i = 0; i < 8; i++) { orig::SmoothJob sj = {FPITCH, 2480 * i / 8, 2480 * (i + 1) / 8, 0, 1860, false}; /* orig state has own buffers; time on its own */ (void)sj; } best = 0; } (void)best; }
        return 0;
    }
    if (mode == "mixed") {   // 178 scroll commits, a 180 settle commit of the same frame, back to 178 (the shade / scroll-end pattern)
        std::string which = argc > 2 ? argv[2] : "both"; int threads = argc > 3 ? atoi(argv[3]) : 4; int snap = argc > 4 ? atoi(argv[4]) : 1; int pi = argc > 5 ? atoi(argv[5]) : 2;
        for (Impl* I : {&IMP_ORIG, &IMP_OPT}) {
            if ((which == "orig" && I != &IMP_ORIG) || (which == "opt" && I != &IMP_OPT)) continue;
            Frame ct = new_frame(); CfgC c = default_cfg(); c.threads = threads; c.snap = snap; c.pi = pi;
            I->configure(c); I->reset(); make_page(ct.p, 1, 1);
            std::vector<double> t178, t180, t178b, t4; std::vector<double> r180, r178b, r4;
            for (int cyc = 0; cyc < 12; cyc++) {
                for (int k = 0; k < 4; k++) { list_frame(ct.p, 500, 1100, (cyc * 4 + k) * 61 + 7); Stage st = measure(*I, ct.fd, 178, true); if (cyc >= 2) t178.push_back(st.tot); }
                Stage s180 = measure(*I, ct.fd, 180, false); if (cyc >= 2) { t180.push_back(s180.tot); r180.push_back(s180.rows); }
                text_band(ct.p, 1000, 40, 160, 2300, 900 + cyc, CREAM);
                Stage sb = measure(*I, ct.fd, 178, false); if (cyc >= 2) { t178b.push_back(sb.tot); r178b.push_back(sb.rows); }
                Stage s4 = measure(*I, ct.fd, 4, false); if (cyc >= 2) { t4.push_back(s4.tot); r4.push_back(s4.rows); }
            }
            printf("%-4s thr %d snap %d pi %d: 178 scroll %.2f | 180 settle (rows %.0f) %.2f | 178 after 180 (rows %.0f) %.2f | GC16 mode 4 after (rows %.0f) %.2f ms\n", I->name, threads, snap, pi, med(t178), med(r180), med(t180), med(r178b), med(t178b), med(r4), med(t4));
        }
        return 0;
    }
    if (mode == "bench") {
        int reps = argc > 2 ? atoi(argv[2]) : 1; std::string which = argc > 3 ? argv[3] : "both";
        auto scs = scenarios();
        struct Combo { int mode; bool scrolling; };
        Combo combos[] = {{178, true}, {180, false}, {177, false}, {4, false}};
        int thr[] = {argc > 4 ? atoi(argv[4]) : 4};
        bool hdr = true;
        for (auto& sc : scs) for (auto cb : combos) for (int t : thr) {
            CfgC c = default_cfg(); c.threads = t;
            if (which != "opt") { run_bench(IMP_ORIG, c, cb.mode, cb.scrolling, sc, reps, hdr, ""); hdr = false; }
            if (which != "orig") { run_bench(IMP_OPT, c, cb.mode, cb.scrolling, sc, reps, hdr, ""); hdr = false; }
        }
        return 0;
    }
    return 2;
}
