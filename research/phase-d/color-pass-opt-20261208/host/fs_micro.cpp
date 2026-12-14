#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <vector>
#include <arm_neon.h>
static uint64_t now_ns() { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (uint64_t)ts.tv_sec * 1000000000ull + ts.tv_nsec; }
typedef int32_t fs_v4 __attribute__((vector_size(16)));
static inline fs_v4 fs_widen(uint32_t rgb) { return (fs_v4)vreinterpretq_s32_u32(vmovl_u16(vget_low_u16(vmovl_u8(vcreate_u8((uint64_t)rgb))))); }
static inline fs_v4 fs_clamp255(fs_v4 v) { return (fs_v4)vmaxq_s32(vminq_s32((int32x4_t)v, vdupq_n_s32(255)), vdupq_n_s32(0)); }
static inline uint32_t fs_pack(fs_v4 q) { const uint16x4_t h = vmovn_u32((uint32x4_t)q); return vget_lane_u32(vreinterpret_u32_u8(vmovn_u16(vcombine_u16(h, h))), 0); }
const int W = 2480, H = 1860, SW = 310;
struct Lane { const uint32_t* s; uint32_t* o; fs_v4 *cur, *nxt; fs_v4 carry, p0, p1; };
template <int K>
static void run(const uint8_t* in, uint8_t* out) {
    static fs_v4 e[8][2][322];
    memset(e, 0, sizeof e);
    for (int g = 0; g < 8; g += K) {
        int cp = 0;
        for (int y = 0; y < H; y++) {
            Lane L[K];
            for (int k = 0; k < K; k++) { L[k].s = (const uint32_t*)(in + (size_t)y * W * 4) + (g + k) * SW; L[k].o = (uint32_t*)(out + (size_t)y * W * 4) + (g + k) * SW; L[k].cur = e[g + k][cp]; L[k].nxt = e[g + k][cp ^ 1]; L[k].carry = L[k].p0 = L[k].p1 = fs_v4{0,0,0,0}; }
            const bool down = y < H - 1;
            for (int t = 0; t < SW; t++) {
                for (int k = 0; k < K; k++) {
                    Lane& l = L[k];
                    const uint32_t px = l.s[t];
                    const fs_v4 v = fs_clamp255(fs_widen(px & 0xffffff) + ((l.cur[t] + l.carry) >> 4));
                    const fs_v4 q = ((v * 240 + 2160) >> 12) * 17;
                    const fs_v4 ee = v - q;
                    l.o[t] = fs_pack(q) | (px & 0xff000000u);
                    l.carry = ee * 7;
                    if (down) { if (t) l.nxt[t - 1] = l.p0 + ee * 3; l.p0 = l.p1 + ee * 5; l.p1 = ee; }
                }
            }
            if (down) for (int k = 0; k < K; k++) L[k].nxt[SW - 1] = L[k].p0;
            cp ^= 1;
        }
    }
}

// wavefront: K strips, rows y (chain A) and y+1 (chain B, 2 columns behind) in lockstep
struct RL { const uint32_t* s; uint32_t* o; fs_v4 *cur, *nxt; fs_v4 carry, p0, p1; };
static inline void step(RL& l, int t, bool down) {
    const uint32_t px = l.s[t];
    const fs_v4 v = fs_clamp255(fs_widen(px & 0xffffff) + ((l.cur[t] + l.carry) >> 4));
    const fs_v4 q = ((v * 240 + 2160) >> 12) * 17;
    const fs_v4 ee = v - q;
    l.o[t] = fs_pack(q) | (px & 0xff000000u);
    l.carry = ee * 7;
    if (down) { if (t) l.nxt[t - 1] = l.p0 + ee * 3; l.p0 = l.p1 + ee * 5; l.p1 = ee; }
}
template <int K>
static void runwf(const uint8_t* in, uint8_t* out) {
    static fs_v4 e[8][3][322];
    memset(e, 0, sizeof e);
    for (int g = 0; g < 8; g += K) {
        int c0 = 0;   // arrays: e[.][c0] input of row y, e[.][(c0+1)%3] mid, e[.][(c0+2)%3] output of row y+1
        for (int y = 0; y < H; y += 2) {
            RL A[K], B[K];
            const bool downB = y + 1 < H - 1;
            for (int k = 0; k < K; k++) {
                int sx = (g + k) * SW;
                A[k] = {(const uint32_t*)(in + (size_t)y * W * 4) + sx, (uint32_t*)(out + (size_t)y * W * 4) + sx, e[g + k][c0], e[g + k][(c0 + 1) % 3], fs_v4{0,0,0,0}, fs_v4{0,0,0,0}, fs_v4{0,0,0,0}};
                B[k] = {(const uint32_t*)(in + (size_t)(y + 1) * W * 4) + sx, (uint32_t*)(out + (size_t)(y + 1) * W * 4) + sx, e[g + k][(c0 + 1) % 3], e[g + k][(c0 + 2) % 3], fs_v4{0,0,0,0}, fs_v4{0,0,0,0}, fs_v4{0,0,0,0}};
            }
            for (int t = 0; t < SW + 2; t++) {
                for (int k = 0; k < K; k++) {
                    if (t < SW) step(A[k], t, true);
                    if (t == SW) A[k].nxt[SW - 1] = A[k].p0;
                    if (t >= 2) step(B[k], t - 2, downB);
                }
            }
            if (downB) for (int k = 0; k < K; k++) B[k].nxt[SW - 1] = B[k].p0;
            c0 = (c0 + 2) % 3;
        }
    }
}

