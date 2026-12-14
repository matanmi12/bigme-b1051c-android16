// host_dither_check driver (lab10): feeds test frames through the lab10 colour pass (the real color_apply_inc block of work/shim/lab10/hwcshim.cpp, extracted by
// extract2.py) with smooth 2 and dumps, after every commit, g_cproc (the converted frame the dither starts from) and the commit buffer that goes to the panel.
// host_dither_check.py compares them against the Python reference of the dither report. Also: `time` mode (smooth 1 vs 2 on a full frame).
//   dcheck dump <dir>      run the scenarios; for commit N write <dir>/cN.cproc, <dir>/cN.out, <dir>/cN.meta and then <dir>/cN.ready; wait for <dir>/cN.ack
//   dcheck time [reps]     stage times (median ms) of full-frame commits, smooth 1 vs 2, 1 and 4 threads
#define main bench_main
#include "bench164.cpp"
#undef main
#include <unistd.h>

static int g_n;
static std::string g_dir;
static void dump_commit(const char* scen, int mode, const CfgC& c, const CommitC& r) {
    StateC s = IMP_OPT.state();
    const int kind = (c.smooth && (mode == 177 || mode == 180)) ? c.smooth : 0;
    char p[512];
    snprintf(p, sizeof p, "%s/c%d.cproc", g_dir.c_str(), g_n); FILE* f = fopen(p, "wb"); fwrite(s.cproc, 1, s.len, f); fclose(f);
    snprintf(p, sizeof p, "%s/c%d.out", g_dir.c_str(), g_n); f = fopen(p, "wb"); fwrite(s.out[r.outidx], 1, s.len, f); fclose(f);
    snprintf(p, sizeof p, "%s/c%d.meta", g_dir.c_str(), g_n); f = fopen(p, "w");
    fprintf(f, "%d %s mode=%d cfg_smooth=%d kind=%d rows=%d copied=%d outidx=%d threads=%d snap=%d pi=%d text=%d\n", g_n, scen, mode, c.smooth, kind, r.rows, r.copied, r.outidx, c.threads, c.snap, c.pi, c.text);
    fclose(f);
    snprintf(p, sizeof p, "%s/c%d.ready", g_dir.c_str(), g_n); f = fopen(p, "w"); fclose(f);
    snprintf(p, sizeof p, "%s/c%d.ack", g_dir.c_str(), g_n);
    while (access(p, F_OK) != 0) usleep(5000);
    g_n++;
}
static CommitC step(const char* scen, Frame& src, int mode, const CfgC& c, bool scrolling = false) {
    CommitC r = IMP_OPT.commit(src.fd, mode, scrolling, 0);
    if (!r.ok || r.outidx < 0) { fprintf(stderr, "commit failed in %s (mode %d)\n", scen, mode); exit(2); }
    dump_commit(scen, mode, c, r);
    return r;
}
static CfgC cfg_for(int smooth, int threads, int snap, int pi) {
    CfgC c = default_cfg(); c.smooth = smooth; c.threads = threads; c.snap = snap; c.pi = pi; c.text = 0; return c;
}
static void fresh(const CfgC& c) { IMP_OPT.reset(); IMP_OPT.lut(); IMP_OPT.configure(c); }

