// Host wrapper around the REAL Floyd-Steinberg code of the shim (smooth_strip, extracted at build time from
// work/shim/hwcshim.cpp by build.sh: nothing of the shim is copied into the repo, nothing is modified).
// API (ctypes): fs_run(cur, out, in_state, rowchg, W, H, reuse, top, bot)
//   cur      RGBA8 input frame (the colour-converted pixels = g_cproc), H*W*4
//   out      RGBA8 smoothed frame (g_csm; read for the reuse rule, written)
//   in_state RGBA8 the input the smoothed frame was made from (g_csm_in; updated)
//   rowchg   H bytes, 1 = row converted in this pass (g_crowseq[y] == cseq)
//   reuse    0 = flip / first pass (rows 0..H, everything stored), 1 = incremental pass over rows top..bot
// 8 strips of W*s/8 .. W*(s+1)/8, exactly like color_apply_inc (jobs here run in sequence: the strips are independent).
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <arm_neon.h>
static uint8_t *g_cproc, *g_csm_in, *g_csm;
static uint32_t* g_crowseq;
static int g_opt_pass = 1;
#include "fs_block.inc"
extern "C" void fs_run(const uint8_t* cur, uint8_t* out, uint8_t* in_state, const uint8_t* rowchg, int W, int H, int reuse, int top, int bot, int opt) {
    g_cproc = (uint8_t*)cur; g_csm = out; g_csm_in = in_state; g_opt_pass = opt;
    static uint32_t* seq = nullptr; static int cap = 0;
    if (cap < H) { free(seq); seq = (uint32_t*)malloc(H * 4); cap = H; }
    for (int y = 0; y < H; y++) seq[y] = rowchg[y] ? 1 : 0;
    g_crowseq = seq;
    if (!reuse) { top = 0; bot = H; }
    for (int s = 0; s < 8; s++) {
        SmoothJob j = {(size_t)W * 4, W * s / 8, W * (s + 1) / 8, top, bot, reuse != 0, 1};
        smooth_strip(&j);
    }
}