template <int K, int R>
static void runwr(const uint8_t* in, uint8_t* out) {
    static fs_v4 e[8][R + 1][322];
    memset(e, 0, sizeof e);
    for (int g = 0; g < 8; g += K) {
        int c0 = 0;
        int y = 0;
        for (; y + R <= H; y += R) {
            RL L[R][K];
            for (int r = 0; r < R; r++) for (int k = 0; k < K; k++) {
                int sx = (g + k) * SW;
                L[r][k] = {(const uint32_t*)(in + (size_t)(y + r) * W * 4) + sx, (uint32_t*)(out + (size_t)(y + r) * W * 4) + sx, e[g + k][(c0 + r) % (R + 1)], e[g + k][(c0 + r + 1) % (R + 1)], fs_v4{0,0,0,0}, fs_v4{0,0,0,0}, fs_v4{0,0,0,0}};
            }
            const bool lastdown = y + R < H;   // last row of the group has a next row only if not the final row of the frame
            for (int t = 0; t < SW + 2 * (R - 1) + 1; t++) {
                for (int k = 0; k < K; k++) {
                    for (int r = 0; r < R; r++) {
                        int u = t - 2 * r;
                        bool down = r < R - 1 || y + R < H;
                        if (u >= 0 && u < SW) step(L[r][k], u, down);
                        if (u == SW && down) L[r][k].nxt[SW - 1] = L[r][k].p0;
                    }
                }
            }
            c0 = (c0 + R) % (R + 1);
        }
    }
}
int main() {
    std::vector<uint8_t> in((size_t)W * H * 4), o1((size_t)W * H * 4), o2((size_t)W * H * 4), o4((size_t)W * H * 4), o8((size_t)W * H * 4);
    uint32_t r = 1; for (size_t i = 0; i < in.size(); i++) { r = r * 1664525u + 1013904223u; in[i] = (uint8_t)(r >> 16); }
    for (int rep = 0; rep < 2; rep++) {
        uint64_t t0 = now_ns(); run<1>(in.data(), o1.data()); double a = (now_ns() - t0) / 1e6;
        t0 = now_ns(); run<2>(in.data(), o2.data()); double b = (now_ns() - t0) / 1e6;
        t0 = now_ns(); run<4>(in.data(), o4.data()); double c = (now_ns() - t0) / 1e6;
        t0 = now_ns(); run<8>(in.data(), o8.data()); double d = (now_ns() - t0) / 1e6;
        t0 = now_ns(); runwf<2>(in.data(), o8.data()); double f2 = (now_ns() - t0) / 1e6; int s2 = !memcmp(o1.data(), o8.data(), o1.size());
        t0 = now_ns(); runwf<1>(in.data(), o8.data()); double f1 = (now_ns() - t0) / 1e6; int s1 = !memcmp(o1.data(), o8.data(), o1.size());
        t0 = now_ns(); runwf<4>(in.data(), o8.data()); double f4 = (now_ns() - t0) / 1e6; int s4 = !memcmp(o1.data(), o8.data(), o1.size());
        { double v[4]; int sm[4]; 
          t0 = now_ns(); runwr<2,3>(in.data(), o8.data()); v[0] = (now_ns() - t0) / 1e6; sm[0] = !memcmp(o1.data(), o8.data(), o1.size());
          t0 = now_ns(); runwr<1,3>(in.data(), o8.data()); v[1] = (now_ns() - t0) / 1e6; sm[1] = !memcmp(o1.data(), o8.data(), o1.size());
          t0 = now_ns(); runwr<2,4>(in.data(), o8.data()); v[2] = (now_ns() - t0) / 1e6; sm[2] = !memcmp(o1.data(), o8.data(), o1.size());
          t0 = now_ns(); runwr<1,4>(in.data(), o8.data()); v[3] = (now_ns() - t0) / 1e6; sm[3] = !memcmp(o1.data(), o8.data(), o1.size());
          printf("R=3: K=2 %.1f(%d) K=1 %.1f(%d)  R=4: K=2 %.1f(%d) K=1 %.1f(%d)\n", v[0], sm[0], v[1], sm[1], v[2], sm[2], v[3], sm[3]); }
        printf("wavefront K=1 %.1f (same %d)  K=2 %.1f (same %d)  K=4 %.1f (same %d)\n", f1, s1, f2, s2, f4, s4);
        printf("K=1 %.1f ms  K=2 %.1f  K=4 %.1f  K=8 %.1f   same %d %d %d\n", a, b, c, d, !memcmp(o1.data(), o2.data(), o1.size()), !memcmp(o1.data(), o4.data(), o1.size()), !memcmp(o1.data(), o8.data(), o1.size()));
    }
}