static void run_dump() {
    static Frame src = new_frame();
    // S1: full-page changes, identical commits (0 rows; the three commit buffers rotate), Regal 180, 4 threads
    { CfgC c = cfg_for(2, 4, 1, 0); fresh(c); make_page(src.p, 1, 1);
      step("S1-page-a", src, 180, c); step("S1-same", src, 180, c); make_page(src.p, 2, 11); step("S1-page-b", src, 180, c);
      step("S1-same2", src, 180, c); step("S1-same3", src, 180, c); step("S1-same4", src, 180, c); }
    // S2: partial-row updates in 180 / 177 (typing band, scroll, shade, single rows, first / last row), 1 thread, no snap
    { CfgC c = cfg_for(2, 1, 0, 0); fresh(c); make_page(src.p, 1, 3); step("S2-base", src, 180, c);
      text_band(src.p, 1000, 40, 160, 2300, 501, CREAM); step("S2-typing40", src, 177, c);
      list_frame(src.p, 500, 1100, 61 * 3 + 7); step("S2-scroll600", src, 180, c);
      shade_frame(src.p, 1100, 5); step("S2-shade1100", src, 180, c);
      rowp(src.p, 0)[17] ^= 0x00123456u; rowp(src.p, FH - 1)[2479] ^= 0x00654321u; step("S2-first-last-row", src, 177, c);
      rowp(src.p, 254)[254] ^= 0x00ffffffu; rowp(src.p, 255)[255] ^= 0x00ffffffu; rowp(src.p, 509)[2477] ^= 0x0000ffffu; step("S2-mask-wrap-rows", src, 180, c);
      step("S2-same", src, 180, c); }
    // S3: mode flips 178 -> 180 -> 178 (and 177), with partial updates in between; 4 threads, snap 1
    { CfgC c = cfg_for(2, 4, 1, 0); fresh(c); make_page(src.p, 3, 7);
      step("S3-178-a", src, 178, c, true); list_frame(src.p, 300, 1500, 100); step("S3-178-scroll", src, 178, c, true);
      step("S3-flip-180", src, 180, c); text_band(src.p, 800, 40, 160, 2300, 7, CREAM); step("S3-180-typing", src, 180, c);
      step("S3-flip-178", src, 178, c, true); list_frame(src.p, 400, 1000, 33); step("S3-178-scroll2", src, 178, c, true);
      step("S3-flip-177", src, 177, c); step("S3-flip-178-b", src, 178, c, true); step("S3-flip-180-b", src, 180, c);
      step("S3-flip-4", src, 4, c); step("S3-back-180", src, 180, c); }
    // S4: smoothing kind flips 2 -> 1 -> 2 -> 0 -> 2 (kind 1 output is not compared against the mask rule; kind 2 must be exact again afterwards)
    { CfgC c = cfg_for(2, 4, 1, 0); fresh(c); make_page(src.p, 2, 21); step("S4-k2", src, 180, c);
      c.smooth = 1; IMP_OPT.configure(c); list_frame(src.p, 500, 900, 5); step("S4-k1", src, 180, c);
      c.smooth = 2; IMP_OPT.configure(c); step("S4-k2-again", src, 180, c);
      c.smooth = 0; IMP_OPT.configure(c); text_band(src.p, 100, 40, 160, 2300, 9, CREAM); step("S4-k0", src, 180, c);
      c.smooth = 2; IMP_OPT.configure(c); step("S4-k2-after-k0", src, 180, c); }
    // S5: random sequences (the equivalence test's mutations and modes), smooth 2, random threads / snap / pi (pi 0..2)
    for (int seq = 0; seq < 6; seq++) {
        Rng rg(900 + seq); std::vector<uint8_t> hist;
        CfgC c = random_cfg(rg); c.smooth = 2; c.text = 0; fresh(c);
        make_page(src.p, 1 + rg.range(3), rg.next());
        for (int i = 0; i < 12; i++) {
            if (rg.range(6) == 0) { c.smooth = rg.range(4) == 0 ? 1 : 2; if (rg.range(5) == 0) c.smooth = 0; IMP_OPT.configure(c); }
            mutate(src.p, rg, rg.range(11), hist);
            static const int M[] = {180, 177, 178, 180, 4, 180, 179};
            int mode = M[rg.range(7)];
            char nm[64]; snprintf(nm, sizeof nm, "S5-rand%d-%d", seq, i);
            step(nm, src, mode, c, rg.range(3) == 0);
        }
    }
    char p[512]; snprintf(p, sizeof p, "%s/done", g_dir.c_str()); FILE* f = fopen(p, "w"); fclose(f);
}

