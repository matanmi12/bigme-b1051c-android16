// Our own error-diffusion variants for the host study (plain C, RGB8 interleaved, 16 panel levels 0,17..255).
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
static inline int q16(int v) { return ((v * 240 + 2160) >> 12) * 17; }
static inline int cl(int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); }
// Floyd-Steinberg exactly as the shim (v = clamp(px + (err>>4)); err x16; 7/3/5/1; no serpentine) in nstrip vertical strips
// (x boundaries W*s/nstrip) and, if rowchunk>0, restarted with zero error every rowchunk rows (tile-parallel wavefront model).
void fs_tiled(const uint8_t* in, uint8_t* out, int W, int H, int nstrip, int rowchunk, int serp) {
    int32_t* err = (int32_t*)calloc((size_t)2 * 3 * (W + 2), 4);
    for (int s = 0; s < nstrip; s++) {
        int x0 = W * s / nstrip, x1 = W * (s + 1) / nstrip, w = x1 - x0;
        for (int yc = 0; yc < H; yc += (rowchunk > 0 ? rowchunk : H)) {
            int y1 = rowchunk > 0 ? (yc + rowchunk < H ? yc + rowchunk : H) : H;
            memset(err, 0, (size_t)2 * 3 * (W + 2) * 4);
            for (int y = yc; y < y1; y++) {
                int cp = (y & 1), np = cp ^ 1, down = y < y1 - 1;
                int rev = serp && (y & 1);
                for (int c = 0; c < 3; c++) memset(err + ((size_t)c * 2 + np) * (W + 2), 0, (size_t)(W + 2) * 4);
                for (int k = 0; k < w; k++) {
                    int i = rev ? w - 1 - k : k, x = x0 + i, dx = rev ? -1 : 1;
                    for (int c = 0; c < 3; c++) {
                        int32_t* ec = err + ((size_t)c * 2 + cp) * (W + 2) + 1;
                        int32_t* en = err + ((size_t)c * 2 + np) * (W + 2) + 1;
                        int v = cl(in[((size_t)y * W + x) * 3 + c] + (ec[i] >> 4));
                        int q = q16(v), e = v - q;
                        out[((size_t)y * W + x) * 3 + c] = (uint8_t)q;
                        if (i + dx >= 0 && i + dx < w) ec[i + dx] += 7 * e;
                        if (down) {
                            if (i - dx >= 0 && i - dx < w) en[i - dx] += 3 * e;
                            en[i] += 5 * e;
                            if (i + dx >= 0 && i + dx < w) en[i + dx] += e;
                        }
                    }
                }
            }
        }
    }
    free(err);
}
// Dot diffusion (Knuth 1987): classes processed in rank order; each pixel sends its error to the 8 neighbours of HIGHER class
// (orthogonal weight 2, diagonal 1, normalised over the eligible neighbours). tile > 0: neighbours in another tile x tile block
// are not eligible (what a compute shader with shared memory per workgroup can do). cls is n*n ranks 0..n*n-1.
void dot_diff(const uint8_t* in, uint8_t* out, int W, int H, const int32_t* cls, int n, int tile) {
    float* acc = (float*)calloc((size_t)W * H * 3, sizeof(float));
    int N = n * n;
    for (int k = 0; k < N; k++) {
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
            if (cls[(y % n) * n + (x % n)] != k) continue;
            float wsum = 0, ws[8]; int idx[8], m = 0;
            for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
                if (!dx && !dy) continue;
                int yy = y + dy, xx = x + dx;
                if (yy < 0 || yy >= H || xx < 0 || xx >= W) continue;
                if (tile > 0 && (yy / tile != y / tile || xx / tile != x / tile)) continue;
                if (cls[(yy % n) * n + (xx % n)] <= k) continue;
                float wt = (dx && dy) ? 1.f : 2.f; ws[m] = wt; idx[m++] = yy * W + xx; wsum += wt;
            }
            for (int c = 0; c < 3; c++) {
                float v = in[((size_t)y * W + x) * 3 + c] + acc[((size_t)y * W + x) * 3 + c];
                if (v < 0) v = 0; if (v > 255) v = 255;
                int q = q16((int)(v + 0.5f)); out[((size_t)y * W + x) * 3 + c] = (uint8_t)q;
                float e = v - q;
                for (int j = 0; j < m; j++) acc[(size_t)idx[j] * 3 + c] += e * ws[j] / wsum;
            }
        }
    }
    free(acc);
}
