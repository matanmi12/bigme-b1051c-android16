// tabtool (0.1.65 host): bake the colour table of the real 0.1.65 block for given settings and dump it.
//   tabtool OUT.bin sat con bri mode oks okn gamut lint conb6 gscan [threads] [reps]
// OUT.bin: 262144 uint32 (r<<12|g<<6|b; R | G<<8 | B<<16 | 0xff<<24) of the table; stderr: median bake ms over reps (each rep rebakes from scratch).
#define main bench_main_unused
#include "h164.cpp"
#undef main
int main(int argc, char** argv) {
    if (argc < 12) { fprintf(stderr, "usage\n"); return 2; }
    using namespace opt;
    ColorParams p = {};
    p.sat = atoi(argv[2]); p.con = atoi(argv[3]); p.bri = atoi(argv[4]); p.mode = atoi(argv[5]); p.oks = atoi(argv[6]); p.okn = atoi(argv[7]);
    p.lut = -1; p.gamut = atoi(argv[8]); p.lint = atoi(argv[9]); p.conb6 = atoi(argv[10]); p.gscan = atoi(argv[11]);
    g_color_threads = argc > 12 ? atoi(argv[12]) : 4;
    int reps = argc > 13 ? atoi(argv[13]) : 1;
    g_cp_want = p; color_select(p.mode);
    std::vector<double> ms;
    for (int i = 0; i < reps; i++) {
        for (int k = 0; k < 2; k++) g_tabs[k].valid = false;
        uint64_t t0 = now_ns(); build_tables(); ms.push_back((now_ns() - t0) / 1e6);
    }
    std::sort(ms.begin(), ms.end());
    fprintf(stderr, "use3d=%d gscan_eff=%d bake_ms_median=%.2f min=%.2f\n", (int)g_use3d, g_cp_eff.gscan, ms[ms.size() / 2], ms[0]);
    if (!g_use3d) return 3;
    FILE* f = fopen(argv[1], "wb"); fwrite(g_ctab, 4, 64 * 64 * 64, f); fclose(f);
    return 0;
}