static void run_time(int reps) {
    printf("Mac host timings, median ms per commit (stage columns: smooth/dither = FS pass + copy-out for smooth 1, dither pass for smooth 2; conv = table conversion; scan = read + compare)\n");
    printf("%-18s %-4s thr smooth | total  scan  conv  smooth_stage\n", "scenario", "mode");
    for (int thr : {1, 4}) for (int smooth : {1, 2}) {
        CfgC c = cfg_for(smooth, thr, 1, 0);
        static Frame ct = new_frame(); static std::vector<uint8_t> pa(FPITCH * FH), pb(FPITCH * FH); static bool init;
        if (!init) { make_page(pa.data(), 2, 11); make_page(pb.data(), 3, 12); init = true; }
        for (int mode : {180, 177}) {
            struct S { const char* n; std::function<void(uint8_t*, int)> gen; int n_; };
            std::vector<S> sc = {
                {"full-frame(appsw)", [&](uint8_t* f, int i) { memcpy(f, (i & 1) ? pa.data() : pb.data(), FPITCH * FH); }, 8},
                {"shade(1100 rows)", [&](uint8_t* f, int i) { if (i & 1) make_page(f, 1, 1); else shade_frame(f, 1100, 3 + i); }, 8},
                {"scroll(600 rows)", [&](uint8_t* f, int i) { list_frame(f, 500, 1100, i * 61 + 7); }, 8},
                {"typing(40 rows)", [&](uint8_t* f, int i) { text_band(f, 1000, 40, 160, 2300, 500 + i, CREAM); }, 8},
            };
            if (mode == 177) sc.resize(1);
            for (auto& s : sc) {
                std::vector<double> tot, scan, conv, sm;
                for (int rep = 0; rep < reps; rep++) {
                    IMP_OPT.reset(); IMP_OPT.configure(c); IMP_OPT.lut();
                    make_page(ct.p, 1, 1); IMP_OPT.commit(ct.fd, mode, false, 0); IMP_OPT.commit(ct.fd, mode, false, 0);
                    for (int i = 0; i < s.n_; i++) {
                        s.gen(ct.p, i);
                        uint64_t t0 = now_ns(); CommitC r = IMP_OPT.commit(ct.fd, mode, false, 0); uint64_t t1 = now_ns();
                        uint64_t* m = IMP_OPT.marks();
                        if (!r.ok || !m[0]) continue;
                        uint64_t m1 = m[1] ? m[1] : m[0], m2 = m[2] ? m[2] : m1, m3 = m[3] ? m[3] : m2, m5 = m[5] ? m[5] : m3;
                        tot.push_back(ms_of(t1 - t0)); scan.push_back(ms_of(m2 - m1)); conv.push_back(ms_of(m3 - m2)); sm.push_back(ms_of(m5 - m3));
                    }
                }
                printf("%-18s %-4d %d   %d      | %6.2f %5.2f %5.2f %6.2f\n", s.n, mode, thr, smooth, med(tot), med(scan), med(conv), med(sm));
                fflush(stdout);
            }
        }
    }
}
// unit test: the NEON row against the scalar reference (exhaustive over v for every channel/mask value, plus random rows of odd widths and every mask row)
static int run_rowtest() {
    opt::dither_init(); opt::g_opt_pass = true;
    long bad = 0, rows = 0; Rng rg(4242);
    std::vector<uint32_t> in(2560), a(2560), b(2560);
    for (int y = 0; y < 255 * 2; y++) for (int n : {2480, 2560, 2477, 255, 256, 100, 17, 16, 1}) {
        for (int x = 0; x < n; x++) in[x] = rg.next();
        opt::dither_row(in.data(), a.data(), n, y); opt::dither_row_scalar(in.data(), b.data(), n, y);
        rows++; if (memcmp(a.data(), b.data(), n * 4)) { bad++; fprintf(stderr, "row mismatch y=%d n=%d\n", y, n); }
    }
    // every (v, m): a row of 255 pixels at mask row y, pixel x holds value v in all channels and a random alpha
    for (int y = 0; y < 255; y++) for (int v = 0; v < 256; v++) {
        for (int x = 0; x < 2480; x++) in[x] = (uint32_t)v * 0x010101u | (rg.next() & 0xff000000u);
        opt::dither_row(in.data(), a.data(), 2480, y); opt::dither_row_scalar(in.data(), b.data(), 2480, y);
        rows++; if (memcmp(a.data(), b.data(), 2480 * 4)) bad++;
    }
    printf("dither_row NEON vs scalar: %ld rows, %ld mismatches (all 256 values x every mask row x 2480 px, plus random rows, widths 2480/2560/2477/255/256/100/17/16/1, y 0..509)\n", rows, bad);
    return bad != 0;
}
int main(int argc, char** argv) {
    std::string m = argc > 1 ? argv[1] : "";
    if (m == "rowtest") return run_rowtest();
    if (m == "dump" && argc > 2) { g_dir = argv[2]; run_dump(); return 0; }
    if (m == "time") { run_time(argc > 2 ? atoi(argv[2]) : 5); return 0; }
    fprintf(stderr, "usage: dcheck dump <dir> | dcheck time [reps]\n");
    return 1;
}
