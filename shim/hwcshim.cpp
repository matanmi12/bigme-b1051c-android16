// hwcshim -- HWC2 interposer for Bigme's hwcomposer.mt6877.so.
// B1051C Pro port (2026-10-17) of awong-dev/hibreak-pro-color tools/hwcshim:
//   our HWC BuildID is bdef0c8d90fec30662441f364f4f06b7, so the BuildID-gated
//   OverlayPortParam/CommitInfo peeks are DISABLED. The RGBA fix therefore takes the
//   client-target fd from vendor-API/ABI sources captured in setClientTarget:
//   gralloc_extra_query(handle, GRALLOC_EXTRA_GET_ION_FD=1) or native_handle fd[0].
//   knob: vendor.debug.hwc.shim.ct_src  0 auto (peek>gralloc>handle), 1 peek only,
//                                       2 gralloc ion fd, 3 native_handle fd[0]
//
// THE FIX (2026-09-17): on a GSI the HWC pre-converts the RGBA client target
// to gray8 on the CPU (OverlayEngine::processImage -> convertToGray) and
// commits that buffer, but the kernel's DRM_IOCTL_EINK_UPDATE path reads the
// fd as 4 bytes/pixel and converts to gray itself. Result: every 4 gray pixels
// collapse into one -> the frame tiled 4x. With commit_use_ct (default on) the
// commit's fd is swapped for the RGBA client target and the panel is correct.
//
// Installed as /vendor/lib64/hw/hwcomposer.mtk_common.so. libhardware tries
// `hwcomposer.<ro.hardware.hwcomposer>.so` (= mtk_common) before
// `hwcomposer.<ro.hardware>.so` (= mt6877), so this module wins without the
// original being renamed. It dlopens the real HWC, patches getFunction on the
// hwc2_device it returns, and hands back that same device -- so every real
// entry point keeps receiving the device pointer it expects.
//
// Two layers of visibility:
//
//   IN  -- what SurfaceFlinger hands the HWC over HWC2: layers, composition
//          types, the client target and its gralloc geometry/format.
//   OUT -- what the HWC hands the kernel. The real HWC calls its own exported
//          functions and libdrm/libc through the PLT (it is not linked
//          -Bsymbolic), so we rewrite its GOT slots for:
//            xrz::EffectHandler::convertToGray / imageSmoothing
//            OverlayEngine::convertLayerToGray / processImage
//            mtk_commit(drm_eink_update)       -> DRM_IOCTL_EINK_UPDATE
//            drmModeAddFB2WithModifiers / drmModeAtomicCommit / drmModeSetCrtc
//            ioctl
//
// Struct offsets marked BUILD-SPECIFIC were recovered by disassembling the
// HWC with BuildID 8a5cbea66efcb94a1a6cfdb53a239598 (firmware
// Bigme_HiBreak_V1.0_20251125). They are only used when the loaded library's
// BuildID matches; otherwise those peeks are skipped and only ABI-defined
// hooks stay active.
//
// Runtime knobs (all readable by the composer domain: `vendor.debug.hwc.`
// maps to vendor_mtk_hwc_debug_log_prop; set them from a root shell, then
// `pkill -f composer@2.3` -- init respawns it and SF reconnects):
//
//   vendor.debug.hwc.shim.log           0 quiet, 1 normal (default), 2 verbose
//   vendor.debug.hwc.shim.refresh_mode  -1 never call setLayerRefreshMode
//                                       (default); otherwise the EinkRefreshMode
//                                       to apply to every layer (178 = NORMAL)
//   vendor.debug.hwc.shim.preview       N -> ASCII-preview the next N gray
//                                       conversions and eink commits
//   vendor.debug.hwc.shim.disable       1 -> pure passthrough, no hooks
//   vendor.debug.hwc.shim.perf          0 (default) off; 1 -> timing instrumentation of the vendor commit path, one
//                                       "perf n=60 ..." log line per 60 commits (avg/max in us); 2 -> also one line
//                                       per commit. Runtime-toggleable, but the memcmp/memcpy/sync_wait GOT hooks
//                                       (cmp/cpy/fence) are installed only if it is non-zero when the composer starts.
//                                       All hooks are pass-through; with 0 at start no extra GOT slot is patched.
//   vendor.debug.hwc.shim.scroll_wait_ms N  -1 (default) = off. >= 0: while a scroll runs (vendor.xrz.is_scrolling) the
//                                       vendor commit thread's fixed per-frame wait (OverlayEngine::threadLoop usleep of
//                                       120 ms / 80 ms, "skip,wait for next frame") is cut to N ms (0 = none). Runtime.
//   vendor.debug.hwc.shim.wait_ms        N  -1 (default) = off. Same cut in ALL states; scroll_wait_ms wins while scrolling.
//   vendor.debug.hwc.shim.commit_stride  N  -> rewrite drm_eink_update.stride before the ioctl (0 = leave)
//   vendor.debug.hwc.shim.commit_format  N  -> rewrite .format (-1 = leave)
//   vendor.debug.hwc.shim.commit_mode    N  -> rewrite .mode   (-1 = leave)
//   vendor.debug.hwc.shim.commit_height  N  -> rewrite .height (0 = leave)
//   vendor.debug.hwc.shim.commit_use_ct  1 (DEFAULT; 0 = tiled baseline) -> commit the RGBA client target itself
//                                          instead of the HWC's CPU-converted gray8
//                                          buffer. The kernel (eink_pre_process ->
//                                          0x48c3f8c4) reads the fd at 4 B/px, pitch
//                                          = width*4, and runs its own rgb->gray; the
//                                          gray8 buffer is what produces the 4:1 tiling.
//   NOTE: `stride`/`height` in drm_eink_update are really the source WIDTH/HEIGHT
//   (the kernel clamps the update rect to x,y,x+w-1,y+h-1); +0x30/+0x34 are x/y.
//   Sleep picture (Lock & Sleep app, ROADMAP feature 18; module 0.1.35):
//   vendor.debug.hwc.shim.standby        N  -> frame #N is ready in standby_path (2480x1860 RGBX, 18,451,200 B); it is
//                                             committed as one GC16 when SurfaceFlinger turns the panel off, so the
//                                             bistable panel keeps it while the tablet sleeps. 0 = none (transparent).
//   vendor.debug.hwc.shim.standby_path   file (default /data/vendor/b1051c/sleep/frame.rgbx)
//   vendor.debug.hwc.shim.standby_test   N  -> commit the loaded frame now, display on (A/B and the orientation check)
//   vendor.debug.hwc.shim.standby_wake_gc16  1 (default) -> one settled full refresh after the first commit of a wake
//   vendor.debug.hwc.shim.standby_dither -1 (default: the last commit's value) or the dither field of that GC16
//   vendor.debug.hwc.shim.standby_hold_ms 0  -> wait this long between our commit and the vendor's OFF
//   Time of sleep (Lock & Sleep 0.2.0; module 0.1.48): clock.bin next to the frame holds the app's glyphs for
//   "0-9 : AM PM" and an empty box of the frame; the shim writes the local time into that box at OFF.
//   vendor.debug.hwc.shim.standby_clock  1 (default) -> draw it; 0 = leave the box empty
//   (module 0.1.59: clock.bin may be "B1SLPCK2": the time is drawn with the same glow + outline as the text before it)
//
// No STL, no libc++: the only DT_NEEDED are liblog, libdl, libc.

#include <android/log.h>
#include <dlfcn.h>
#include <elf.h>
#include <errno.h>
#include <inttypes.h>
#include <link.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <poll.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/system_properties.h>
#include <time.h>
#include <unistd.h>
#include <dirent.h>
#include <sched.h>
#include <stddef.h>
#include <math.h>
#include <linux/dma-buf.h>
#include <new>   // placement new (g_ink_state_mem)
#if defined(__aarch64__)
#include <arm_neon.h>
#include "dither_mask255.h"   // lab10: kMask255, the CFA-aware blue-noise mask (generated from bn255cfa_a4.r8, see gen_mask_header.py)
#endif

// The stock Bigme 3D LUTs g_c001 / g_c002 are NOT compiled in (2026-11-28): they are read at run time from
// /data/vendor/b1051c/color/g_c00{1,2}.rgb, which the installer / module provide from the user's own firmware
// (research/phase-d/color/LUT-AT-INSTALL.md). Without them the stock-LUT stage is skipped.
#ifdef B1051C_LUT_DATA_LINKED
#error "lut_data.h must not be part of the shipped shim: the LUTs are loaded from files"
#endif

#define TAG "hwcshim"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, TAG, __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)
#define LOGV(...) do { if (g_log >= 2) __android_log_print(ANDROID_LOG_DEBUG, TAG, __VA_ARGS__); } while (0)

static const char* REAL_HWC = "/vendor/lib64/hw/hwcomposer.mt6877.so";
static const char* REAL_HWC_BASENAME = "hwcomposer.mt6877.so";
static const uint8_t KNOWN_BUILD_ID[16] = {0x8a,0x5c,0xbe,0xa6,0x6e,0xfc,0xb9,0x4a,
                                           0x1a,0x6c,0xfd,0xb5,0x3a,0x23,0x95,0x98};
// Bigme B1051C Pro, firmware B1051C_R_4.9.0 (vendor mp1V15125): the build whose CommitInfo+0x8b and
// OverlayPortParam+0x78/+0x178 were disassembled for the processImage crash guard (review 2026-10-21: that guard
// ran ungated on any HWC exporting the symbol).
static const uint8_t KNOWN_BUILD_ID_B1051C[16] = {0xbd,0xef,0x0c,0x8d,0x90,0xfe,0xc3,0x06,
                                                  0x62,0x44,0x1f,0x36,0x4f,0x4f,0x06,0xb7};

// ---------------------------------------------------------------- libhardware
// Minimal copies of hardware/libhardware/include/hardware/{hardware,hwcomposer2}.h
// (LP64 layout). The NDK does not ship them.

struct hw_module_t;
struct hw_device_t;
struct hw_module_methods_t {
    int (*open)(const hw_module_t*, const char*, hw_device_t**);
};
struct hw_module_t {
    uint32_t tag;
    uint16_t module_api_version;
    uint16_t hal_api_version;
    const char* id;
    const char* name;
    const char* author;
    hw_module_methods_t* methods;
    void* dso;
    uint64_t reserved[32 - 7];
};
struct hw_device_t {
    uint32_t tag;
    uint32_t version;
    hw_module_t* module;
    uint64_t reserved[12];
    int (*close)(hw_device_t*);
};
#define MAKE_TAG_CONSTANT(A,B,C,D) (((A) << 24) | ((B) << 16) | ((C) << 8) | (D))
#define HARDWARE_MODULE_TAG MAKE_TAG_CONSTANT('H','W','M','T')

typedef void (*hwc2_function_pointer_t)();
struct hwc2_device_t {
    hw_device_t common;
    void (*getCapabilities)(hwc2_device_t*, uint32_t* outCount, int32_t* outCapabilities);
    hwc2_function_pointer_t (*getFunction)(hwc2_device_t*, int32_t descriptor);
};

typedef uint64_t hwc2_display_t;
typedef uint64_t hwc2_layer_t;
struct native_handle_t { int version; int numFds; int numInts; int data[0]; };
typedef const native_handle_t* buffer_handle_t;
struct hwc_rect_t { int32_t left, top, right, bottom; };
struct hwc_frect_t { float left, top, right, bottom; };
struct hwc_region_t { size_t numRects; const hwc_rect_t* rects; };

enum {
    FN_ACCEPT_DISPLAY_CHANGES = 1, FN_CREATE_LAYER = 2, FN_DESTROY_LAYER = 4,
    FN_DUMP = 6, FN_GET_CHANGED_COMPOSITION_TYPES = 8, FN_GET_CLIENT_TARGET_SUPPORT = 9,
    FN_GET_DISPLAY_REQUESTS = 14, FN_PRESENT_DISPLAY = 20, FN_REGISTER_CALLBACK = 21,
    FN_SET_CLIENT_TARGET = 23, FN_SET_LAYER_BLEND_MODE = 27, FN_SET_LAYER_BUFFER = 28,
    FN_SET_LAYER_COMPOSITION_TYPE = 30, FN_SET_LAYER_DATASPACE = 31,
    FN_SET_LAYER_DISPLAY_FRAME = 32, FN_SET_LAYER_PLANE_ALPHA = 33,
    FN_SET_LAYER_SOURCE_CROP = 35, FN_SET_LAYER_SURFACE_DAMAGE = 36, FN_SET_LAYER_TRANSFORM = 37, FN_SET_LAYER_Z_ORDER = 39,
    FN_SET_POWER_MODE = 41, FN_VALIDATE_DISPLAY = 43,
    // Bigme extension. Recovered from the vendor composer@2.3-service: its
    // initDispatch requests descriptor 71 into the slot used by
    // "HwcHal setLayerRefreshMode mode=%x"; the HWC side is
    // HWCMediator::layerStateSetRefreshMode(hwc2_device*, ulong, ulong, int).
    FN_BIGME_SET_LAYER_REFRESH_MODE = 71,
    FN_MAX_PROBE = 128,
};

typedef int32_t (*PFN_acceptDisplayChanges)(hwc2_device_t*, hwc2_display_t);
typedef int32_t (*PFN_createLayer)(hwc2_device_t*, hwc2_display_t, hwc2_layer_t*);
typedef int32_t (*PFN_destroyLayer)(hwc2_device_t*, hwc2_display_t, hwc2_layer_t);
typedef void    (*PFN_dump)(hwc2_device_t*, uint32_t* outSize, char* outBuffer);
typedef int32_t (*PFN_getChangedCompositionTypes)(hwc2_device_t*, hwc2_display_t, uint32_t*, hwc2_layer_t*, int32_t*);
typedef int32_t (*PFN_getClientTargetSupport)(hwc2_device_t*, hwc2_display_t, uint32_t, uint32_t, int32_t, int32_t);
typedef int32_t (*PFN_getDisplayRequests)(hwc2_device_t*, hwc2_display_t, int32_t*, uint32_t*, hwc2_layer_t*, int32_t*);
typedef int32_t (*PFN_presentDisplay)(hwc2_device_t*, hwc2_display_t, int32_t* outFence);
typedef int32_t (*PFN_setClientTarget)(hwc2_device_t*, hwc2_display_t, buffer_handle_t, int32_t, int32_t, hwc_region_t);
typedef int32_t (*PFN_setLayerBlendMode)(hwc2_device_t*, hwc2_display_t, hwc2_layer_t, int32_t);
typedef int32_t (*PFN_setLayerBuffer)(hwc2_device_t*, hwc2_display_t, hwc2_layer_t, buffer_handle_t, int32_t);
typedef int32_t (*PFN_setLayerCompositionType)(hwc2_device_t*, hwc2_display_t, hwc2_layer_t, int32_t);
typedef int32_t (*PFN_setLayerDataspace)(hwc2_device_t*, hwc2_display_t, hwc2_layer_t, int32_t);
typedef int32_t (*PFN_setLayerDisplayFrame)(hwc2_device_t*, hwc2_display_t, hwc2_layer_t, hwc_rect_t);
typedef int32_t (*PFN_setLayerPlaneAlpha)(hwc2_device_t*, hwc2_display_t, hwc2_layer_t, float);
typedef int32_t (*PFN_setLayerSourceCrop)(hwc2_device_t*, hwc2_display_t, hwc2_layer_t, hwc_frect_t);
typedef int32_t (*PFN_setLayerSurfaceDamage)(hwc2_device_t*, hwc2_display_t, hwc2_layer_t, hwc_region_t);
typedef int32_t (*PFN_setLayerTransform)(hwc2_device_t*, hwc2_display_t, hwc2_layer_t, int32_t);
typedef int32_t (*PFN_setLayerZOrder)(hwc2_device_t*, hwc2_display_t, hwc2_layer_t, uint32_t);
typedef int32_t (*PFN_setPowerMode)(hwc2_device_t*, hwc2_display_t, int32_t);
typedef int32_t (*PFN_validateDisplay)(hwc2_device_t*, hwc2_display_t, uint32_t*, uint32_t*);
typedef int32_t (*PFN_bigmeSetLayerRefreshMode)(hwc2_device_t*, hwc2_display_t, hwc2_layer_t, int32_t);

// ---------------------------------------------------------------- state

static void* g_real_handle;
static hw_module_t* g_real_module;
static hwc2_device_t* g_dev;
static hwc2_function_pointer_t (*g_real_getFunction)(hwc2_device_t*, int32_t);
static hwc2_function_pointer_t g_real_fn[FN_MAX_PROBE];
static bool g_probed;
static bool g_build_id_ok;      // gate for BUILD-SPECIFIC struct peeks (HiBreak build, see file header)
static bool g_b1051c_ok;        // gate for the B1051C-build peeks (processImage guard)
static int  g_log = 1;
static bool g_disabled;
static int  g_refresh_mode = -1;
static int  g_refresh_mode_applied = -1;
static int  g_preview_budget;   // decremented per preview; refilled from prop
static int  g_commit_stride, g_commit_height;
static int  g_commit_format = -1, g_commit_mode = -1;
static int  g_commit_use_ct = 1;
static int  g_last_ct_fd = -1;      // OverlayPortParam+0x78 seen at processImage/convertLayerToGray IN
static int  g_ct_src = 0;           // B1051C port: where the client-target fd comes from (see header)
static int  g_ct_ion_fd = -1;       // gralloc_extra_query(ct, 1) at setClientTarget (-1 = query failed)
static int  g_ct_handle_fd0 = -1;   // ct native_handle->data[0] at setClientTarget
static uint64_t g_ct_ms;            // when SF handed that client target over (ms; under g_lock)
// The last client targets with their acquire fences (review 2026-10-21: the commit used the newest client target
// whose GPU rendering may not have finished; the vendor fenced only its own job's). Newest first; under g_lock.
struct CtRef { int fd; int fence; uint64_t seq; buffer_handle_t h; ino_t ino; };   // h: SF's handle (GPU shadow wraps it; only dereferenced after an inode check)   // fd = gralloc ion fd; fence = our dup of SF's acquire fence (-1 = none / signalled)
#define CT_RING 4
static CtRef g_ctring[CT_RING] = {{-1, -1, 0, nullptr, 0}, {-1, -1, 0, nullptr, 0}, {-1, -1, 0, nullptr, 0}, {-1, -1, 0, nullptr, 0}};
static uint64_t g_ct_seq;
// Which ring entry a pick returned (GPU shadow identity + evidence): seq / handle of the entry, its index (0 = newest), the newest
// seq at that moment, fallback = nothing was complete (newest returned), unfinished = its acquire fence was still unsignalled
// after the wait (the colour pass then reads a frame SF is still rendering).
struct CtPick { uint64_t seq, newest; buffer_handle_t h; int idx; bool fallback, unfinished; ino_t ino; };
// ct_snap (lab6, ct-tear 2026-12-08; research/phase-d/ct-tear-20261208/DESIGN.md): vendor.debug.hwc.shim.ct_snap 0 = the colour pass as
// before (one pass reads the client target for its whole ~20 ms); 1 = two-phase pass (scan into g_craw, then convert from g_craw) with
// a ring validation after the scan and up to 2 re-scans of a newer client target, plus the pick never takes an entry whose buffer
// re-appeared with a newer sequence. ct_fp N > 0: every N-th colour pass fingerprints the client target right before and right after its
// read window and logs 'ct fp' (changed = a torn frame went to the panel). Both read by refresh_knobs.
static int g_ct_snap, g_ct_fp;
// lab8: vendor.debug.hwc.shim.opt (default 1; read by refresh_knobs): 1 = the 0.1.64 colour-pass code (NEON Floyd-Steinberg wavefront, soft force on
// smoothing-only mode flips, dynamic 16-row chunks, conv_nearest / tetra equal-run skip, 64-byte scan_row); 0 = the 0.1.63 code for those pieces
// (scalar Floyd-Steinberg, a smoothing flip converts every row, static row bands, per-pixel nearest loop, memcpy + memcmp scan). The output is
// bit-identical either way (host test); only the time differs. g_opt_pass = the value the running colour pass uses (set under MapGuard at the
// start of color_apply_inc, so a knob change never takes effect in the middle of a pass).
static int g_opt = 1;
static bool g_opt_pass = true;
struct CtVal { bool ok, found, reapp; int dist, distinct; uint64_t newest; };   // ct_validate_locked result
static uint64_t g_ct_waits, g_ct_fallbacks;   // stats: fence waits that blocked; older target picked

// Colour pipeline state (see "colour pipeline" below); read from props in refresh_knobs().
// Stock knobs (sat/con/bri/mode) plus the wave 3 stages (ROADMAP wave 3 step 4; vendor.debug.hwc.shim.*, all 0 = off):
//   level_black 0..128  input black point (8-bit): everything at or below it becomes black ("text darkening")
//   level_white 0..128  255 minus the input white point: everything at or above it becomes white ("background bleach")
//   ok_sat   -100..300  chroma change in OKLCh, in %, with ok_neutral 0..100 (chroma, 1/1000) below which greys are
//                       protected (scaled by (C/n)^2)
//   tone     -100..100  contrast around mid-grey on OKLab lightness, in %
//   lut      -1/0/1     the stock 3D LUT: -1 as stock (with vivid only), 0 never, 1 always
//   cal      0 / N      the panel calibration table (calibration step 4, 2026-10-26): 33^3 RGB8 from build_lut.py in
//                       /data/vendor/b1051c/color/cal.lut, measured with every other stage off, so it replaces them
//                       (levels stay); N > 0 = on, a new N reloads the file. Missing / wrong size = the stages as usual.
//   gamut    0/1        OKLCh chroma stage, colours pushed out of the sRGB gamut: 0 = clamp each linear channel (the
//                       behavior before this knob existed), 1 = "G4": same clamp for mild overshoot, hue-preserving
//                       soft-knee chroma compression for strong overshoot (table-build time only, 3D table path)
//   lut_interp 0/1      the stock 3D LUT lookup: 0 = lut_map truncation (the behavior before this knob existed),
//                       1 = tetrahedral interpolation of the 64^3 cube, channels within 1e-6 of 0/1 snapped to 0/1
//   con_b6   0/1        contrast curve: 0 = the stock-port curve 1 - (1-c)^g, 1 = Bigme B6 Color 2.2.6 luminance-adaptive contrast
//                       (shader code verbatim: gamma mixes baseGamma*1.5 -> baseGamma with luminance); needs the 3D table path
struct ColorParams { int sat, con, bri, mode, lb, lw, oks, okn, tone, lut, cal, gamut, lint, conb6, gscan; };   // gscan (0.1.65, knob gamut_scan): part of the table key
static ColorParams g_cp_want = {0, 0, 0, 0, 0, 0, 0, 0, 0, -1, 0, 0, 0, 0, 0}, g_cp_built = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -2, -1, -1, -1, -1, -1};
// What this commit uses: g_cp_want, minus vivid in the fast modes (ROADMAP wave 3 step 1, 11a: Fast / Extreme / A2
// without the 3D LUT; vendor.debug.hwc.shim.vivid_fast=1 keeps it). Set per vendor commit, read by the ink paths too.
static ColorParams g_cp_eff = {0, 0, 0, 0, 0, 0, 0, 0, 0, -1, 0, 0, 0, 0, 0};
static int g_vivid_fast = 0;
// Dither knobs (research/phase-d/color/KERNEL-DITHER.md, HD256-SMOOTHING.md; all off by default):
//   smooth 1       stock "HD 256" smoothing on our own pass in the 16-level modes (177, 180): Floyd-Steinberg per
//                  channel to the panel's 16 levels, 8 strips, a pixel whose input did not change keeps its output
//                  (no crawling grain); the kernel's floor to 4 bits then keeps every value. Not in Fast / Extreme.
//   smooth 2       (lab10) the same stage with the CFA-aware blue-noise MASK dither instead of Floyd-Steinberg: stateless per pixel, same modes (177, 180),
//                  same output levels (17 k). Mask = our own bn255cfa_a4 (dither_mask255.h, 255 x 255, indexed by the commit buffer's pixel mod 255). With
//                  gpu_post 2 + gpu_modes 1 the Regal / HD commits can be GPU live (lookup + the same dither in one fragment pass); text > 0 still excludes live.
//                  Scroll commits (178 / 179) never get a shim dither (the kernel dithers there), for smooth 1 as for 2.
//   fast_dither N  the kernel dither of Fast / Extreme commits: -1 = the vendor's (3 / 6), 0..8 = that type
//   gc16_prep 1    a requested full refresh after a Fast / Extreme / A2 update is sent with dither 0 (it re-sent
//                  the fast commit's dither 3 / 6 and came out 1-bit); 2 = also a GU16 with dither 0 before it
//   text N         text enhancement 0..100 (0 = off: exactly the old code path, no extra work): a 3x3 neutral-gated
//                  local-contrast edge darkening of the SOURCE pixels, before the colour table (research/phase-d/
//                  text-enhance/TEXT-ENHANCE.md, candidate A). Only in the 16-level modes: HD 177, Regal 180 and GC16 (4)
//                  (text_mode); not in Fast / Extreme / A2 / DU, and not in the pen paths (they run in Fast modes).
static int g_smooth = 0, g_fast_dither = -1, g_gc16_prep = 0, g_text = 0;
// Auto full refresh: the vendor HWC's "auto global flush" (clean_frequency) only turns a rect commit into a
// full-area commit in the current mode; our commits are always full-area, so on the GSI it changes nothing.
// We count page turns the same way (check_commit raised by einkd, >= 800 ms apart) and make every N-th a GC16.
static int g_clean_freq = 0, g_check_commit = 0, g_auto_gc16 = 1;
// Settled full refresh: ONE GC16 of the final frame instead of GC16 on every frame of a screen change (owner
// 2026-10-18: "too many flashes"). vendor.debug.hwc.shim.gc16_req is a counter the app bumps; each new value, and
// every clean_frequency-th page turn (auto_gc16 1; 2 = the old in-place rewrite), asks for one GC16 once commits
// have been quiet for vendor.debug.hwc.shim.gc16_quiet_ms (default 350, at most 2.5 s after the request). A helper
// thread re-sends the last commit with mode 4, so it also works on a static screen, where the HWC commits nothing.
static pthread_mutex_t g_commit_lock = PTHREAD_MUTEX_INITIALIZER;   // one mtk_commit at a time (HWC + helper)
static uint64_t g_last_commit_ms;   // atomic
// pixel_interp (still-only tetra, 2026-12-06): vendor.debug.hwc.shim.pixel_interp 0 = nearest, 1 = tetra always, 2 = tetra
// only in the settled "retetra" pass (color_apply_inc, retetra). g_ink_mode: vendor.debug.hwc.shim.ink == 1 (E-Ink Control
// sets it in Pen mode): tetra is off then (knob 2). Both are written by pixel_interp_poll() (refresh_knobs, ink thread).
// g_commit_waiting: HWC threads waiting for g_commit_lock; the retetra pass bails out between bands while it is > 0.
static int g_pixel_interp;          // atomic
static int g_ink_mode;              // atomic
static int g_commit_waiting;        // atomic
static uint32_t g_last_vendor_mode = 180;   // atomic: e-ink mode of the last vendor commit (the GC16 helper's colour stages)
static int g_gc16_internal;         // atomic: auto-N request from the HWC thread
static int g_turns;                 // page turns since the last GC16 (HWC thread; reset by the helper too)
// Stock counts a "page" only when the update covers >= 40 % of the screen (HWC countFlushLimit, const 0.4); we
// counted every touch-driven commit (ours are always full-area), so small taps added up too. SF's surface damage
// is no help (it is not re-sent for static layers, so stale full damage lingers), so we measure the picture:
// one sample per 8x8 cell of the client target, compared with the frame at the previous candidate.
static int g_page_min_pct = 40;     // vendor.debug.hwc.shim.page_min_pct (0 = count every touch-driven commit)
static int g_boot_damage;           // vendor.debug.hwc.shim.boot_damage: 1 while booting (module post-fs-data)
static uint8_t g_thumb[(2480 / 8) * (1860 / 8)];
static bool g_thumb_valid;

// True Regal: with global_refresh_mode 180 the vendor HWC commits 177 unless a layer carries 180 (none does on
// the GSI; verified 2026-10-18: Regal requested, 0xb1 committed). vendor.debug.hwc.shim.force_regal 0 = vendor behaviour.
static int g_global_mode = 0, g_force_regal = 1;
static int  g_color_enable = 1, g_color_threads = 4;
// Scrolling (wave 4, stock "Page sliding optimization"): einkd sets vendor.xrz.is_scrolling while a finger drags; the
// vendor HWC commits Fast (178) in HD 256 / Regal meanwhile and cleans with its own GC16 ~350 ms after its first frame
// back in the quality mode. A still screen has no such frame: then the helper cleans once commits are quiet
// (scroll_clean 1 = GC16 like the vendor, default; 2 = the frame again in the app's mode, no flash; 0 = vendor only),
// and a vendor GC16 that still follows becomes a normal update: one flash per scroll. vendor.debug.hwc.shim.scroll
// (E-Ink Control, per app): 179 = the scroll's Fast updates go out as Extreme (also in a Fast app, which then gets
// the frame again in Fast at the end); 0 / 178 = no rewrite (einkd reads the same prop: 0 = no scroll detection).
static int g_scroll_mode = 178, g_scroll_clean = 1;
static int g_scrolling;                  // atomic: vendor.xrz.is_scrolling as the helper saw it last
static int g_scroll_pending;             // atomic: 0, or the mode the helper cleans in (4 = GC16) once quiet
static int g_scroll_cleaned;             // atomic: the helper cleaned this scroll
static int g_scroll_vendor;              // atomic: the vendor's cleaning GC16 is still to come
static int g_scroll_fast;                // atomic: this scroll put Fast / Extreme on the panel (else nothing to clean)
static uint64_t g_scroll_end_ms, g_scroll_t1_ms;   // atomic: scroll end; first vendor commit after it (0 = none yet)

static int (*real_gralloc_extra_query)(buffer_handle_t, int, void*);

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;

struct BufInfo {
    bool valid;
    int32_t w, h, stride, vstride, alloc_size, format, usage, q17, ion_fd;
    uint32_t sf_info[8];
};

struct LayerState {
    bool used;
    hwc2_layer_t id;
    hwc2_display_t display;
    buffer_handle_t buffer;
    BufInfo buf;
    int32_t comp_requested, comp_changed_to;
    int32_t dataspace, transform, blend;
    float alpha;
    uint32_t z;
    hwc_rect_t frame;
    hwc_frect_t crop;
    int32_t refresh_mode;   // last value we pushed via descriptor 71
    uint32_t buffer_changes;
    buffer_handle_t damaged_for;   // boot_damage: buffer we last forced full damage for
    uint64_t chg_seq;              // g_layer_seq when its picture or geometry last changed
    uint64_t buf_ms;               // when it last got a new buffer (a playing video)
    hwc_rect_t dmg;                // SF's surface damage for dmg_buf (union, buffer pixels; full = the whole crop)
    buffer_handle_t dmg_buf;       // the buffer that damage belongs to (the keyboard area classifies by it)
};
#define MAX_LAYERS 96
static LayerState g_layers[MAX_LAYERS];
// Parts of the screen with a mode of their own (owner 2026-10-27; desc 71 showed the HWC honours per-layer modes, but
// one e-ink update has one mode, and A16's SF never sends them, so the shim decides per commit from what changed):
//   nav_mode N    when the only layer that changed since the last vendor commit is the navigation strip (a layer along
//                 a full screen edge, 80..400 px thick; the status bar is ~53), only that strip goes out, in mode N
//                 (178 default, 179, 16; 0 = the app's mode). Same pixels as the app's mode (colour stages, smoothing),
//                 so only what really changed is driven.
//   video_mode N  while a video layer plays (YUV, >= 5 % of the screen, a new frame within 600 ms): the whole screen
//                 in mode N (179 default, 178; 0 = off); when it stops, one clean as after a scroll.
// Under g_lock: g_layer_seq counts layer changes; g_commit_layer_seq = its value at the previous vendor commit.
static uint64_t g_layer_seq, g_commit_layer_seq, g_layer_gone_seq;
static hwc_rect_t g_gone_box;      // union of the layers removed since the last vendor commit (empty: right <= left)
static int g_nav_mode = 178, g_video_mode = 179;
static uint64_t g_video_ms;        // atomic: last commit with a playing video
// Keyboard area (owner 2026-11-11, ALPHA7-PLAN 3.4). E-Ink Control publishes the keyboard window as
// vendor.debug.hwc.shim.ime_rect "l,t,r,b,rotation" in display pixels ("0" = no keyboard; rotation 0 only). A commit
// where only layers inside that area changed goes out as the area alone, in
//   ime_mode N        178 Fast (default) while typing; 0 = the app's mode
//   ime_swipe_mode N  0x10 A2 (default) from the 3rd keyboard-only commit in a row, each closer than ime_swipe_gap_ms
//                     (default 150) to the one before: a swipe trail is being drawn; 0 = ime_mode
// and every commit that touched the area arms one GC16 of that area ime_clean_ms (default 1500, 0 = off) after the
// last of them, once the screen is quiet (the settled full refresh helper sends it).
static pthread_mutex_t g_ime_lock = PTHREAD_MUTEX_INITIALIZER;
static int g_ime_l, g_ime_t, g_ime_r, g_ime_b, g_ime_ok;   // display pixels of the keyboard window (under g_ime_lock)
static int g_ime_mode = 178, g_ime_swipe_mode = 0x10, g_ime_swipe_gap = 150, g_ime_clean_ms = 1500;
static uint64_t g_ime_last_ms;     // under g_ime_lock: the last commit that touched the keyboard area
static hwc_rect_t g_ime_clean_rect;   // under g_ime_lock: the area to clean
static int g_ime_clean;            // atomic: a clean-up of g_ime_clean_rect is due
// While a swipe runs in an app that changes the screen too (live search results), only the keyboard area goes out;
// the rest waits until the swipe pauses for ime_rest_ms (default 150) and then goes out once in the app's mode.
static int g_ime_rest_ms = 150;
static int g_ime_rest;             // atomic: the rest of the screen is due (g_ime_rest_rect, g_ime_rest_mode)
static hwc_rect_t g_ime_rest_rect; // under g_ime_lock
static uint32_t g_ime_rest_mode;   // under g_ime_lock
static int g_ime_rest_dither;      // under g_ime_lock: the app's own dither for that update

struct Counters {
    uint64_t validate, present, set_client_target, create_layer, destroy_layer;
    uint64_t eink_update, eink_vsync, eink_other;
    uint64_t convert_to_gray, image_smoothing, convert_layer_to_gray, process_image;
    uint64_t addfb2, atomic_commit, set_crtc;
    uint64_t status_props_dropped;   // vendor.xrz.* status writes swallowed by hook_property_set
    uint64_t last_present_ns, present_max_us;
};
static Counters g_ct;

static buffer_handle_t g_ct_handle;
static BufInfo g_ct_buf;
static int32_t g_ct_dataspace;

// The last eink commit seen, kept for `dumpsys SurfaceFlinger` (our DUMP hook).
struct drm_eink_update {          // 68 bytes; DRM_IOWR(0x40 + 0x8f, 0x44) = 0xC04464CF
    uint32_t mode;
    int32_t  left, top, right, bottom;   // inclusive
    uint32_t dither;
    uint32_t rsvd0[4];
    int32_t  fd;
    uint32_t format;                     // 0 => HWC already produced gray8 in place
    uint32_t rsvd1[2];                   // all fields are 4-byte aligned in the HWC (68-byte copy)
    uint32_t stride;                     // pixels
    uint32_t height;
    uint32_t rsvd2;
};
static_assert(sizeof(drm_eink_update) == 0x44, "drm_eink_update must be 68 bytes");
#define DRM_IOCTL_EINK_UPDATE      0xC04464CFu
#define DRM_IOCTL_EINK_WAIT_VSYNC  0xC00464D1u
static drm_eink_update g_last_update;
static uint64_t g_last_update_seq;
// Pen ink layer (see "pen ink layer" below): while a pen session runs, the vendor's own commits are held back, as
// stock's handwrittenservice did with vendor.xrz.disable_commit=1, so they cannot paint over the provisional ink.
static int g_ink_session;           // atomic: 1 = vendor commits are held
static int g_ink_inflight;          // atomic: vendor commits past the hold check that have not returned yet
static int g_ink_cancel;            // atomic: the display left ON -> drop the session without a settle commit
static int g_ink_held;              // vendor commits swallowed in this session (under g_lock)
static drm_eink_update g_ink_held_u;   // the last of them: mode/dither for the settle commit (under g_lock)
// Sleep picture (Lock & Sleep app; ROADMAP feature 18, module 0.1.35): the app pre-renders the panel's raw frame into
// vendor.debug.hwc.shim.standby_path and bumps the counter prop vendor.debug.hwc.shim.standby; the full-refresh helper
// thread loads it into an ION buffer of ours, and setPowerMode(OFF) commits it as one GC16 before the vendor turns the
// panel off (the kernel's eink_suspend waits for the pending update; stock showed its standby picture the same way).
// Nothing else reaches the panel while it sleeps: a commit after the suspend stalls 4 s and fails (2026-10-19).
static int g_display_off;           // atomic: 1 from setPowerMode(OFF) until the next ON (display 0)
static int g_standby_hold;          // atomic: 1 while the vendor's OFF runs after our commit (its own commits are dropped)
static int g_standby_shown;         // atomic: the sleep picture was committed at the last OFF
static int g_wake_gc16;             // atomic: arm one settled GC16 after the first vendor commit following that wake
static pthread_mutex_t g_standby_lock = PTHREAD_MUTEX_INITIALIZER;   // order: g_standby_lock -> g_commit_lock -> g_lock
struct Standby {
    int fd = -1; uint8_t* map = nullptr;   // our ION buffer (cached), allocated once
    int loaded_seq = 0; bool valid = false;
    uint64_t load_ms = 0, commit_ns = 0;
    int commits = 0, last_ret = 0, last_errno = 0, fails = 0;
};
static Standby g_standby;           // under g_standby_lock
#define STANDBY_W 2480
#define STANDBY_H 1860
#define STANDBY_BYTES ((size_t)STANDBY_W * STANDBY_H * 4)
#define PAGE_W STANDBY_H   // the portrait page the app draws: 1860 wide, 2480 tall
#define PAGE_H STANDBY_W
// Time of sleep (Lock & Sleep 0.2.0, module 0.1.48). Android tells apps about the screen going off ~650 ms after
// setPowerMode(OFF) (measured 2026-10-29: OFF 22 ms after "Going to sleep", SCREEN_OFF 650 ms later), so the app
// cannot draw the time into the frame. It leaves a box of the frame empty and writes clock.bin next to it: header,
// glyph table, 8-bit coverage per glyph (box height, page orientation). At OFF the shim writes the local time into
// the box, from the frame's own pixels under it (saved at load), so each sleep starts from a clean box.
#define CLOCK_MAGIC "B1SLPCK1"
#define CLOCK2_MAGIC "B1SLPCK2"
#define CLOCK_MAX_GLYPHS 16
#define CLOCK_FILE_MAX (2u << 20)
struct ClockHdr {
    char magic[8]; uint32_t seq;   // the frame counter this file belongs to
    uint32_t flags;                // bit 0: 24-hour; bit 1: rot 90 (else SurfaceFlinger's ROT_270)
    int32_t off_s, off2_s;         // UTC offset now, and after trans_s (next DST change; 0 = none)
    int64_t trans_s;
    uint32_t fg;                   // text colour, bytes R,G,B,A
    int32_t box_x, box_y, box_w, box_h, x0, nglyph, reserved;   // page px; x0 = pen start (left aligned)
};
struct ClockGlyph { uint8_t ch, pad[3]; int32_t adv_q6, left, w; };   // advance in 1/64 px; bitmap x = pen + left
static_assert(sizeof(ClockHdr) == 64, "clock.bin header");
static_assert(sizeof(ClockGlyph) == 16, "clock.bin glyph");
// "B1SLPCK2" (module 0.1.59, Lock & Sleep 0.3.2): the time gets the same glow + outline as the text before it. Header of
// 72 B = the CK1 fields up to fg, then hc (halo colour, bytes R,G,B,A: the page colour), then box_x/y/w/h (the box
// INCLUDES the halo padding), x0, nglyph, hpad (the padding the app measured, informational), reserved. Glyph table as
// in CK1 (16 B each; `left` is negative by about hpad, `w` = the cell width = advance + 2 * hpad). Then, per glyph and in
// table order, two planes of w * box_h bytes, page-oriented 8-bit alpha: the HALO plane (glow + crisp stroke, one plane,
// halo colour) and the FILL plane (the glyph, text colour). The shim composites ALL halos of the string src-over onto
// the saved frame pixels first (the same arithmetic as the app drawing the glow passes: the app's own glow left of the
// box is continued without a seam), then all fills. The file length must equal the sum exactly.
struct ClockHdr2 {
    char magic[8]; uint32_t seq, flags;
    int32_t off_s, off2_s;
    int64_t trans_s;
    uint32_t fg, hc;
    int32_t box_x, box_y, box_w, box_h, x0, nglyph, hpad, reserved;
};
static_assert(sizeof(ClockHdr2) == 72, "clock.bin v2 header");
struct ClockParsed {               // result of clock_parse: pointers point into the file buffer
    int ver; ClockHdr h; uint32_t hc; int32_t hpad;
    ClockGlyph g[CLOCK_MAX_GLYPHS]; const uint8_t* bits[CLOCK_MAX_GLYPHS]; const uint8_t* hbits[CLOCK_MAX_GLYPHS];
};
struct Clock {
    bool valid = false; ClockParsed p;
    uint8_t* file = nullptr;       // the whole file; p.bits / p.hbits point into it
    uint8_t* bg = nullptr;         // the frame under the box, page order, 4 B/px
    int draws = 0;
};
static Clock g_clock;              // under g_standby_lock

// ---------------------------------------------------------------- helpers

static uint64_t now_ns() {
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + ts.tv_nsec;
}

static int prop_int(const char* name, int def) {
    char v[PROP_VALUE_MAX] = {0};
    if (__system_property_get(name, v) <= 0 || !v[0]) return def;
    return (int)strtol(v, nullptr, 0);
}

static int clampi(int v, int lo, int hi);

// ---------------------------------------------------------------- perf instrumentation (knob perf)
// Where the ~37 ms per panel update goes. Everything here is behind g_perf; the GOT hooks exist only if g_perf_hooks.
// Phases per vendor commit (us): p2pi presentDisplay start -> processImage entry, pi processImage, cmp/cpy memcmp/memcpy
// >= 1 MiB inside processImage, fence sync_wait inside processImage, pi2c processImage return -> hook_mtk_commit entry,
// knobs/cls/ctpick/lock/prep/color/post inside hook_mtk_commit, ioctl the real mtk_commit, commit the whole hook,
// gap between commit starts, e2e presentDisplay start -> real mtk_commit return; vs = EINK_WAIT_VSYNC ioctls.
static int g_perf;                  // 0 off, 1 summary every 60 commits, 2 + one line per commit
static int g_perf_hooks;            // latched at shim_open: memcmp/memcpy/sync_wait GOT hooks installed
// Vendor frame-wait hook (usleep GOT slot, installed always; knobs scroll_wait_ms / wait_ms, -1 = pass-through).
static int g_scroll_wait_ms = -1, g_wait_ms = -1;
static uintptr_t g_hwc_base;                          // load bias of the real HWC (set by got_cb)
static uint64_t g_wt_n, g_wt_req_us, g_wt_slp_us;     // atomics: replaced sleeps, requested us, actually slept us
// GPU shadow mode (EXPERIMENTAL, see the gpush section before hook_mtk_commit). Knobs vendor.debug.hwc.shim.gpu (0 off = default,
// 1 shadow), gpu_var (0 nearest, 1 trilinear, 2 tetra), gpu_every (every Nth colour commit), gpu_cmp (compare every Nth GPU frame,
// 0 never). Read per commit by refresh_knobs (gpu itself always; the other three only while it is non-zero).
static int g_gpu, g_gpu_var, g_gpu_every = 1, g_gpu_cmp = 30;
// GPU live mode (gpu = 2, lab7): gpu_var default 1 (trilinear) when live; gpu_verify N = read-back check of the first N live frames before the kernel gets
// them (default 8, 0 = off); gpu_modes 0 = live only in Fast / Extreme (178 / 179), 1 = also 177 / 180 (smooth 0 or 2 with gpu_post 2, text 0); gpu_selftest N = validated
// self-test frames before arming (default 3). Read by refresh_knobs only while gpu = 2.
static int g_gpu_verify = 8, g_gpu_modes, g_gpu_selftest = 3;
// Round 4 knobs (read with the others, only while gpu is non-zero): gpu_when 1 = GPU job right after the CPU colour pass, before the
// ioctl (default), 0 = after the ioctl; gpu_reps 1..8 draws per job (each timed); gpu_sync 0 glFinish, 1 EGL fence sync + client wait;
// gpu_inval 1 = glInvalidateFramebuffer before each draw (default); gpu_rebind 1 = glEGLImageTargetTexture2DOES on the input every
// frame (stale-texture test); gpu_prio (read at GPU init only) 0 default, 1 EGL_IMG_context_priority HIGH, 2 LOW.
static int g_gpu_when = 1, g_gpu_reps = 1, g_gpu_sync, g_gpu_inval = 1, g_gpu_rebind;
// lab9 knobs (all default 0 = lab8 behaviour). gpu_var 3 = tiled-2D table, 2 hardware-bilinear lookups + manual lerp; 4 = trilinear from 8 texelFetch (exact reference);
// gpu_snap 1 = snapshot-first live frame (blit the client target into a GPU-private texture, validate, retry only the blit, colour pass from the snapshot);
// gpu_fence 1 = live jobs wait on an EGL fence instead of glFinish; gpu_post 1 = placeholder Bayer 8x8 dither to 16 levels after the table lookup (live only); gpu_post 2 (lab10) = the mask dither fused into the lookup pass, for smooth-2 commits only (live only);
// pace_ms N = minimum gap between two scroll commits (CPU or live path; 0 = off); fcp_skip 1 = no page-change sampling (frame_change_pct) while a scroll runs.
static int g_gpu_snap, g_gpu_fence, g_gpu_post, g_pace_ms, g_fcp_skip;
static int g_pf_tid;                // atomic: tid inside real_processImage (0 = none)
// processImage -> the next commit (atomics: the two need not share a thread)
static uint64_t g_pf_pst, g_pf_p2pi_us, g_pf_pi_us, g_pf_pi_end_ns;
// big memcmp / memcpy / sync_wait inside processImage since the last commit (atomics)
static uint64_t g_pf_cmp_ns, g_pf_cmp_n, g_pf_cmp_maxn, g_pf_cpy_ns, g_pf_cpy_n, g_pf_cpy_maxn, g_pf_fence_ns, g_pf_fence_n;
// EINK_WAIT_VSYNC ioctls in the window (atomics: another thread)
static uint64_t g_pf_vs_n, g_pf_vs_ns, g_pf_vs_max_ns;
static uint64_t g_pf_prev_t0;       // commit thread: start of the previous vendor mtk_commit
static uint64_t g_pf_total, g_pf_recommits;   // lifetime counters (atomics)
struct PfStat { uint64_t sum, max; };
struct PfWin {
    uint32_t n, mode, dropped, cmp_n, cpy_n, fence_n, color_n, fail_n, smo_n;
    uint64_t cmp_maxn, cpy_maxn;
    PfStat rows, tscan, tconv, tcpy, smo, gap, e2e, p2pi, pi, cmp, cpy, fence, pi2c, knobs, cls, ctpick, lock, prep, color, te, post, ioctl, commit;
};
static PfWin g_pfw;                 // commit thread (and perf_reset)
// What the last color_apply_inc did (written by it, read by perf_commit; commit thread, the pen path may overwrite it:
// instrumentation only). scan/conv/cpy: thread-summed us of the plain path (read + compare / convert changed rows /
// copy-out rows); rt: rows re-converted by retetra (-1 = no retetra pass), rt_state 0 none 1 done 2 interrupted 3 skipped.
struct PfInc { uint32_t scan_us, conv_us, cpy_us; int nt, text, rt, rt_state; bool force, soft; uint32_t sm_us; int sm; };   // lab10: sm_us = wall time of the smoothing / dither stage incl. its copy-out into the commit buffer, sm = its kind   // force: any forced pass (hard or soft); soft: a soft one (rows restamped, not all converted)
static PfInc g_pfi;
// ct_snap / ct_fp evidence (commit thread; written by color_apply_inc). Per pass (g_snc, read by perf_commit) and per n=60 window (g_snw).
// dist_* = ring sequence distance newest - picked: at pick time and at the end of the (last) read window; nodist = -1 (no ring pick).
struct SnapPass { bool on, ring, valid, reapp; int scans, retries, dpick, dend, distinct; uint32_t scan_us, conv_us; int fp; uint32_t fp_us; };   // fp: -1 not taken, else changed sample rows
static SnapPass g_snc;
struct SnapWin { uint32_t passes, scans, retries, unval, noring, fp_n, fp_changed, reapp_end, d0, d1, d2, d3p, de0, de1, de2, de3p;
                 uint64_t scan_us, conv_us, scan_max, conv_max; };
static SnapWin g_snw;
static uint64_t g_pres_n, g_pres_sig, g_pres_none;   // atomics (HWC thread): presentDisplay calls with ct_fp/perf>=2, fence signalled at return, no fence
static uint64_t g_snl_passes, g_snl_scans, g_snl_retries, g_snl_unval, g_snl_fp_n, g_snl_fp_changed;   // lifetime
static inline uint64_t pf_us(uint64_t from, uint64_t to) { return from && to > from ? (to - from) / 1000 : 0; }
static inline void pf_acc(PfStat& s, uint64_t v) { s.sum += v; if (v > s.max) s.max = v; }
static void perf_reset() {
    g_pfw = PfWin();
    g_pf_prev_t0 = 0;
    __atomic_store_n(&g_pf_pst, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&g_pf_pi_end_ns, 0, __ATOMIC_RELAXED);
}
static void perf_drop() {           // a hook_mtk_commit that went out without committing
    g_pfw.dropped++;
    __atomic_store_n(&g_pf_pst, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&g_pf_pi_end_ns, 0, __ATOMIC_RELAXED);
}
static void perf_pi_enter(uint64_t t) {
    uint64_t pst = __atomic_load_n(&g_ct.last_present_ns, __ATOMIC_RELAXED);
    __atomic_store_n(&g_pf_pst, pst, __ATOMIC_RELAXED);
    __atomic_store_n(&g_pf_p2pi_us, pf_us(pst, t), __ATOMIC_RELAXED);
}
static void perf_pi_leave(uint64_t t1, uint64_t t2) {
    __atomic_store_n(&g_pf_pi_us, pf_us(t1, t2), __ATOMIC_RELAXED);
    __atomic_store_n(&g_pf_pi_end_ns, t2, __ATOMIC_RELAXED);
}
static void perf_big(uint64_t* ns, uint64_t* cnt, uint64_t* maxn, uint64_t dt_ns, uint64_t n) {
    __atomic_fetch_add(ns, dt_ns, __ATOMIC_RELAXED);
    __atomic_fetch_add(cnt, 1, __ATOMIC_RELAXED);
    if (maxn && n > __atomic_load_n(maxn, __ATOMIC_RELAXED)) __atomic_store_n(maxn, n, __ATOMIC_RELAXED);
}
static void perf_vs(uint64_t dt_ns) {
    __atomic_fetch_add(&g_pf_vs_n, 1, __ATOMIC_RELAXED);
    __atomic_fetch_add(&g_pf_vs_ns, dt_ns, __ATOMIC_RELAXED);
    uint64_t m = __atomic_load_n(&g_pf_vs_max_ns, __ATOMIC_RELAXED);
    while (dt_ns > m && !__atomic_compare_exchange_n(&g_pf_vs_max_ns, &m, dt_ns, true, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
}

// One counted vendor commit (hook_mtk_commit, after the unlock). Times are now_ns() stamps: tc0 entry, tc1 after
// refresh_knobs, tp0/tp1 around ct_pick, tl1 lock acquired, tpr1 end of prep, t0/t1 around real_mtk_commit, dt its us.
static void perf_commit(uint64_t tc0, uint64_t tc1, uint64_t tp0, uint64_t tp1, uint64_t tl1, uint64_t tpr1,
                        uint64_t t0, uint64_t t1, uint64_t dt, uint64_t color_us, uint32_t mode, uint64_t te_us, int rows, int copied, int cs) {
    uint64_t tend = now_ns();
    uint64_t pst = __atomic_exchange_n(&g_pf_pst, 0, __ATOMIC_RELAXED);
    if (!pst) pst = __atomic_load_n(&g_ct.last_present_ns, __ATOMIC_RELAXED);
    uint64_t p2pi = __atomic_exchange_n(&g_pf_p2pi_us, 0, __ATOMIC_RELAXED);
    uint64_t pi = __atomic_exchange_n(&g_pf_pi_us, 0, __ATOMIC_RELAXED);
    uint64_t pi_end = __atomic_exchange_n(&g_pf_pi_end_ns, 0, __ATOMIC_RELAXED);
    uint64_t cmp_ns = __atomic_exchange_n(&g_pf_cmp_ns, 0, __ATOMIC_RELAXED), cmp_n = __atomic_exchange_n(&g_pf_cmp_n, 0, __ATOMIC_RELAXED);
    uint64_t cmp_mx = __atomic_exchange_n(&g_pf_cmp_maxn, 0, __ATOMIC_RELAXED);
    uint64_t cpy_ns = __atomic_exchange_n(&g_pf_cpy_ns, 0, __ATOMIC_RELAXED), cpy_n = __atomic_exchange_n(&g_pf_cpy_n, 0, __ATOMIC_RELAXED);
    uint64_t cpy_mx = __atomic_exchange_n(&g_pf_cpy_maxn, 0, __ATOMIC_RELAXED);
    uint64_t fen_ns = __atomic_exchange_n(&g_pf_fence_ns, 0, __ATOMIC_RELAXED), fen_n = __atomic_exchange_n(&g_pf_fence_n, 0, __ATOMIC_RELAXED);
    uint64_t gap = pf_us(g_pf_prev_t0, t0);
    g_pf_prev_t0 = t0;
    uint64_t e2e = pf_us(pst, t1), pi2c = pf_us(pi_end, tc0), knobs = pf_us(tc0, tc1), cls = pf_us(tc1, tp0);
    uint64_t ctpick = pf_us(tp0, tp1), lock = pf_us(tp1, tl1), prep = pf_us(tl1, tpr1);
    uint64_t post = pf_us(tpr1, t0); post = post > color_us ? post - color_us : 0;
    uint64_t commit = pf_us(tc0, tend);
    uint64_t cmp = cmp_ns / 1000, cpy = cpy_ns / 1000, fence = fen_ns / 1000;
    __atomic_fetch_add(&g_pf_total, 1, __ATOMIC_RELAXED);
    // replaced vendor frame waits since the previous commit: requested / slept ms (hook_usleep)
    static uint64_t s_wt_req, s_wt_slp;
    const uint64_t wq = __atomic_load_n(&g_wt_req_us, __ATOMIC_RELAXED), ws = __atomic_load_n(&g_wt_slp_us, __ATOMIC_RELAXED);
    const unsigned wt_req_ms = (unsigned)((wq - s_wt_req) / 1000), wt_slp_ms = (unsigned)((ws - s_wt_slp) / 1000);
    s_wt_req = wq; s_wt_slp = ws;
    if (g_perf >= 2)
        LOGI("perf1 mode=0x%x wait=%u/%u gap=%u e2e=%u p2pi=%u pi=%u cmp=%u(%u,%zu) cpy=%u(%u,%zu) fence=%u(%u) pi2c=%u knobs=%u cls=%u"
             " ctpick=%u lock=%u prep=%u color=%u(%u) te=%u post=%u ioctl=%u commit=%u"
             " rows=%d copied=%d cstate=%s nt=%d full=%d text=%d rt=%d rtstate=%s ts_scan_us=%u ts_conv_us=%u ts_cpy_us=%u soft=%d opt=%d sm=%d sm_us=%u", mode & 0xffff, wt_req_ms, wt_slp_ms, (unsigned)gap, (unsigned)e2e,
             (unsigned)p2pi, (unsigned)pi, (unsigned)cmp, (unsigned)cmp_n, (size_t)cmp_mx, (unsigned)cpy, (unsigned)cpy_n,
             (size_t)cpy_mx, (unsigned)fence, (unsigned)fen_n, (unsigned)pi2c, (unsigned)knobs, (unsigned)cls, (unsigned)ctpick,
             (unsigned)lock, (unsigned)prep, (unsigned)color_us, color_us ? 1u : 0u, (unsigned)te_us, (unsigned)post, (unsigned)dt, (unsigned)commit,
             rows, copied, cs == 1 ? "ok" : cs == 2 ? "fail" : "none", cs ? g_pfi.nt : 0, cs ? (int)g_pfi.force : 0, cs ? g_pfi.text : 0, cs ? g_pfi.rt : -1,
             !cs ? "none" : g_pfi.rt_state == 1 ? "done" : g_pfi.rt_state == 2 ? "interrupted" : g_pfi.rt_state == 3 ? "skipped" : "none",
             cs ? (unsigned)g_pfi.scan_us : 0u, cs ? (unsigned)g_pfi.conv_us : 0u, cs ? (unsigned)g_pfi.cpy_us : 0u,
             cs ? (int)g_pfi.soft : 0, (int)g_opt_pass, cs ? g_pfi.sm : 0, cs ? (unsigned)g_pfi.sm_us : 0u);
    PfWin& w = g_pfw;
    w.n++; w.mode = mode & 0xffff;
    pf_acc(w.gap, gap); pf_acc(w.e2e, e2e); pf_acc(w.p2pi, p2pi); pf_acc(w.pi, pi);
    pf_acc(w.cmp, cmp); w.cmp_n += (uint32_t)cmp_n; if (cmp_mx > w.cmp_maxn) w.cmp_maxn = cmp_mx;
    pf_acc(w.cpy, cpy); w.cpy_n += (uint32_t)cpy_n; if (cpy_mx > w.cpy_maxn) w.cpy_maxn = cpy_mx;
    pf_acc(w.fence, fence); w.fence_n += (uint32_t)fen_n;
    pf_acc(w.pi2c, pi2c); pf_acc(w.knobs, knobs); pf_acc(w.cls, cls); pf_acc(w.ctpick, ctpick); pf_acc(w.lock, lock);
    pf_acc(w.prep, prep); pf_acc(w.color, color_us); pf_acc(w.te, te_us); if (color_us) w.color_n++;
    pf_acc(w.post, post); pf_acc(w.ioctl, dt); pf_acc(w.commit, commit);
    if (cs) { pf_acc(w.rows, (uint64_t)rows); pf_acc(w.tscan, g_pfi.scan_us); pf_acc(w.tconv, g_pfi.conv_us); pf_acc(w.tcpy, g_pfi.cpy_us); if (g_pfi.sm) { pf_acc(w.smo, g_pfi.sm_us); w.smo_n++; } }
    if (cs == 2) w.fail_n++;
    if (g_perf >= 2 && cs == 1 && g_snc.on)
        LOGI("perf1 ctsnap scans=%d retries=%d valid=%d ring=%d reapp=%d dist_pick=%d dist_end=%d distinct=%d scan_wall_us=%u conv_wall_us=%u",
             g_snc.scans, g_snc.retries, (int)g_snc.valid, (int)g_snc.ring, (int)g_snc.reapp, g_snc.dpick, g_snc.dend, g_snc.distinct,
             (unsigned)g_snc.scan_us, (unsigned)g_snc.conv_us);
    if (w.n < 60) return;
    uint64_t vn = __atomic_exchange_n(&g_pf_vs_n, 0, __ATOMIC_RELAXED), vs = __atomic_exchange_n(&g_pf_vs_ns, 0, __ATOMIC_RELAXED);
    uint64_t vm = __atomic_exchange_n(&g_pf_vs_max_ns, 0, __ATOMIC_RELAXED);
    const uint64_t n = w.n;
    // replaced vendor frame waits in this window: count / requested ms / slept ms
    static uint64_t s_wn, s_wq, s_ws;
    const uint64_t wn = __atomic_load_n(&g_wt_n, __ATOMIC_RELAXED), wq2 = __atomic_load_n(&g_wt_req_us, __ATOMIC_RELAXED), ws2 = __atomic_load_n(&g_wt_slp_us, __ATOMIC_RELAXED);
#define PFA(s) (unsigned)((s).sum / n), (unsigned)(s).max
    LOGI("perf n=60 mode=0x%x gap=%u/%u e2e=%u/%u p2pi=%u/%u pi=%u/%u cmp=%u/%u(%u,%zu) cpy=%u/%u(%u,%zu) fence=%u/%u(%u)"
         " pi2c=%u/%u knobs=%u/%u cls=%u/%u ctpick=%u/%u lock=%u/%u prep=%u/%u color=%u/%u(%u) te=%u/%u post=%u/%u ioctl=%u/%u"
         " commit=%u/%u vs=%u/%u(%u) wait=%u/%u/%u dropped=%u rows=%u/%u(over %u colour commits, %u failed) ts_scan_us=%u/%u ts_conv_us=%u/%u ts_cpy_us=%u/%u smooth_us=%u/%u(over %u smoothed commits)", w.mode, PFA(w.gap), PFA(w.e2e), PFA(w.p2pi), PFA(w.pi), PFA(w.cmp),
         (unsigned)w.cmp_n, (size_t)w.cmp_maxn, PFA(w.cpy), (unsigned)w.cpy_n, (size_t)w.cpy_maxn, PFA(w.fence),
         (unsigned)w.fence_n, PFA(w.pi2c), PFA(w.knobs), PFA(w.cls), PFA(w.ctpick), PFA(w.lock), PFA(w.prep), PFA(w.color),
         (unsigned)w.color_n, PFA(w.te), PFA(w.post), PFA(w.ioctl), PFA(w.commit),
         (unsigned)(vn ? vs / vn / 1000 : 0), (unsigned)(vm / 1000), (unsigned)vn, (unsigned)(wn - s_wn), (unsigned)((wq2 - s_wq) / 1000), (unsigned)((ws2 - s_ws) / 1000), (unsigned)w.dropped,
         (unsigned)(w.rows.sum / (w.color_n ? w.color_n : 1)), (unsigned)w.rows.max, (unsigned)w.color_n, (unsigned)w.fail_n,
         (unsigned)(w.tscan.sum / (w.color_n ? w.color_n : 1)), (unsigned)w.tscan.max, (unsigned)(w.tconv.sum / (w.color_n ? w.color_n : 1)),
         (unsigned)w.tconv.max, (unsigned)(w.tcpy.sum / (w.color_n ? w.color_n : 1)), (unsigned)w.tcpy.max,
         (unsigned)(w.smo.sum / (w.smo_n ? w.smo_n : 1)), (unsigned)w.smo.max, (unsigned)w.smo_n);
#undef PFA
    if (g_ct_snap || g_ct_fp > 0) {   // ct_snap / ct_fp window: passes, scans (incl. retries), unvalidated, wall times (mean/max us), distances, fingerprint check
        const SnapWin& q = g_snw; const uint32_t pn = q.passes ? q.passes : 1;
        LOGI("perf ctsnap n=60 ct_snap=%d ct_fp=%d passes=%u scans=%u retries=%u unvalidated=%u noring=%u reapp_end=%u scan_us=%u/%u conv_us=%u/%u"
             " dist_pick(0/1/2/3+)=%u/%u/%u/%u dist_end(0/1/2/3+)=%u/%u/%u/%u fp_checked=%u fp_changed=%u present_fence_lifetime(n/signalled_at_return/none)=%" PRIu64 "/%" PRIu64 "/%" PRIu64
             " [lifetime passes=%" PRIu64 " scans=%" PRIu64 " retries=%" PRIu64 " unvalidated=%" PRIu64 " fp=%" PRIu64 "/%" PRIu64 " changed]",
             g_ct_snap, g_ct_fp, q.passes, q.scans, q.retries, q.unval, q.noring, q.reapp_end, (unsigned)(q.scan_us / pn), (unsigned)q.scan_max,
             (unsigned)(q.conv_us / pn), (unsigned)q.conv_max, q.d0, q.d1, q.d2, q.d3p, q.de0, q.de1, q.de2, q.de3p, q.fp_n, q.fp_changed,
             __atomic_load_n(&g_pres_n, __ATOMIC_RELAXED), __atomic_load_n(&g_pres_sig, __ATOMIC_RELAXED), __atomic_load_n(&g_pres_none, __ATOMIC_RELAXED),
             g_snl_passes, g_snl_scans, g_snl_retries, g_snl_unval, g_snl_fp_n, g_snl_fp_changed);
        g_snw = SnapWin();
    }
    s_wn = wn; s_wq = wq2; s_ws = ws2;
    w = PfWin();
}

static void pixel_interp_poll() {
    const int v = prop_int("vendor.debug.hwc.shim.pixel_interp", 0);
    __atomic_store_n(&g_pixel_interp, (v == 1 || v == 2) ? v : 0, __ATOMIC_RELAXED);
    __atomic_store_n(&g_ink_mode, prop_int("vendor.debug.hwc.shim.ink", 0) == 1, __ATOMIC_RELAXED);
}

static void refresh_knobs() {
    pixel_interp_poll();
    g_log = prop_int("vendor.debug.hwc.shim.log", 1);
    {
        int pf = prop_int("vendor.debug.hwc.shim.perf", 0);
        if (pf != 0 && g_perf == 0) perf_reset();   // a fresh window when it is switched on
        g_perf = pf;
    }
    {
        int a = prop_int("vendor.debug.hwc.shim.scroll_wait_ms", -1), b = prop_int("vendor.debug.hwc.shim.wait_ms", -1);
        __atomic_store_n(&g_scroll_wait_ms, a > 1000 ? 1000 : a < 0 ? -1 : a, __ATOMIC_RELAXED);
        __atomic_store_n(&g_wait_ms, b > 1000 ? 1000 : b < 0 ? -1 : b, __ATOMIC_RELAXED);
    }
    g_refresh_mode = prop_int("vendor.debug.hwc.shim.refresh_mode", -1);
    g_commit_stride = prop_int("vendor.debug.hwc.shim.commit_stride", 0);
    g_commit_height = prop_int("vendor.debug.hwc.shim.commit_height", 0);
    g_commit_format = prop_int("vendor.debug.hwc.shim.commit_format", -1);
    g_commit_mode   = prop_int("vendor.debug.hwc.shim.commit_mode", -1);
    g_commit_use_ct = prop_int("vendor.debug.hwc.shim.commit_use_ct", 1);
    g_ct_src = prop_int("vendor.debug.hwc.shim.ct_src", 0);
    g_ct_snap = prop_int("vendor.debug.hwc.shim.ct_snap", 0) != 0;
    g_opt = prop_int("vendor.debug.hwc.shim.opt", 1) != 0;
    g_ct_fp = prop_int("vendor.debug.hwc.shim.ct_fp", 0);
    if (g_ct_fp < 0) g_ct_fp = 0;
    g_color_enable = prop_int("vendor.debug.hwc.shim.color", 1);
    g_color_threads = prop_int("vendor.debug.hwc.shim.color_threads", 4);
    g_cp_want.sat  = prop_int("vendor.xrz.global_color_enhance", 0);
    g_cp_want.con  = prop_int("vendor.xrz.global_contrast", 0);
    g_cp_want.bri  = prop_int("vendor.xrz.global_brightness_level", 0);
    g_cp_want.mode = prop_int("vendor.xrz.global_color_mode", 0);
    g_cp_want.lb   = clampi(prop_int("vendor.debug.hwc.shim.level_black", 0), 0, 128);
    g_cp_want.lw   = clampi(prop_int("vendor.debug.hwc.shim.level_white", 0), 0, 128);
    g_cp_want.oks  = clampi(prop_int("vendor.debug.hwc.shim.ok_sat", 0), -100, 300);
    g_cp_want.okn  = clampi(prop_int("vendor.debug.hwc.shim.ok_neutral", 20), 0, 100);
    g_cp_want.tone = clampi(prop_int("vendor.debug.hwc.shim.tone", 0), -100, 100);
    g_cp_want.lut  = clampi(prop_int("vendor.debug.hwc.shim.lut", -1), -1, 1);
    g_cp_want.cal  = clampi(prop_int("vendor.debug.hwc.shim.cal", 0), 0, 1000000);
    g_cp_want.gamut = clampi(prop_int("vendor.debug.hwc.shim.gamut", 0), 0, 1);
    g_cp_want.lint = clampi(prop_int("vendor.debug.hwc.shim.lut_interp", 0), 0, 1);
    g_cp_want.conb6 = clampi(prop_int("vendor.debug.hwc.shim.con_b6", 0), 0, 1);
    g_cp_want.gscan = clampi(prop_int("vendor.debug.hwc.shim.gamut_scan", 1), 0, 1);   // 0.1.65: 1 = first-exit search in gamut_cmax (default), 0 = the old bisection
    g_smooth = prop_int("vendor.debug.hwc.shim.smooth", 0);
    if (g_smooth > 2) g_smooth = 1;   // lab10: 2 = mask dither; any other positive value stays the lab9 meaning (Floyd-Steinberg)
    g_pace_ms = clampi(prop_int("vendor.debug.hwc.shim.pace_ms", 0), 0, 100);
    g_fcp_skip = clampi(prop_int("vendor.debug.hwc.shim.fcp_skip", 0), 0, 1);
    g_gpu = prop_int("vendor.debug.hwc.shim.gpu", 0);
    if (g_gpu) {
        g_gpu_var = clampi(prop_int("vendor.debug.hwc.shim.gpu_var", g_gpu == 2 ? 1 : 0), 0, 4);
        g_gpu_every = clampi(prop_int("vendor.debug.hwc.shim.gpu_every", 1), 1, 100000);
        g_gpu_cmp = clampi(prop_int("vendor.debug.hwc.shim.gpu_cmp", 30), 0, 100000);
        g_gpu_when = clampi(prop_int("vendor.debug.hwc.shim.gpu_when", 1), 0, 1);
        g_gpu_reps = clampi(prop_int("vendor.debug.hwc.shim.gpu_reps", 1), 1, 8);
        g_gpu_sync = clampi(prop_int("vendor.debug.hwc.shim.gpu_sync", 0), 0, 1);
        g_gpu_inval = clampi(prop_int("vendor.debug.hwc.shim.gpu_inval", 1), 0, 1);
        g_gpu_rebind = clampi(prop_int("vendor.debug.hwc.shim.gpu_rebind", 0), 0, 1);
        g_gpu_snap = clampi(prop_int("vendor.debug.hwc.shim.gpu_snap", 0), 0, 1);
        g_gpu_fence = clampi(prop_int("vendor.debug.hwc.shim.gpu_fence", 0), 0, 1);
        g_gpu_post = clampi(prop_int("vendor.debug.hwc.shim.gpu_post", 0), 0, 2);   // lab10: 2 = fused mask dither (Regal / HD, smooth 2)
        if (g_gpu == 2) {
            g_gpu_verify = clampi(prop_int("vendor.debug.hwc.shim.gpu_verify", 8), 0, 100000);
            g_gpu_modes = clampi(prop_int("vendor.debug.hwc.shim.gpu_modes", 0), 0, 1);
            g_gpu_selftest = clampi(prop_int("vendor.debug.hwc.shim.gpu_selftest", 3), 1, 10);
            g_ct_snap = 1;   // live: the pick never takes a re-appeared buffer (the CPU fallback passes use the validated two-phase pass too)
        }
    }
    g_text = clampi(prop_int("vendor.debug.hwc.shim.text", 0), 0, 100);
    g_fast_dither = clampi(prop_int("vendor.debug.hwc.shim.fast_dither", -1), -1, 8);
    g_gc16_prep = prop_int("vendor.debug.hwc.shim.gc16_prep", 0);
    g_clean_freq = prop_int("vendor.xrz.clean_frequency", 0);
    g_check_commit = prop_int("vendor.xrz.check_commit", 0);
    g_auto_gc16 = prop_int("vendor.debug.hwc.shim.auto_gc16", 1);
    g_page_min_pct = prop_int("vendor.debug.hwc.shim.page_min_pct", 40);
    g_boot_damage = prop_int("vendor.debug.hwc.shim.boot_damage", 0);
    g_global_mode = prop_int("vendor.xrz.global_refresh_mode", 0);
    g_force_regal = prop_int("vendor.debug.hwc.shim.force_regal", 1);
    g_vivid_fast = prop_int("vendor.debug.hwc.shim.vivid_fast", 0);
    g_scroll_mode = prop_int("vendor.debug.hwc.shim.scroll", 178);
    g_scroll_clean = prop_int("vendor.debug.hwc.shim.scroll_clean", 1);
    g_nav_mode = prop_int("vendor.debug.hwc.shim.nav_mode", 178);
    g_ime_mode = prop_int("vendor.debug.hwc.shim.ime_mode", 178);
    g_ime_swipe_mode = prop_int("vendor.debug.hwc.shim.ime_swipe_mode", 0x10);
    g_ime_swipe_gap = clampi(prop_int("vendor.debug.hwc.shim.ime_swipe_gap_ms", 150), 20, 1000);
    g_ime_clean_ms = clampi(prop_int("vendor.debug.hwc.shim.ime_clean_ms", 1500), 0, 10000);
    g_ime_rest_ms = clampi(prop_int("vendor.debug.hwc.shim.ime_rest_ms", 150), 30, 2000);
    {
        char v[PROP_VALUE_MAX] = {0};
        int l = 0, t = 0, r = 0, b = 0, rot = -1;
        bool ok = __system_property_get("vendor.debug.hwc.shim.ime_rect", v) > 0
                  && sscanf(v, "%d,%d,%d,%d,%d", &l, &t, &r, &b, &rot) == 5 && rot == 0 && r > l && b > t;
        pthread_mutex_lock(&g_ime_lock);
        g_ime_ok = ok; g_ime_l = l; g_ime_t = t; g_ime_r = r; g_ime_b = b;
        pthread_mutex_unlock(&g_ime_lock);
    }
    g_video_mode = prop_int("vendor.debug.hwc.shim.video_mode", 179);
    if (g_cp_want.sat < 0) g_cp_want.sat = 0; if (g_cp_want.sat > 100) g_cp_want.sat = 100;
    if (g_cp_want.con < 0) g_cp_want.con = 0; if (g_cp_want.con > 100) g_cp_want.con = 100;
    if (g_cp_want.bri < 0) g_cp_want.bri = 0; if (g_cp_want.bri > 100) g_cp_want.bri = 100;
    int p = prop_int("vendor.debug.hwc.shim.preview", 0);
    if (p > 0) {
        g_preview_budget = p;
        __system_property_set("vendor.debug.hwc.shim.preview", "0");  // one-shot; may be denied, harmless
    }
}

// Log the first `burst` events, then every `every`th.
struct Limiter { uint64_t n; uint32_t burst, every; };
static bool lim(Limiter& l) {
    uint64_t n = __atomic_fetch_add(&l.n, 1, __ATOMIC_RELAXED);
    if (g_log >= 2) return true;
    return n < l.burst || (n % l.every) == 0;
}

// Text enhancement strength for a commit in e-ink mode `mode` (low 16 bits): the knob in the 16-level modes (HD 177,
// Regal 180, GC16 4: a full refresh must show the same page as the 177 commits around it), else 0. The pass
// converts a frame with one strength; a change of it converts every row again (color_apply_inc).
static int text_mode(uint32_t mode) {
    uint32_t m = mode & 0xffff;
    return (g_text > 0 && g_color_enable && (m == 177 || m == 180 || m == 4)) ? g_text : 0;
}

// ---------------------------------------------------------------- colour pipeline
// CPU port of Bigme's SurfaceFlinger "process shader" (stock B1051C_R_4.9.0, recovered verbatim from
// /system/bin/surfaceflinger): contrast and brightness gamma curves, the HSL "vivid" stretch, then the
// 3D LUT g_c001 (g_c002 in colour mode 2 = Comic, which also skips the curves). Same props as stock:
//   vendor.debug.hwc.shim.auto_gc16 1 (default): every vendor.xrz.clean_frequency-th page turn becomes GC16
//   vendor.xrz.global_color_enhance  vivid / saturation 0-100
//   vendor.xrz.global_contrast       contrast 0-100
//   vendor.xrz.global_brightness_level  colour brightness 0-100
//   vendor.xrz.global_color_mode     0 default, 1 magazine, 2 comic, 3 video, 4 custom
// Source = SF's client target (always freshly rendered), destination = the HWC's own buffer for this
// commit, so the effect can never be applied twice. All zero -> off (plain client-target commit).
// Knobs: vendor.debug.hwc.shim.color (0 = off), vendor.debug.hwc.shim.color_threads (1-8, default 4).
// The stock "dither" shader is SF's dim-layer path (colour * ditherAlpha + <1/512 noise); AOSP's own
// dimming already produces the same result, so there is nothing to port for it here.

static uint32_t* g_ctab;          // 64^3 lattice -> output pixel (memory order R,G,B,A), used when vivid > 0
static uint32_t  g_c1d[256];      // exact 8-bit curve (contrast/brightness only)
static bool      g_use3d;
static uint8_t   g_q6[256];       // 8-bit value -> nearest 6-bit lattice index

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static float clampf01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

static bool color_3d(const ColorParams& p) { return p.sat > 0 || p.oks != 0 || p.tone != 0 || p.lut == 1 || p.cal > 0 || (p.conb6 && p.con > 0 && p.mode != 2); }

static bool color_active() {
    const ColorParams& p = g_cp_eff;
    return g_color_enable && (color_3d(p) || (p.mode != 2 && (p.con > 0 || p.bri > 0)) || p.lb > 0 || p.lw > 0);
}

// The parameters for a commit in e-ink mode `mode` (low 16 bits of drm_eink_update.mode): the 3D stages (vivid,
// OKLCh, tone, LUT) stay off in the fast modes unless vivid_fast is set; levels and the 1D curves stay.
// Fast 0xb2, Extreme 0xb3, A2 0x10, DU 0x2 (HWC-COMMIT-POLICY.md).
// HD 256 smoothing applies to the 16-level modes the apps run in: HD 177 and Regal 180 (smooth knob).
// lab10: returns the kind: 0 none, 1 Floyd-Steinberg (stock-like), 2 CFA-aware mask dither (stateless; same modes, same pipeline point).
static int smooth_mode(uint32_t mode) {
    uint32_t m = mode & 0xffff;
    return (g_smooth > 0 && g_color_enable && (m == 177 || m == 180)) ? g_smooth : 0;
}

static void color_select(uint32_t mode) {
    ColorParams p = g_cp_want;
    uint32_t m = mode & 0xffff;
    if (!g_vivid_fast && (m == 178 || m == 179 || m == 0x10 || m == 0x2)) { p.sat = 0; p.oks = 0; p.tone = 0; p.cal = 0; p.gamut = 0; p.lint = 0; if (p.lut == 1) p.lut = -1; }
    if (p.gamut == 0 || p.oks == 0) p.gscan = 0;   // the knob only matters with the G4 stage: no table rebuild for nothing
    g_cp_eff = p;
}

// ---- OKLab (Björn Ottosson, 2020), for the saturation and tone stages ---------------------------------------
static float srgb_lin(float c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
static float srgb_enc(float l) { return l <= 0.0031308f ? 12.92f * l : 1.055f * powf(l, 1.0f / 2.4f) - 0.055f; }
static void oklab_from_srgb(const float c[3], float lab[3]) {
    float r = srgb_lin(c[0]), g = srgb_lin(c[1]), b = srgb_lin(c[2]);
    float l = cbrtf(0.4122214708f * r + 0.5363325363f * g + 0.0514459929f * b);
    float m = cbrtf(0.2119034982f * r + 0.6806995451f * g + 0.1073969566f * b);
    float s = cbrtf(0.0883024619f * r + 0.2817188376f * g + 0.6299787005f * b);
    lab[0] = 0.2104542553f * l + 0.7936177850f * m - 0.0040720468f * s;
    lab[1] = 1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s;
    lab[2] = 0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s;
}
static void srgb_from_oklab(const float lab[3], float c[3]) {
    float l = lab[0] + 0.3963377774f * lab[1] + 0.2158037573f * lab[2];
    float m = lab[0] - 0.1055613458f * lab[1] - 0.0638541728f * lab[2];
    float s = lab[0] - 0.0894841775f * lab[1] - 1.2914855480f * lab[2];
    l = l * l * l; m = m * m * m; s = s * s * s;
    float r = +4.0767416621f * l - 3.3077115913f * m + 0.2309699292f * s;
    float g = -1.2684380046f * l + 2.6097574011f * m - 0.3413193965f * s;
    float b = -0.0041960863f * l - 0.7034186147f * m + 1.7076147010f * s;
    c[0] = clampf01(srgb_enc(clampf01(r))); c[1] = clampf01(srgb_enc(clampf01(g))); c[2] = clampf01(srgb_enc(clampf01(b)));
}

// ---- stock 3D LUTs g_c001 / g_c002, loaded at run time -------------------------------------------------------
// 2 x 512*512*3 bytes, top-down RGB (the stock 512x512 32-bpp BMPs without the header, rows flipped, alpha dropped),
// 64x64x64 cube as 8x8 tiles of 64x64. Not part of the shim binary: /data/vendor/b1051c/color/g_c001.rgb / g_c002.rgb
// are copied there from the user's own firmware (module post-fs-data.sh). A file with the wrong size or SHA-256 is
// treated like a missing one (the stock-LUT stage is skipped, one warning); nothing here can crash the composer.
#define LUT_BYTES ((size_t)512 * 512 * 3)
static const char* const kLutPath[2] = {"/data/vendor/b1051c/color/g_c001.rgb", "/data/vendor/b1051c/color/g_c002.rgb"};
static const uint8_t kLutSha[2][32] = {   // SHA-256 of the layout above, firmware B1051C_R_4.9.0
    {0xb6,0x18,0x74,0x9f,0xb4,0x4c,0x40,0xec,0x6c,0x38,0x90,0x55,0x98,0x7e,0x7f,0x84,0x01,0x72,0x0c,0x90,0x2b,0xbc,0xda,0xd4,0xdb,0x5c,0x41,0x34,0x3d,0xfa,0x8a,0x8f},
    {0xe7,0x1c,0x4c,0x8f,0xc3,0x4b,0x66,0xa4,0x1f,0x31,0x23,0xe5,0x3c,0xd3,0x32,0xa8,0x6a,0x1c,0xe1,0x77,0x08,0x9d,0x39,0xae,0x16,0x14,0x80,0x87,0x41,0xa3,0x7e,0xbb}};
static uint8_t* g_lut_buf;                // 2 * LUT_BYTES, allocated at the first load
static const uint8_t* g_lut_c1;           // NULL = not loaded (stage skipped)
static const uint8_t* g_lut_c2;
static uint64_t g_lut_try_ns;             // last attempt (monotonic); 0 = never
static int g_lut_logged;                  // bit 0 / 1: file 0 / 1 failure already logged

static void lut_sha256(const uint8_t* d, size_t n, uint8_t out[32]) {
    static const uint32_t K[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,
        0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,
        0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,
        0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    uint32_t h[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    auto rotr = [](uint32_t x, int k) { return (x >> k) | (x << (32 - k)); };
    auto block = [&](const uint8_t* b) {
        uint32_t w[64];
        for (int i = 0; i < 16; i++) w[i] = (uint32_t)b[4*i] << 24 | (uint32_t)b[4*i+1] << 16 | (uint32_t)b[4*i+2] << 8 | b[4*i+3];
        for (int i = 16; i < 64; i++) {
            uint32_t s0 = rotr(w[i-15], 7) ^ rotr(w[i-15], 18) ^ (w[i-15] >> 3), s1 = rotr(w[i-2], 17) ^ rotr(w[i-2], 19) ^ (w[i-2] >> 10);
            w[i] = w[i-16] + s0 + w[i-7] + s1;
        }
        uint32_t a = h[0], bb = h[1], c = h[2], dd = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; i++) {
            uint32_t t1 = hh + (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
            uint32_t t2 = (rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)) + ((a & bb) ^ (a & c) ^ (bb & c));
            hh = g; g = f; f = e; e = dd + t1; dd = c; c = bb; bb = a; a = t1 + t2;
        }
        h[0] += a; h[1] += bb; h[2] += c; h[3] += dd; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    };
    size_t full = n / 64;
    for (size_t i = 0; i < full; i++) block(d + 64 * i);
    uint8_t tail[128]; size_t rem = n - full * 64;
    memcpy(tail, d + full * 64, rem); tail[rem] = 0x80;
    size_t tl = rem < 56 ? 64 : 128;
    memset(tail + rem + 1, 0, tl - rem - 1);
    uint64_t bits = (uint64_t)n * 8;
    for (int i = 0; i < 8; i++) tail[tl - 1 - i] = (uint8_t)(bits >> (8 * i));
    for (size_t i = 0; i < tl; i += 64) block(tail + i);
    for (int i = 0; i < 8; i++) { out[4*i] = (uint8_t)(h[i] >> 24); out[4*i+1] = (uint8_t)(h[i] >> 16); out[4*i+2] = (uint8_t)(h[i] >> 8); out[4*i+3] = (uint8_t)h[i]; }
}

// Load (or retry, at most every 10 s) the LUT files. Returns true when the set of usable LUTs changed. Called from
// build_tables only (under g_map_lock, before any worker reads g_lut_c1/2).
static bool lut_load() {
    uint64_t t = now_ns();
    if (g_lut_c1 && g_lut_c2) return false;
    if (g_lut_try_ns && t - g_lut_try_ns < 10000000000ull) return false;
    g_lut_try_ns = t ? t : 1;
    if (!g_lut_buf) g_lut_buf = (uint8_t*)malloc(2 * LUT_BYTES);
    if (!g_lut_buf) return false;
    bool changed = false;
    for (int i = 0; i < 2; i++) {
        const uint8_t*& slot = i ? g_lut_c2 : g_lut_c1;
        if (slot) continue;
        uint8_t* dst = g_lut_buf + (size_t)i * LUT_BYTES;
        const char* why = nullptr;
        struct stat st; memset(&st, 0, sizeof(st));
        int fd = open(kLutPath[i], O_RDONLY | O_CLOEXEC);
        if (fd < 0) why = strerror(errno);
        else if (fstat(fd, &st) != 0 || (size_t)st.st_size != LUT_BYTES) why = "wrong size";
        else {
            size_t got = 0;
            while (got < LUT_BYTES) { ssize_t n = read(fd, dst + got, LUT_BYTES - got); if (n <= 0) break; got += (size_t)n; }
            if (got != LUT_BYTES) why = "short read";
            else {
                uint8_t sum[32]; lut_sha256(dst, LUT_BYTES, sum);
                if (memcmp(sum, kLutSha[i], 32) != 0) why = "SHA-256 mismatch (not the stock B1051C_R_4.9.0 table)";
            }
        }
        if (fd >= 0) close(fd);
        if (why) {
            if (!(g_lut_logged & (1 << i))) { LOGW("lut: %s not loaded (%s, %lld B): stock-LUT stage skipped", kLutPath[i], why, (long long)st.st_size); g_lut_logged |= 1 << i; }
            continue;
        }
        slot = dst; changed = true; g_lut_logged &= ~(1 << i);
        LOGI("lut: %s loaded", kLutPath[i]);
    }
    return changed;
}
static inline bool lut_wanted(const ColorParams& p) { return p.lut == 1 || (p.lut == -1 && p.sat > 0); }

// lutMap(): 64x64x64 cube laid out as 8x8 tiles of 64x64 (blue selects the tile), nearest sample in
// red/green (Skia image-shader eval, no filtering) and a linear mix between the two blue tiles.
static void lut_map(const uint8_t* lut, float c[3]) {
    float blue = c[2] * 63.0f, bf = floorf(blue), bc = ceilf(blue);
    int q1y = (int)floorf(bf / 8.0f), q1x = (int)bf - q1y * 8;
    int q2y = (int)floorf(bc / 8.0f), q2x = (int)bc - q2y * 8;
    float tx = 63.0f * c[0], ty = 63.0f * c[1];
    int x1 = clampi((int)(q1x * 64 + tx), 0, 511), y1 = clampi((int)(q1y * 64 + ty), 0, 511);
    int x2 = clampi((int)(q2x * 64 + tx), 0, 511), y2 = clampi((int)(q2y * 64 + ty), 0, 511);
    const uint8_t* a = lut + ((size_t)y1 * 512 + x1) * 3;
    const uint8_t* b = lut + ((size_t)y2 * 512 + x2) * 3;
    float f = blue - bf;
    for (int k = 0; k < 3; k++) c[k] = clampf01((a[k] + (b[k] - a[k]) * f) / 255.0f);
}

// lut_interp = 1: tetrahedral interpolation over the 64^3 cube (same layout as lut_map reads), in double.
// Channels within 1e-6 of 0 or 1 are snapped first (c = 1 arrives as 0.99999994 from the float chain and would
// otherwise land in cell 62). A pure gray input stays gray when the cube diagonal is.
static void lut_map_tetra(const uint8_t* lut, float c[3]) {
    for (int k = 0; k < 3; k++) { if (!(c[k] > 1e-6f)) c[k] = 0.0f; else if (c[k] >= 1.0f - 1e-6f) c[k] = 1.0f; }   // NaN -> 0
    int i[3]; double f[3];
    for (int k = 0; k < 3; k++) {
        double x = (double)c[k] * 63.0;
        x = !(x > 0.0) ? 0.0 : (x > 63.0 ? 63.0 : x);   // NaN -> 0; so 0 <= i <= 62 and every cube index stays in 0..63
        i[k] = (int)floor(x); if (i[k] > 62) i[k] = 62;
        f[k] = x - i[k];
    }
    auto at = [&](int dr, int dg, int db, int k) -> double {
        int r = i[0] + dr, g = i[1] + dg, b = i[2] + db;
        return (double)lut[((size_t)((b >> 3) * 64 + g) * 512 + (b & 7) * 64 + r) * 3 + k];
    };
    double fr = f[0], fg = f[1], fb = f[2];
    int p1[3], p2[3]; double w1, w2, w3;   // path 000 -> p1 -> p2 -> 111, weights by the sorted fractions
    if (fr >= fg && fg >= fb)      { p1[0]=1; p1[1]=0; p1[2]=0; p2[0]=1; p2[1]=1; p2[2]=0; w1=fr; w2=fg; w3=fb; }
    else if (fr >= fb && fb > fg)  { p1[0]=1; p1[1]=0; p1[2]=0; p2[0]=1; p2[1]=0; p2[2]=1; w1=fr; w2=fb; w3=fg; }
    else if (fb > fr && fr >= fg)  { p1[0]=0; p1[1]=0; p1[2]=1; p2[0]=1; p2[1]=0; p2[2]=1; w1=fb; w2=fr; w3=fg; }
    else if (fg > fr && fr >= fb)  { p1[0]=0; p1[1]=1; p1[2]=0; p2[0]=1; p2[1]=1; p2[2]=0; w1=fg; w2=fr; w3=fb; }
    else if (fg >= fb && fb > fr)  { p1[0]=0; p1[1]=1; p1[2]=0; p2[0]=0; p2[1]=1; p2[2]=1; w1=fg; w2=fb; w3=fr; }
    else                           { p1[0]=0; p1[1]=0; p1[2]=1; p2[0]=0; p2[1]=1; p2[2]=1; w1=fb; w2=fg; w3=fr; }
    for (int k = 0; k < 3; k++) {
        double c0 = at(0, 0, 0, k), a = at(p1[0], p1[1], p1[2], k), b = at(p2[0], p2[1], p2[2], k), c7 = at(1, 1, 1, k);
        double v = c0 + w1 * (a - c0) + w2 * (b - a) + w3 * (c7 - b);
        v /= 255.0;
        c[k] = (float)(!(v > 0.0) ? 0.0 : (v > 1.0 ? 1.0 : v));
    }
}

// gamut = 1 ("G4"): OKLCh chroma stage with a gamut-aware overflow. Chroma is scaled as before (C * f), but a colour
// that leaves the sRGB cube is handled per how far out it is, x = C_req / Cmax(L, h): up to kGamutBlendA the usual
// per-channel clamp (round trip through sRGB), beyond kGamutBlendB a hue- and lightness-preserving soft knee on the
// chroma (Cmax * knee(x), linear up to kGamutKnee, then tanh toward Cmax), in between a smoothstep blend in OKLab.
// kGamutBlendA/B = 120 / 150 %. Table-build time only; the boundary search runs just for colours that overshoot.
static const double kGamutKnee = 0.75, kGamutBlendA = 1.2, kGamutBlendB = 1.5;

// u* = per-unit-chroma offsets of the cone responses at one hue, so a probe at chroma C is three multiply-adds
struct GamutDir { double L, ul, um, us; };
static GamutDir gamut_dir(double L, double ca, double sa) {
    return {L, 0.3963377774 * ca + 0.2158037573 * sa, -0.1055613458 * ca - 0.0638541728 * sa, -0.0894841775 * ca - 1.2914855480 * sa};
}
static bool gamut_inside(const GamutDir& d, double C) {
    double l = d.L + C * d.ul, m = d.L + C * d.um, s = d.L + C * d.us;
    l = l * l * l; m = m * m * m; s = s * s * s;
    double r = 4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s;
    if (!(r >= -1e-9 && r <= 1 + 1e-9)) return false;
    double g = -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s;
    if (!(g >= -1e-9 && g <= 1 + 1e-9)) return false;
    double b = -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s;
    return b >= -1e-9 && b <= 1 + 1e-9;
}

// signed distance of the probe from the cube: max over the six channel bounds, <= 0 exactly when gamut_inside() is true
static double gamut_f(const GamutDir& d, double C) {
    double l = d.L + C * d.ul, m = d.L + C * d.um, s = d.L + C * d.us;
    l = l * l * l; m = m * m * m; s = s * s * s;
    double r = 4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s;
    double g = -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s;
    double b = -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s;
    double f = fmax(-r, r - 1.0);
    f = fmax(f, fmax(-g, g - 1.0));
    f = fmax(f, fmax(-b, b - 1.0));
    return f - 1e-9;
}

// Largest chroma inside the cube at lightness L and hue d, searched from [0, 0.4] (bisection, as before). The result
// only ever grows from below, so the search stops as soon as it is >= `enough` (the caller then knows Creq / Cmax is
// small enough that the exact value is not needed). The cube is not convex in chroma for blues (a ray can graze or
// re-enter the cube): do not probe Creq itself, and do not bracket from a neighbouring lattice point (tried: wrong
// crossing at the blue cusp, up to 120 LSB). The first kGamutCoarse halvings (and more for dark rays, whose Cmax is
// tiny) run unchanged and so pick the same crossing as the full 28-step bisection; the bracket left (inside at lo,
// outside at up) is then closed by Illinois regula falsi to 1e-7 instead of ~20 more halvings.
static const int kGamutCoarse = 10;
// 0.1.65 (knob gamut_scan, scan = 1): the bisection above can end on a later crossing of the ray with the cube at the blue cusp (a spike of up to
// 121 LSB on the blue axis at some contrast / brightness settings). The scan walks the ray in 160 steps for the FIRST exit and refines inside that
// bracket (same Illinois closing). scan = 0 is the bisection, unchanged.
static double gamut_cmax(const GamutDir& d, double enough, int scan) {
    if (!(d.L > 0.0 && d.L < 1.0)) return 0.0;
    double lo = 0.0, up = 0.4;
    if (scan) {
        const int K = 160; const double top = 0.4;
        up = -1.0;
        for (int k = 1; k <= K; k++) { double c = top * k / K; if (gamut_inside(d, c)) lo = c; else { up = c; break; } }
        if (up < 0.0) return lo;
        if (lo >= enough) return lo;
    } else {
    for (int it = 0; it < 28 && lo < enough && (it < kGamutCoarse || up - lo > 0.05 * up); it++) {
        double mid = 0.5 * (lo + up);
        if (gamut_inside(d, mid)) lo = mid; else up = mid;
    }
    }
    if (lo >= enough || !(up - lo > 1e-7)) return lo;
    double flo = gamut_f(d, lo), fup = gamut_f(d, up);
    if (!(flo <= 0.0 && fup > 0.0)) return lo;   // up was never probed (still 0.4) or sits on the tolerance edge
    for (int it = 0; it < 24 && up - lo > 1e-7; it++) {
        double x = lo + (up - lo) * flo / (flo - fup), fx;   // flo <= 0 < fup, so x lies inside [lo, up)
        if (x <= lo) x = lo + 0.5 * (up - lo); else if (x >= up) x = up - 0.5 * (up - lo);
        fx = gamut_f(d, x);
        if (fx <= 0.0) { lo = x; flo = fx; fup *= 0.5; }
        else           { up = x; fup = fx; flo *= 0.5; }
    }
    return lo;
}

// lab in/out (OKLab); oks > 0 or < 0 as for the plain chroma stage
static void gamut_chroma_g4(float lab[3], int oks, int okn, int scan) {
    double L = lab[0], a = lab[1], b = lab[2];
    if (!isfinite(L) || !isfinite(a) || !isfinite(b)) return;   // leave it to the clamps of the plain path
    double C = hypot(a, b), ca = C > 0.0 ? a / C : 1.0, sa = C > 0.0 ? b / C : 0.0;   // cos / sin of the hue angle
    double s = oks / 100.0, n = okn / 1000.0;
    double guard = n <= 0.0 ? 1.0 : (C >= n ? 1.0 : (C / n) * (C / n));
    double f = 1.0 + s * guard;
    double Creq = C * (f > 0.0 ? f : 0.0);
    // cm >= Creq / kGamutBlendA means x <= kGamutBlendA, nothing to blend: the search then ends early
    GamutDir gd = gamut_dir(L, ca, sa);
    double cm = gamut_cmax(gd, Creq / kGamutBlendA, scan), x = Creq / (cm > 1e-9 ? cm : 1e-9);
    double t = (x - kGamutBlendA) / (kGamutBlendB - kGamutBlendA);
    t = t < 0.0 ? 0.0 : (t > 1.0 ? 1.0 : t);
    double beta = t * t * (3.0 - 2.0 * t);
    // the per-channel clamp result, as OKLab; for a colour inside the cube the clamp does nothing, skip the round trip
    float req[3] = {(float)L, (float)(Creq * ca), (float)(Creq * sa)}, rgb[3];
    if (beta < 1.0 && !gamut_inside(gd, Creq)) { srgb_from_oklab(req, rgb); oklab_from_srgb(rgb, req); }
    if (beta > 0.0) {
        double k = kGamutKnee;
        double Cs = cm * (x <= k ? x : k + (1.0 - k) * tanh((x - k > 0.0 ? x - k : 0.0) / (1.0 - k)));
        req[0] = (float)((1.0 - beta) * req[0] + beta * L);
        req[1] = (float)((1.0 - beta) * req[1] + beta * (Cs * ca));
        req[2] = (float)((1.0 - beta) * req[2] + beta * (Cs * sa));
    }
    if (isfinite(req[0]) && isfinite(req[1]) && isfinite(req[2])) { lab[0] = req[0]; lab[1] = req[1]; lab[2] = req[2]; }
}

// ---- panel calibration table (cal) ---------------------------------------------------------------------------
#define CAL_N 33
#define CAL_BYTES ((size_t)CAL_N * CAL_N * CAL_N * 3)
static uint8_t* g_cal;          // CAL_N^3 x RGB8, entry ((r * 33 + g) * 33 + b) * 3 (build_lut.py, numpy C order)
static int  g_cal_gen;          // the cal value the table was (tried to be) loaded for
static bool g_cal_ok;

static void cal_load(int gen) {
    if (gen == g_cal_gen) return;
    g_cal_gen = gen; g_cal_ok = false;
    if (gen <= 0) return;
    const char* path = "/data/vendor/b1051c/color/cal.lut";
    const int lab_slot = prop_int("vendor.debug.hwc.shim.cal_lab_slot", 0);
    if (lab_slot == 1) path = "/data/vendor/b1051c/color/ink_color_lab_a.lut";
    if (lab_slot == 2) path = "/data/vendor/b1051c/color/ink_color_lab_b.lut";
    if (!g_cal) g_cal = (uint8_t*)malloc(CAL_BYTES);
    int fd = g_cal ? open(path, O_RDONLY | O_CLOEXEC) : -1;
    struct stat st; memset(&st, 0, sizeof(st));
    if (fd < 0 || fstat(fd, &st) != 0 || (size_t)st.st_size != CAL_BYTES) {
        LOGW("cal: %s not loaded (%s, %lld B, need %zu): colour stages as usual", path, fd < 0 ? strerror(errno) : "size",
             (long long)st.st_size, CAL_BYTES);
        if (fd >= 0) close(fd);
        return;
    }
    size_t got = 0;
    while (got < CAL_BYTES) {
        ssize_t n = read(fd, g_cal + got, CAL_BYTES - got);
        if (n <= 0) break;
        got += (size_t)n;
    }
    close(fd);
    g_cal_ok = got == CAL_BYTES;
    LOGI("cal: table #%d %s (%zu B)", gen, g_cal_ok ? "loaded" : "short read", got);
}

static void cal_map(float c[3]) {   // trilinear over the 33^3 lattice
    int i[3]; float f[3];
    for (int k = 0; k < 3; k++) {
        float x = clampf01(c[k]) * (CAL_N - 1);
        i[k] = (int)x; if (i[k] > CAL_N - 2) i[k] = CAL_N - 2;
        f[k] = x - i[k];
    }
    float o[3] = {0, 0, 0};
    for (int dr = 0; dr < 2; dr++)
        for (int dg = 0; dg < 2; dg++)
            for (int db = 0; db < 2; db++) {
                float w = (dr ? f[0] : 1 - f[0]) * (dg ? f[1] : 1 - f[1]) * (db ? f[2] : 1 - f[2]);
                const uint8_t* e = g_cal + (((size_t)(i[0] + dr) * CAL_N + (i[1] + dg)) * CAL_N + (i[2] + db)) * 3;
                for (int k = 0; k < 3; k++) o[k] += w * e[k];
            }
    for (int k = 0; k < 3; k++) c[k] = clampf01(o[k] / 255.0f);
}

static void process_px(const ColorParams& p, float c[3]) {
    // wave 3 levels: input black / white points, per channel (background bleach, text darkening)
    if (p.lb > 0 || p.lw > 0) {
        float lo = p.lb / 255.0f, hi = 1.0f - p.lw / 255.0f;
        for (int k = 0; k < 3; k++) c[k] = clampf01((c[k] - lo) / (hi - lo));
    }
    // the calibration table was measured with every other stage off: it replaces them
    if (p.cal > 0 && g_cal_ok) { cal_map(c); return; }
    if (p.mode != 2) {
        if (p.con > 0) {
            if (p.conb6) {   // Bigme B6 Color 2.2.6 shader, verbatim
                float lum = c[0] * 0.2126f + c[1] * 0.7152f + c[2] * 0.0722f;
                float baseGamma = fmaxf(0.5f, 1.0f - p.con * 0.01f);
                float a = baseGamma * 1.5f, adj = a + (baseGamma - a) * lum;
                for (int k = 0; k < 3; k++) c[k] = clampf01(1.0f - powf(1.0f - c[k], adj));
            } else {
            float g = 1.001f - p.con / 100.0f;
            for (int k = 0; k < 3; k++) c[k] = 1.0f - powf(1.0f - c[k], g);
            }
        }
        if (p.bri > 0) {
            float g = 1.001f - p.bri / 100.0f;
            for (int k = 0; k < 3; k++) c[k] = powf(c[k], g);
        }
        if (p.sat > 0) {
            float inc = p.sat / 100.0f;
            float mn = fminf(fminf(c[0], c[1]), c[2]), mx = fmaxf(fmaxf(c[0], c[1]), c[2]);
            float delta = mx - mn, value = mx + mn, L = value / 2.0f, S;
            if (L <= 0.5f) S = value > 0.0f ? delta / value : 0.0f;          // the shader divides by 0 at black;
            else S = (2.0f - value) > 0.0f ? delta / (2.0f - value) : 0.0f;  // the result is black either way
            float alpha = (inc + S > 1.0f) ? S : 1.0f - inc;
            alpha = 1.0f / (alpha + 0.0001f) - 1.0f;
            for (int k = 0; k < 3; k++) c[k] = clampf01(c[k] + (c[k] - L) * alpha);
        }
    }
    // wave 3: chroma in OKLCh with the neutrals protected, and a contrast curve on OKLab lightness
    if (p.oks != 0 || p.tone != 0) {
        float lab[3];
        oklab_from_srgb(c, lab);
        if (p.oks != 0 && p.gamut != 0) gamut_chroma_g4(lab, p.oks, p.okn, p.gscan);
        else if (p.oks != 0) {
            float C = sqrtf(lab[1] * lab[1] + lab[2] * lab[2]);
            float n = p.okn / 1000.0f, guard = (n <= 0.0f || C >= n) ? 1.0f : (C / n) * (C / n);
            float f = 1.0f + (p.oks / 100.0f) * guard;
            if (f < 0.0f) f = 0.0f;
            lab[1] *= f; lab[2] *= f;
        }
        if (p.tone != 0) lab[0] = clampf01(0.5f + (lab[0] - 0.5f) * (1.0f + p.tone / 100.0f));
        srgb_from_oklab(lab, c);
    }
    const uint8_t* lutd = p.mode == 2 ? g_lut_c2 : g_lut_c1;   // NULL (file missing / wrong) = the stage is skipped
    if (lut_wanted(p) && lutd) { if (p.lint) lut_map_tetra(lutd, c); else lut_map(lutd, c); }
}

// Two table sets are kept: the fast modes drop the 3D stages (color_select), so an app with a keyboard, or two
// apps in different modes, would otherwise rebuild the 64^3 table (~130 ms) at every switch.
static uint64_t g_tab_gen;   // counts build_tables calls: the table content may differ after each (GPU shadow re-uploads on change)
struct TableSet { ColorParams p; bool valid, use3d; uint32_t* ctab; uint32_t c1d[256]; uint64_t used; };
static TableSet g_tabs[2];

// one red plane (64 x 64 colours) of the 3D table; pure, so planes can be built on any thread
struct TabJob { const ColorParams* p; uint32_t* ctab; int r; };
static void tab_plane(const TabJob& j) {
    const int r = j.r;
    for (int g = 0; g < 64; g++)
        for (int b = 0; b < 64; b++) {
            float c[3] = {r / 63.0f, g / 63.0f, b / 63.0f};
            process_px(*j.p, c);
            j.ctab[(r << 12) | (g << 6) | b] = (uint32_t)lrintf(c[0] * 255.0f) | ((uint32_t)lrintf(c[1] * 255.0f) << 8)
                                             | ((uint32_t)lrintf(c[2] * 255.0f) << 16) | 0xff000000u;
        }
}
static void tab_plane_job(void* j) { tab_plane(*(const TabJob*)j); }
static void pool_run(void (*fn)(void*), void* jobs, size_t jobsz, int n, int threads);   // worker pool, defined below

static void build_tables() {
    ColorParams p = g_cp_eff;
    uint64_t t0 = now_ns();
    for (int v = 0; v < 256; v++) g_q6[v] = (uint8_t)((v * 63 + 127) / 255);
    cal_load(p.cal);
    if (lut_wanted(p) && lut_load()) for (int i = 0; i < 2; i++) g_tabs[i].valid = false;   // LUT arrived after tables were built
    TableSet* t = nullptr;
    for (int i = 0; i < 2; i++) if (g_tabs[i].valid && memcmp(&g_tabs[i].p, &p, sizeof(p)) == 0) t = &g_tabs[i];
    if (t) {
        t->used = t0;
        g_use3d = t->use3d; g_ctab = t->ctab; memcpy(g_c1d, t->c1d, sizeof(g_c1d));
        g_cp_built = p;
        g_tab_gen++;
        return;
    }
    t = &g_tabs[0];
    for (int i = 1; i < 2; i++) if (!g_tabs[i].valid || g_tabs[i].used < t->used) t = &g_tabs[i];
    t->p = p; t->valid = true; t->used = t0; t->use3d = color_3d(p);
    if (!t->use3d) {
        for (int v = 0; v < 256; v++) {
            float c[3] = {v / 255.0f, v / 255.0f, v / 255.0f};
            process_px(p, c);
            t->c1d[v] = (uint32_t)lrintf(c[0] * 255.0f);
        }
    } else {
        if (!t->ctab) t->ctab = (uint32_t*)malloc(64 * 64 * 64 * sizeof(uint32_t));
        if (!t->ctab) { t->use3d = false; t->valid = false; g_use3d = false; g_tab_gen++; return; }
        TabJob jobs[64];
        for (int r = 0; r < 64; r++) jobs[r] = {&p, t->ctab, r};
        // gamut = 1 makes the build several times slower: spread the 64 red planes over the colour worker pool (idle here:
        // build_tables runs on the commit thread under g_map_lock, which also serialises pool_run). The table is the
        // same bytes either way (process_px is pure per colour).
        if (p.gamut != 0 && p.oks != 0 && g_color_threads > 1) pool_run(tab_plane_job, jobs, sizeof(TabJob), 64, g_color_threads);
        else for (int r = 0; r < 64; r++) tab_plane(jobs[r]);
    }
    g_use3d = t->use3d; g_ctab = t->ctab; memcpy(g_c1d, t->c1d, sizeof(g_c1d));
    g_cp_built = p;
    g_tab_gen++;
    LOGI("colour tables: vivid=%d contrast=%d brightness=%d mode=%d levels=%d/%d ok_sat=%d(n%d) tone=%d lut=%d%s cal=%d%s gamut=%d lut_interp=%d conb6=%d gamut_scan=%d path=%s (%" PRIu64 " ms)",
         p.sat, p.con, p.bri, p.mode, p.lb, p.lw, p.oks, p.okn, p.tone, p.lut, lut_wanted(p) && !(p.mode == 2 ? g_lut_c2 : g_lut_c1) ? "(no stock LUT file)" : "", p.cal, p.cal > 0 && !g_cal_ok ? "(not loaded)" : "", p.gamut, p.lint, p.conb6, p.gscan,
         g_use3d ? "3D-LUT" : "1D-curve", (now_ns() - t0) / 1000000);
}

// ---- text enhancement + the incremental row pass (in this block so the host harness compiles the real code) -------
// Candidate A of research/phase-d/text-enhance/TEXT-ENHANCE.md: per pixel Y = (54R+183G+19B+128)>>8, chroma = max-min,
// neutral gate g = clamp((56-chroma)*2, 0, 64); lo/hi = min/max of Y over the 3x3 window, a neighbour counting only if
// its chroma <= 24 (the pixel itself always); e = clamp((hi-lo-20)*100>>7, 0, 64); wl = clamp((230-Y)*13>>4, 0, 64);
// k = S*590>>8; delta = ((k*(((e*g>>6)*wl)>>6)+32>>6) * (Y-(3*lo>>2)) + 128) >> 8, subtracted from R, G and B (clamp
// 0). Bit-exact with textenh_ref.py (research/.../v2/textenh). The idea (neutral gate, local luma range, darken by
// Y - 0.75*low) follows the Apache-2.0 deepenText in dianqk/LineageOS_gsi_HBPC (lineage-23.2, commit c1b0751b,
// hbpc/patches/hibreak/frameworks_native/0001-HiBreak-Pro-Color.patch); this is an independent fixed-point
// implementation with different ramps and gain.
// It runs on the source pixels BEFORE the table (cream F7F4E7 is near-neutral there, yellow after the table).
// Output row y depends on source rows y-1..y+1 (clamped at 0 and H-1): see the invariants below inc_detect.
#define TE_W 2560
struct TeScratch {                    // one per worker, static: no allocation per frame
    uint32_t px[3][TE_W];             // ring of 3 prepped source rows (a copy: the source may be uncached)
    uint8_t  lo[3][TE_W], hi[3][TE_W], yy[3][TE_W], gt[3][TE_W];   // horizontal gated min/max, luma, gate
    uint8_t  tl[TE_W + 2], th[TE_W + 2];
    uint8_t  d[TE_W];                 // delta of the output row
    uint32_t f[TE_W];                 // filtered output row (input of the table lookup)
    int      tag[3];                  // source row held by each ring slot, -1 = none
};
static TeScratch g_tescr[8];

static inline int te_min(int a, int b) { return a < b ? a : b; }
static inline int te_max(int a, int b) { return a > b ? a : b; }

static void te_prep(TeScratch* s, const uint8_t* raw, size_t pitch, int n, int row) {
    const int sl = row % 3;
    uint32_t* px = s->px[sl];
    memcpy(px, raw + (size_t)row * pitch, (size_t)n * 4);
    uint8_t *Y8 = s->yy[sl], *G8 = s->gt[sl], *lo = s->lo[sl], *hi = s->hi[sl];
    for (int x = 0; x < n; x++) {
        uint32_t p = px[x];
        int r = p & 255, g = (p >> 8) & 255, b = (p >> 16) & 255;
        int y = (54 * r + 183 * g + 19 * b + 128) >> 8;
        int ch = te_max(te_max(r, g), b) - te_min(te_min(r, g), b);
        int gate = (56 - ch) * 2; gate = gate < 0 ? 0 : (gate > 64 ? 64 : gate);
        bool neutral = ch <= 24;
        s->tl[x + 1] = (uint8_t)(neutral ? y : 255);
        s->th[x + 1] = (uint8_t)(neutral ? y : 0);
        Y8[x] = (uint8_t)y; G8[x] = (uint8_t)gate;
    }
    s->tl[0] = s->tl[1]; s->tl[n + 1] = s->tl[n];
    s->th[0] = s->th[1]; s->th[n + 1] = s->th[n];
    for (int x = 0; x < n; x++) {
        lo[x] = (uint8_t)te_min(s->tl[x], te_min(s->tl[x + 1], s->tl[x + 2]));
        hi[x] = (uint8_t)te_max(s->th[x], te_max(s->th[x + 1], s->th[x + 2]));
    }
    s->tag[sl] = row;
}

static void te_begin(TeScratch* s) { s->tag[0] = s->tag[1] = s->tag[2] = -1; }

// Filtered output row y (n pixels, alpha kept) into s->f, from source rows y-1..y+1 of `raw` (read only), strength S 1..100.
static void te_row(TeScratch* s, const uint8_t* raw, size_t pitch, int n, int H, int y, int S) {
    const int rr[3] = {y > 0 ? y - 1 : 0, y, y + 1 < H ? y + 1 : H - 1};
    for (int i = 0; i < 3; i++) if (s->tag[rr[i] % 3] != rr[i]) te_prep(s, raw, pitch, n, rr[i]);
    const uint8_t *la = s->lo[rr[0] % 3], *lb = s->lo[rr[1] % 3], *lc = s->lo[rr[2] % 3];
    const uint8_t *ha = s->hi[rr[0] % 3], *hb = s->hi[rr[1] % 3], *hc = s->hi[rr[2] % 3];
    const uint8_t *Yb = s->yy[rr[1] % 3], *Gb = s->gt[rr[1] % 3];
    const uint32_t* pb = s->px[rr[1] % 3];
    const int k = (S * 590) >> 8;
    uint8_t* d = s->d;
    for (int x = 0; x < n; x++) {
        int y0 = Yb[x];
        int l = te_min(y0, te_min(la[x], te_min(lb[x], lc[x])));
        int h = te_max(y0, te_max(ha[x], te_max(hb[x], hc[x])));
        int df = h - l - 20; df = df < 0 ? 0 : df;
        int e = (df * 100) >> 7; e = e > 64 ? 64 : e;
        int w = 230 - y0; w = w < 0 ? 0 : w;
        int wl = (w * 13) >> 4; wl = wl > 64 ? 64 : wl;
        int a1 = (e * Gb[x]) >> 6;
        int a2 = (a1 * wl) >> 6;
        int m = (k * a2 + 32) >> 6;
        d[x] = (uint8_t)((m * (y0 - ((3 * l) >> 2)) + 128) >> 8);   // <= 229
    }
    uint32_t* f = s->f;
    for (int x = 0; x < n; x++) {
        uint32_t p = pb[x]; int dl = d[x];
        if (dl) {
            int r = (int)(p & 255) - dl, g = (int)((p >> 8) & 255) - dl, b = (int)((p >> 16) & 255) - dl;
            r = r < 0 ? 0 : r; g = g < 0 ? 0 : g; b = b < 0 ? 0 : b;
            p = (p & 0xff000000u) | (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16);
        }
        f[x] = p;
    }
}

// The table lookup of the colour pass for one row (3D or 1D path), as in color_rows.
// Experimental sampling of the already-built 64^3 table (not lut_interp).
static int g_pi_applied;  // pixel_interp value the colour cache (g_cproc / g_craw / row tags) corresponds to; MapGuard
// Same result as the original array/lambda version (host test: exhaustive over all 2^24 RGB inputs, test_tetra.cpp):
// no frac[]/step[] arrays, node fast path (all three fractions 0: weight 255 on the base corner = the corner itself).
static inline uint32_t pixel_tetra_lookup(const uint32_t* table, uint32_t p) {
    const unsigned v0 = (p & 255u) * 63u, v1 = ((p >> 8) & 255u) * 63u, v2 = ((p >> 16) & 255u) * 63u;
    const unsigned q0 = v0 < 63u * 255u ? v0 / 255u : 62u;
    const unsigned q1 = v1 < 63u * 255u ? v1 / 255u : 62u;
    const unsigned q2 = v2 < 63u * 255u ? v2 / 255u : 62u;
    const unsigned base = q0 * 4096u + q1 * 64u + q2;
    unsigned fa = v0 - q0 * 255u, fb = v1 - q1 * 255u, fc = v2 - q2 * 255u;
    if ((fa | fb | fc) == 0) return (table[base] & 0x00ffffffu) | 0xff000000u;
    unsigned sa = 4096u, sb = 64u, sc = 1u, t;
    if (fa < fb) { t = fa; fa = fb; fb = t; t = sa; sa = sb; sb = t; }
    if (fb < fc) { t = fb; fb = fc; fc = t; t = sb; sb = sc; sc = t; }
    if (fa < fb) { t = fa; fa = fb; fb = t; t = sa; sa = sb; sb = t; }
    const uint32_t p0 = table[base];
    const uint32_t p1 = table[base + sa];
    const uint32_t p2 = table[base + sa + sb];
    const uint32_t p3 = table[base + 4161];
    const unsigned w0 = 255 - fa, w1 = fa - fb, w2 = fb - fc, w3 = fc;
    const unsigned r = w0 * (p0 & 255u) + w1 * (p1 & 255u) + w2 * (p2 & 255u) + w3 * (p3 & 255u);
    const unsigned g = w0 * ((p0 >> 8) & 255u) + w1 * ((p1 >> 8) & 255u) + w2 * ((p2 >> 8) & 255u) + w3 * ((p3 >> 8) & 255u);
    const unsigned b = w0 * ((p0 >> 16) & 255u) + w1 * ((p1 >> 16) & 255u) + w2 * ((p2 >> 16) & 255u) + w3 * ((p3 >> 16) & 255u);
    return 0xff000000u | ((r + 127u) / 255u) | (((g + 127u) / 255u) << 8) | (((b + 127u) / 255u) << 16);
}
// Nearest-lattice conversion (64^3 table, index = q6(r)<<12 | q6(g)<<6 | q6(b)), 0.1.64: the output is a pure function of the
// pixel, so a group of 8 pixels that all equal the previous pixel is written as that pixel's result without any lookup (flat
// UI areas); other groups compute the 8 lattice indices with vector arithmetic (q6(v) = (v*63+127)/255, exact: see the host
// test) and gather the table entries. Same output as the per-pixel loop for every input (host test: exhaustive q6, random and
// synthetic frames, orig vs wip side by side).
static void conv_nearest(const uint32_t* T, const uint32_t* in, uint32_t* out, int n) {
    if (n <= 0) return;
    if (!g_opt_pass) {   // opt 0: the 0.1.63 per-pixel loop
        for (int k = 0; k < n; k++) { const uint32_t p = in[k]; out[k] = T[(g_q6[p & 0xff] << 12) | (g_q6[(p >> 8) & 0xff] << 6) | g_q6[(p >> 16) & 0xff]]; }
        return;
    }
    int i = 0;
    uint32_t prev = in[0];
    uint32_t prev_out = T[(g_q6[prev & 0xff] << 12) | (g_q6[(prev >> 8) & 0xff] << 6) | g_q6[(prev >> 16) & 0xff]];
#if defined(__aarch64__)
    uint32x4_t vprev = vdupq_n_u32(prev), vpo = vdupq_n_u32(prev_out);
    const uint16x8_t k128 = vdupq_n_u16(128);
    for (; i + 8 <= n; i += 8) {
        const uint32x4_t a = vld1q_u32(in + i), b = vld1q_u32(in + i + 4);
        if (vminvq_u32(vandq_u32(vceqq_u32(a, vprev), vceqq_u32(b, vprev))) == 0xffffffffu) { vst1q_u32(out + i, vpo); vst1q_u32(out + i + 4, vpo); continue; }
        const uint8x8x4_t d = vld4_u8((const uint8_t*)(in + i));       // R, G, B, A planes of 8 pixels
        uint16x8_t q[3];
        for (int c = 0; c < 3; c++) {                                  // t = v*63 + 128; (t + (t >> 8)) >> 8 == (v*63 + 127) / 255 for v in 0..255
            const uint16x8_t t = vmlaq_n_u16(k128, vmovl_u8(d.val[c]), 63);
            q[c] = vshrq_n_u16(vsraq_n_u16(t, t, 8), 8);
        }
        const uint32x4_t i0 = vorrq_u32(vorrq_u32(vshll_n_u16(vget_low_u16(q[0]), 12), vshll_n_u16(vget_low_u16(q[1]), 6)), vmovl_u16(vget_low_u16(q[2])));
        const uint32x4_t i1 = vorrq_u32(vorrq_u32(vshll_n_u16(vget_high_u16(q[0]), 12), vshll_n_u16(vget_high_u16(q[1]), 6)), vmovl_u16(vget_high_u16(q[2])));
        out[i] = T[vgetq_lane_u32(i0, 0)]; out[i + 1] = T[vgetq_lane_u32(i0, 1)]; out[i + 2] = T[vgetq_lane_u32(i0, 2)]; out[i + 3] = T[vgetq_lane_u32(i0, 3)];
        out[i + 4] = T[vgetq_lane_u32(i1, 0)]; out[i + 5] = T[vgetq_lane_u32(i1, 1)]; out[i + 6] = T[vgetq_lane_u32(i1, 2)]; out[i + 7] = T[vgetq_lane_u32(i1, 3)];
        prev = in[i + 7]; prev_out = out[i + 7]; vprev = vdupq_n_u32(prev); vpo = vdupq_n_u32(prev_out);
    }
#endif
    for (; i < n; i++) {                                               // tail (and the whole row without NEON): a run of equal pixels looks up once
        const uint32_t p = in[i];
        if (p != prev) { prev = p; prev_out = T[(g_q6[p & 0xff] << 12) | (g_q6[(p >> 8) & 0xff] << 6) | g_q6[(p >> 16) & 0xff]]; }
        out[i] = prev_out;
    }
}
static void conv_lookup(const uint32_t* in, uint32_t* out, int n, bool tetra) {
    if (g_use3d && tetra) {
        if (n <= 0) return;
        uint32_t prev = in[0], prev_out = pixel_tetra_lookup(g_ctab, prev);   // a run of equal pixels converts once
        out[0] = prev_out;
        int i = 1;
#if defined(__aarch64__)
        // 0.1.64: 8 pixels equal to the previous one are written without the per-pixel compare chain (opt 0: not)
        uint32x4_t vprev = vdupq_n_u32(prev), vpo = vdupq_n_u32(prev_out);
        for (; g_opt_pass && i + 8 <= n; i += 8) {
            const uint32x4_t a = vld1q_u32(in + i), b = vld1q_u32(in + i + 4);
            if (vminvq_u32(vandq_u32(vceqq_u32(a, vprev), vceqq_u32(b, vprev))) == 0xffffffffu) { vst1q_u32(out + i, vpo); vst1q_u32(out + i + 4, vpo); continue; }
            for (int k = 0; k < 8; ++k) {
                const uint32_t px = in[i + k];
                if (px != prev) { prev = px; prev_out = pixel_tetra_lookup(g_ctab, px); }
                out[i + k] = prev_out;
            }
            vprev = vdupq_n_u32(prev); vpo = vdupq_n_u32(prev_out);
        }
#endif
        for (; i < n; ++i) {
            const uint32_t px = in[i];
            if (px != prev) { prev = px; prev_out = pixel_tetra_lookup(g_ctab, px); }
            out[i] = prev_out;
        }
        return;
    }
    if (g_use3d) {
        conv_nearest(g_ctab, in, out, n);
    } else {
        for (int i = 0; i < n; i++) {
            uint32_t p = in[i];
            out[i] = g_c1d[p & 0xff] | (g_c1d[(p >> 8) & 0xff] << 8) | (g_c1d[(p >> 16) & 0xff] << 16) | 0xff000000u;
        }
    }
}

// Our own commit buffers for the colour pipeline (review 2026-10-21: the pass converted the whole 2480x1860 frame on
// every commit, into the vendor's buffer). The processed frame lives in `g_cproc` (cached memory); a pass converts
// only the rows of the client target that differ from `g_craw`, the raw copy of what was converted before, and
// stamps them with the pass number in `g_crowseq`. The commit carries one of COUT_N dma-bufs in turn (the kernel
// keeps reading a buffer while the panel updates, so one buffer serialised every update: 2026-10-22 04:3x, two
// commits per swipe); each gets the rows that changed since it was last used. Invariants: g_cproc == convert(g_craw)
// row by row, and dma-buf k == g_cproc for every row with g_crowseq <= k.synced. A change of the tables converts
// every row again. Text enhancement (strength S > 0): convert(g_craw) at row y = table(filter(g_craw rows y-1..y+1)),
// so a source change in row y converts rows y-1..y+1 (clamped at 0 and H-1, bands of different workers included) and
// a change of S (entering / leaving a text mode too) converts every row again (g_cte_last, like a table rebuild).
#define COUT_N 3
static uint8_t*  g_cproc;                     // processed frame, cached
static uint8_t*  g_craw;                      // raw copy of the converted client-target rows, cached
static uint32_t* g_crowseq;                   // per row: pass that last changed it
static uint8_t*  g_crowtet;                   // per row: 1 = the row of g_cproc was converted with tetra (3D table only)
static uint8_t*  g_cchg;                      // per row (text passes): the source row changed in this pass
static uint32_t  g_cseq;                      // pass counter
static bool      g_craw_valid;
static int       g_cte_last;                  // text strength g_cproc was converted with (0 = none)

// ---- 0.1.64 colour-pass work scheduling and row primitives ---------------------------------------------------------------
// Passes without text enhancement hand out the rows in chunks of INC_CHUNK through one atomic counter shared by the jobs (one job
// per worker thread): when the changed rows sit together (a list scroll: all of them in two of four static bands) every worker
// still gets its share, and a slow core takes fewer chunks. Every row is processed independently of the others (its own row of
// g_craw / g_cproc / g_crowseq / g_crowtet / g_cchg and the output buffer), so the result does not depend on who takes which chunk.
// Passes with text enhancement keep static bands (their per-worker ring scratch g_tescr[i] is tied to the band).
#define INC_CHUNK 16
static inline int inc_chunk_start(int* next, int H) {
    const int y = __atomic_fetch_add(next, 1, __ATOMIC_RELAXED) * INC_CHUNK;
    return y < H ? y : -1;
}

// Compare one client-target row (`bytes` bytes) with its copy in g_craw and bring the copy up to date. Returns true when the row
// differs (or `force`). Each 64 bytes of the source are read once (the source may be uncached) and the same registers are used for
// the compare and for the store into the copy, so the copy is exactly what was compared. g_craw ends up byte-identical to
// "memcpy the whole row when it differs" (0.1.63): a block that is equal is already equal to the copy.
static inline bool scan_row(const uint8_t* src, uint8_t* raw, size_t bytes, bool force) {
    if (force) { memcpy(raw, src, bytes); return true; }
    if (!g_opt_pass) {   // opt 0: the 0.1.63 scan (copy the row to the stack, compare, store when different)
        uint32_t in[2560];
        memcpy(in, src, bytes);
        if (memcmp(in, raw, bytes) == 0) return false;
        memcpy(raw, in, bytes);
        return true;
    }
    bool diff = false;
    size_t i = 0;
#if defined(__aarch64__)
    for (; i + 64 <= bytes; i += 64) {
        const uint8x16x4_t sv = vld1q_u8_x4(src + i);
        const uint8x16x4_t rv = vld1q_u8_x4(raw + i);
        const uint8x16_t x = vorrq_u8(vorrq_u8(veorq_u8(sv.val[0], rv.val[0]), veorq_u8(sv.val[1], rv.val[1])),
                                      vorrq_u8(veorq_u8(sv.val[2], rv.val[2]), veorq_u8(sv.val[3], rv.val[3])));
        if (vmaxvq_u8(x) != 0) { vst1q_u8_x4(raw + i, sv); diff = true; }
    }
#else
    uint8_t blk[64];
    for (; i + 64 <= bytes; i += 64) {
        memcpy(blk, src + i, 64);
        if (memcmp(blk, raw + i, 64) != 0) { memcpy(raw + i, blk, 64); diff = true; }
    }
#endif
    if (i < bytes) {
        uint8_t tail[64];
        const size_t m = bytes - i;
        memcpy(tail, src + i, m);
        if (memcmp(tail, raw + i, m) != 0) { memcpy(raw + i, tail, m); diff = true; }
    }
    return diff;
}

// One band of the incremental pass (worker): diff, convert the changed rows into g_cproc, bring the commit buffer's
// rows up to date.
// `soft` (0.1.64): every row is restamped and copied out like a forced pass, but a row is converted only when it changed or its tag
// differs from the one wanted now: g_cproc already holds convert(g_craw row) with that tag (the cache invariant above), so converting
// it again would write the same bytes. Used when only the smoothing source changed (see color_apply_inc).
struct IncJob { const uint8_t* src; uint8_t* out; uint32_t synced; size_t pitch; int x1, y0, y1; bool force; int conv, copied;
                const uint8_t* from;     // rows copied into `out` from here (g_cproc); null = convert only (smoothing)
                int text, H; TeScratch* te; uint64_t te_ns;
                bool tetra;              // convert changed rows with tetra (immutable during the job)
                int* next;               // chunk counter of a dynamic pass; null = the static band y0..y1
                bool soft;
                bool pf; uint64_t t_all_ns, t_conv_ns, t_cpy_ns;     // knob perf != 0, text == 0 only: job time, conversion, copy-out (ns), summed over the job's chunks
              };

// Text passes, phase 1 (every band, before any band converts): diff the source rows against g_craw, update g_craw,
// flag the changed rows in g_cchg. Phase 2 needs all flags because a band's edge rows depend on its neighbour's rows.
static void inc_detect(IncJob* j) {
    int n = j->x1 > 2560 ? 2560 : j->x1;
    size_t bytes = (size_t)n * 4;
    for (int y = j->y0; y < j->y1; y++) {
        size_t off = (size_t)y * j->pitch;
        g_cchg[y] = scan_row(j->src + off, g_craw + off, bytes, j->force) ? 1 : 0;
    }
}
static void inc_detect_job(void* j) { inc_detect((IncJob*)j); }

// Row y was (re)converted into g_cproc: stamp it, set its tag and bring the commit buffer's row up to date.
static inline void inc_row_done(IncJob* j, size_t off, size_t bytes, int y, bool* copied_row) {
    g_crowseq[y] = g_cseq;
    g_crowtet[y] = (j->tetra && g_use3d) ? 1 : 0;
    if (j->from) { memcpy(j->out + off, g_cproc + off, bytes); *copied_row = true; }   // stamp > synced: always copied
}

// The plain (text == 0) pass over the rows ya..yb-1 (one chunk, or the whole static band). PF = knob perf != 0: the same code plus clock
// reads around the conversion of a changed row and around a copy-out, accumulated into the job (t_conv_ns / t_cpy_ns, summed over its
// chunks); PF = false compiles to the loop without clock reads. A row is converted straight into g_cproc (no row buffer).
// `soft` (see color_apply_inc): rows are restamped and copied like a forced pass but converted only if changed or tagged wrong.
template <bool PF>
static void inc_rows_range(IncJob* j, int ya, int yb, int n, size_t bytes, int* conv, int* copied) {
    uint32_t in[2560];
    const uint8_t want = (j->tetra && g_use3d) ? 1 : 0;
    uint64_t tconv = 0, tcpy = 0;
    for (int y = ya; y < yb; y++) {
        size_t off = (size_t)y * j->pitch;
        memcpy(in, j->src + off, bytes);                                   // the uncached read, once
        bool chg = j->force || memcmp(in, g_craw + off, bytes) != 0;
        if (chg) memcpy(g_craw + off, in, bytes);
        if (chg || (j->soft && g_crowtet[y] != want)) {
            const uint64_t a = PF ? now_ns() : 0;
            conv_lookup(in, (uint32_t*)(g_cproc + off), n, j->tetra);
            const uint64_t b = PF ? now_ns() : 0;
            bool cr = false;
            inc_row_done(j, off, bytes, y, &cr);
            (*conv)++; if (cr) (*copied)++;
            if (PF) { tconv += b - a; tcpy += now_ns() - b; }
            continue;
        }
        if (j->soft) { g_crowseq[y] = g_cseq; (*conv)++; }                 // restamp only (soft force)
        if (j->from && g_crowseq[y] > j->synced) {
            const uint64_t a = PF ? now_ns() : 0;
            memcpy(j->out + off, j->from + off, bytes);
            (*copied)++;
            if (PF) tcpy += now_ns() - a;
        }
    }
    if (PF) { j->t_conv_ns += tconv; j->t_cpy_ns += tcpy; }
}

static void inc_rows(IncJob* j) {
    int n = j->x1 > 2560 ? 2560 : j->x1;
    uint32_t outrow[2560];
    size_t bytes = (size_t)n * 4;
    int conv = 0, copied = 0;
    if (j->text > 0) {                    // phase 2 of a text pass: g_craw is current (inc_detect), flags in g_cchg
        const uint8_t want = (j->tetra && g_use3d) ? 1 : 0;
        te_begin(j->te);
        for (int y = j->y0; y < j->y1; y++) {
            size_t off = (size_t)y * j->pitch;
            const bool nb = g_cchg[y] || (y > 0 && g_cchg[y - 1]) || (y + 1 < j->H && g_cchg[y + 1]);
            if (j->force || nb || j->soft) {
                if (j->force || nb || g_crowtet[y] != want) {
                    uint64_t t0 = now_ns();
                    te_row(j->te, g_craw, j->pitch, n, j->H, y, j->text);
                    j->te_ns += now_ns() - t0;
                    conv_lookup(j->te->f, outrow, n, j->tetra);
                    memcpy(g_cproc + off, outrow, bytes);
                    g_crowtet[y] = want;
                }
                g_crowseq[y] = g_cseq;
                conv++;
            }
            if (j->from && g_crowseq[y] > j->synced) { memcpy(j->out + off, j->from + off, bytes); copied++; }
        }
        j->conv = conv; j->copied = copied;
        return;
    }
    const uint64_t tb = j->pf ? now_ns() : 0;
    auto run = [&](int ya, int yb) {
        if (j->pf) inc_rows_range<true>(j, ya, yb, n, bytes, &conv, &copied); else inc_rows_range<false>(j, ya, yb, n, bytes, &conv, &copied);
    };
    if (j->next) {
        for (int ya; (ya = inc_chunk_start(j->next, j->H)) >= 0;) run(ya, ya + INC_CHUNK < j->H ? ya + INC_CHUNK : j->H);
    } else {
        run(j->y0, j->y1);
    }
    j->conv = conv; j->copied = copied;
    if (j->pf) j->t_all_ns = now_ns() - tb;
}

static void inc_rows_job(void* j) { inc_rows((IncJob*)j); }

// The conversion part of color_apply_inc: bands over nt workers. text = 0: one phase (diff + convert per band, the
// code path from before the text knob). text > 0: detect all changed rows, then convert the rows within one row of a
// changed row. g_cseq must already be advanced. Returns the rows converted, *copied rows refreshed in `out`, *te_ns
// the thread time spent in the text filter.
static int inc_convert(const uint8_t* s, uint8_t* out, uint32_t synced, size_t pitch, int stride, int height, bool force,
                       int text, const uint8_t* from, int nt, int* copied, uint64_t* te_ns, bool tetra, bool soft) {
    IncJob jobs[8];
    const bool pf = g_perf != 0 && text == 0;
    int next = 0;
    for (int i = 0; i < nt; i++)
        jobs[i] = {s, out, synced, pitch, stride, height * i / nt, height * (i + 1) / nt, force, 0, 0, from, text, height, &g_tescr[i], 0, tetra,
                   (text > 0 || !g_opt_pass) ? nullptr : &next, soft, pf, 0, 0, 0};
    if (text > 0) pool_run(inc_detect_job, jobs, sizeof(IncJob), nt, nt);
    pool_run(inc_rows_job, jobs, sizeof(IncJob), nt, nt);
    int conv = 0, cp = 0;
    uint64_t te = 0;
    for (int i = 0; i < nt; i++) { conv += jobs[i].conv; cp += jobs[i].copied; te += jobs[i].te_ns; }
    if (pf) {   // thread-summed times of the bands (perf only); scan = band - conversion - copy-out = read + compare (+ clock reads)
        uint64_t all = 0, cv = 0, cy = 0;
        for (int i = 0; i < nt; i++) { all += jobs[i].t_all_ns; cv += jobs[i].t_conv_ns; cy += jobs[i].t_cpy_ns; }
        g_pfi.scan_us = (all > cv + cy ? all - cv - cy : 0) / 1000; g_pfi.conv_us = cv / 1000; g_pfi.cpy_us = cy / 1000;
    }
    g_pfi.nt = nt; g_pfi.force = force; g_pfi.text = text;
    *copied = cp; *te_ns = te;
    return conv;
}

// ---- ct_snap (lab6/lab8): the two-phase pass -------------------------------------------------------------------
// Phase 1, inc_scan: read every client-target row once (the only reads of the client target, 64 bytes at a time: see scan_row), compare it with
// g_craw, and where it differs store it into g_craw and MARK the row in g_cchg. No conversion. Phase 2, inc_convert_marked: convert
// the marked rows from g_craw (cached memory, never from the client target) exactly as inc_rows_range / the text branch of inc_rows do (same
// lookup, same g_crowseq / g_crowtet stamps, same copy-out of rows newer than the commit buffer's `synced`), so everything but
// the source of the bytes is the old pass. Marks are only ever SET by a scan (clear = true only for the first scan of a pass): a second
// scan of another buffer (retry) therefore leaves the union of all rows that were written into g_craw in this pass marked, which is a
// superset of the rows where g_craw differs from what g_cproc was converted from; after a scan that covers every row g_craw equals
// the scanned buffer row by row whatever the earlier scans wrote (every row was compared and overwritten if different), so a retry
// cannot leave a mix. Text enhancement uses the same marks (inc_rows text branch: row y converts when y-1..y+1 is marked).
// next != null: rows are handed out in chunks (opt = 1), else the static band y0..y1. rows / ns: rows written into g_craw by this job, job time (perf only).
struct ScanJob { const uint8_t* src; size_t pitch; int x1, y0, y1; bool force, pf; int* next; int H; int rows; uint64_t ns; };
__attribute__((noinline)) static void inc_scan_rows(ScanJob* j) {
    int n = j->x1 > 2560 ? 2560 : j->x1;
    size_t bytes = (size_t)n * 4;
    int w = 0;
    const uint64_t tb = j->pf ? now_ns() : 0;
    auto rows = [&](int ya, int yb) {
        for (int y = ya; y < yb; y++) {
            size_t off = (size_t)y * j->pitch;
            if (scan_row(j->src + off, g_craw + off, bytes, j->force)) { g_cchg[y] = 1; w++; }
        }
    };
    if (j->next) {
        for (int ya; (ya = inc_chunk_start(j->next, j->H)) >= 0;) rows(ya, ya + INC_CHUNK < j->H ? ya + INC_CHUNK : j->H);
    } else {
        rows(j->y0, j->y1);
    }
    j->rows = w;
    if (j->pf) j->ns = now_ns() - tb;
}
static void inc_scan_job(void* j) { inc_scan_rows((ScanJob*)j); }
// Returns the rows written into g_craw by this scan; *thread_ns = thread-summed band time (perf only).
__attribute__((noinline)) static int inc_scan(const uint8_t* s, size_t pitch, int stride, int height, bool force, bool clear, int nt, uint64_t* thread_ns) {
    if (clear) memset(g_cchg, 0, (size_t)height);
    ScanJob jobs[8];
    const bool pf = g_perf != 0;
    int next = 0;
    for (int i = 0; i < nt; i++) jobs[i] = {s, pitch, stride, height * i / nt, height * (i + 1) / nt, force, pf, g_opt_pass ? &next : nullptr, height, 0, 0};
    pool_run(inc_scan_job, jobs, sizeof(ScanJob), nt, nt);
    int w = 0; uint64_t t = 0;
    for (int i = 0; i < nt; i++) { w += jobs[i].rows; t += jobs[i].ns; }
    if (thread_ns) *thread_ns = t;
    return w;
}

template <bool PF>
static void inc_rows_marked_range(IncJob* j, int ya, int yb, int n, size_t bytes, int* conv, int* copied) {
    const uint8_t want = (j->tetra && g_use3d) ? 1 : 0;
    uint64_t tconv = 0, tcpy = 0;
    for (int y = ya; y < yb; y++) {
        size_t off = (size_t)y * j->pitch;
        if (j->force || g_cchg[y] || (j->soft && g_crowtet[y] != want)) {
            const uint64_t a = PF ? now_ns() : 0;
            conv_lookup((const uint32_t*)(g_craw + off), (uint32_t*)(g_cproc + off), n, j->tetra);
            const uint64_t b = PF ? now_ns() : 0;
            bool cr = false;
            inc_row_done(j, off, bytes, y, &cr);
            (*conv)++; if (cr) (*copied)++;
            if (PF) { tconv += b - a; tcpy += now_ns() - b; }
            continue;
        }
        if (j->soft) { g_crowseq[y] = g_cseq; (*conv)++; }                 // restamp only (soft force)
        if (j->from && g_crowseq[y] > j->synced) {
            const uint64_t a = PF ? now_ns() : 0;
            memcpy(j->out + off, j->from + off, bytes);
            (*copied)++;
            if (PF) tcpy += now_ns() - a;
        }
    }
    if (PF) { j->t_conv_ns += tconv; j->t_cpy_ns += tcpy; }
}
__attribute__((noinline)) static void inc_rows_marked(IncJob* j) {   // one function (the shim's size budget): the PF instantiations are chosen at run time
    int n = j->x1 > 2560 ? 2560 : j->x1;
    size_t bytes = (size_t)n * 4;
    int conv = 0, copied = 0;
    const uint64_t tb = j->pf ? now_ns() : 0;
    auto run = [&](int ya, int yb) {
        if (j->pf) inc_rows_marked_range<true>(j, ya, yb, n, bytes, &conv, &copied); else inc_rows_marked_range<false>(j, ya, yb, n, bytes, &conv, &copied);
    };
    if (j->next) {
        for (int ya; (ya = inc_chunk_start(j->next, j->H)) >= 0;) run(ya, ya + INC_CHUNK < j->H ? ya + INC_CHUNK : j->H);
    } else {
        run(j->y0, j->y1);
    }
    j->conv = conv; j->copied = copied;
    if (j->pf) j->t_all_ns = now_ns() - tb;
}
static void inc_rows_marked_job(void* j) { IncJob* ij = (IncJob*)j; if (ij->text > 0) inc_rows(ij); else inc_rows_marked(ij); }

// Phase 2 (same contract and return values as inc_convert; g_cseq already advanced; g_cchg holds the marks of inc_scan).
__attribute__((noinline)) static int inc_convert_marked(uint8_t* out, uint32_t synced, size_t pitch, int stride, int height, bool force,
                              int text, const uint8_t* from, int nt, int* copied, uint64_t* te_ns, bool tetra, bool soft) {
    IncJob jobs[8];
    const bool pf = g_perf != 0 && text == 0;
    int next = 0;
    for (int i = 0; i < nt; i++)
        jobs[i] = {nullptr, out, synced, pitch, stride, height * i / nt, height * (i + 1) / nt, force, 0, 0, from, text, height, &g_tescr[i], 0, tetra,
                   (text > 0 || !g_opt_pass) ? nullptr : &next, soft, pf, 0, 0, 0};
    pool_run(inc_rows_marked_job, jobs, sizeof(IncJob), nt, nt);
    int conv = 0, cp = 0;
    uint64_t te = 0;
    for (int i = 0; i < nt; i++) { conv += jobs[i].conv; cp += jobs[i].copied; te += jobs[i].te_ns; }
    if (pf) {
        uint64_t cv = 0, cy = 0;
        for (int i = 0; i < nt; i++) { cv += jobs[i].t_conv_ns; cy += jobs[i].t_cpy_ns; }
        g_pfi.conv_us = cv / 1000; g_pfi.cpy_us = cy / 1000;
    }
    g_pfi.nt = nt; g_pfi.force = force; g_pfi.text = text;
    *copied = cp; *te_ns = te;
    return conv;
}

// Retetra (pixel_interp 2): the rows of g_cproc still converted with nearest (g_crowtet == 0) are converted again with
// tetra from g_craw (the raw copy of what they were converted from), in bands so the caller can stop between them.
// A row done is stamped with the current pass (g_cseq) like any converted row, so the copy to the commit buffer and the
// smoothing step pick it up through g_crowseq. Rows not reached stay nearest, tag 0: today's picture.
// 0.1.64: without text enhancement the rows of a band are handed out in chunks (see INC_CHUNK) and converted straight from g_craw into g_cproc.
struct RtJob { size_t pitch; int x1, y0, y1, text, H; TeScratch* te; int conv; int* next; int by0, by1; };
static void retetra_rows(RtJob* j) {
    int n = j->x1 > 2560 ? 2560 : j->x1;
    uint32_t outrow[2560];
    size_t bytes = (size_t)n * 4;
    int conv = 0;
    if (j->text > 0) {
        te_begin(j->te);
        for (int y = j->y0; y < j->y1; y++) {
            if (g_crowtet[y]) continue;
            size_t off = (size_t)y * j->pitch;
            te_row(j->te, g_craw, j->pitch, n, j->H, y, j->text);
            conv_lookup(j->te->f, outrow, n, true);
            memcpy(g_cproc + off, outrow, bytes);
            g_crowseq[y] = g_cseq;
            g_crowtet[y] = 1;
            conv++;
        }
    } else if (!j->next) {   // opt 0: the static band
        for (int y = j->y0; y < j->y1; y++) {
            if (g_crowtet[y]) continue;
            size_t off = (size_t)y * j->pitch;
            conv_lookup((const uint32_t*)(g_craw + off), (uint32_t*)(g_cproc + off), n, true);
            g_crowseq[y] = g_cseq;
            g_crowtet[y] = 1;
            conv++;
        }
    } else {
        const int nchunks = (j->by1 - j->by0 + INC_CHUNK - 1) / INC_CHUNK;
        for (int c; (c = __atomic_fetch_add(j->next, 1, __ATOMIC_RELAXED)) < nchunks;) {
            const int ya = j->by0 + c * INC_CHUNK, yb = ya + INC_CHUNK < j->by1 ? ya + INC_CHUNK : j->by1;
            for (int y = ya; y < yb; y++) {
                if (g_crowtet[y]) continue;
                size_t off = (size_t)y * j->pitch;
                conv_lookup((const uint32_t*)(g_craw + off), (uint32_t*)(g_cproc + off), n, true);
                g_crowseq[y] = g_cseq;
                g_crowtet[y] = 1;
                conv++;
            }
        }
    }
    j->conv = conv;
}
static void retetra_rows_job(void* j) { retetra_rows((RtJob*)j); }

// dma-buf mappings, cached per buffer (identified by its inode; a live mapping pins the buffer, so the
// inode cannot be recycled while we hold it). Round-robin eviction keeps at most 8 buffers mapped.
struct MapEnt { void* ptr; size_t size; ino_t ino; dev_t dev; bool rw; };
static MapEnt g_maps[8];
static unsigned g_map_next;
// g_maps is shared by the HWC thread and the pen ink thread (settle commit): whoever maps holds this lock for as
// long as it uses the pointer, since a later map_dmabuf may evict (munmap) it.
static pthread_mutex_t g_map_lock = PTHREAD_MUTEX_INITIALIZER;
struct MapGuard { MapGuard() { pthread_mutex_lock(&g_map_lock); } ~MapGuard() { pthread_mutex_unlock(&g_map_lock); } };

static void* map_dmabuf(int fd, size_t need, bool rw) {
    struct stat st;
    if (fstat(fd, &st) != 0) return nullptr;
    for (MapEnt& e : g_maps)
        if (e.ptr && e.ino == st.st_ino && e.dev == st.st_dev && (e.rw || !rw)) return e.size >= need ? e.ptr : nullptr;
    off_t sz = lseek(fd, 0, SEEK_END);
    if (sz < (off_t)need) { if (sz < 0) sz = (off_t)need; else return nullptr; }
    void* p = mmap(nullptr, (size_t)sz, rw ? (PROT_READ | PROT_WRITE) : PROT_READ, MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) return nullptr;
    MapEnt& e = g_maps[g_map_next++ % 8];
    if (e.ptr) munmap(e.ptr, e.size);
    e = {p, (size_t)sz, st.st_ino, st.st_dev, rw};
    return p;
}

static void dmabuf_sync(int fd, uint64_t flags) {
    struct dma_buf_sync s = {flags};
    ioctl(fd, DMA_BUF_IOCTL_SYNC, &s);
}

// Like stock's dirty area: % of the screen covered by the bounding box of the 8x8 cells that changed since the
// last call (a cell = mean luma of 4 samples, changed by more than ~8 %). A page of text on white changes only the
// cells with ink, so a plain changed-cell count would miss page turns; the box does not. HWC thread only.
static int frame_change_pct(int fd, int w, int h, int stride_px) {
    if (fd < 0 || w <= 0 || h <= 0 || w > 2480 || h > 1860) return 100;
    MapGuard mg;
    size_t need = (size_t)stride_px * h * 4;
    const uint8_t* p = (const uint8_t*)map_dmabuf(fd, need, false);
    if (!p) return 100;
    dmabuf_sync(fd, DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ);
    int tw = w / 8, th = h / 8, x0 = tw, x1 = -1, y0 = th, y1 = -1;
    for (int ty = 0; ty < th; ty++) {
        const uint8_t* r0 = p + ((size_t)(ty * 8 + 2) * stride_px) * 4;
        const uint8_t* r1 = p + ((size_t)(ty * 8 + 6) * stride_px) * 4;
        for (int tx = 0; tx < tw; tx++) {
            size_t a = (size_t)(tx * 8 + 2) * 4, b = (size_t)(tx * 8 + 6) * 4;
            const uint8_t* s4[4] = {r0 + a, r0 + b, r1 + a, r1 + b};
            int sum = 0;
            for (int k = 0; k < 4; k++) sum += (s4[k][0] * 77 + s4[k][1] * 150 + s4[k][2] * 29) >> 8;
            uint8_t y = (uint8_t)(sum >> 2);
            uint8_t& t = g_thumb[ty * tw + tx];
            if (g_thumb_valid && (y > t ? y - t : t - y) > 20) {
                if (tx < x0) x0 = tx; if (tx > x1) x1 = tx;
                if (ty < y0) y0 = ty; if (ty > y1) y1 = ty;
            }
            t = y;
        }
    }
    dmabuf_sync(fd, DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ);
    bool first = !g_thumb_valid;
    g_thumb_valid = true;
    if (first) return 100;
    return x1 < 0 ? 0 : (x1 - x0 + 1) * (y1 - y0 + 1) * 100 / (tw * th);
}

// A band of rows to convert. With `raw` set (incremental pass), a row equal to its copy in `raw` is skipped and a
// converted row is copied into `raw`; `done` counts the rows converted.
struct ColorJob { const uint8_t* src; uint8_t* dst; uint8_t* raw; size_t pitch; int x0, x1, y0, y1; bool force; int done; bool tetra; };

static void color_rows(ColorJob* j) {
    int n = j->x1 - j->x0;
    uint32_t in[2560], out[2560];            // one row; bulk copies are much faster than pixel-wise
    if (n > 2560) n = 2560;                  // access on uncached buffers
    size_t bytes = (size_t)n * 4;
    int done = 0;
    for (int y = j->y0; y < j->y1; y++) {
        size_t off = (size_t)y * j->pitch + (size_t)j->x0 * 4;
        memcpy(in, j->src + off, bytes);
        if (j->raw) {
            if (!j->force && memcmp(in, j->raw + off, bytes) == 0) continue;   // unchanged since the row was last converted
            memcpy(j->raw + off, in, bytes);
        }
        conv_lookup(in, out, n, j->tetra);
        memcpy(j->dst + off, out, bytes);
        done++;
    }
    j->done = done;
}

// Persistent worker pool (review 2026-10-21: three threads were created and joined on every commit). The caller
// works too, so `g_color_threads` is the total; workers block on a condvar between frames.
static pthread_mutex_t g_pool_mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_pool_cv = PTHREAD_COND_INITIALIZER, g_pool_done = PTHREAD_COND_INITIALIZER;
static void (*g_pool_fn)(void*);
static char* g_pool_jobs;
static size_t g_pool_jobsz;
static int g_pool_njobs, g_pool_next, g_pool_pending, g_pool_threads;
static uint64_t g_pool_gen;

static void pool_work() {   // take jobs until none are left
    for (;;) {
        pthread_mutex_lock(&g_pool_mx);
        if (g_pool_next >= g_pool_njobs) { pthread_mutex_unlock(&g_pool_mx); return; }
        void* j = g_pool_jobs + g_pool_jobsz * (size_t)g_pool_next++;
        pthread_mutex_unlock(&g_pool_mx);
        g_pool_fn(j);
        pthread_mutex_lock(&g_pool_mx);
        if (--g_pool_pending == 0) pthread_cond_broadcast(&g_pool_done);
        pthread_mutex_unlock(&g_pool_mx);
    }
}

static void* pool_thread(void*) {
    uint64_t seen = 0;
    for (;;) {
        pthread_mutex_lock(&g_pool_mx);
        while (g_pool_gen == seen) pthread_cond_wait(&g_pool_cv, &g_pool_mx);
        seen = g_pool_gen;
        pthread_mutex_unlock(&g_pool_mx);
        pool_work();
    }
    return nullptr;
}

// Run fn on each of the n jobs (jobsz bytes apart) on the pool and this thread; returns when all are done.
// Serialised by the caller (g_map_lock).
static void pool_run(void (*fn)(void*), void* jobs, size_t jobsz, int n, int threads) {
    int want = clampi(threads, 1, 8) - 1;
    while (g_pool_threads < want) {
        pthread_t th;
        if (pthread_create(&th, nullptr, pool_thread, nullptr) != 0) break;
        pthread_detach(th);
        g_pool_threads++;
    }
    pthread_mutex_lock(&g_pool_mx);
    g_pool_fn = fn; g_pool_jobs = (char*)jobs; g_pool_jobsz = jobsz; g_pool_njobs = n; g_pool_next = 0; g_pool_pending = n; g_pool_gen++;
    pthread_cond_broadcast(&g_pool_cv);
    pthread_mutex_unlock(&g_pool_mx);
    pool_work();
    pthread_mutex_lock(&g_pool_mx);
    while (g_pool_pending > 0) pthread_cond_wait(&g_pool_done, &g_pool_mx);
    pthread_mutex_unlock(&g_pool_mx);
}

static void color_rows_job(void* j) { color_rows((ColorJob*)j); }

static int dmabuf_alloc(size_t len, uint32_t flags);   // ION dma-buf (defined with the pen ink layer below)

#define ION_FLAG_CACHED_ 1
struct COut { int fd; uint8_t* map; uint32_t synced; };
static COut      g_cout[COUT_N] = {{-1, nullptr, 0}, {-1, nullptr, 0}, {-1, nullptr, 0}};
static int       g_cout_next;
static int       g_cout_last = -1;            // fd of the last buffer committed (dump)
static size_t    g_cout_len;
static uint32_t  g_cout_stride, g_cout_height;
static uint64_t g_cstat_frames, g_cstat_rows, g_cstat_us;   // dump stats

static void cout_release() {
    for (int i = 0; i < COUT_N; i++) {
        if (g_cout[i].map) munmap(g_cout[i].map, g_cout_len);
        if (g_cout[i].fd >= 0) close(g_cout[i].fd);
        g_cout[i] = {-1, nullptr, 0};
    }
    g_cout_len = 0;
}

static bool cout_prepare(uint32_t stride, uint32_t height) {
    size_t need = (size_t)stride * 4 * height;
    if (g_cout[0].fd >= 0 && g_cout_stride == stride && g_cout_height == height && g_cout_len >= need) return true;
    cout_release();
    for (int i = 0; i < COUT_N; i++) {
        int fd = dmabuf_alloc(need, ION_FLAG_CACHED_);   // cached: the pass writes it; DMA_BUF_SYNC_END flushes for the kernel
        void* m = fd >= 0 ? mmap(nullptr, need, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0) : MAP_FAILED;
        if (m == MAP_FAILED) { if (fd >= 0) close(fd); cout_release(); return false; }
        g_cout[i] = {fd, (uint8_t*)m, 0};
    }
    g_cout_len = need; g_cout_stride = stride; g_cout_height = height;
    uint8_t* proc = (uint8_t*)realloc(g_cproc, need);
    uint8_t* raw = (uint8_t*)realloc(g_craw, need);
    uint32_t* seq = (uint32_t*)realloc(g_crowseq, (size_t)height * sizeof(uint32_t));
    uint8_t* chg = (uint8_t*)realloc(g_cchg, (size_t)height);
    uint8_t* tet = (uint8_t*)realloc(g_crowtet, (size_t)height);
    if (!proc || !raw || !seq || !chg || !tet) { cout_release(); return false; }
    g_cproc = proc; g_craw = raw; g_crowseq = seq; g_cchg = chg; g_crowtet = tet;
    memset(g_crowseq, 0, (size_t)height * sizeof(uint32_t));
    memset(g_crowtet, 0, (size_t)height);
    g_craw_valid = false;
    LOGI("colour: %d own commit buffers %ux%u (%zu B each, cached ION) fds=%d,%d,%d + processed and raw copies",
         COUT_N, stride, height, need, g_cout[0].fd, g_cout[1].fd, g_cout[2].fd);
    return true;
}

// ---- HD 256 smoothing (knob smooth; research/phase-d/color/HD256-SMOOTHING.md) ---------------------------------
// Our own implementation of what the stock HWC's imageSmoothing does: Floyd-Steinberg per channel to the 16 levels
// the panel shows (0, 17, .. 255; the kernel's floor to 4 bits keeps them), in 8 vertical strips that no error
// crosses, and a pixel whose input equals the last smoothed input keeps its last output, so the grain does not crawl
// over unchanged content. Like stock's fast path it starts at the first changed row with zero error (the exact
// variant recurses from row 0; the difference is invisible). Input g_cproc, previous input g_csm_in, output g_csm.
static uint8_t* g_csm;            // smoothed frame (what the commit buffers get while smoothing)
static uint8_t* g_csm_in;         // the g_cproc rows it was made from
static size_t   g_csm_len;
static bool     g_csm_valid;               // reuse allowed (smooth 1 only)
static int      g_csm_last;                // lab10: the smoothing kind of the last pass (0 none, 1 Floyd-Steinberg, 2 mask dither)


// 0.1.64: the Floyd-Steinberg pass. The scalar loop of 0.1.63 is bound by the latency of its dependency chain (the error carried to the
// right pixel: shift, clamp, multiply, subtract, multiply, add ... per pixel), not by instructions. The same arithmetic is done with
//  - the three channels of a pixel in one 4-lane vector (lane 3 stays 0: the alpha byte is copied from the input),
//  - the right error and the two pending next-row sums in registers instead of read-modify-write on a row buffer, and
//  - FS_R consecutive rows of a strip as a wavefront: row r+1 runs two pixels behind row r (it needs the error that row r sends to
//    its pixel t only after row r has processed pixel t+1), so FS_R independent chains are in flight at once.
// Everything is exact integer arithmetic (sums, shifts, multiplies, min/max), so every error value, every quantised level and every
// stored byte is the same as in the scalar loop: per channel v = clamp(px + (err >> 4), 0, 255); q = ((v * 240 + 2160) >> 12) * 17 (the nearest of the 16 panel levels); e = v - q;
// err[right] += 7e; next row: err[left] += 3e, err[down] += 5e, err[right] += e (the bottom row of the pass sends nothing down).
typedef int32_t fs_v4 __attribute__((vector_size(16)));
static inline fs_v4 fs_widen(uint32_t rgb) {   // lanes: r, g, b, 0 (rgb has the alpha byte cleared)
#if defined(__aarch64__)
    return (fs_v4)vreinterpretq_s32_u32(vmovl_u16(vget_low_u16(vmovl_u8(vcreate_u8((uint64_t)rgb)))));
#else
    return fs_v4{(int32_t)(rgb & 255), (int32_t)((rgb >> 8) & 255), (int32_t)((rgb >> 16) & 255), 0};
#endif
}
static inline fs_v4 fs_clamp255(fs_v4 v) {
#if defined(__aarch64__)
    return (fs_v4)vmaxq_s32(vminq_s32((int32x4_t)v, vdupq_n_s32(255)), vdupq_n_s32(0));
#else
    fs_v4 m0 = v < 0, m1 = v > 255;
    v = v & ~m0;
    return (v & ~m1) | (fs_v4{255, 255, 255, 255} & m1);
#endif
}
static inline uint32_t fs_pack(fs_v4 q) {      // r | g << 8 | b << 16 (lanes are 0..255)
#if defined(__aarch64__)
    const uint16x4_t h = vmovn_u32((uint32x4_t)q);
    return vget_lane_u32(vreinterpret_u32_u8(vmovn_u16(vcombine_u16(h, h))), 0);
#else
    return (uint32_t)q[0] | ((uint32_t)q[1] << 8) | ((uint32_t)q[2] << 16);
#endif
}

struct SmoothJob { size_t pitch; int x0, x1, y0, y1; bool reuse; uint32_t cseq; };   // one strip x0..x1, rows y0..y1; cseq = the pass number (rows with this stamp were converted in this pass)

#define FS_R 4               // rows in flight (wavefront depth)
#define FS_ARR (FS_R + 1)    // error row buffers rotating through the group
struct FsRow {
    const uint32_t* s; uint32_t* ps; uint32_t* o;   // this row of g_cproc / g_csm_in / g_csm at the strip's first pixel
    fs_v4 *cur, *nxt;                                // error sums of this row / of the next row (one vector per pixel)
    fs_v4 carry, p0, p1;                             // 7e of the left pixel; pending sums for next-row pixels t-1 and t
    bool store, down;                                // write the output (else: only propagate the error: the row did not change); a row follows
};

// One pixel of one row. A pixel equal to the one smoothed last time keeps its last output (reuse): o and ps already hold the values then.
static inline void fs_pix(FsRow& L, int t, bool reuse) {
    const uint32_t px = L.s[t];
    const fs_v4 v = fs_clamp255(fs_widen(px & 0x00ffffffu) + ((L.cur[t] + L.carry) >> 4));
    const fs_v4 q = ((v * 240 + 2160) >> 12) * 17;
    const fs_v4 e = v - q;
    if (L.store && (!reuse || L.ps[t] != px)) { L.o[t] = fs_pack(q) | (px & 0xff000000u); L.ps[t] = px; }
    L.carry = e * 7;
    if (L.down) {
        if (t > 0) L.nxt[t - 1] = L.p0 + e * 3;
        L.p0 = L.p1 + e * 5;
        L.p1 = e;
    }
}

// R rows of one strip (w pixels) as a wavefront; row r is 2r pixels behind row 0.
template <int R>
static void fs_group(FsRow* L, int w, bool reuse) {
    for (int r = 0; r < R; r++) L[r].carry = L[r].p0 = L[r].p1 = fs_v4{0, 0, 0, 0};
    const int t0 = 2 * (R - 1), tend = w + 2 * (R - 1);
    auto guarded = [&](int t) {
        for (int r = 0; r < R; r++) {
            const int u = t - 2 * r;
            if (u >= 0 && u < w) fs_pix(L[r], u, reuse);
            else if (u == w && L[r].down) L[r].nxt[w - 1] = L[r].p0;   // the last pixel's pending sum is final
        }
    };
    int t = 0;
    for (; t < t0 && t <= tend; t++) guarded(t);
    if (t < w) {                       // steady state: every row active; the row state lives in local copies (registers)
        FsRow M[R];
        for (int r = 0; r < R; r++) M[r] = L[r];
        for (; t < w; t++) for (int r = 0; r < R; r++) fs_pix(M[r], t - 2 * r, reuse);
        for (int r = 0; r < R; r++) L[r] = M[r];
    }
    for (; t <= tend; t++) guarded(t);
}

static inline int q16(int v) { return ((v * 240 + 2160) >> 12) * 17; }   // nearest of the 16 levels (scalar loop, opt 0)
// opt 0: the 0.1.63 scalar loop (kept only for the A/B knob; same output as smooth_strip below)
static void smooth_strip_scalar(SmoothJob* j) {
    int w = j->x1 - j->x0;
    if (w <= 0 || w > 320) return;
    static thread_local int32_t err[3][2][323];   // FS numerators (x16) per channel, this row / next row, +1 guard
    for (int c = 0; c < 3; c++) memset(err[c][j->y0 & 1], 0, sizeof(err[c][0]));
    for (int y = j->y0; y < j->y1; y++) {
        int cp = y & 1, np = cp ^ 1;
        for (int c = 0; c < 3; c++) memset(err[c][np], 0, sizeof(err[c][0]));
        const uint32_t* s = (const uint32_t*)(g_cproc + (size_t)y * j->pitch);
        uint32_t* ps = (uint32_t*)(g_csm_in + (size_t)y * j->pitch);
        uint32_t* o = (uint32_t*)(g_csm + (size_t)y * j->pitch);
        bool down = y < j->y1 - 1;
        for (int x = j->x0; x < j->x1; x++) {
            int i = x - j->x0 + 1;
            uint32_t px = s[x], out = px & 0xff000000u;
            int e[3];
            for (int c = 0; c < 3; c++) {
                int v = (int)((px >> (8 * c)) & 0xff) + (err[c][cp][i] >> 4);
                v = v < 0 ? 0 : (v > 255 ? 255 : v);
                int q = q16(v);
                e[c] = v - q;
                out |= (uint32_t)q << (8 * c);
            }
            if (j->reuse && ps[x] == px) out = o[x];
            o[x] = out; ps[x] = px;
            bool right = x < j->x1 - 1;
            for (int c = 0; c < 3; c++) {
                if (right) err[c][cp][i + 1] += 7 * e[c];
                if (down) {
                    if (i > 1) err[c][np][i - 1] += 3 * e[c];
                    err[c][np][i] += 5 * e[c];
                    if (right) err[c][np][i + 1] += e[c];
                }
            }
        }
    }
}

static void smooth_strip(SmoothJob* j) {
    if (!g_opt_pass) { smooth_strip_scalar(j); return; }
    const int w = j->x1 - j->x0;
    if (w <= 0 || w > 320) return;           // a strip wider than 320 pixels is skipped (stride > 2560 never reaches the pass)
    fs_v4 err[FS_ARR][320];
    memset(err, 0, sizeof err);
    int c0 = 0;
    for (int y = j->y0; y < j->y1;) {
        const int R = j->y1 - y < FS_R ? j->y1 - y : FS_R;
        FsRow L[FS_R];
        for (int r = 0; r < R; r++) {
            const size_t off = (size_t)(y + r) * j->pitch;
            L[r].s = (const uint32_t*)(g_cproc + off) + j->x0;
            L[r].ps = (uint32_t*)(g_csm_in + off) + j->x0;
            L[r].o = (uint32_t*)(g_csm + off) + j->x0;
            L[r].cur = err[(c0 + r) % FS_ARR]; L[r].nxt = err[(c0 + r + 1) % FS_ARR];
            L[r].store = !j->reuse || g_crowseq[y + r] == j->cseq;   // rows not converted in this pass keep their output (equal input)
            L[r].down = y + r < j->y1 - 1;
        }
        switch (R) {
            case 4: fs_group<4>(L, w, j->reuse); break;
            case 3: fs_group<3>(L, w, j->reuse); break;
            case 2: fs_group<2>(L, w, j->reuse); break;
            default: fs_group<1>(L, w, j->reuse); break;
        }
        c0 = (c0 + R) % FS_ARR;
        y += R;
    }
}

static void smooth_strip_job(void* j) { smooth_strip((SmoothJob*)j); }

// ---- lab10: CFA-aware mask dither (knob smooth 2; research/phase-d/gpu-roadmap-20261208/dither/REPORT.md) -----------------------------
// Stateless per-pixel replacement for the Floyd-Steinberg pass, same modes (177 / 180), same place in the pipeline (after the colour table, before the
// copy into the commit buffer) and the same output level set as FS: 17 * k, k = 0..15 (q16 above: the nearest of the 16 panel levels). Rule, per channel,
// with ONE mask value m for R, G and B:  b = v / 17, r = v - 17 b, up = 512 r > 17 (2 m + 1), out = 17 (b + up).
// With r integer the test is r > thr[m], thr[m] = floor(17 (2 m + 1) / 512) (0..16): the byte version below uses that (8-bit compare, no widening of the
// threshold). The mask is indexed by the pixel of the commit buffer, (y mod 255, x mod 255): 255 = 3 x 85 keeps the panel colour filter's sub-lattices
// aligned (never & 255). The grain is anchored to the screen, not to the content: a row dithers the same way whatever else changed, so there is no state
// (no error carry, no previous-input cache) and a mode flip needs no pass of its own beyond restamping the rows (color_apply_inc).
static uint8_t g_dthr[255 * 255];      // thr[m] per mask texel, built once from kMask255
static bool g_dthr_ready;              // set before any pool job runs (color_apply_inc, commit thread, MapGuard held)
static void dither_init() {
    if (g_dthr_ready) return;
    for (int i = 0; i < 255 * 255; i++) g_dthr[i] = (uint8_t)((17u * (2u * kMask255[i] + 1u)) >> 9);
    g_dthr_ready = true;
}
// scalar reference of one 8-bit channel (also the host test's reference): m = the mask value, not the threshold
static inline uint32_t dither_ch(uint32_t v, uint32_t m) {
    const uint32_t b = v / 17u, r = v - 17u * b;
    return 17u * (b + (512u * r > 17u * (2u * m + 1u) ? 1u : 0u));
}
static void dither_row_scalar(const uint32_t* s, uint32_t* o, int n, int y) {
    const uint8_t* mr = kMask255 + (size_t)(y % 255) * 255;
    int mx = 0;
    for (int x = 0; x < n; x++) {
        const uint32_t px = s[x], m = mr[mx];
        if (++mx == 255) mx = 0;
        o[x] = dither_ch(px & 255u, m) | (dither_ch((px >> 8) & 255u, m) << 8) | (dither_ch((px >> 16) & 255u, m) << 16) | (px & 0xff000000u);
    }
}
// One row, n pixels (n <= 2560) from x = 0: mask thresholds repeated into a linear row, then 16 pixels per iteration.
static void dither_row(const uint32_t* s, uint32_t* o, int n, int y) {
    if (!g_opt_pass) { dither_row_scalar(s, o, n, y); return; }
    uint8_t tl[2560 + 16] __attribute__((aligned(16)));
    const uint8_t* tr = g_dthr + (size_t)(y % 255) * 255;
    for (int x = 0; x < n; x += 255) memcpy(tl + x, tr, (size_t)(n - x < 255 ? n - x : 255));
    int x = 0;
#if defined(__aarch64__)
    const uint8x16_t c241 = vdupq_n_u8(241), c17 = vdupq_n_u8(17);
    const uint32x4_t amask = vdupq_n_u32(0xff000000u);
    for (; x + 16 <= n; x += 16) {
        const uint8x16_t t = vld1q_u8(tl + x);
        const uint8x16x2_t z0 = vzipq_u8(t, t);
        const uint8x16x2_t za = vzipq_u8(z0.val[0], z0.val[0]), zb = vzipq_u8(z0.val[1], z0.val[1]);   // 4 pixels x 4 bytes each
        const uint8x16_t th[4] = {za.val[0], za.val[1], zb.val[0], zb.val[1]};
        for (int q = 0; q < 4; q++) {
            const uint8x16_t v = vld1q_u8((const uint8_t*)(s + x + 4 * q));
            // b = (v * 241) >> 12 = v / 17 for v = 0..255 (checked exhaustively on the host)
            const uint8x16_t b = vcombine_u8(vmovn_u16(vshrq_n_u16(vmull_u8(vget_low_u8(v), vget_low_u8(c241)), 12)), vmovn_u16(vshrq_n_u16(vmull_u8(vget_high_u8(v), vget_high_u8(c241)), 12)));
            const uint8x16_t base = vmulq_u8(b, c17);                       // 17 b
            const uint8x16_t r = vsubq_u8(v, base);
            const uint8x16_t up = vandq_u8(vcgtq_u8(r, th[q]), c17);        // 17 where r > thr
            const uint8x16_t res = vaddq_u8(base, up);
            vst1q_u8((uint8_t*)(o + x + 4 * q), vbslq_u8(vreinterpretq_u8_u32(amask), v, res));   // alpha byte from the input
        }
    }
#endif
    if (x < n) {   // tail (never with 2480 / 2560 wide rows; kept for any other width)
        for (; x < n; x++) {
            const uint32_t px = s[x], m = kMask255[(size_t)(y % 255) * 255 + (size_t)(x % 255)];
            o[x] = dither_ch(px & 255u, m) | (dither_ch((px >> 8) & 255u, m) << 8) | (dither_ch((px >> 16) & 255u, m) << 16) | (px & 0xff000000u);
        }
    }
}
// The rows of g_cproc newer than the commit buffer's `synced`, dithered straight into the commit buffer (the same rows copy_rows_job copies for FS).
struct DitherJob { uint8_t* out; const uint8_t* from; uint32_t synced; size_t pitch; int n, H, copied; int* next; int y0, y1; };
static void dither_rows_job(void* v) {
    DitherJob* j = (DitherJob*)v;
    int c = 0;
    auto rows = [&](int ya, int yb) {
        for (int y = ya; y < yb; y++)
            if (g_crowseq[y] > j->synced) { dither_row((const uint32_t*)(j->from + (size_t)y * j->pitch), (uint32_t*)(j->out + (size_t)y * j->pitch), j->n, y); c++; }
    };
    if (j->next) {
        for (int ya; (ya = inc_chunk_start(j->next, j->H)) >= 0;) rows(ya, ya + INC_CHUNK < j->H ? ya + INC_CHUNK : j->H);
    } else {
        rows(j->y0, j->y1);
    }
    j->copied = c;
}

// The rows of g_csm newer than the commit buffer's `synced` into the commit buffer, in dynamically scheduled chunks (they are contiguous
// rows, often all in one static band).
struct CopyJob { uint8_t* out; const uint8_t* from; uint32_t synced; size_t pitch, bytes; int H, copied; int* next; int y0, y1; };   // next == null (opt 0): the static band y0..y1

static void copy_rows_job(void* v) {
    CopyJob* j = (CopyJob*)v;
    int n = 0;
    auto rows = [&](int ya, int yb) {
        for (int y = ya; y < yb; y++)
            if (g_crowseq[y] > j->synced) { memcpy(j->out + (size_t)y * j->pitch, j->from + (size_t)y * j->pitch, j->bytes); n++; }
    };
    if (j->next) {
        for (int ya; (ya = inc_chunk_start(j->next, j->H)) >= 0;) rows(ya, ya + INC_CHUNK < j->H ? ya + INC_CHUNK : j->H);
    } else {
        rows(j->y0, j->y1);
    }
    j->copied = n;
}

// Incremental pass: client target -> the next of our commit buffers. *fd = that buffer, *rows = rows converted,
// *copied = rows refreshed in the buffer. `smooth`: HD 256 smoothing after the conversion (the buffer gets the
// smoothed rows). `text`: text enhancement strength (text_mode of the commit's mode; 0 = off). g_cte_us = the thread
// time of the text filter in this pass. False = not done (caller commits the client target unprocessed).
static uint64_t g_cte_us, g_cstat_te_us;     // last pass / sum over the passes with text on
static uint64_t g_cstat_te_frames;
// Called only with MapGuard held. Invalidate the output, not the colour table.
// A change of the knob converts every row again, except 0 -> 2: nothing in the cache is tetra then, and the retetra
// pass fills the rows in later. The row tags restart at 0 (nearest).
static void refresh_pixel_interp() {
    const int wanted = __atomic_load_n(&g_pixel_interp, __ATOMIC_RELAXED);
    if (wanted == g_pi_applied) return;
    const int old = g_pi_applied;
    g_pi_applied = wanted;
    if (old == 0 && wanted == 2) return;
    g_craw_valid = false;
    g_csm_valid = false;
    if (g_crowtet && g_cout_height) memset(g_crowtet, 0, (size_t)g_cout_height);
}
// retetra: this pass belongs to a refresh that is sent anyway (settled GC16 / scroll end / wake / vendor GC16): with
// pixel_interp 2 (and not in Pen mode) the rows still converted with nearest are converted again with tetra, in bands
// of RT_BAND rows; the pass stops between bands while an HWC commit waits for g_commit_lock (rows left stay nearest).
// No panel update of its own: the caller sends exactly the commit it would send without it.
#define RT_BAND 200
static uint64_t g_pi_rt_rows, g_pi_rt_passes, g_pi_rt_bails;   // MapGuard; log only
static int g_pi_last_rt = -1;   // rows the last color_apply_inc re-converted with tetra; -1 = no retetra pass (recommit log)
// ct_fp window fingerprint (the same sparse row hash as gpush::fp_take, here taken on the pass's own mapping inside its dma-buf read sync).
#define WFP_ROWS 48
struct WFp { bool ok; uint64_t t_ns; uint32_t row[WFP_ROWS]; };
static uint32_t wfp_hash_row(const uint8_t* r, size_t bytes) {
    uint64_t h = 1469598103934665603ull; const uint64_t* w = (const uint64_t*)r;
    for (size_t i = 0; i < bytes / 8; i++) { h ^= w[i]; h *= 1099511628211ull; h ^= h >> 29; }
    return (uint32_t)(h ^ (h >> 32));
}
__attribute__((noinline)) static void wfp_take(WFp* f, const uint8_t* p, size_t pitch, uint32_t height) {
    f->ok = false; f->t_ns = now_ns();
    if (!p || height < 2) return;
    for (int i = 0; i < WFP_ROWS; i++) f->row[i] = wfp_hash_row(p + (size_t)((uint64_t)i * (height - 1) / (WFP_ROWS - 1)) * pitch, pitch);
    f->ok = true;
}
__attribute__((noinline)) static int wfp_changed(const WFp& a, const WFp& b) {   // sample rows that differ; -1 = a fingerprint is missing
    if (!a.ok || !b.ok) return -1;
    int c = 0;
    for (int i = 0; i < WFP_ROWS; i++) if (a.row[i] != b.row[i]) c++;
    return c;
}
static int ct_pick(int wait_ms, CtPick* pk);   // defined with the ring below (default argument there)
static CtVal ct_validate_locked(uint64_t seq, ino_t ino);

// GPU live mode (gpu = 2, lab7; research/phase-d/gpu-live-20261208/DESIGN.md section 4). A commit that the GPU converted writes none of the CPU
// caches below, so they describe an old frame. lv_invalidate_cpu_caches() (called for every GPU frame handed to the kernel) marks them stale and
// the next color_apply_inc, whoever calls it (HWC thread or the settled-GC16 helper), runs as a forced full pass: every row is scanned, converted,
// stamped with the new pass number and therefore copied into each of the three COUT buffers when that buffer is next used. g_lv_dirty is false
// forever with gpu != 2, so nothing changes for gpu 0 / 1. g_lv_resync_pass: the last color_apply_inc was such a pass (instrumentation only).
static bool g_lv_dirty, g_lv_resync_pass;   // MapGuard
static void lv_invalidate_cpu_caches() { MapGuard mg; g_craw_valid = false; g_csm_valid = false; g_lv_dirty = true; }

// ct_snap / ct_fp accounting + the 'ct fp' log line of one pass (commit thread).
__attribute__((noinline)) static void snap_account(SnapPass& sp, bool snap, bool track, bool want_ev, bool fpw, const CtPick& lpk, int fp_changed, uint32_t fp_us) {
    if (fpw) {
        sp.fp = fp_changed; sp.fp_us = fp_us;
        LOGI("ct fp: ct_snap=%d result=%s changed=%d/%d window_us=%u seq=%" PRIu64 " ino=%llu newest_at_pick=%" PRIu64 " dist_pick=%d dist_end=%d reapp=%d distinct=%d valid=%d scans=%d retries=%d idx=%d fallback=%d",
             (int)snap, sp.fp < 0 ? "n/a" : sp.fp ? "TORN" : "clean", sp.fp, WFP_ROWS, sp.fp_us, lpk.seq, (unsigned long long)lpk.ino, lpk.newest,
             sp.dpick, sp.dend, (int)sp.reapp, sp.distinct, (int)sp.valid, sp.scans, sp.retries, lpk.idx, (int)lpk.fallback);
    }
    g_snc = sp;
    if (want_ev) {
        SnapWin& q = g_snw;
        q.passes++; g_snl_passes++;
        q.scans += (uint32_t)sp.scans; g_snl_scans += (uint64_t)sp.scans;
        q.retries += (uint32_t)sp.retries; g_snl_retries += (uint64_t)sp.retries;
        if (snap && !track) q.noring++;
        if (snap && track && !sp.valid) { q.unval++; g_snl_unval++; }
        if (track) {
            (sp.dpick <= 0 ? q.d0 : sp.dpick == 1 ? q.d1 : sp.dpick == 2 ? q.d2 : q.d3p)++;
            (sp.dend <= 0 ? q.de0 : sp.dend == 1 ? q.de1 : sp.dend == 2 ? q.de2 : q.de3p)++;
            if (sp.reapp) q.reapp_end++;
        }
        q.scan_us += sp.scan_us; q.conv_us += sp.conv_us;
        if (sp.scan_us > q.scan_max) q.scan_max = sp.scan_us;
        if (sp.conv_us > q.conv_max) q.conv_max = sp.conv_us;
        if (sp.fp >= 0) { q.fp_n++; g_snl_fp_n++; if (sp.fp > 0) { q.fp_changed++; g_snl_fp_changed++; } }
    }
}

// pk: the caller's ring pick for src_fd (updated to the buffer finally read); used_fd: the client target finally read (ct_snap re-scan).
#ifndef BENCH_MARK
#define BENCH_MARK(i) ((void)0)   // stage timers of the host benchmark (research/phase-d/color-pass-opt-20261208); nothing in the shim
#endif
static bool color_apply_inc(int src_fd, uint32_t stride, uint32_t height, int* fd, int* rows, int* copied, int smooth, int text,
                            bool retetra, CtPick* pk = nullptr, int* used_fd = nullptr) {
    MapGuard mg;
    BENCH_MARK(0);
    g_snc = SnapPass{false, false, false, false, 0, 0, -1, -1, 0, 0, 0, -1, 0};
    refresh_pixel_interp();
    g_opt_pass = __atomic_load_n(&g_opt, __ATOMIC_RELAXED) != 0;   // one value for the whole pass
    *rows = 0; *copied = 0; *fd = -1; g_cte_us = 0;
    if (g_perf) g_pfi = PfInc{0, 0, 0, 0, 0, -1, 0, false, false, 0, 0};
    if (stride == 0 || height == 0 || stride > 2560) return false;
    if (g_ct_buf.valid && (g_ct_buf.stride != (int32_t)stride || g_ct_buf.h != (int32_t)height)) return false;
    if (!cout_prepare(stride, height)) return false;
    bool rebuilt = memcmp(&g_cp_built, &g_cp_eff, sizeof(ColorParams)) != 0;
    if (rebuilt) build_tables();
    if (g_use3d && !g_ctab) return false;
    size_t pitch = (size_t)stride * 4, need = pitch * height;
    const uint8_t* s = (const uint8_t*)map_dmabuf(src_fd, need, false);
    if (!s) return false;
    COut& k = g_cout[g_cout_next];
    g_cout_next = (g_cout_next + 1) % COUT_N;
    bool force = !g_craw_valid || rebuilt || g_lv_dirty;
    if (g_lv_dirty) { g_lv_dirty = false; g_lv_resync_pass = true; }   // cleared only here, after every early return: a failed pass leaves the next one forced
    if (smooth == 2) dither_init();   // lab10: mask dither needs no frame store (g_csm / g_csm_in untouched)
    if (smooth == 1 && g_csm_len != need) {
        uint8_t* a = (uint8_t*)realloc(g_csm, need);
        uint8_t* b = a ? (uint8_t*)realloc(g_csm_in, need) : nullptr;
        if (a) g_csm = a;
        if (b) g_csm_in = b;
        if (!a || !b) { g_csm_len = 0; smooth = 0; } else g_csm_len = need;
        g_csm_valid = false;
    }
    // `force` = every row is stamped and brought to the commit buffer again; `hard` = every row is also converted again.
    // A change of the smoothing source only needs the former: g_cproc is still convert(g_craw) for every row (the cache invariant),
    // so the rows whose tag already is the wanted one are restamped without conversion (`soft`, 0.1.64; same bytes, stamps, counts).
    // lab8: the two kinds of force are kept apart HERE. `hard` is captured from `force` right after its initial value, which holds every
    // reason that makes the CPU caches (g_craw / g_cproc) untrustworthy: !g_craw_valid (also set by lv_invalidate_cpu_caches, the table /
    // pixel_interp / buffer-size changes), a table rebuild, and g_lv_dirty (a GPU frame went to the panel without touching the caches).
    // Only the later `smooth != g_csm_last` flip raises `force` without `hard`, so soft = force && !hard is true for a smoothing-only flip
    // and never for a pass forced after GPU frames. opt 0: every force is hard (0.1.63).
    bool hard = force;
    // lab10: the kind is compared (0 / 1 / 2). Any change restamps every row (the commit buffers hold the other kind's rows). For kind 2 that is
    // all there is to it: restamping costs no conversion (soft) and the dither below runs only over rows newer than each buffer's `synced`.
    // g_csm_valid is the FS reuse cache, meaningless for kind 2; a flip to or from FS drops it as before.
    if (smooth != g_csm_last) { force = true; g_csm_valid = false; }   // every row again from the other source
    g_csm_last = smooth;
    if (text != g_cte_last) { force = true; hard = true; }   // g_cproc was converted with another strength: every row again
    g_cte_last = text;
    if (!g_opt_pass) hard = force;
    const bool soft = force && !hard;
    g_cseq++;
    dmabuf_sync(src_fd, DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ);
    dmabuf_sync(k.fd, DMA_BUF_SYNC_START | DMA_BUF_SYNC_WRITE);
    int nt = clampi(g_color_threads, 1, 8);
    int cp = 0;
    uint64_t te_ns = 0;
    // Tetra: always with knob 1; with knob 2 only in a retetra pass, outside Pen mode, on the 3D table. The first
    // bands re-convert the rows still nearest from g_craw; if all are done the rows that changed since get tetra too,
    // else (an HWC commit is waiting) they stay nearest.
    BENCH_MARK(7);
    const int pi = __atomic_load_n(&g_pixel_interp, __ATOMIC_RELAXED);
    bool tetra = pi == 1;
    int rt_rows = 0;
    g_pi_last_rt = -1;
    if (retetra && pi == 2 && !(g_use3d && !__atomic_load_n(&g_ink_mode, __ATOMIC_RELAXED)
        && __atomic_load_n(&g_commit_waiting, __ATOMIC_ACQUIRE) == 0)) {
        static Limiter LNO = {0, 10, 50};   // knob 2 asked for, pass skipped: say why (visible evidence, not silence)
        g_pfi.rt_state = 3;
        if (lim(LNO)) LOGI("retetra: skipped (%s)", !g_use3d ? "1D table in this mode" : __atomic_load_n(&g_ink_mode, __ATOMIC_RELAXED) ? "Pen mode" : "a commit is waiting");
    }
    if (retetra && pi == 2 && g_use3d && !__atomic_load_n(&g_ink_mode, __ATOMIC_RELAXED)
        && __atomic_load_n(&g_commit_waiting, __ATOMIC_ACQUIRE) == 0) {
        bool bailed = false;
        const uint64_t rt_t0 = now_ns();
        if (!force) {
            for (int y0 = 0; y0 < (int)height; y0 += RT_BAND) {
                const int y1 = y0 + RT_BAND < (int)height ? y0 + RT_BAND : (int)height;
                bool any = false;
                for (int y = y0; y < y1 && !any; y++) any = g_crowtet[y] == 0;
                if (!any) continue;
                if (__atomic_load_n(&g_commit_waiting, __ATOMIC_ACQUIRE) > 0) { bailed = true; break; }
                const int bnt = (y1 - y0) < nt * 8 ? 1 : nt;
                RtJob rj[8];
                int rnext = 0;
                for (int i = 0; i < bnt; i++)
                    rj[i] = {pitch, (int)stride, y0 + (y1 - y0) * i / bnt, y0 + (y1 - y0) * (i + 1) / bnt, text, (int)height, &g_tescr[i], 0, g_opt_pass ? &rnext : nullptr, y0, y1};
                pool_run(retetra_rows_job, rj, sizeof(RtJob), bnt, bnt);
                for (int i = 0; i < bnt; i++) rt_rows += rj[i].conv;
            }
        }
        tetra = !bailed;
        g_pi_rt_passes++; g_pi_rt_rows += (uint64_t)rt_rows; if (bailed) g_pi_rt_bails++;
        g_pi_last_rt = rt_rows;
        g_pfi.rt = rt_rows; g_pfi.rt_state = bailed ? 2 : 1;
        // A pass that did something (rows, stopped, or full) is always logged up to 200 times, then every 5th; a pass with
        // nothing to do (every row already tetra) is logged rarely. The old single limiter (burst 20, every 20th) hid passes.
        static Limiter LRT = {0, 200, 5}, LRT0 = {0, 5, 100};
        const bool acted = rt_rows > 0 || bailed || force;
        if (acted ? lim(LRT) : lim(LRT0))
            LOGI("retetra: %d rows re-converted with tetra in %.1f ms, interrupted=%s%s (totals: passes=%" PRIu64 " rows=%" PRIu64 " bails=%" PRIu64 ")",
                 rt_rows, (double)(now_ns() - rt_t0) / 1e6, bailed ? "y (rest stays nearest)" : "n", force ? ", full pass (main pass converts all rows with tetra)" : "",
                 g_pi_rt_passes, g_pi_rt_rows, g_pi_rt_bails);
    }
    // ct_snap 0: the old one-phase pass. ct_snap 1: scan (read the client target into g_craw, mark changed rows), validate against the
    // ring, re-scan a newer client target when the buffer could have been re-rendered (<= 2 times), then convert the marked rows
    // from g_craw. See the comment at inc_scan and DESIGN.md. `pk` (the caller's pick) is updated to the buffer finally read.
    SnapPass sp = {false, false, false, false, 0, 0, -1, -1, 0, 0, 0, -1, 0};
    const bool snap = g_ct_snap != 0;
    const bool track = pk && pk->seq != 0;                 // ring pick known (seq / ino / newest at pick time)
    const bool want_ev = snap || g_ct_fp > 0 || g_perf >= 2;
    static uint32_t s_fpn;
    const bool fpw = g_ct_fp > 0 && (++s_fpn % (uint32_t)g_ct_fp) == 0;
    WFp fp0, fp1; fp0.ok = fp1.ok = false;
    CtPick lpk = track ? *pk : CtPick{};
    BENCH_MARK(1);
    int cur_fd = src_fd; bool src_open = true;
    CtVal lv = {false, false, false, -1, 0, 0};
    if (track) sp.dpick = (int)(lpk.newest - lpk.seq);
    int conv;
    if (!snap) {
        if (fpw) wfp_take(&fp0, s, pitch, height);
        conv = inc_convert(s, k.map, k.synced, pitch, (int)stride, (int)height, hard, text, smooth ? nullptr : g_cproc, nt, &cp, &te_ns, tetra, soft);
        if (fpw) wfp_take(&fp1, s, pitch, height);
        sp.scans = 1;
        if (track && want_ev) { pthread_mutex_lock(&g_lock); lv = ct_validate_locked(lpk.seq, lpk.ino); pthread_mutex_unlock(&g_lock); }
    } else {
        sp.on = true;
        uint64_t thr = 0, scan_wall = 0;
        int attempt = 0;
        for (;;) {
            if (fpw) wfp_take(&fp0, s, pitch, height);
            const uint64_t a = now_ns();
            inc_scan(s, pitch, (int)stride, (int)height, hard, attempt == 0, nt, &thr);
            scan_wall += now_ns() - a;
            if (fpw) wfp_take(&fp1, s, pitch, height);
            sp.scans++;
            if (!track) break;
            pthread_mutex_lock(&g_lock); lv = ct_validate_locked(lpk.seq, lpk.ino); pthread_mutex_unlock(&g_lock);
            if (lv.ok) { sp.valid = true; break; }
            if (attempt >= 2) break;                         // still not validated: go on with what the last scan read (counted)
            CtPick p2 = {};
            const int fd2 = ct_pick(50, &p2);                // the newest complete client target (ct_snap: never a re-appeared buffer)
            if (fd2 < 0 || p2.seq == 0 || p2.seq <= lpk.seq) break;   // nothing newer to read: a re-scan of the same buffer cannot get better
            const uint8_t* s2 = (const uint8_t*)map_dmabuf(fd2, need, false);
            if (!s2) break;
            dmabuf_sync(cur_fd, DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ);
            dmabuf_sync(fd2, DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ);
            cur_fd = fd2; s = s2; lpk = p2; attempt++; sp.retries++;
        }
        BENCH_MARK(2);
        dmabuf_sync(cur_fd, DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ);   // the client target is not read again by this pass
        src_open = false;
        g_pfi.scan_us = (uint32_t)(thr / 1000);
        const uint64_t b = now_ns();
        conv = inc_convert_marked(k.map, k.synced, pitch, (int)stride, (int)height, hard, text, smooth ? nullptr : g_cproc, nt, &cp, &te_ns, tetra, soft);
        sp.conv_us = (uint32_t)((now_ns() - b) / 1000);
        sp.scan_us = (uint32_t)(scan_wall / 1000);
        if (pk && track) *pk = lpk;
    }
    if (soft && (snap || text > 0)) memset(g_cchg, 1, (size_t)height);   // the marks a forced pass leaves (every row)
    g_pfi.force = force; g_pfi.soft = soft;   // full=1 for any forced pass (soft or not), soft=1 for the soft one
    BENCH_MARK(3);
    if (used_fd) *used_fd = cur_fd;
    if (text > 0) { g_cte_us = te_ns / 1000; g_cstat_te_us += g_cte_us; g_cstat_te_frames++; }
    const uint64_t sm_t0 = g_perf ? now_ns() : 0;
    if (smooth == 2) {
        // lab10 mask dither: no strips, no state; the changed rows are dithered g_cproc -> commit buffer (BENCH_MARK 4 = start, 5 = end)
        BENCH_MARK(4);
        DitherJob dj[8];
        int dnext = 0;
        for (int i = 0; i < nt; i++)
            dj[i] = {k.map, g_cproc, k.synced, pitch, (int)stride, (int)height, 0, g_opt_pass ? &dnext : nullptr, (int)height * i / nt, (int)height * (i + 1) / nt};
        pool_run(dither_rows_job, dj, sizeof(DitherJob), nt, nt);
        for (int i = 0; i < nt; i++) cp += dj[i].copied;
    } else if (smooth == 1) {
        int top = -1, bot = -1;                      // the rows this pass converted
        for (int y = 0; y < (int)height; y++) if (g_crowseq[y] == g_cseq) { if (top < 0) top = y; bot = y + 1; }
        if (top >= 0) {
            const bool reuse = g_csm_valid;
            if (!reuse) { top = 0; bot = (int)height; }
            // Strips are independent; the jobs are queued 0, 2, 4, 6, 1, 3, 5, 7 so that neighbouring strips (which share a cache line
            // of g_csm / g_csm_in at their common edge) do not run on two threads at the same time.
            SmoothJob sj[8];
            for (int i = 0; i < 8; i++) {
                const int s8 = i < 4 ? 2 * i : 2 * (i - 4) + 1;
                sj[i] = {pitch, (int)stride * s8 / 8, (int)stride * (s8 + 1) / 8, top, bot, reuse, g_cseq};
            }
            pool_run(smooth_strip_job, sj, sizeof(SmoothJob), 8, nt);
            if (!reuse) for (int y = 0; y < (int)height; y++) g_crowseq[y] = g_cseq;
            g_csm_valid = true;
        }
        BENCH_MARK(4);
        CopyJob cj[8];
        int cnext = 0;
        for (int i = 0; i < nt; i++)
            cj[i] = {k.map, g_csm, k.synced, pitch, (size_t)stride * 4, (int)height, 0, g_opt_pass ? &cnext : nullptr, (int)height * i / nt, (int)height * (i + 1) / nt};
        pool_run(copy_rows_job, cj, sizeof(CopyJob), nt, nt);
        for (int i = 0; i < nt; i++) cp += cj[i].copied;
    }
    if (g_perf && smooth) { g_pfi.sm_us = (uint32_t)((now_ns() - sm_t0) / 1000); g_pfi.sm = smooth; }
    BENCH_MARK(5);
    dmabuf_sync(k.fd, DMA_BUF_SYNC_END | DMA_BUF_SYNC_WRITE);
    if (src_open) dmabuf_sync(cur_fd, DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ);
    k.synced = g_cseq;
    g_craw_valid = true;
    sp.ring = track; sp.reapp = lv.reapp; sp.distinct = lv.distinct;
    if (track) sp.dend = lv.dist;
    snap_account(sp, snap, track, want_ev, fpw, lpk, fpw ? wfp_changed(fp0, fp1) : -1, (fp0.ok && fp1.ok) ? (uint32_t)((fp1.t_ns - fp0.t_ns) / 1000) : 0);
    static int last_reported_request = -1, last_reported_pixel_interp = -1;
    if (conv > 0 && g_use3d) {
        const int req = prop_int("vendor.debug.hwc.shim.gc16_req", 0);
        if (req != last_reported_request || last_reported_pixel_interp != g_pi_applied) {
            last_reported_request = req;
            last_reported_pixel_interp = g_pi_applied;
            LOGI("colour-lab pixel_interp=%d mode=3d rows=%d req=%d", last_reported_pixel_interp, conv, req);
        }
    }
    BENCH_MARK(6);
    *rows = conv; *copied = cp; *fd = k.fd;
    g_cout_last = k.fd;
    return true;
}

// Full pass of one box into a caller's buffer (pen ink paths): the processed client target rendered into `dst_fd`.
// False = not done.
static bool color_apply(int src_fd, int dst_fd, uint32_t stride, uint32_t height, int left, int top, int right, int bottom, bool tetra) {
    MapGuard mg;
    refresh_pixel_interp();
    if (stride == 0 || height == 0 || stride > 2560) return false;
    if (g_ct_buf.valid && (g_ct_buf.stride != (int32_t)stride || g_ct_buf.h != (int32_t)height)) return false;
    int x0 = clampi(left, 0, (int)stride), x1 = clampi(right + 1, 0, (int)stride);
    int y0 = clampi(top, 0, (int)height), y1 = clampi(bottom + 1, 0, (int)height);
    if (x1 <= x0 || y1 <= y0) return false;
    if (memcmp(&g_cp_built, &g_cp_eff, sizeof(ColorParams)) != 0) { build_tables(); g_craw_valid = false; }
    if (g_use3d && !g_ctab) return false;
    size_t pitch = (size_t)stride * 4, need = pitch * height;
    const uint8_t* s = (const uint8_t*)map_dmabuf(src_fd, need, false);
    uint8_t* d = (uint8_t*)map_dmabuf(dst_fd, need, true);
    if (!s || !d) return false;
    dmabuf_sync(src_fd, DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ);
    dmabuf_sync(dst_fd, DMA_BUF_SYNC_START | DMA_BUF_SYNC_WRITE);
    int nt = clampi(g_color_threads, 1, 8), rows = y1 - y0;
    if (rows < nt * 8) nt = 1;
    ColorJob jobs[8];
    for (int i = 0; i < nt; i++) jobs[i] = {s, d, nullptr, pitch, x0, x1, y0 + rows * i / nt, y0 + rows * (i + 1) / nt, true, 0, tetra};
    pool_run(color_rows_job, jobs, sizeof(ColorJob), nt, nt);
    dmabuf_sync(dst_fd, DMA_BUF_SYNC_END | DMA_BUF_SYNC_WRITE);
    dmabuf_sync(src_fd, DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ);
    return true;
}

static const char* hal_format_name(int32_t f) {
    switch (f) {
        case 1: return "RGBA_8888"; case 2: return "RGBX_8888"; case 3: return "RGB_888";
        case 4: return "RGB_565"; case 5: return "BGRA_8888"; case 0x16: return "RGBA_FP16";
        case 0x2b: return "RGBA_1010102"; case 0x23: return "YCbCr_420_888";
        case 0x11: return "YCrCb_420_SP"; case 0x14: return "YCbCr_422_I";
        case 0x35: return "BLOB"; case 0x22: return "IMPLEMENTATION_DEFINED";
        case 0x38: return "R_8"; case 0x36: return "Y8"; case 0x20203859: return "Y8(fourcc)";
        default: return "?";
    }
}
static const char* comp_name(int32_t t) {
    switch (t) { case 0: return "INVALID"; case 1: return "CLIENT"; case 2: return "DEVICE";
                 case 3: return "SOLID"; case 4: return "CURSOR"; case 5: return "SIDEBAND";
                 default: return "?"; }
}
static void fourcc_str(uint32_t f, char out[5]) {
    for (int i = 0; i < 4; i++) { char c = (char)((f >> (8*i)) & 0xff); out[i] = (c >= 32 && c < 127) ? c : '.'; }
    out[4] = 0;
}

// gralloc_extra_query ids. Recovered from the HWC's getPrivateHandle
// (0xade08): it queries 10,11,12,13,15,14,100,17 in that order and defaults
// 13 (vertical stride) to 11 (height) when zero. 16 = usage and 1 = ion fd are
// inferred from MediaTek's public gralloc_extra.h and are labelled as such.
static void query_buf(buffer_handle_t h, BufInfo* b) {
    memset(b, 0, sizeof(*b));
    if (!h || !real_gralloc_extra_query) return;
    int32_t v;
#define Q(id, field) do { v = 0; if (real_gralloc_extra_query(h, id, &v) == 0) b->field = v; } while (0)
    Q(10, w); Q(11, h); Q(12, stride); Q(13, vstride); Q(14, alloc_size); Q(15, format);
    Q(16, usage); Q(17, q17); Q(1, ion_fd);
#undef Q
    uint32_t big[1024]; memset(big, 0, sizeof(big));
    if (real_gralloc_extra_query(h, 100, big) == 0) memcpy(b->sf_info, big, sizeof(b->sf_info));
    b->valid = true;
}

static void log_handle_raw(const char* what, buffer_handle_t h) {
    if (!h) { LOGI("%s: handle=NULL", what); return; }
    char line[1024]; int n = snprintf(line, sizeof(line), "%s: handle=%p ver=%d fds=%d ints=%d fd[",
                                      what, h, h->version, h->numFds, h->numInts);
    for (int i = 0; i < h->numFds && n < (int)sizeof(line) - 16; i++)
        n += snprintf(line + n, sizeof(line) - n, "%s%d", i ? "," : "", h->data[i]);
    n += snprintf(line + n, sizeof(line) - n, "] ints[");
    for (int i = 0; i < h->numInts && n < (int)sizeof(line) - 16; i++)
        n += snprintf(line + n, sizeof(line) - n, "%s%x", i ? "," : "", (unsigned)h->data[h->numFds + i]);
    snprintf(line + n, sizeof(line) - n, "]");
    LOGI("%s", line);
}

static void log_bufinfo(const char* what, const BufInfo* b) {
    if (!b->valid) { LOGI("%s: (no gralloc_extra)", what); return; }
    LOGI("%s: %dx%d stride=%d(px) vstride=%d alloc=%d fmt=0x%x(%s) usage=0x%x q17=0x%x ion_fd=%d "
         "bytes/row@32bpp=%d @8bpp=%d @2bpp=%d",
         what, b->w, b->h, b->stride, b->vstride, b->alloc_size, b->format, hal_format_name(b->format),
         b->usage, b->q17, b->ion_fd, b->stride * 4, b->stride, b->stride / 4);
    LOGI("%s: sf_info[0..7]=%08x %08x %08x %08x %08x %08x %08x %08x", what,
         b->sf_info[0], b->sf_info[1], b->sf_info[2], b->sf_info[3],
         b->sf_info[4], b->sf_info[5], b->sf_info[6], b->sf_info[7]);
}

static bool bufinfo_differs(const BufInfo* a, const BufInfo* b) {
    return a->w != b->w || a->h != b->h || a->stride != b->stride || a->format != b->format ||
           a->usage != b->usage || a->alloc_size != b->alloc_size;
}

// ---------------------------------------------------------------- previews
//
// The diagnostic that answers the pitch question directly: render a buffer as
// ASCII at candidate pitches. The pitch that produces a coherent picture is
// the pitch the content was written at. `pitch_score` is the same idea as a
// number: mean |row[r] - row[r+1]| is small at the true pitch and large at a
// wrong one.

static double pitch_score(const uint8_t* base, size_t avail, uint32_t pitch, uint32_t width, uint32_t rows) {
    if (pitch == 0 || width == 0 || rows < 2) return -1;
    uint64_t acc = 0, cnt = 0;
    for (uint32_t r = 0; r + 1 < rows; r += 7) {
        size_t o0 = (size_t)r * pitch, o1 = (size_t)(r + 1) * pitch;
        if (o1 + width > avail) break;
        for (uint32_t x = 0; x < width; x += 13) { int d = (int)base[o0 + x] - (int)base[o1 + x]; acc += d < 0 ? -d : d; cnt++; }
    }
    return cnt ? (double)acc / cnt : -1;
}

static void preview_gray(const char* what, const uint8_t* base, size_t avail, uint32_t pitch, uint32_t width, uint32_t height) {
    static const char ramp[] = "@%#*+=-:. ";   // dark -> light
    const uint32_t cols = 82, rows = 41;
    uint32_t sx = width / cols ? width / cols : 1, sy = height / rows ? height / rows : 1;
    LOGI("%s: preview pitch=%u %ux%u (each char = %ux%u px)", what, pitch, width, height, sx, sy);
    char line[cols + 1];
    for (uint32_t r = 0; r < rows; r++) {
        uint32_t y = r * sy; if (y >= height) break;
        for (uint32_t c = 0; c < cols; c++) {
            uint32_t x = c * sx; size_t o = (size_t)y * pitch + x;
            line[c] = (o < avail) ? ramp[base[o] * 9 / 255] : '?';
        }
        line[cols] = 0;
        LOGI("|%s|", line);
    }
}

static void preview_rgba_lum(const char* what, const uint8_t* base, size_t avail, uint32_t pitch_bytes, uint32_t width, uint32_t height) {
    static const char ramp[] = "@%#*+=-:. ";
    const uint32_t cols = 82, rows = 41;
    uint32_t sx = width / cols ? width / cols : 1, sy = height / rows ? height / rows : 1;
    LOGI("%s: RGBA luminance preview pitch=%uB %ux%u", what, pitch_bytes, width, height);
    char line[cols + 1];
    for (uint32_t r = 0; r < rows; r++) {
        uint32_t y = r * sy; if (y >= height) break;
        for (uint32_t c = 0; c < cols; c++) {
            uint32_t x = c * sx; size_t o = (size_t)y * pitch_bytes + (size_t)x * 4;
            if (o + 3 >= avail) { line[c] = '?'; continue; }
            unsigned l = (base[o] * 77 + base[o+1] * 150 + base[o+2] * 29) >> 8;
            line[c] = ramp[l * 9 / 255];
        }
        line[cols] = 0;
        LOGI("|%s|", line);
    }
}

// Byte-pattern statistics over the first `bytes`: fraction of 0xFF at each
// residue mod 4. In-place RGBA->gray8 leaves alpha (=0xFF) at every 4th byte
// in the untouched tail; a fully-converted gray8 region shows no such stripe.
static void stripe_stats(const char* what, const uint8_t* base, size_t bytes) {
    uint64_t ff[4] = {0,0,0,0}, n[4] = {0,0,0,0};
    for (size_t i = 0; i < bytes; i += 1) { n[i & 3]++; if (base[i] == 0xff) ff[i & 3]++; }
    LOGI("%s: 0xFF fraction by byte%%4 over %zu B: %.2f %.2f %.2f %.2f", what, bytes,
         n[0] ? (double)ff[0]/n[0] : 0, n[1] ? (double)ff[1]/n[1] : 0,
         n[2] ? (double)ff[2]/n[2] : 0, n[3] ? (double)ff[3]/n[3] : 0);
}

static bool take_preview() {
    if (g_preview_budget <= 0) return false;
    g_preview_budget--;
    return true;
}

// ---------------------------------------------------------------- GOT hooking

struct HookSpec { const char* sym; void* hook; void** orig; int hits; };

struct GotCtx { HookSpec* specs; size_t n; int total; };

static int got_cb(struct dl_phdr_info* info, size_t, void* data) {
    GotCtx* ctx = (GotCtx*)data;
    if (!info->dlpi_name || !strstr(info->dlpi_name, REAL_HWC_BASENAME)) return 0;
    ElfW(Addr) bias = info->dlpi_addr;
    g_hwc_base = (uintptr_t)bias;
    const ElfW(Dyn)* dyn = nullptr;
    for (int i = 0; i < info->dlpi_phnum; i++)
        if (info->dlpi_phdr[i].p_type == PT_DYNAMIC) dyn = (const ElfW(Dyn)*)(bias + info->dlpi_phdr[i].p_vaddr);
    if (!dyn) { LOGE("got: no PT_DYNAMIC in %s", info->dlpi_name); return 1; }

    const ElfW(Sym)* symtab = nullptr; const char* strtab = nullptr;
    const ElfW(Rela)* jmprel = nullptr; size_t jmprelsz = 0;
    const ElfW(Rela)* rela = nullptr; size_t relasz = 0;
    auto fix = [&](ElfW(Addr) p) -> ElfW(Addr) { return p < bias ? p + bias : p; };
    for (const ElfW(Dyn)* d = dyn; d->d_tag != DT_NULL; d++) {
        switch (d->d_tag) {
            case DT_SYMTAB: symtab = (const ElfW(Sym)*)fix(d->d_un.d_ptr); break;
            case DT_STRTAB: strtab = (const char*)fix(d->d_un.d_ptr); break;
            case DT_JMPREL: jmprel = (const ElfW(Rela)*)fix(d->d_un.d_ptr); break;
            case DT_PLTRELSZ: jmprelsz = d->d_un.d_val; break;
            case DT_RELA: rela = (const ElfW(Rela)*)fix(d->d_un.d_ptr); break;
            case DT_RELASZ: relasz = d->d_un.d_val; break;
        }
    }
    if (!symtab || !strtab) { LOGE("got: no symtab/strtab"); return 1; }

    auto scan = [&](const ElfW(Rela)* r, size_t sz) {
        if (!r) return;
        for (size_t i = 0; i < sz / sizeof(ElfW(Rela)); i++) {
            uint32_t type = ELF64_R_TYPE(r[i].r_info);
            if (type != R_AARCH64_JUMP_SLOT && type != R_AARCH64_GLOB_DAT) continue;
            const char* name = strtab + symtab[ELF64_R_SYM(r[i].r_info)].st_name;
            for (size_t s = 0; s < ctx->n; s++) {
                if (strcmp(name, ctx->specs[s].sym) != 0) continue;
                void** slot = (void**)(bias + r[i].r_offset);
                uintptr_t page = (uintptr_t)slot & ~(uintptr_t)(getpagesize() - 1);
                if (mprotect((void*)page, getpagesize(), PROT_READ | PROT_WRITE) != 0) {
                    LOGE("got: mprotect %p failed: %s", slot, strerror(errno)); continue;
                }
                if (!*ctx->specs[s].orig) *ctx->specs[s].orig = *slot;   // dlsym failed: fall back to slot
                *slot = ctx->specs[s].hook;
                ctx->specs[s].hits++; ctx->total++;
                LOGV("got: %s slot %p -> %p (orig %p)", name, slot, ctx->specs[s].hook, *ctx->specs[s].orig);
            }
        }
    };
    scan(jmprel, jmprelsz);
    scan(rela, relasz);
    return 1;
}

// BuildID of the loaded real HWC, via its PT_NOTE.
static int buildid_cb(struct dl_phdr_info* info, size_t, void* data) {
    if (!info->dlpi_name || !strstr(info->dlpi_name, REAL_HWC_BASENAME)) return 0;
    for (int i = 0; i < info->dlpi_phnum; i++) {
        if (info->dlpi_phdr[i].p_type != PT_NOTE) continue;
        const uint8_t* p = (const uint8_t*)(info->dlpi_addr + info->dlpi_phdr[i].p_vaddr);
        const uint8_t* end = p + info->dlpi_phdr[i].p_memsz;
        while (p + sizeof(ElfW(Nhdr)) <= end) {
            const ElfW(Nhdr)* nh = (const ElfW(Nhdr)*)p;
            const uint8_t* name = p + sizeof(*nh);
            const uint8_t* desc = name + ((nh->n_namesz + 3) & ~3u);
            if (nh->n_type == NT_GNU_BUILD_ID && nh->n_namesz == 4 && memcmp(name, "GNU", 4) == 0) {
                size_t n = nh->n_descsz < 20 ? nh->n_descsz : 20;
                memcpy(data, desc, n);
                ((uint8_t*)data)[20] = (uint8_t)nh->n_descsz;
                return 1;
            }
            p = desc + ((nh->n_descsz + 3) & ~3u);
        }
    }
    return 0;
}

// ---------------------------------------------------------------- OUT hooks

struct Rect { int32_t left, top, right, bottom; };   // android::Rect

// xrz::EffectHandler::convertToGray(void* src, void* dst, android::Rect, int pitchBytes, int)
// Static member; the HWC calls it with dst == src (in-place) and
// pitch = 4 * stride (see OverlayEngine::convertLayerToGray at 0xa56b0).
static int64_t (*real_convertToGray)(void*, void*, Rect, int, int);
static int64_t hook_convertToGray(void* src, void* dst, Rect r, int pitch, int flag) {
    static Limiter L = {0, 30, 300};
    uint32_t w = (uint32_t)(r.right - r.left), h = (uint32_t)(r.bottom - r.top);
    bool pv = take_preview();
    bool say = lim(L) || pv;
    if (say) LOGI("convertToGray IN : src=%p dst=%p rect=[%d,%d,%d,%d] (%ux%u) pitch=%dB flag=%d in_place=%d",
                  src, dst, r.left, r.top, r.right, r.bottom, w, h, pitch, flag, src == dst);
    size_t avail = (size_t)pitch * h;
    if (pv && src && pitch > 0) {
        preview_rgba_lum("convertToGray src", (const uint8_t*)src, avail, (uint32_t)pitch, w, h);
        stripe_stats("convertToGray src", (const uint8_t*)src, avail);
    }
    uint64_t t0 = now_ns();
    int64_t ret = real_convertToGray(src, dst, r, pitch, flag);
    uint64_t dt = now_ns() - t0;
    __atomic_fetch_add(&g_ct.convert_to_gray, 1, __ATOMIC_RELAXED);
    if (say && dst && pitch > 0) {
        const uint8_t* d = (const uint8_t*)dst;
        double s_w = pitch_score(d, avail, w, w, h);
        double s_pitch = pitch_score(d, avail, (uint32_t)pitch, w, h);
        double s_stride = pitch_score(d, avail, (uint32_t)pitch / 4, w, h);
        LOGI("convertToGray OUT: ret=%" PRId64 " %" PRIu64 "us  dst[0..7]=%02x%02x%02x%02x%02x%02x%02x%02x "
             "row-continuity score (lower=coherent): pitch=w(%u):%.1f pitch/4(%u):%.1f pitch(%u):%.1f",
             ret, dt / 1000, d[0], d[1], d[2], d[3], d[4], d[5], d[6], d[7],
             w, s_w, (unsigned)pitch / 4, s_stride, (unsigned)pitch, s_pitch);
        if (pv) {
            stripe_stats("convertToGray dst first quarter", d, avail / 4);
            stripe_stats("convertToGray dst last quarter", d + avail - avail / 4, avail / 4);
            preview_gray("convertToGray dst @pitch/4", d, avail, (uint32_t)pitch / 4, w, h);
            preview_gray("convertToGray dst @pitch", d, avail, (uint32_t)pitch, w, h);
        }
    }
    return ret;
}

// xrz::EffectHandler::imageSmoothing(void*, void*, void*, void*, android::Rect, int, int)
static int64_t (*real_imageSmoothing)(void*, void*, void*, void*, Rect, int, int);
static int64_t hook_imageSmoothing(void* a, void* b, void* c, void* d, Rect r, int x, int y) {
    static Limiter L = {0, 20, 300};
    if (lim(L)) LOGI("imageSmoothing: %p %p %p %p rect=[%d,%d,%d,%d] %d %d", a, b, c, d, r.left, r.top, r.right, r.bottom, x, y);
    int64_t ret = real_imageSmoothing(a, b, c, d, r, x, y);
    __atomic_fetch_add(&g_ct.image_smoothing, 1, __ATOMIC_RELAXED);
    return ret;
}

// BUILD-SPECIFIC peeks into OverlayPortParam / CommitInfo (see file header).
static void log_port_and_commit(const char* what, const uint8_t* param, const uint8_t* ci) {
    if (!g_build_id_ok || !param || !ci) return;
    const uint8_t* obj = *(const uint8_t* const*)(param + 0x178);
    int32_t src_fd = *(const int32_t*)(param + 0x78);
    int32_t ow = 0, oh = 0, os = 0;
    if (obj) { ow = *(const int32_t*)(obj + 0x48); oh = *(const int32_t*)(obj + 0x4c); os = *(const int32_t*)(obj + 0x50); }
    LOGI("%s: port.src_fd=%d port.obj=%p {w=%d h=%d stride=%d}  ci.mode=0x%x ci.rect=[%d,%d,%d,%d] ci.dither=%d "
         "ci.format=%d ci.flag5c=%d ci.antiflicker=%d",
         what, src_fd, obj, ow, oh, os,
         *(const uint32_t*)(ci + 0x08), *(const int32_t*)(ci + 0x0c), *(const int32_t*)(ci + 0x10),
         *(const int32_t*)(ci + 0x14), *(const int32_t*)(ci + 0x18), *(const int32_t*)(ci + 0x3c),
         *(const int32_t*)(ci + 0x54), ci[0x5c], ci[0x8c]);
}

static int64_t (*real_convertLayerToGray)(void*, void*, void*);
static void capture_ct_fd(const void* param) {
    // B1051C port: the +0x78 peek is only trusted on the known HWC build. Otherwise use the
    // fd sources captured at setClientTarget (same buffer the HWC is about to convert).
    int src = g_ct_src;
    if (src == 0) src = (g_build_id_ok && param) ? 1 : (g_ct_ion_fd >= 0 ? 2 : 3);
    int fd = -1;
    if (src == 1) { if (g_build_id_ok && param) fd = *(const int32_t*)((const uint8_t*)param + 0x78); }
    else if (src == 2) fd = g_ct_ion_fd;
    else if (src == 3) fd = g_ct_handle_fd0;
    if (fd >= 0) g_last_ct_fd = fd;
}

// The client target to read: the newest one whose acquire fence has signalled (SF's GPU work is done), else an
// older complete one; with none complete, the newest (the caller may wait on it with ct_pick). A buffer that is
// still being rendered into is never picked over an older complete frame. Caller holds g_lock.
static int ct_pick_locked(CtPick* pk = nullptr) {
    if (pk) *pk = CtPick{0, g_ctring[0].seq, nullptr, -1, false, false, 0};
    if (!(g_ct_src == 0 && !g_build_id_ok && g_ct_ion_fd >= 0)) return g_last_ct_fd;   // peek / handle sources
    int busy[CT_RING]; int nbusy = 0;
    for (int i = 0; i < CT_RING; i++) {
        CtRef& r = g_ctring[i];
        if (r.fd < 0) continue;
        if (g_ct_snap && r.ino) {   // ct_snap: an entry whose buffer re-appeared in a newer entry is being (or was) re-rendered: never pick it
            bool reapp = false;
            for (int j = 0; j < i; j++) if (g_ctring[j].fd >= 0 && g_ctring[j].ino == r.ino) reapp = true;
            if (reapp) continue;
        }
        if (r.fence >= 0) {
            struct pollfd p = {r.fence, POLLIN, 0};
            if (poll(&p, 1, 0) > 0) { close(r.fence); r.fence = -1; }
        }
        bool same_as_busy = false;
        for (int k = 0; k < nbusy; k++) if (busy[k] == r.fd) same_as_busy = true;
        if (r.fence < 0 && !same_as_busy) { if (i > 0) g_ct_fallbacks++; if (pk) { pk->seq = r.seq; pk->h = r.h; pk->idx = i; pk->ino = r.ino; } return r.fd; }
        if (r.fence >= 0) busy[nbusy++] = r.fd;
    }
    if (pk && g_ctring[0].fd >= 0) { pk->seq = g_ctring[0].seq; pk->h = g_ctring[0].h; pk->idx = 0; pk->fallback = true; pk->ino = g_ctring[0].ino; }
    return g_ctring[0].fd >= 0 ? g_ctring[0].fd : g_ct_ion_fd;
}

// Like ct_pick_locked, but when only an unfinished newest target exists, waits up to wait_ms for its fence
// (outside g_lock).
static int ct_pick(int wait_ms, CtPick* pk = nullptr) {
    pthread_mutex_lock(&g_lock);
    int fd = ct_pick_locked(pk);
    int wfd = -1;
    if (wait_ms > 0 && fd == g_ctring[0].fd && g_ctring[0].fence >= 0) wfd = dup(g_ctring[0].fence);
    pthread_mutex_unlock(&g_lock);
    if (wfd >= 0) {
        struct pollfd p = {wfd, POLLIN, 0};
        __atomic_fetch_add(&g_ct_waits, 1, __ATOMIC_RELAXED);
        int prc = poll(&p, 1, wait_ms);
        close(wfd);
        if (pk) pk->unfinished = prc <= 0;
    }
    return fd;
}

// ct_snap validation (caller holds g_lock): could the buffer of ring entry `seq` have been re-rendered by SurfaceFlinger by now?
// Rule (DESIGN.md): SF's FramebufferSurface releases buffer B(s) only after the present of frame s+1 (fence = that present fence), and with
// the 3-buffer queue frame s+3 is the first to dequeue B(s) again, which SF starts right after frame s+2's present, BEFORE s+3's
// setClientTarget. So the entry is safe while newest <= s+1 and the same inode has not re-appeared in a newer entry, and unsafe at
// newest >= s+2. The distance limit is 1 only if the ring shows >= 3 distinct buffers (3-buffer queue seen); with fewer it is 0 (2 buffers:
// s+2 reuses B(s)). found = false: the entry left the ring (distance >= CT_RING) = invalid.
__attribute__((noinline)) static CtVal ct_validate_locked(uint64_t seq, ino_t ino) {
    CtVal v = {false, false, false, -1, 0, g_ctring[0].seq};
    ino_t seen[CT_RING]; int ns = 0; int at = -1;
    for (int i = 0; i < CT_RING; i++) {
        const CtRef& r = g_ctring[i];
        if (r.fd < 0) continue;
        if (r.seq == seq) at = i;
        bool dup_ = false;
        for (int k = 0; k < ns; k++) if (seen[k] == r.ino) dup_ = true;
        if (!dup_ && r.ino) seen[ns++] = r.ino;
    }
    v.distinct = ns;
    v.dist = (int)(v.newest - seq);
    if (at < 0) return v;
    v.found = true;
    for (int j = 0; j < at; j++) if (g_ctring[j].fd >= 0 && ino && g_ctring[j].ino == ino) v.reapp = true;
    v.ok = !v.reapp && ino != 0 && v.dist <= (ns >= 3 ? 1 : 0);
    return v;
}

static int64_t hook_convertLayerToGray(void* self, void* param, void* ci) {
    static Limiter L = {0, 30, 300};
    capture_ct_fd(param);
    bool say = lim(L);
    if (say) log_port_and_commit("convertLayerToGray IN ", (const uint8_t*)param, (const uint8_t*)ci);
    int64_t ret = real_convertLayerToGray(self, param, ci);
    __atomic_fetch_add(&g_ct.convert_layer_to_gray, 1, __ATOMIC_RELAXED);
    if (say) { LOGI("convertLayerToGray OUT: ret=%" PRId64, ret); log_port_and_commit("convertLayerToGray OUT", (const uint8_t*)param, (const uint8_t*)ci); }
    return ret;
}

// Vendor bug (crash 2026-10-18, global_refresh_mode=180): processImage ionMMap()s the port fd (param+0x78) with
// the size of its own GraphicBuffer (param+0x178: height @0x4c, stride px @0x50, 4 B/px). If that mmap fails it
// still runs the "skip same frame" memcmp (CommitInfo+0x8b set) on the MAP_FAILED pointer -> SIGSEGV. When the
// dma-buf is smaller than that (or the fd is bad), clear +0x8b for this call so the vendor's own failure path runs.
static bool port_fd_mappable(const uint8_t* param) {
    int fd = *(const int*)(param + 0x78);
    const uint8_t* gb = *(const uint8_t* const*)(param + 0x178);
    if (fd < 0 || gb == nullptr) return false;
    int64_t need = (int64_t)*(const int*)(gb + 0x4c) * *(const int*)(gb + 0x50) * 4;
    off_t size = lseek(fd, 0, SEEK_END);
    return size > 0 && need > 0 && size >= need;
}

// Perf hooks (knob perf; installed only if it was non-zero at start): pass-through, timed only for calls of >= 1 MiB
// made by the thread that is inside real_processImage. They call the saved pointers, never memcpy/memcmp by name.
static void* (*real_memcpy)(void*, const void*, size_t);
static int (*real_memcmp)(const void*, const void*, size_t);
static int (*real_sync_wait)(int, int);
static void* hook_memcpy(void* d, const void* s, size_t n) {
    if (n >= (1u << 20) && g_perf && __atomic_load_n(&g_pf_tid, __ATOMIC_RELAXED) == gettid()) {
        uint64_t t = now_ns();
        void* r = real_memcpy(d, s, n);
        perf_big(&g_pf_cpy_ns, &g_pf_cpy_n, &g_pf_cpy_maxn, now_ns() - t, n);
        return r;
    }
    return real_memcpy(d, s, n);
}
static int hook_memcmp(const void* a, const void* b, size_t n) {
    if (n >= (1u << 20) && g_perf && __atomic_load_n(&g_pf_tid, __ATOMIC_RELAXED) == gettid()) {
        uint64_t t = now_ns();
        int r = real_memcmp(a, b, n);
        perf_big(&g_pf_cmp_ns, &g_pf_cmp_n, &g_pf_cmp_maxn, now_ns() - t, n);
        return r;
    }
    return real_memcmp(a, b, n);
}
static int hook_sync_wait(int fd, int timeout) {
    if (g_perf && __atomic_load_n(&g_pf_tid, __ATOMIC_RELAXED) == gettid()) {
        uint64_t t = now_ns();
        int r = real_sync_wait(fd, timeout);
        perf_big(&g_pf_fence_ns, &g_pf_fence_n, nullptr, now_ns() - t, 0);
        return r;
    }
    return real_sync_wait(fd, timeout);
}

// Vendor frame wait. OverlayEngine::threadLoop (hwcomposer.mt6877.so 4.9.0, call at 0xa8658, return address 0xa8660) sleeps
// delay_ms * 1000 us after logging "skip,wait for next frame"; CommitPolicy::checkLayersAndSetCommitInfo sets delay_ms = 0 for
// base modes 0xb2/0xb3/0xb7, else 120 (80 with a flag). With scroll_wait_ms / wait_ms >= 0 that one call is shortened (never
// lengthened). Everything else, and every call with both knobs at -1, goes straight to the real usleep. No locks, no allocation.
static int (*real_usleep)(useconds_t);
static int g_wt_tid, g_wt_bad;       // atomics: tid confirmed as the commit thread / last tid confirmed as another thread
static bool wait_is_commit_thread(uintptr_t ra) {
    if (g_b1051c_ok && g_hwc_base && ra - g_hwc_base != 0xa8660) return false;   // exactly the threadLoop call site
    const int tid = (int)gettid();
    if (__atomic_load_n(&g_wt_tid, __ATOMIC_RELAXED) == tid) return true;
    if (__atomic_load_n(&g_wt_bad, __ATOMIC_RELAXED) == tid) return false;
    char nm[24] = {0};
    prctl(PR_GET_NAME, (unsigned long)nm, 0, 0, 0);
    const bool ok = strncmp(nm, "OverlayEngine", 13) == 0;
    __atomic_store_n(ok ? &g_wt_tid : &g_wt_bad, tid, __ATOMIC_RELAXED);
    return ok;
}
static int hook_usleep(useconds_t us) {
    const int sw = __atomic_load_n(&g_scroll_wait_ms, __ATOMIC_RELAXED), aw = __atomic_load_n(&g_wait_ms, __ATOMIC_RELAXED);
    if ((sw < 0 && aw < 0) || (us != 120000 && us != 80000)) return real_usleep(us);
    const int want = (sw >= 0 && __atomic_load_n(&g_scrolling, __ATOMIC_ACQUIRE)) ? sw : aw;
    if (want < 0 || (useconds_t)want * 1000u >= us || !wait_is_commit_thread((uintptr_t)__builtin_return_address(0)))
        return real_usleep(us);
    __atomic_fetch_add(&g_wt_n, 1, __ATOMIC_RELAXED);
    __atomic_fetch_add(&g_wt_req_us, us, __ATOMIC_RELAXED);
    __atomic_fetch_add(&g_wt_slp_us, (uint64_t)want * 1000u, __ATOMIC_RELAXED);
    return want > 0 ? real_usleep((useconds_t)want * 1000u) : 0;
}

static int64_t (*real_processImage)(void*, void*, void*);
static int64_t hook_processImage(void* self, void* param, void* ci) {
    static Limiter L = {0, 30, 300};
    const uint64_t pt0 = g_perf ? now_ns() : 0;
    if (pt0) perf_pi_enter(pt0);
    capture_ct_fd(param);
    bool say = lim(L);
    if (say) log_port_and_commit("processImage IN ", (const uint8_t*)param, (const uint8_t*)ci);
    // B1051C build only (review 2026-10-21): these offsets come from its disassembly and mean nothing elsewhere
    uint8_t* skip_same = g_b1051c_ok ? (uint8_t*)ci + 0x8b : nullptr;
    uint8_t saved_skip = skip_same ? *skip_same : 0;
    bool guarded = skip_same && saved_skip && !port_fd_mappable((const uint8_t*)param);
    if (guarded) {
        static Limiter LG = {0, 20, 600};
        *skip_same = 0;
        if (lim(LG)) LOGW("processImage: port fd %d not mappable at GraphicBuffer size -> same-frame check off for this frame",
                          *(const int*)((const uint8_t*)param + 0x78));
    }
    const uint64_t pt1 = pt0 ? now_ns() : 0;
    const bool tid_set = pt1 && g_perf_hooks;
    if (tid_set) __atomic_store_n(&g_pf_tid, (int)gettid(), __ATOMIC_RELAXED);
    int64_t ret = real_processImage(self, param, ci);
    if (guarded) *skip_same = saved_skip;
    if (tid_set) __atomic_store_n(&g_pf_tid, 0, __ATOMIC_RELAXED);
    if (pt1) perf_pi_leave(pt1, now_ns());
    __atomic_fetch_add(&g_ct.process_image, 1, __ATOMIC_RELAXED);
    if (say) { LOGI("processImage OUT: ret=%" PRId64, ret); log_port_and_commit("processImage OUT", (const uint8_t*)param, (const uint8_t*)ci); }
    return ret;
}

static void log_eink_update(const char* what, const drm_eink_update* u, int ret, uint64_t dt_us) {
    LOGI("%s: mode=0x%x area=[%d,%d,%d,%d] dither=%u fd=%d format=%u stride=%u height=%u rsvd0=%x,%x,%x,%x rsvd1=%x,%x rsvd2=%x ret=%d %" PRIu64 "us",
         what, u->mode, u->left, u->top, u->right, u->bottom, u->dither, u->fd, u->format, u->stride, u->height,
         u->rsvd0[0], u->rsvd0[1], u->rsvd0[2], u->rsvd0[3], u->rsvd1[0], u->rsvd1[1], u->rsvd2, ret, dt_us);
}

// Map the committed dma-buf and look at what the kernel is about to read.
static void preview_commit_buffer(const drm_eink_update* u) {
    if (u->fd < 0 || u->stride == 0 || u->height == 0) return;
    uint32_t w = (uint32_t)(u->right - u->left + 1);
    size_t want = (size_t)u->stride * u->height * 4;
    void* m = mmap(nullptr, want, PROT_READ, MAP_SHARED, u->fd, 0);
    if (m == MAP_FAILED) { want = (size_t)u->stride * u->height; m = mmap(nullptr, want, PROT_READ, MAP_SHARED, u->fd, 0); }
    if (m == MAP_FAILED) { LOGW("commit preview: mmap fd=%d failed: %s", u->fd, strerror(errno)); return; }
    const uint8_t* b = (const uint8_t*)m;
    LOGI("commit preview: mapped %zu B of fd=%d; row-continuity: @stride(%u):%.1f @stride*4(%u):%.1f @w(%u):%.1f",
         want, u->fd, u->stride, pitch_score(b, want, u->stride, w, u->height),
         u->stride * 4, pitch_score(b, want, u->stride * 4, w, u->height),
         w, pitch_score(b, want, w, w, u->height));
    stripe_stats("commit buffer head", b, want / 4);
    preview_gray("commit buffer @stride", b, want, u->stride, w, u->height);
    if (want >= (size_t)u->stride * 4 * u->height)
        preview_gray("commit buffer @stride*4", b, want, u->stride * 4, w, u->height);
    munmap(m, want);
}

// ======================================================================================================================
// GPU shadow mode (EXPERIMENTAL). Knob vendor.debug.hwc.shim.gpu, default 0 = NOTHING of this section runs: no library
// is loaded, no thread exists, the only per-commit cost is the integer test at the call site in hook_mtk_commit.
//   1 = SHADOW: the kernel still gets exactly the CPU pass output. In addition, after the ioctl of a commit that ran the
//       CPU colour pass, the same client target goes through the same 64^3 table on the GPU (one full-screen pass into one
//       2480x1860 RGBA8888 AHardwareBuffer), timed, and every vendor.debug.hwc.shim.gpu_cmp-th GPU frame compared with the
//       CPU result. The GPU output is never handed to the kernel. Nothing here may change what the CPU path produces.
//   vendor.debug.hwc.shim.gpu_every N  GPU pass on every Nth colour commit (default 1)
//   vendor.debug.hwc.shim.gpu_var   V  0 nearest (CPU nearest path bit for bit), 1 hardware trilinear, 2 tetrahedral
//   vendor.debug.hwc.shim.gpu_cmp   N  compare with the CPU frame every Nth GPU frame (default 30, 0 = never)
// Toggled at run time like every other knob (refresh_knobs per commit); the composer is never restarted. Set it ONLY
// from a root shell at run time, never from post-fs-data (a GPU driver fault cannot be caught: it kills the composer).
//
// Threads and locks. All GL / EGL calls run on ONE dedicated thread (own EGL context). The commit thread hands it one job
// at a time and WAITS (condvar, 200 ms timeout; longer for the first frames and the init) while holding g_commit_lock; the
// GPU thread takes no shim lock at all, so the two cannot deadlock. The GPU pass runs AFTER the real_mtk_commit ioctl and
// before g_commit_lock is released: the panel update of this frame is not delayed, g_cproc / the table stay stable for the
// compare, and the client target is guaranteed to be the one the CPU pass just read. Cost: the commit hook returns later
// by the GPU time, and the next commit / settled-GC16 helper waits that long for g_commit_lock (acceptable in shadow mode).
// Failure policy: ANY failure (dlopen / dlsym, EGL, shader, FBO, GL error, AHardwareBuffer, timeout) logs one line and
// disables the GPU path for the life of the process; the commit path then behaves exactly as with knob 0. After a timeout
// the GPU thread is abandoned (never touched again); the job it may still run holds only its own AHardwareBuffer refs.
// The client target is wrapped on the commit thread with an ordered ladder of strategies (see wrap_ladder; one log line per
// attempt, the winner is remembered): A = AHardwareBuffer_createFromHandle, CLONE method only (the buffer is imported again,
// the shim's handle is not owned, nothing of it is closed; REGISTER = TAKE_UNREGISTERED_HANDLE would take ownership of the
// HAL's handle and free it on release, so it is never used), over a small usage x stride matrix; B = a hand-built
// ANativeWindowBuffer around the HAL's handle, passed straight to eglCreateImageKHR. Cached per dma-buf inode (6 entries,
// LRU); a cached entry pins its buffer, so a stale handle pointer can never alias another buffer. libEGL / libGLESv3 /
// libnativewindow are dlopen()ed on first use and are NOT DT_NEEDED of the shim.
// ======================================================================================================================
namespace gpush {

typedef void* Ptr;
struct AHBDesc { uint32_t width, height, layers, format; uint64_t usage; uint32_t stride, rfu0; uint64_t rfu1; };
struct AHB;   // opaque AHardwareBuffer
#define AHB_USAGE_CPU_READ_OFTEN 3ull
#define AHB_USAGE_GPU_SAMPLED 0x100ull
#define AHB_USAGE_GPU_FRAMEBUFFER 0x200ull
#define GPU_SLOTS 6
#define GPU_TIMEOUT_MS 200
#define GPU_FIRST_TIMEOUT_MS 2000
#define GPU_INIT_TIMEOUT_MS 5000

// EGL / GLES / libnativewindow entry points, resolved with dlsym (no DT_NEEDED).
struct Fn {
    Ptr (*eglGetDisplay)(Ptr); unsigned (*eglInitialize)(Ptr, int*, int*); const char* (*eglQueryString)(Ptr, int);
    unsigned (*eglBindAPI)(unsigned); unsigned (*eglChooseConfig)(Ptr, const int*, Ptr*, int, int*);
    Ptr (*eglCreateContext)(Ptr, Ptr, Ptr, const int*); Ptr (*eglCreatePbufferSurface)(Ptr, Ptr, const int*);
    unsigned (*eglMakeCurrent)(Ptr, Ptr, Ptr, Ptr); int (*eglGetError)(); Ptr (*eglGetProcAddress)(const char*);
    Ptr (*eglCreateImageKHR)(Ptr, Ptr, unsigned, Ptr, const int*); unsigned (*eglDestroyImageKHR)(Ptr, Ptr);
    Ptr (*eglGetNativeClientBufferANDROID)(const void*);
    void (*glEGLImageTargetTexture2DOES)(unsigned, Ptr);
    const unsigned char* (*glGetString)(unsigned); unsigned (*glGetError)();
    unsigned (*glCreateShader)(unsigned); void (*glShaderSource)(unsigned, int, const char* const*, const int*);
    void (*glCompileShader)(unsigned); void (*glGetShaderiv)(unsigned, unsigned, int*); void (*glGetShaderInfoLog)(unsigned, int, int*, char*);
    void (*glDeleteShader)(unsigned);
    unsigned (*glCreateProgram)(); void (*glAttachShader)(unsigned, unsigned); void (*glLinkProgram)(unsigned);
    void (*glGetProgramiv)(unsigned, unsigned, int*); void (*glGetProgramInfoLog)(unsigned, int, int*, char*);
    void (*glUseProgram)(unsigned); int (*glGetUniformLocation)(unsigned, const char*); void (*glUniform1i)(int, int);
    void (*glGenTextures)(int, unsigned*); void (*glDeleteTextures)(int, const unsigned*); void (*glBindTexture)(unsigned, unsigned);
    void (*glActiveTexture)(unsigned); void (*glTexParameteri)(unsigned, unsigned, int);
    void (*glTexImage3D)(unsigned, int, int, int, int, int, int, unsigned, unsigned, const void*);
    void (*glTexImage2D)(unsigned, int, int, int, int, int, unsigned, unsigned, const void*);
    void (*glPixelStorei)(unsigned, int);
    void (*glGenFramebuffers)(int, unsigned*); void (*glBindFramebuffer)(unsigned, unsigned);
    void (*glFramebufferTexture2D)(unsigned, unsigned, unsigned, unsigned, int); unsigned (*glCheckFramebufferStatus)(unsigned);
    void (*glViewport)(int, int, int, int); void (*glDisable)(unsigned); void (*glDrawArrays)(unsigned, int, int); void (*glFinish)();
    void (*glGenVertexArrays)(int, unsigned*); void (*glBindVertexArray)(unsigned);
    void (*glFlush)(); void (*glInvalidateFramebuffer)(unsigned, int, const unsigned*);   // the latter ES 3.0, optional
    Ptr (*eglCreateSyncKHR)(Ptr, unsigned, const int*); unsigned (*eglClientWaitSyncKHR)(Ptr, Ptr, int, uint64_t);
    unsigned (*eglDestroySyncKHR)(Ptr, Ptr); unsigned (*eglQueryContext)(Ptr, Ptr, int, int*);   // fence sync (EGL_KHR_fence_sync), optional
    int (*AHardwareBuffer_allocate)(const AHBDesc*, AHB**); void (*AHardwareBuffer_release)(AHB*); void (*AHardwareBuffer_describe)(const AHB*, AHBDesc*);
    int (*AHardwareBuffer_lock)(AHB*, uint64_t, int32_t, const void*, void**); int (*AHardwareBuffer_unlock)(AHB*, int32_t*);
    int (*AHardwareBuffer_lockAndGetInfo)(AHB*, uint64_t, int32_t, const void*, void**, int32_t*, int32_t*);   // API 29, optional
    int (*AHardwareBuffer_createFromHandle)(const AHBDesc*, const native_handle_t*, int32_t, AHB**);          // API 31
    const native_handle_t* (*AHardwareBuffer_getNativeHandle)(const AHB*);                                  // API 26
};
static Fn F;

struct Slot {
    bool used; ino_t ino; dev_t dev; AHB* ahb; void* anb; int w, h; uint64_t use, seq;   // seq = ring seq of the handle it was imported from   // commit thread (under g_commit_lock); anb = strategy B wrapper (heap)
    Ptr img; unsigned tex;                                               // GPU thread only
};
static Slot g_slot[GPU_SLOTS];
struct Job {
    int op, slot, w, h, var, oidx;           // oidx: output buffer of a frame job, -1 = the shadow's single output, 0..2 = live
    bool import, upload;
    const uint32_t* lut;
    int reps, sync, inval, rebind, prio;     // knobs for this job (prio: init only)
    uint64_t t_submit, t_start, t_setup_end, t_done, t_wake;   // now_ns stamps: commit thread submit / GPU thread start / before the first draw / GPU thread end / commit thread woke
    uint32_t call_us, wait_us, rep_us[8]; int cpu0, cpu1; bool sync_fell_back;   // draw-call submission, flush->finish wait (rep 0), draw+finish per rep, GPU thread CPU at start / end
    uint32_t wrap_us, draw_us, lut_us;       // results
    char msg[200]; int code; bool failed;    // failure text + code (GPU thread -> commit thread)
    int stage;                               // 1 = the client-target EGLImage / texture step failed (the ladder may try the next strategy)
    char info[640]; uint32_t out_stride;     // init result
    const uint8_t* mask; bool upload_mask;   // lab10: the 255 x 255 dither mask (R8UI, unit 3), uploaded once
    int snap, post; bool upload2d; const uint32_t* lut2d;   // lab9: snap 0 = one pass from the client target, 1 = blit into the snapshot only, 2 = colour pass from the snapshot; post = 1 second fragment stage (Bayer placeholder), 2 (lab10) mask dither fused into the table lookup; lut2d = 512x512 tiled table (var 3)
    AHB* lahb[3]; uint32_t lstride[3];       // OP_LOUT result: the three live output buffers and their strides (px)
};
enum { OP_INIT = 1, OP_FRAME, OP_FLUSH, OP_LOUT };

// ---- the GPU thread's world (touched by that thread only after the init job; handshake through g_mx) ----
struct World {
    Ptr dpy, ctx; AHB* out; Ptr out_img; unsigned out_tex, fbo, vao, lut_tex, prog[16]; unsigned mask_tex; unsigned tile_tex, snap_tex, snap_fbo, mid_tex, mid_fbo;   /* prog: 0..4 table variants, 5 copy (snapshot blit), 6 post stage, 8..12 = variants 0..4 with the mask dither fused (lab10) */ int w, h; int filter; bool sync_ok; unsigned cur_prog; int prio_got;
    AHB* lout[3]; Ptr lout_img[3]; unsigned lout_tex[3], lfbo[3]; unsigned cur_fbo;   // live outputs (OP_LOUT); cur_fbo = the FBO bound now (0 = none known)
    void *h_egl, *h_gl, *h_nw;
};
static World W;
static pthread_mutex_t g_mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_cv_job, g_cv_done;
static Job* g_job; static bool g_job_pending, g_job_done;
static pthread_t g_thread;

static bool g_started, g_inited, g_dead, g_live;   // commit thread, under g_commit_lock
static uint32_t* g_stage;                           // 64^3 table copy handed to the GPU thread
static uint32_t g_stage2d[512 * 512];               // lab9: the table as 8x8 tiles of 64x64 (tile = r, x = b, y = g) for var 3
static bool g_mask_done;                           // lab10: the dither mask texture exists on the GPU thread
static uint64_t g_lut2d_done = ~0ull;               // g_tab_gen of the table currently in the 2D tile texture
static int g_df_snap, g_df_post;                    // set around draw_frame by lv_frame (live frames only): Job.snap / Job.post
static uint64_t g_lut_gen_done = ~0ull;             // g_tab_gen of the table currently in the GL texture
static uint64_t g_use_clock;
static uint32_t g_frames, g_every_n, g_lv_frames;   // g_lv_frames: live frames drawn (first-frame timeout)
static AHB* g_out_ahb; static int g_out_w, g_out_h; static uint32_t g_out_stride;
static bool g_cmp_pending;
static uint32_t g_draw_us[60]; static uint64_t g_wrap_sum, g_wrap_max; static uint32_t g_win_n;
static uint32_t g_w_hand[60], g_w_setup[60], g_w_call[60], g_w_wait[60], g_w_wake[60];   // round 4 split of the GPU job (us), window of 60
static uint64_t g_w_rep2_sum, g_w_rep2_n; static int g_w_cpu_n[16];                      // time of rep 2.. (reps > 1), CPU histogram of the GPU thread
static uint64_t g_cmp_frames, g_cmp_bad, g_cmp_px, g_cmp_diff; static int g_cmp_max;
static int g_last_state = -1;

static const char* kState[] = {"off", "ok", "skip-1d", "skip-noct", "skip-size", "skip-fmt"};
enum { ST_OFF, ST_OK, ST_SKIP_1D, ST_SKIP_NOCT, ST_SKIP_SIZE, ST_SKIP_FMT };

static void set_state(int st, const char* extra = "") {   // logs state changes only
    if (st == g_last_state) return;
    g_last_state = st;
    LOGI("gpu shadow: state %s %s", kState[st], extra);
}

static void fail(Job* j, int code, const char* what) {
    j->failed = true; j->code = code;
    snprintf(j->msg, sizeof(j->msg), "%s", what);
}

// ---------------------------------------------------------------------------------------------- GPU thread side
static const char* VS_SRC =
    "#version 300 es\n"
    "void main() { vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
    "  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); }\n";
static const char* FS_HEAD =
    "#version 300 es\n"
    "precision highp float; precision highp int; precision highp sampler3D; precision highp sampler2D;\n"
    "uniform sampler2D src; uniform sampler3D lut; uniform sampler2D lut2; out vec4 o;\n"
    "const float N = 64.0;\n";
// The 3D texture is the shim's table as it lies in memory (index r<<12|g<<6|b, texel bytes R,G,B,A): x = b, y = g, z = r.
static const char* FS_NEAREST =   // = CPU nearest path: g_q6[v] = (v*63+127)/255, T[r<<12|g<<6|b], alpha 1
    "void main() {\n"
    "  ivec4 v = ivec4(texelFetch(src, ivec2(gl_FragCoord.xy), 0) * 255.0 + 0.5);\n"
    "  ivec3 q = (v.rgb * 63 + 127) / 255;\n"
    "  o = vec4(texelFetch(lut, q.bgr, 0).rgb, 1.0);\n"
    "}\n";
static const char* FS_TRILINEAR =   // hardware filtering of the 3D texture (GL_LINEAR)
    "void main() {\n"
    "  vec3 c = texelFetch(src, ivec2(gl_FragCoord.xy), 0).rgb;\n"
    "  o = vec4(texture(lut, c.bgr * ((N - 1.0) / N) + 0.5 / N).rgb, 1.0);\n"
    "}\n";
static const char* FS_TETRA =   // tetrahedral, 4 texelFetch (axes in texture order b,g,r: the walk is symmetric)
    "vec3 tl(ivec3 i) { return texelFetch(lut, i, 0).rgb; }\n"
    "void main() {\n"
    "  vec3 c = texelFetch(src, ivec2(gl_FragCoord.xy), 0).bgr;\n"
    "  vec3 p = c * (N - 1.0);\n"
    "  ivec3 i = min(ivec3(floor(p)), ivec3(62));\n"
    "  vec3 f = p - vec3(i);\n"
    "  vec3 prev = tl(i), v = prev; ivec3 q = i;\n"
    "  for (int k = 0; k < 3; k++) {\n"
    "    int a = (f.x >= f.y && f.x >= f.z) ? 0 : (f.y >= f.z ? 1 : 2);\n"
    "    float fa = f[a]; f[a] = -1.0; q[a] += 1;\n"
    "    vec3 cur = tl(q); v += (cur - prev) * fa; prev = cur;\n"
    "  }\n"
    "  o = vec4(v, 1.0);\n"
    "}\n";

// ---- lab9 variants ----
// var 3: the table as a 512x512 2D texture (8x8 tiles of 64x64, tile index = r, x = b, y = g): two HARDWARE BILINEAR lookups (layers floor(p.r), +1) and a
// float lerp in r. Equals trilinear mathematically; avoids the 3D filtering path. Sample points are texel centres (p + 0.5) / 512, p <= 63, so the
// bilinear footprint never leaves its 64x64 tile (at p = 63 the weight of the next texel is exactly 0).
static const char* FS_TILED =
    "vec3 tile(int r, vec2 gb) {\n"
    "  vec2 o = vec2(float((r & 7) * 64), float((r >> 3) * 64));\n"
    "  return texture(lut2, (o + gb + 0.5) / 512.0).rgb;\n"
    "}\n"
    "void main() {\n"
    "  vec3 p = texelFetch(src, ivec2(gl_FragCoord.xy), 0).rgb * 63.0;\n"
    "  int ir = min(int(floor(p.r)), 62);\n"
    "  float fr = p.r - float(ir);\n"
    "  vec2 gb = vec2(p.b, p.g);\n"
    "  o = vec4(mix(tile(ir, gb), tile(ir + 1, gb), fr), 1.0);\n"
    "}\n";
// var 4: exact trilinear with 8 texelFetch (reference for the hardware filter; slow)
static const char* FS_TRI8 =
    "vec3 tl(ivec3 i) { return texelFetch(lut, i, 0).rgb; }\n"
    "void main() {\n"
    "  vec3 p = texelFetch(src, ivec2(gl_FragCoord.xy), 0).bgr * 63.0;\n"
    "  ivec3 i = min(ivec3(floor(p)), ivec3(62));\n"
    "  vec3 f = p - vec3(i);\n"
    "  vec3 x0 = mix(tl(i), tl(i + ivec3(1,0,0)), f.x);\n"
    "  vec3 x1 = mix(tl(i + ivec3(0,1,0)), tl(i + ivec3(1,1,0)), f.x);\n"
    "  vec3 x2 = mix(tl(i + ivec3(0,0,1)), tl(i + ivec3(1,0,1)), f.x);\n"
    "  vec3 x3 = mix(tl(i + ivec3(0,1,1)), tl(i + ivec3(1,1,1)), f.x);\n"
    "  o = vec4(mix(mix(x0, x1, f.y), mix(x2, x3, f.y), f.z), 1.0);\n"
    "}\n";
// lab10: the mask dither fused into any table variant: the variant's main() is renamed body_main() (it writes the global `o`), then the 16-level mask rule runs on
// the 8-bit value the render target would have stored. Same rule as dither_cfa_mask.frag / the CPU (dither_ch): b = v / 17, r = v - 17 b, up = 512 r > 17 (2 m + 1),
// out = 17 (b + up), ONE m per pixel for R, G, B, m = mask[(y mod 255), (x mod 255)] with x, y the pixel of the output buffer = the commit buffer's pixel (gl_FragCoord
// of an FBO over a texture: row 0 = memory row 0, no flip; the table pass reads the source with the same coordinates). 17 k / 255 = k / 15 round-trips exactly through RGBA8.
static const char* FS_DITHER_DECL =
    "precision highp usampler2D;\n"
    "uniform usampler2D mask; out vec4 fo;\n"
    "uint d1(uint v, uint m) { uint b = v / 17u; uint r = v - 17u * b; return 17u * (b + ((512u * r > 17u * (2u * m + 1u)) ? 1u : 0u)); }\n";
static const char* FS_DITHER_MAIN =
    "void main() {\n"
    "  body_main();\n"
    "  uvec3 v = min(uvec3(clamp(o.rgb, 0.0, 1.0) * 255.0 + 0.5), uvec3(255u));\n"
    "  uint m = texelFetch(mask, ivec2(uvec2(ivec2(gl_FragCoord.xy)) % 255u), 0).r;\n"
    "  fo = vec4(vec3(uvec3(d1(v.r, m), d1(v.g, m), d1(v.b, m))) / 255.0, 1.0);\n"
    "}\n";
static const char* FS_COPY = "void main() { o = vec4(texelFetch(src, ivec2(gl_FragCoord.xy), 0).rgb, 1.0); }\n";
// post stage PLACEHOLDER (gpu_post 1): ordered Bayer 8x8 dither to 16 levels per channel. Only for measuring the cost of a two-stage pass; the real
// dither / text-edge stage comes from the dither research. Reads the first stage's output from `src`.
static const char* FS_POST_BAYER =
    "void main() {\n"
    "  ivec2 q = ivec2(gl_FragCoord.xy);\n"
    "  int x = q.x & 7, y = q.y & 7, xy = x ^ y;\n"
    "  int idx = ((y & 1) << 5) | ((xy & 1) << 4) | (((y >> 1) & 1) << 3) | (((xy >> 1) & 1) << 2) | (((y >> 2) & 1) << 1) | ((xy >> 2) & 1);\n"
    "  float th = (float(idx) + 0.5) / 64.0;\n"
    "  vec3 v = texelFetch(src, q, 0).rgb * 255.0 / 17.0;\n"
    "  vec3 l = min(floor(v + th), vec3(15.0));\n"
    "  o = vec4(l * 17.0 / 255.0, 1.0);\n"
    "}\n";

template <class T> static bool rsym(void* h, const char* n, T& out) { out = (T)dlsym(h, n); return out != nullptr; }
#define GP_R(h, f) do { if (!rsym(h, #f, F.f)) { fail(j, 1, "dlsym " #f " failed"); return; } } while (0)
#define GP_RE(f) do { if (!rsym(W.h_egl, #f, F.f)) { fail(j, 1, "dlsym " #f " failed"); return; } } while (0)
#define GP_GLCHK(what) do { unsigned e_ = F.glGetError(); if (e_) { char b_[80]; snprintf(b_, sizeof(b_), "GL error after %s", what); fail(j, (int)e_, b_); return; } } while (0)

static bool has_ext(const char* list, const char* name) {
    if (!list) return false;
    size_t n = strlen(name);
    for (const char* p = list; (p = strstr(p, name)); p += n)
        if ((p == list || p[-1] == ' ') && (p[n] == ' ' || p[n] == 0)) return true;
    return false;
}

static void op_init(Job* j) {
    const uint64_t t0 = now_ns();
    W.h_egl = dlopen("libEGL.so", RTLD_NOW | RTLD_LOCAL);
    if (!W.h_egl) { fail(j, 2, "dlopen libEGL.so failed"); return; }
    W.h_gl = dlopen("libGLESv3.so", RTLD_NOW | RTLD_LOCAL);
    if (!W.h_gl) W.h_gl = dlopen("libGLESv2.so", RTLD_NOW | RTLD_LOCAL);
    if (!W.h_gl) { fail(j, 2, "dlopen libGLESv3.so / libGLESv2.so failed"); return; }
    W.h_nw = dlopen("libnativewindow.so", RTLD_NOW | RTLD_LOCAL);
    if (!W.h_nw) { fail(j, 2, "dlopen libnativewindow.so failed"); return; }
    GP_RE(eglGetDisplay); GP_RE(eglInitialize); GP_RE(eglQueryString); GP_RE(eglBindAPI); GP_RE(eglChooseConfig);
    GP_RE(eglCreateContext); GP_RE(eglCreatePbufferSurface); GP_RE(eglMakeCurrent); GP_RE(eglGetError); GP_RE(eglGetProcAddress);
    GP_R(W.h_gl, glGetString); GP_R(W.h_gl, glGetError); GP_R(W.h_gl, glCreateShader); GP_R(W.h_gl, glShaderSource);
    GP_R(W.h_gl, glCompileShader); GP_R(W.h_gl, glGetShaderiv); GP_R(W.h_gl, glGetShaderInfoLog); GP_R(W.h_gl, glDeleteShader);
    GP_R(W.h_gl, glCreateProgram); GP_R(W.h_gl, glAttachShader); GP_R(W.h_gl, glLinkProgram); GP_R(W.h_gl, glGetProgramiv);
    GP_R(W.h_gl, glGetProgramInfoLog); GP_R(W.h_gl, glUseProgram); GP_R(W.h_gl, glGetUniformLocation); GP_R(W.h_gl, glUniform1i);
    GP_R(W.h_gl, glGenTextures); GP_R(W.h_gl, glDeleteTextures); GP_R(W.h_gl, glBindTexture); GP_R(W.h_gl, glActiveTexture);
    GP_R(W.h_gl, glTexParameteri); GP_R(W.h_gl, glTexImage3D); GP_R(W.h_gl, glTexImage2D); GP_R(W.h_gl, glPixelStorei); GP_R(W.h_gl, glGenFramebuffers);
    GP_R(W.h_gl, glBindFramebuffer); GP_R(W.h_gl, glFramebufferTexture2D); GP_R(W.h_gl, glCheckFramebufferStatus);
    GP_R(W.h_gl, glViewport); GP_R(W.h_gl, glDisable); GP_R(W.h_gl, glDrawArrays); GP_R(W.h_gl, glFinish);
    GP_R(W.h_gl, glGenVertexArrays); GP_R(W.h_gl, glBindVertexArray); GP_R(W.h_gl, glFlush);
    rsym(W.h_gl, "glInvalidateFramebuffer", F.glInvalidateFramebuffer);   // optional
    GP_R(W.h_nw, AHardwareBuffer_allocate); GP_R(W.h_nw, AHardwareBuffer_release); GP_R(W.h_nw, AHardwareBuffer_describe);
    GP_R(W.h_nw, AHardwareBuffer_lock); GP_R(W.h_nw, AHardwareBuffer_unlock); GP_R(W.h_nw, AHardwareBuffer_getNativeHandle);
    GP_R(W.h_nw, AHardwareBuffer_createFromHandle);
    rsym(W.h_nw, "AHardwareBuffer_lockAndGetInfo", F.AHardwareBuffer_lockAndGetInfo);   // optional (log only)

    W.dpy = F.eglGetDisplay(nullptr);   // EGL_DEFAULT_DISPLAY
    int maj = 0, min = 0;
    if (!W.dpy || !F.eglInitialize(W.dpy, &maj, &min)) { fail(j, F.eglGetError(), "eglInitialize failed"); return; }
    const char* eext = F.eglQueryString(W.dpy, 0x3055);   // EGL_EXTENSIONS
    const bool surfaceless = has_ext(eext, "EGL_KHR_surfaceless_context");
    const bool e_nb = has_ext(eext, "EGL_ANDROID_image_native_buffer"), e_gcb = has_ext(eext, "EGL_ANDROID_get_native_client_buffer");
    const bool e_dma = has_ext(eext, "EGL_EXT_image_dma_buf_import"), e_nfs = has_ext(eext, "EGL_ANDROID_native_fence_sync");
    if (!e_nb || !e_gcb) { fail(j, 3, "EGL_ANDROID_image_native_buffer / EGL_ANDROID_get_native_client_buffer missing"); return; }
    F.eglBindAPI(0x30A0);   // EGL_OPENGL_ES_API
    const int cfgattr[] = {0x3040, 0x40, 0x3033, 1, 0x3024, 8, 0x3023, 8, 0x3022, 8, 0x3021, 8, 0x3038};   // ES3, pbuffer, RGBA8888
    Ptr cfg = nullptr; int ncfg = 0;
    if (!F.eglChooseConfig(W.dpy, cfgattr, &cfg, 1, &ncfg) || ncfg < 1) { fail(j, F.eglGetError(), "eglChooseConfig failed"); return; }
    const int ctxattr[] = {0x3098, 3, 0x3038};   // EGL_CONTEXT_CLIENT_VERSION 3
    const bool e_prio = has_ext(eext, "EGL_IMG_context_priority");
    W.ctx = nullptr;
    if (j->prio > 0 && e_prio) {   // SurfaceFlinger's RenderEngine runs a HIGH priority context: ours is MEDIUM unless asked
        const int pa[] = {0x3098, 3, 0x3100, j->prio == 1 ? 0x3101 : 0x3103, 0x3038};   // EGL_CONTEXT_PRIORITY_LEVEL_IMG HIGH / LOW
        W.ctx = F.eglCreateContext(W.dpy, cfg, nullptr, pa);
    }
    if (!W.ctx) W.ctx = F.eglCreateContext(W.dpy, cfg, nullptr, ctxattr);
    if (!W.ctx) { fail(j, F.eglGetError(), "eglCreateContext (ES3) failed"); return; }
    Ptr surf = nullptr;
    if (!surfaceless) {
        const int pb[] = {0x3057, 1, 0x3056, 1, 0x3038};
        surf = F.eglCreatePbufferSurface(W.dpy, cfg, pb);
        if (!surf) { fail(j, F.eglGetError(), "eglCreatePbufferSurface failed"); return; }
    }
    if (!F.eglMakeCurrent(W.dpy, surf, surf, W.ctx)) { fail(j, F.eglGetError(), "eglMakeCurrent failed"); return; }
    W.prio_got = -1;
    rsym(W.h_egl, "eglQueryContext", F.eglQueryContext);
    if (F.eglQueryContext && e_prio) { int pv = -1; if (F.eglQueryContext(W.dpy, W.ctx, 0x3100, &pv)) W.prio_got = pv; }
    const char* gext = (const char*)F.glGetString(0x1F03);
    const bool g_img = has_ext(gext, "GL_OES_EGL_image"), g_ext = has_ext(gext, "GL_OES_EGL_image_external");
    if (!g_img) { fail(j, 4, "GL_OES_EGL_image missing"); return; }
    F.eglCreateImageKHR = (decltype(F.eglCreateImageKHR))F.eglGetProcAddress("eglCreateImageKHR");
    F.eglDestroyImageKHR = (decltype(F.eglDestroyImageKHR))F.eglGetProcAddress("eglDestroyImageKHR");
    F.eglGetNativeClientBufferANDROID = (decltype(F.eglGetNativeClientBufferANDROID))F.eglGetProcAddress("eglGetNativeClientBufferANDROID");
    F.glEGLImageTargetTexture2DOES = (decltype(F.glEGLImageTargetTexture2DOES))F.eglGetProcAddress("glEGLImageTargetTexture2DOES");
    if (!F.eglCreateImageKHR || !F.eglDestroyImageKHR || !F.eglGetNativeClientBufferANDROID || !F.glEGLImageTargetTexture2DOES) {
        fail(j, 5, "eglGetProcAddress: EGLImage entry points missing"); return;
    }
    F.eglCreateSyncKHR = (decltype(F.eglCreateSyncKHR))F.eglGetProcAddress("eglCreateSyncKHR");
    F.eglClientWaitSyncKHR = (decltype(F.eglClientWaitSyncKHR))F.eglGetProcAddress("eglClientWaitSyncKHR");
    F.eglDestroySyncKHR = (decltype(F.eglDestroySyncKHR))F.eglGetProcAddress("eglDestroySyncKHR");
    W.sync_ok = has_ext(eext, "EGL_KHR_fence_sync") && F.eglCreateSyncKHR && F.eglClientWaitSyncKHR && F.eglDestroySyncKHR;
    snprintf(j->info, sizeof(j->info),
             "EGL %d.%d vendor=\"%s\" | GL vendor=\"%s\" renderer=\"%s\" version=\"%s\" | ctx=%s | ext: surfaceless=%d native_buffer=%d "
             "get_client_buffer=%d dma_buf_import=%d native_fence_sync=%d GL_OES_EGL_image=%d image_external=%d | fence_sync_usable=%d invalidate_fb=%d ctx_priority_ext=%d prio_asked=%d prio_got=0x%x",
             maj, min, F.eglQueryString(W.dpy, 0x3053), F.glGetString(0x1F00), F.glGetString(0x1F01), F.glGetString(0x1F02),
             surfaceless ? "surfaceless" : "1x1 pbuffer", surfaceless, e_nb, e_gcb, e_dma, e_nfs, g_img, g_ext,
             (int)W.sync_ok, F.glInvalidateFramebuffer != nullptr, (int)e_prio, j->prio, (unsigned)W.prio_got);

    // The one output buffer: RGBA8888, GPU colour target (EGLImage -> texture -> FBO), CPU readable.
    AHBDesc d = {(uint32_t)j->w, (uint32_t)j->h, 1, 1 /* R8G8B8A8_UNORM */,
                 AHB_USAGE_GPU_FRAMEBUFFER | AHB_USAGE_GPU_SAMPLED | AHB_USAGE_CPU_READ_OFTEN, 0, 0, 0};
    int rc = F.AHardwareBuffer_allocate(&d, &W.out);
    if (rc != 0 || !W.out) { fail(j, rc, "AHardwareBuffer_allocate(output) failed"); return; }
    AHBDesc od = {};
    F.AHardwareBuffer_describe(W.out, &od);
    j->out_stride = od.stride;
    const int imgattr[] = {0x30D2, 1, 0x3038};   // EGL_IMAGE_PRESERVED_KHR
    W.out_img = F.eglCreateImageKHR(W.dpy, nullptr, 0x3140, F.eglGetNativeClientBufferANDROID(W.out), imgattr);   // EGL_NATIVE_BUFFER_ANDROID
    if (!W.out_img) { fail(j, F.eglGetError(), "eglCreateImageKHR(output) failed"); return; }
    F.glGenTextures(1, &W.out_tex);
    F.glBindTexture(0xDE1, W.out_tex);
    F.glEGLImageTargetTexture2DOES(0xDE1, W.out_img);
    F.glTexParameteri(0xDE1, 0x2801, 0x2600); F.glTexParameteri(0xDE1, 0x2800, 0x2600);
    GP_GLCHK("output EGLImage target");
    F.glGenFramebuffers(1, &W.fbo);
    F.glBindFramebuffer(0x8D40, W.fbo);
    F.glFramebufferTexture2D(0x8D40, 0x8CE0, 0xDE1, W.out_tex, 0);
    unsigned fs = F.glCheckFramebufferStatus(0x8D40);
    if (fs != 0x8CD5) { fail(j, (int)fs, "framebuffer over the output AHardwareBuffer incomplete"); return; }
    F.glViewport(0, 0, j->w, j->h);
    F.glDisable(0xBE2); F.glDisable(0xBD0); F.glDisable(0xB71); F.glDisable(0xC11); F.glDisable(0xB90);   // blend, dither, depth, scissor, stencil
    F.glGenVertexArrays(1, &W.vao); F.glBindVertexArray(W.vao);
    F.glActiveTexture(0x84C1);   // unit 1 = the 64^3 table (RGBA8, x=b y=g z=r), unit 0 = the client target
    F.glGenTextures(1, &W.lut_tex);
    F.glBindTexture(0x806F, W.lut_tex);
    F.glTexParameteri(0x806F, 0x2802, 0x812F); F.glTexParameteri(0x806F, 0x2803, 0x812F); F.glTexParameteri(0x806F, 0x8072, 0x812F);
    F.glActiveTexture(0x84C0);
    GP_GLCHK("init");
    W.w = j->w; W.h = j->h; W.filter = 0;
    snprintf(j->info + strlen(j->info), sizeof(j->info) - strlen(j->info), " | out %dx%d stride=%u px", j->w, j->h, od.stride);
    (void)t0;
}

static unsigned build_prog(Job* j, int var) {
    const bool fused = var >= 8;   // lab10: 8 + table variant = that variant with the mask dither fused in
    if (fused) var -= 8;
    const char* body = var == 1 ? FS_TRILINEAR : var == 2 ? FS_TETRA : var == 3 ? FS_TILED : var == 4 ? FS_TRI8 : var == 5 ? FS_COPY : var == 6 ? FS_POST_BAYER : FS_NEAREST;
    char log[160] = "";
    unsigned vs = F.glCreateShader(0x8B31), fs = F.glCreateShader(0x8B30);
    const char* vsrc[1] = {VS_SRC};
    const char* fsrc[4] = {FS_HEAD, body, nullptr, nullptr};
    int nsrc = 2;
    char head_f[640], body_f[2400];
    if (fused) {   // head: `o` becomes a plain global; body: main -> body_main; then the dither declarations (before the body) and the new main (after)
        const char* ho = strstr(FS_HEAD, "out vec4 o;"); const char* bm = strstr(body, "void main()");
        if (!ho || !bm || strlen(FS_HEAD) + strlen(FS_DITHER_DECL) + 8 >= sizeof(head_f) || strlen(body) + 8 >= sizeof(body_f)) { fail(j, 6, "fused shader: source assembly failed"); return 0; }
        snprintf(head_f, sizeof(head_f), "%.*s%s%s", (int)(ho - FS_HEAD), FS_HEAD, "vec4 o;", ho + strlen("out vec4 o;"));
        strncat(head_f, FS_DITHER_DECL, sizeof(head_f) - strlen(head_f) - 1);
        snprintf(body_f, sizeof(body_f), "%.*svoid body_main()%s", (int)(bm - body), body, bm + strlen("void main()"));
        fsrc[0] = head_f; fsrc[1] = body_f; fsrc[2] = FS_DITHER_MAIN; nsrc = 3;
    }
    int ok = 0;
    F.glShaderSource(vs, 1, vsrc, nullptr); F.glCompileShader(vs); F.glGetShaderiv(vs, 0x8B81, &ok);
    if (!ok) { F.glGetShaderInfoLog(vs, sizeof(log), nullptr, log); char b[200]; snprintf(b, sizeof(b), "vertex shader: %s", log); fail(j, 6, b); return 0; }
    F.glShaderSource(fs, nsrc, fsrc, nullptr); F.glCompileShader(fs); F.glGetShaderiv(fs, 0x8B81, &ok);
    if (!ok) { F.glGetShaderInfoLog(fs, sizeof(log), nullptr, log); char b[200]; snprintf(b, sizeof(b), "fragment shader (var %d): %s", var, log); fail(j, 6, b); return 0; }
    unsigned p = F.glCreateProgram();
    F.glAttachShader(p, vs); F.glAttachShader(p, fs); F.glLinkProgram(p); F.glGetProgramiv(p, 0x8B82, &ok);
    if (!ok) { F.glGetProgramInfoLog(p, sizeof(log), nullptr, log); char b[200]; snprintf(b, sizeof(b), "program link (var %d): %s", var, log); fail(j, 7, b); return 0; }
    F.glDeleteShader(vs); F.glDeleteShader(fs);
    F.glUseProgram(p);
    F.glUniform1i(F.glGetUniformLocation(p, "src"), 0);
    F.glUniform1i(F.glGetUniformLocation(p, "lut"), 1);
    F.glUniform1i(F.glGetUniformLocation(p, "lut2"), 2);
    if (fused) F.glUniform1i(F.glGetUniformLocation(p, "mask"), 3);
    return p;
}

static void op_frame(Job* j) {
    Slot& s = g_slot[j->slot];
    const uint64_t t0 = now_ns();
    j->cpu0 = sched_getcpu();
    if (j->import) {   // a new client-target buffer: (re)create this slot's EGLImage + texture over its AHardwareBuffer
        if (s.img) { F.eglDestroyImageKHR(W.dpy, s.img); s.img = nullptr; }
        if (s.tex) { F.glDeleteTextures(1, &s.tex); s.tex = 0; }
        Ptr cb = s.anb ? (Ptr)s.anb : F.eglGetNativeClientBufferANDROID(s.ahb);
        if (!cb) { j->stage = 1; fail(j, 8, "eglGetNativeClientBufferANDROID(client target) returned null"); return; }
        const int imgattr[] = {0x30D2, 1, 0x3038};
        s.img = F.eglCreateImageKHR(W.dpy, nullptr, 0x3140, cb, imgattr);
        if (!s.img) { int e = F.eglGetError(); j->stage = 1; fail(j, e, "eglCreateImageKHR(client target) failed"); return; }
        { static bool s_img_logged; if (!s_img_logged) { s_img_logged = true; LOGI("gpu shadow: first client-target EGLImage ok (%p), bound as GL_TEXTURE_2D (RGBA gralloc buffer: no external OES needed; shader uses sampler2D/texelFetch in texels, so stride is handled by the image)", s.img); } }
        F.glActiveTexture(0x84C0);
        F.glGenTextures(1, &s.tex);
        F.glBindTexture(0xDE1, s.tex);
        F.glEGLImageTargetTexture2DOES(0xDE1, s.img);
        F.glTexParameteri(0xDE1, 0x2801, 0x2600); F.glTexParameteri(0xDE1, 0x2800, 0x2600);
        { unsigned e_ = F.glGetError(); if (e_) {
            F.glDeleteTextures(1, &s.tex); s.tex = 0; F.eglDestroyImageKHR(W.dpy, s.img); s.img = nullptr;
            j->stage = 1; fail(j, (int)e_, "GL error after client-target EGLImage target"); return; } }
    }
    j->wrap_us = (uint32_t)((now_ns() - t0) / 1000);
    if (j->upload) {   // the shim's table, as it lies in memory
        const uint64_t u0 = now_ns();
        F.glActiveTexture(0x84C1);
        F.glBindTexture(0x806F, W.lut_tex);
        F.glPixelStorei(0xCF5, 4);
        F.glTexImage3D(0x806F, 0, 0x8058, 64, 64, 64, 0, 0x1908, 0x1401, j->lut);
        F.glActiveTexture(0x84C0);
        GP_GLCHK("LUT upload");
        j->lut_us = (uint32_t)((now_ns() - u0) / 1000);
    }
    if (j->upload2d) {   // lab9: the tiled 2D table (var 3), unit 2
        if (!W.tile_tex) F.glGenTextures(1, &W.tile_tex);
        F.glActiveTexture(0x84C2);
        F.glBindTexture(0xDE1, W.tile_tex);
        F.glPixelStorei(0xCF5, 4);
        F.glTexImage2D(0xDE1, 0, 0x8058, 512, 512, 0, 0x1908, 0x1401, j->lut2d);
        F.glTexParameteri(0xDE1, 0x2801, 0x2601); F.glTexParameteri(0xDE1, 0x2800, 0x2601);
        F.glTexParameteri(0xDE1, 0x2802, 0x812F); F.glTexParameteri(0xDE1, 0x2803, 0x812F);
        F.glActiveTexture(0x84C0);
        GP_GLCHK("tiled LUT upload");
    }
    if (j->upload_mask) {   // lab10: the dither mask, R8UI 255 x 255, unit 3, nearest (integer textures are not filterable; the shader wraps with % 255)
        if (!W.mask_tex) F.glGenTextures(1, &W.mask_tex);
        F.glActiveTexture(0x84C3);
        F.glBindTexture(0xDE1, W.mask_tex);
        F.glPixelStorei(0xCF5, 1);
        F.glTexImage2D(0xDE1, 0, 0x8232 /* R8UI */, 255, 255, 0, 0x8D94 /* RED_INTEGER */, 0x1401, j->mask);
        F.glPixelStorei(0xCF5, 4);
        F.glTexParameteri(0xDE1, 0x2801, 0x2600); F.glTexParameteri(0xDE1, 0x2800, 0x2600);
        F.glTexParameteri(0xDE1, 0x2802, 0x812F); F.glTexParameteri(0xDE1, 0x2803, 0x812F);
        F.glActiveTexture(0x84C0);
        GP_GLCHK("dither mask upload");
    }
    // lab9 auxiliary render targets (snapshot / first-stage output), created lazily on this thread
    auto make_rt = [&](unsigned* tex, unsigned* fbo) -> bool {
        if (*tex) return true;
        F.glActiveTexture(0x84C0);
        F.glGenTextures(1, tex); F.glBindTexture(0xDE1, *tex);
        F.glTexImage2D(0xDE1, 0, 0x8058, j->w, j->h, 0, 0x1908, 0x1401, nullptr);
        F.glTexParameteri(0xDE1, 0x2801, 0x2600); F.glTexParameteri(0xDE1, 0x2800, 0x2600);
        F.glTexParameteri(0xDE1, 0x2802, 0x812F); F.glTexParameteri(0xDE1, 0x2803, 0x812F);
        F.glGenFramebuffers(1, fbo); F.glBindFramebuffer(0x8D40, *fbo);
        F.glFramebufferTexture2D(0x8D40, 0x8CE0, 0xDE1, *tex, 0);
        const unsigned st = F.glCheckFramebufferStatus(0x8D40);
        W.cur_fbo = 0;
        if (st != 0x8CD5 || F.glGetError()) { fail(j, (int)st, "auxiliary render target incomplete"); return false; }
        return true;
    };
    if (j->snap == 1 && !make_rt(&W.snap_tex, &W.snap_fbo)) return;
    if (j->post == 1 && j->snap != 1 && !make_rt(&W.mid_tex, &W.mid_fbo)) return;
    const int var = j->var < 0 ? 0 : (j->var > 4 ? 4 : j->var);
    auto use_prog = [&](int idx) -> bool {
        if (!W.prog[idx]) { W.prog[idx] = build_prog(j, idx); if (!W.prog[idx]) return false; }
        if (W.cur_prog != W.prog[idx]) { F.glUseProgram(W.prog[idx]); W.cur_prog = W.prog[idx]; }
        return true;
    };
    const int want = var == 1 ? 0x2601 : 0x2600;   // hardware trilinear needs GL_LINEAR, the others GL_NEAREST
    if (W.filter != want) {
        F.glActiveTexture(0x84C1);
        F.glBindTexture(0x806F, W.lut_tex);
        F.glTexParameteri(0x806F, 0x2801, want); F.glTexParameteri(0x806F, 0x2800, want);
        W.filter = want;
    }
    F.glActiveTexture(0x84C0);
    auto bind_src = [&](unsigned t) { F.glActiveTexture(0x84C0); F.glBindTexture(0xDE1, t); };
    auto bind_fbo = [&](unsigned f) { if (W.cur_fbo != f) { F.glBindFramebuffer(0x8D40, f); W.cur_fbo = f; } };
    const unsigned out_fbo = j->oidx >= 0 ? W.lfbo[j->oidx % 3] : W.fbo;   // oidx >= 0: live output buffer, else the shadow's
    if (j->snap != 1 && !out_fbo) { fail(j, 10, "no framebuffer for the output index"); return; }
    const int reps = j->reps < 1 ? 1 : (j->reps > 8 ? 8 : j->reps);
    const bool use_sync = j->sync && W.sync_ok;
    if (j->sync && !W.sync_ok) { static bool said; if (!said) { said = true; LOGW("gpu shadow: gpu_sync / gpu_fence asked but EGL fence sync is unavailable: using glFinish"); } }
    static const unsigned att0[1] = {0x8CE0};
    j->t_setup_end = now_ns();
    for (int r = 0; r < reps; r++) {
        const uint64_t d0 = now_ns();
        if (j->snap == 1) {   // snapshot blit: client target -> private texture (cheap pass; the only pass that reads the SF-owned buffer)
            if (!use_prog(5)) return;
            bind_src(s.tex);
            if (j->rebind && s.img) F.glEGLImageTargetTexture2DOES(0xDE1, s.img);
            bind_fbo(W.snap_fbo);
            if (j->inval && F.glInvalidateFramebuffer) F.glInvalidateFramebuffer(0x8D40, 1, att0);
            F.glDrawArrays(4, 0, 3);
        } else {
            if (!use_prog(j->post == 2 ? 8 + var : var)) return;
            bind_src(j->snap == 2 ? W.snap_tex : s.tex);
            if (j->rebind && s.img && j->snap != 2) F.glEGLImageTargetTexture2DOES(0xDE1, s.img);
            bind_fbo(j->post == 1 ? W.mid_fbo : out_fbo);
            // A full-screen overwrite: tell the tiler the old colour is dead (no tile load of the previous frame), no glClear.
            if (j->inval && F.glInvalidateFramebuffer) F.glInvalidateFramebuffer(0x8D40, 1, att0);
            F.glDrawArrays(4, 0, 3);
            if (j->post == 1) {   // second fragment stage (placeholder Bayer dither), first stage output as its source
                if (!use_prog(6)) return;
                bind_src(W.mid_tex);
                bind_fbo(out_fbo);
                if (j->inval && F.glInvalidateFramebuffer) F.glInvalidateFramebuffer(0x8D40, 1, att0);
                F.glDrawArrays(4, 0, 3);
            }
        }
        const uint64_t c1 = now_ns();
        if (use_sync) {   // EGL_SYNC_FENCE_KHR, flush, wait up to 100 ms
            Ptr sy = F.eglCreateSyncKHR(W.dpy, 0x30F9, nullptr);
            F.glFlush();
            unsigned rc = 0;
            if (sy) { rc = F.eglClientWaitSyncKHR(W.dpy, sy, 0x1 /* SYNC_FLUSH_COMMANDS_BIT */, 100000000ull); F.eglDestroySyncKHR(W.dpy, sy); }
            if (!sy || rc != 0x30F6 /* CONDITION_SATISFIED */) { j->sync_fell_back = true; F.glFinish(); }
        } else {
            F.glFlush();
            F.glFinish();
        }
        const uint64_t e1 = now_ns();
        j->rep_us[r] = (uint32_t)((e1 - d0) / 1000);
        if (r == 0) { j->call_us = (uint32_t)((c1 - d0) / 1000); j->wait_us = (uint32_t)((e1 - c1) / 1000); }
    }
    j->draw_us = j->rep_us[0];
    j->cpu1 = sched_getcpu();
    GP_GLCHK("draw");
}

// Live mode (gpu = 2): the three output buffers the kernel will read, each its own AHardwareBuffer + EGLImage + texture + FBO. Created once, by the first
// self-test, and never destroyed while the process lives (the kernel, g_last_update and the settled-GC16 helper may still hold their fds).
// COMPOSER_OVERLAY (like the client target's usage) is tried first and dropped if the allocator refuses it.
#define AHB_USAGE_COMPOSER_OVERLAY 0x800ull
__attribute__((noinline)) static void op_lout(Job* j) {
    int made = 0;
    for (int i = 0; i < 3; i++, made++) {
        const uint64_t u0 = AHB_USAGE_GPU_FRAMEBUFFER | AHB_USAGE_GPU_SAMPLED | AHB_USAGE_CPU_READ_OFTEN;
        AHBDesc d = {(uint32_t)j->w, (uint32_t)j->h, 1, 1, u0 | AHB_USAGE_COMPOSER_OVERLAY, 0, 0, 0};
        int rc = F.AHardwareBuffer_allocate(&d, &W.lout[i]);
        if (rc != 0 || !W.lout[i]) { d.usage = u0; W.lout[i] = nullptr; rc = F.AHardwareBuffer_allocate(&d, &W.lout[i]); }
        if (rc != 0 || !W.lout[i]) { W.lout[i] = nullptr; fail(j, rc, "AHardwareBuffer_allocate(live output) failed"); break; }
        AHBDesc od = {};
        F.AHardwareBuffer_describe(W.lout[i], &od);
        j->lstride[i] = od.stride;
        const int imgattr[] = {0x30D2, 1, 0x3038};
        W.lout_img[i] = F.eglCreateImageKHR(W.dpy, nullptr, 0x3140, F.eglGetNativeClientBufferANDROID(W.lout[i]), imgattr);
        if (!W.lout_img[i]) { fail(j, F.eglGetError(), "eglCreateImageKHR(live output) failed"); break; }
        F.glActiveTexture(0x84C0);
        F.glGenTextures(1, &W.lout_tex[i]);
        F.glBindTexture(0xDE1, W.lout_tex[i]);
        F.glEGLImageTargetTexture2DOES(0xDE1, W.lout_img[i]);
        F.glTexParameteri(0xDE1, 0x2801, 0x2600); F.glTexParameteri(0xDE1, 0x2800, 0x2600);
        F.glGenFramebuffers(1, &W.lfbo[i]);
        F.glBindFramebuffer(0x8D40, W.lfbo[i]);
        F.glFramebufferTexture2D(0x8D40, 0x8CE0, 0xDE1, W.lout_tex[i], 0);
        const unsigned fs = F.glCheckFramebufferStatus(0x8D40);
        if (fs != 0x8CD5) { fail(j, (int)fs, "framebuffer over a live output incomplete"); break; }
        if (F.glGetError()) { fail(j, 11, "GL error creating a live output"); break; }
        j->lahb[i] = W.lout[i];
    }
    W.cur_fbo = 0;   // another FBO was bound last: the next frame job binds its own
    if (j->failed) {   // nothing may be left half-made: release what exists (the kernel never saw any of it)
        for (int i = 0; i <= made && i < 3; i++) {
            if (W.lfbo[i]) { F.glBindFramebuffer(0x8D40, 0); } 
            if (W.lout_img[i]) { F.eglDestroyImageKHR(W.dpy, W.lout_img[i]); W.lout_img[i] = nullptr; }
            if (W.lout_tex[i]) { F.glDeleteTextures(1, &W.lout_tex[i]); W.lout_tex[i] = 0; }
            if (W.lout[i]) { F.AHardwareBuffer_release(W.lout[i]); W.lout[i] = nullptr; }
            W.lfbo[i] = 0; j->lahb[i] = nullptr;
        }
    }
}

static void op_flush(Job* j) {
    for (Slot& s : g_slot) {
        if (s.img) { F.eglDestroyImageKHR(W.dpy, s.img); s.img = nullptr; }
        if (s.tex) { F.glDeleteTextures(1, &s.tex); s.tex = 0; }
    }
    (void)j;
}

// ---- strategy B: an ANativeWindowBuffer built by hand around the HAL's handle (layout: AOSP nativebase.h, stable since
// Android 8; Android 7 had void* reserved[2] where layerCount + reserved[1] are now: same size, same offsets) ----
struct NBase { int magic, version; void* reserved[4]; void (*incRef)(NBase*); void (*decRef)(NBase*); };
struct ANB {
    NBase common; int width, height, stride, format, usage_deprecated; uintptr_t layerCount; void* reserved[1];
    const native_handle_t* handle; uint64_t usage; void* reserved_proc[8 - (sizeof(uint64_t) / sizeof(void*))];
};
#if defined(__aarch64__)
static_assert(sizeof(NBase) == 56 && offsetof(NBase, incRef) == 40 && offsetof(NBase, decRef) == 48, "android_native_base_t layout");
static_assert(offsetof(ANB, width) == 56 && offsetof(ANB, height) == 60 && offsetof(ANB, stride) == 64 && offsetof(ANB, format) == 68 &&
              offsetof(ANB, usage_deprecated) == 72 && offsetof(ANB, layerCount) == 80 && offsetof(ANB, reserved) == 88 &&
              offsetof(ANB, handle) == 96 && offsetof(ANB, usage) == 104 && offsetof(ANB, reserved_proc) == 112 && sizeof(ANB) == 168,
              "ANativeWindowBuffer layout (AOSP nativebase.h, arm64)");
#endif
#define GP_ANB_MAGIC ((int)(('_' << 24) | ('b' << 16) | ('f' << 8) | 'r'))   // ANDROID_NATIVE_BUFFER_MAGIC
static void anb_ref_nop(NBase*) {}
static ANB* anb_make(buffer_handle_t h, int w, int hh, int stride, int format, uint64_t usage) {
    ANB* a = (ANB*)calloc(1, sizeof(ANB));
    if (!a) return nullptr;
    a->common.magic = GP_ANB_MAGIC; a->common.version = (int)sizeof(ANB);
    a->common.incRef = anb_ref_nop; a->common.decRef = anb_ref_nop;
    a->width = w; a->height = hh; a->stride = stride; a->format = format; a->usage_deprecated = (int)(uint32_t)usage;
    a->layerCount = 1; a->handle = h; a->usage = usage;
    return a;
}
// Drop what the shim created for a slot. NEVER touches the HAL's handle: the AHardwareBuffer (CLONE) owns only its own
// clone, the ANB only points at the HAL's handle and is just freed. Callers make sure the EGLImage is already destroyed.
static void wrapper_release(AHB* a, void* anb) {
    if (a) F.AHardwareBuffer_release(a);
    if (anb) free(anb);
}
static int fd_count() {   // diagnostics only: the directory fd opened for the listing is not counted
    DIR* d = opendir("/proc/self/fd"); if (!d) return -1;
    int n = 0; while (readdir(d)) n++;
    closedir(d); return n - 3;   // ".", "..", and the DIR's own fd
}

static Job g_jobmem;   // static: an abandoned (timed-out) GPU thread may still write to it

static void* gpu_main(void*) {
    pthread_setname_np(pthread_self(), "hwcshim-gpu");
    for (;;) {
        pthread_mutex_lock(&g_mx);
        while (!g_job_pending) pthread_cond_wait(&g_cv_job, &g_mx);
        Job* j = g_job; g_job_pending = false;
        pthread_mutex_unlock(&g_mx);
        j->t_start = now_ns();
        if (j->op == OP_INIT) op_init(j);
        else if (j->op == OP_FRAME) op_frame(j);
        else if (j->op == OP_FLUSH) op_flush(j);
        else if (j->op == OP_LOUT) op_lout(j);
        j->t_done = now_ns();
        pthread_mutex_lock(&g_mx);
        g_job_done = true;
        pthread_cond_broadcast(&g_cv_done);
        pthread_mutex_unlock(&g_mx);
    }
    return nullptr;
}

// ---------------------------------------------------------------------------------------------- commit thread side
// Everything below runs on the commit thread with g_commit_lock held.
static bool start_thread() {
    pthread_condattr_t a;
    pthread_condattr_init(&a);
    pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
    pthread_cond_init(&g_cv_job, &a);
    pthread_cond_init(&g_cv_done, &a);
    if (pthread_create(&g_thread, nullptr, gpu_main, nullptr) != 0) return false;
    pthread_detach(g_thread);
    g_started = true;
    return true;
}

// Hand the job over and wait for it. False = timed out (the caller disables the path for good).
static bool submit(Job* j, int timeout_ms) {
    pthread_mutex_lock(&g_mx);
    g_job = j; g_job_pending = true; g_job_done = false;
    j->t_submit = now_ns();
    pthread_cond_signal(&g_cv_job);
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    ts.tv_sec += timeout_ms / 1000; ts.tv_nsec += (long)(timeout_ms % 1000) * 1000000L;
    if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
    bool ok = true;
    while (!g_job_done) {
        int rc = pthread_cond_timedwait(&g_cv_done, &g_mx, &ts);
        if (rc == ETIMEDOUT && !g_job_done) { ok = false; break; }
    }
    j->t_wake = now_ns();
    pthread_mutex_unlock(&g_mx);
    return ok;
}

static void disable(const char* what, int code) {
    g_dead = true; g_live = false;
    LOGE("gpu shadow: DISABLED for the life of this process: %s (code 0x%x). The commit path continues as with gpu=0.", what, code);
}

static void stop() {   // the knob went back to 0: stop submitting, drop the cached client-target images
    g_live = false;
    if (g_dead || !g_inited) return;
    Job& j = g_jobmem; memset(&j, 0, sizeof(j)); j.op = OP_FLUSH;
    if (!submit(&j, GPU_TIMEOUT_MS)) { disable("flush timed out", 0); return; }
    for (Slot& s : g_slot) if (s.used) { wrapper_release(s.ahb, s.anb); s.used = false; s.ahb = nullptr; s.anb = nullptr; }
    g_last_state = -1; g_every_n = 0; g_cmp_pending = false;
    LOGI("gpu shadow: knob off: no more work is submitted, EGLImage cache flushed (context kept)");
}

// The handle of the ring entry the CPU pass read (pk.h, carried from ct_pick: this commit's own entry); only without one the ring is
// searched by fd number (first = newest entry with that fd). *hseq = ring seq of the entry used (0 = unknown).
static buffer_handle_t handle_for_fd(int fd, BufInfo* bi, uint64_t* hseq, const CtPick& pk) {
    buffer_handle_t h = nullptr;
    *hseq = 0;
    pthread_mutex_lock(&g_lock);
    if (pk.h) { h = pk.h; *hseq = pk.seq; }
    for (int i = 0; i < CT_RING && !h; i++) if (g_ctring[i].fd == fd && g_ctring[i].h) { h = g_ctring[i].h; *hseq = g_ctring[i].seq; }
    if (!h && g_ct_handle && (g_ct_ion_fd == fd || g_ct_handle_fd0 == fd)) h = g_ct_handle;
    *bi = g_ct_buf;
    pthread_mutex_unlock(&g_lock);
    return h;
}

static void log_out_buffer() {   // once: what a later stage (kernel reads the GPU output) would need
    const native_handle_t* nh = F.AHardwareBuffer_getNativeHandle(g_out_ahb);
    int ion = -1, fd0 = (nh && nh->numFds > 0) ? nh->data[0] : -1;
    if (nh && real_gralloc_extra_query) { int32_t v = -1; if (real_gralloc_extra_query(nh, 1, &v) == 0) ion = v; }
    const int use = ion >= 0 ? ion : fd0;
    long long ls = -1, fsz = -1;
    if (use >= 0) { ls = (long long)lseek(use, 0, SEEK_END); struct stat st; if (fstat(use, &st) == 0) fsz = (long long)st.st_size; }
    void* p = nullptr; int32_t bpp = -1, bps = -1; int rc = -99;
    if (F.AHardwareBuffer_lockAndGetInfo) rc = F.AHardwareBuffer_lockAndGetInfo(g_out_ahb, AHB_USAGE_CPU_READ_OFTEN, -1, nullptr, &p, &bpp, &bps);
    else rc = F.AHardwareBuffer_lock(g_out_ahb, AHB_USAGE_CPU_READ_OFTEN, -1, nullptr, &p);
    if (rc == 0) F.AHardwareBuffer_unlock(g_out_ahb, nullptr);
    LOGI("gpu shadow: output buffer %dx%d describe-stride=%u px (%u B/row); lock rc=%d reports bytesPerPixel=%d bytesPerStride=%d%s; "
         "dmabuf fd: gralloc_extra ion_fd=%d native_handle fd[0]=%d (numFds=%d) size lseek=%lld fstat=%lld need>=%lld (not given to the kernel)",
         g_out_w, g_out_h, g_out_stride, g_out_stride * 4, rc, bpp, bps, F.AHardwareBuffer_lockAndGetInfo ? "" : " (lockAndGetInfo not available)",
         ion, fd0, nh ? nh->numFds : -1, ls, fsz, (long long)g_out_stride * g_out_h * 4);
}

// ---- content fingerprint of the client target (GPU shadow evidence; compare frames only) ----
// FP_ROWS rows spread over the height, each hashed over its whole line, read through the shim's own dma-buf mapping.
#define FP_ROWS 48
struct Fp { bool ok; uint64_t t_ns; uint32_t row[FP_ROWS]; };
static Fp g_fp_pre, g_fp_post, g_fp_g0, g_fp_g1;   // before / after the CPU pass, before / after the GPU job (commit thread, g_commit_lock)
static uint32_t fp_hash_row(const uint8_t* r, size_t bytes) {
    uint64_t h = 1469598103934665603ull; const uint64_t* w = (const uint64_t*)r;
    for (size_t i = 0; i < bytes / 8; i++) { h ^= w[i]; h *= 1099511628211ull; h ^= h >> 29; }
    return (uint32_t)(h ^ (h >> 32));
}
static void fp_take(Fp* f, int fd, uint32_t stride, uint32_t height) {
    f->ok = false; f->t_ns = now_ns();
    if (fd < 0 || stride == 0 || stride > 2560 || height < 2) return;
    const size_t pitch = (size_t)stride * 4, need = pitch * height;
    MapGuard mg;
    const uint8_t* p = (const uint8_t*)map_dmabuf(fd, need, false);
    if (!p) return;
    dmabuf_sync(fd, DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ);
    for (int i = 0; i < FP_ROWS; i++) f->row[i] = fp_hash_row(p + (size_t)((uint64_t)i * (height - 1) / (FP_ROWS - 1)) * pitch, pitch);
    dmabuf_sync(fd, DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ);
    f->ok = true;
}
static void fp_diff(const Fp& a, const Fp& b, uint32_t height, char* o, size_t n) {
    if (!a.ok || !b.ok) { snprintf(o, n, "n/a"); return; }
    int c = 0, fy = -1, ly = -1;
    for (int i = 0; i < FP_ROWS; i++) if (a.row[i] != b.row[i]) { int y = (int)((uint64_t)i * (height - 1) / (FP_ROWS - 1)); c++; if (fy < 0) fy = y; ly = y; }
    if (!c) snprintf(o, n, "same (%u us apart)", (unsigned)((b.t_ns - a.t_ns) / 1000));
    else snprintf(o, n, "CHANGED %d/%d sample rows (y %d..%d, %u us apart)", c, FP_ROWS, fy, ly, (unsigned)((b.t_ns - a.t_ns) / 1000));
}
// Is a compare due for the next GPU frame? (the fingerprints around the CPU pass are taken only then)
static bool cmp_due() {
    if (g_gpu != 1 || g_dead || g_gpu_cmp <= 0) return false;
    if (g_every_n % (uint32_t)g_gpu_every != 0) return false;
    return g_cmp_pending || ((g_frames + 1) % (uint32_t)g_gpu_cmp) == 0;
}

// Identity + timing of one compare frame (filled by shadow_commit).
struct CmpCtx {
    uint64_t cpu_seq, gpu_seq, newest; ino_t cpu_ino, job_ino, slot_ino; int ring_idx, slot; bool fallback, unfinished, imported, hino_ok;
    const void* h; int ct_fd; uint32_t stride, height; uint64_t t_pass_end, t_submit, t_done;
};

// Mismatch classification (var 0 only): re-convert up to 64 of the differing rows from the client target as it is NOW with the CPU
// nearest function and compare with the GPU output and with g_cproc. Returns a one-line verdict.
static void classify_mismatch(const uint8_t* gpu, size_t op, size_t cp, uint32_t cw, const uint8_t* drow, uint32_t ch, const CmpCtx& cx, char* out, size_t on) {
    int total = 0; for (uint32_t y = 0; y < ch; y++) if (drow[y]) total++;
    const int m = total < 64 ? total : 64;
    const size_t pitch = (size_t)cx.stride * 4, need = pitch * cx.height;
    MapGuard mg;
    const uint8_t* p = (const uint8_t*)map_dmabuf(cx.ct_fd, need, false);
    if (!p || m == 0 || cw > 2560) { snprintf(out, on, "classification: not possible (client target not mappable or no rows)"); return; }
    dmabuf_sync(cx.ct_fd, DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ);
    static uint32_t cur[2560], conv[2560];
    int gnow = 0, cnow = 0, neither = 0, seen = 0, pick = 0, next_row = -1;
    for (uint32_t y = 0; y < ch && pick < m; y++) {
        if (!drow[y]) continue;
        if (next_row < 0 || seen >= next_row) {   // every (total/m)-th differing row
            memcpy(cur, p + (size_t)y * pitch, (size_t)cw * 4);
            conv_lookup(cur, conv, (int)cw, false);
            const bool g_ok = memcmp(conv, gpu + (size_t)y * op, (size_t)cw * 4) == 0;
            const bool c_ok = memcmp(conv, g_cproc + (size_t)y * cp, (size_t)cw * 4) == 0;
            if (g_ok) gnow++; else if (c_ok) cnow++; else neither++;
            pick++; next_row = (int)((int64_t)pick * total / m);
        }
        seen++;
    }
    dmabuf_sync(cx.ct_fd, DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ);
    const char* v = gnow == pick ? "GPU matches the CURRENT buffer content: the buffer changed under us (the CPU pass read older content)"
                  : (gnow == 0 && cnow > 0 && neither == 0) ? "CPU result matches the current content, GPU matches neither: the GPU read stale/other data"
                  : (gnow == 0) ? "GPU output matches neither the current content nor g_cproc: stale/other data on the GPU side or content changed yet again"
                  : "mixed";
    snprintf(out, on, "classification of %d sampled differing rows (of %d): gpu==now %d, cpu(g_cproc)==now only %d, neither %d => %s", pick, total, gnow, cnow, neither, v);
}

// Compare the GPU frame with g_cproc. Only where g_cproc is plain table output of this frame: no HD256 smoothing, no text
// enhancement (this frame), and every row converted the same way (all nearest, or all tetra) -- else deferred.
static bool try_compare(bool smooth, int text, int var, const CmpCtx& cx) {
    static Limiter LD = {0, 3, 100};
    const char* why = nullptr;
    if (smooth) why = "HD256 smoothing active";
    else if (text > 0) why = "text enhancement active";
    else if (!g_cproc || !g_crowtet || g_cout_height == 0 || !g_cout_stride) why = "no CPU frame";
    int tag = 0;
    if (!why) {
        tag = g_crowtet[0];
        for (uint32_t y = 1; y < g_cout_height; y++) if (g_crowtet[y] != tag) { why = "rows mixed nearest/tetra (retetra in progress)"; break; }
    }
    if (why) { if (lim(LD)) LOGI("gpu cmp: deferred: %s", why); return false; }
    void* pv = nullptr;
    int rc = F.AHardwareBuffer_lock(g_out_ahb, AHB_USAGE_CPU_READ_OFTEN, -1, nullptr, &pv);
    if (rc != 0 || !pv) { disable("AHardwareBuffer_lock(output) failed", rc); return true; }
    const uint32_t cw = (uint32_t)g_out_w < g_cout_stride ? (uint32_t)g_out_w : g_cout_stride;
    const uint32_t ch = (uint32_t)g_out_h < g_cout_height ? (uint32_t)g_out_h : g_cout_height;
    const size_t cp = (size_t)g_cout_stride * 4, op = (size_t)g_out_stride * 4;
    uint64_t px = 0, diff = 0; int mx = 0, fx = -1, fy = -1; uint32_t fc = 0, fg = 0;
    static uint8_t drow[4096];
    uint32_t nrows = 0, runs = 0, run_a = 0; int first_row = -1, last_row = -1;
    char runtxt[120] = ""; size_t rl = 0;
    for (uint32_t y = 0; y < ch && y < sizeof(drow); y++) {
        const uint32_t* a = (const uint32_t*)(g_cproc + y * cp);
        const uint32_t* b = (const uint32_t*)((const uint8_t*)pv + y * op);
        px += cw;
        drow[y] = 0;
        if (memcmp(a, b, (size_t)cw * 4) != 0) {
            drow[y] = 1; nrows++; if (first_row < 0) first_row = (int)y; last_row = (int)y;
            for (uint32_t x = 0; x < cw; x++) {
                if (a[x] == b[x]) continue;
                diff++;
                for (int c = 0; c < 32; c += 8) { int d = (int)((a[x] >> c) & 255) - (int)((b[x] >> c) & 255); if (d < 0) d = -d; if (d > mx) mx = d; }
                if (fx < 0) { fx = (int)x; fy = (int)y; fc = a[x]; fg = b[x]; }
            }
        }
        const bool prev = y > 0 && drow[y - 1], cur = drow[y];
        if (cur && !prev) { run_a = y; runs++; }
        if ((prev && !cur) || (cur && y + 1 == ch)) {
            if (runs <= 4 && rl < sizeof(runtxt) - 24) rl += snprintf(runtxt + rl, sizeof(runtxt) - rl, "%s%u-%u", rl ? "," : "", run_a, cur ? y : y - 1);
        }
    }
    char first[96] = "";
    if (fx >= 0) snprintf(first, sizeof(first), " first=(%d,%d) cpu=%08x gpu=%08x (memory order R,G,B,A as a little-endian word)", fx, fy, fc, fg);
    char cls[420] = "";
    if (diff && var == 0 && !tag) classify_mismatch((const uint8_t*)pv, op, cp, cw, drow, ch, cx, cls, sizeof(cls));
    F.AHardwareBuffer_unlock(g_out_ahb, nullptr);
    g_cmp_frames++; g_cmp_px += px; g_cmp_diff += diff; if (diff) g_cmp_bad++; if (mx > g_cmp_max) g_cmp_max = mx;
    LOGI("gpu cmp: var=%d ref=%s%s compared=%" PRIu64 " px differ=%" PRIu64 " maxdiff=%d rows_differ=%u of %u first_row=%d last_row=%d runs=%u [%s]%s", var, tag ? "cpu-tetra" : "cpu-nearest",
         (var == 0 && !tag) ? " (must be exact)" : " (informational)", px, diff, mx, nrows, ch, first_row, last_row, runs, runtxt, first);
    LOGI("gpu cmp id: cpu: ring_seq=%" PRIu64 " ino=%llu ring_idx=%d newest_seq=%" PRIu64 " fallback_all_busy=%d fence_unfinished=%d | gpu: slot=%d slot_ino=%llu slot_import_seq=%" PRIu64
         " job_ino=%llu job_seq=%" PRIu64 " handle=%p handle_ino_ok=%d imported_now=%d | when=%d pass_end->gpu_submit=%u us pass_end->gpu_done=%u us",
         cx.cpu_seq, (unsigned long long)cx.cpu_ino, cx.ring_idx, cx.newest, (int)cx.fallback, (int)cx.unfinished, cx.slot, (unsigned long long)cx.slot_ino,
         g_slot[cx.slot].seq, (unsigned long long)cx.job_ino, cx.gpu_seq, cx.h, (int)cx.hino_ok, (int)cx.imported, g_gpu_when,
         (unsigned)((cx.t_submit - cx.t_pass_end) / 1000), (unsigned)((cx.t_done - cx.t_pass_end) / 1000));
    {
        char a[96], b[96], c[96], d[96];
        fp_diff(g_fp_pre, g_fp_post, cx.height, a, sizeof(a)); fp_diff(g_fp_post, g_fp_g0, cx.height, b, sizeof(b));
        fp_diff(g_fp_g0, g_fp_g1, cx.height, c, sizeof(c)); fp_diff(g_fp_post, g_fp_g1, cx.height, d, sizeof(d));
        LOGI("gpu cmp fp (client target, %d sample rows): during CPU pass: %s | CPU pass end -> before GPU job: %s | during GPU job: %s | CPU pass end -> after GPU job: %s", FP_ROWS, a, b, c, d);
    }
    if (cls[0]) LOGI("gpu cmp why: %s", cls);
    return true;
}

static void win_stat(const uint32_t* src, uint32_t* mean, uint32_t* p50, uint32_t* mx) {
    uint32_t v[60]; memcpy(v, src, sizeof(v));
    uint64_t sum = 0; uint32_t m = 0;
    for (int i = 0; i < 60; i++) { sum += v[i]; if (v[i] > m) m = v[i]; }
    for (int i = 1; i < 60; i++) { uint32_t k = v[i]; int q = i - 1; while (q >= 0 && v[q] > k) { v[q + 1] = v[q]; q--; } v[q + 1] = k; }
    *mean = (uint32_t)(sum / 60); *p50 = v[30]; *mx = m;
}
static void window_summary() {
    uint32_t dm, d50, dx, hm, h50, hx, sm, s50, sx, cm, c50, cx, wm, w50, wx, km, k50, kx;
    win_stat(g_draw_us, &dm, &d50, &dx); win_stat(g_w_hand, &hm, &h50, &hx); win_stat(g_w_setup, &sm, &s50, &sx);
    win_stat(g_w_call, &cm, &c50, &cx); win_stat(g_w_wait, &wm, &w50, &wx); win_stat(g_w_wake, &km, &k50, &kx);
    LOGI("gpu summary n=60 var=%d draw_us mean=%u p50=%u max=%u wrap_us mean=%u max=%u | cmp so far: frames=%" PRIu64 " with-diff=%" PRIu64
         " px=%" PRIu64 " differ=%" PRIu64 " maxdiff=%d | total GPU frames=%u | open fds=%d",
         g_gpu_var, dm, d50, dx, (unsigned)(g_wrap_sum / 60), (unsigned)g_wrap_max,
         g_cmp_frames, g_cmp_bad, g_cmp_px, g_cmp_diff, g_cmp_max, g_frames, fd_count());
    char cpus[120] = ""; size_t cl = 0;
    for (int i = 0; i < 16; i++) if (g_w_cpu_n[i]) cl += snprintf(cpus + cl, sizeof(cpus) - cl, "%scpu%d:%d", cl ? " " : "", i, g_w_cpu_n[i]);
    LOGI("gpu summary2 n=60 when=%d sync=%d reps=%d (mean/p50/max us): handoff %u/%u/%u setup %u/%u/%u call %u/%u/%u wait(flush->finish) %u/%u/%u wake %u/%u/%u | draw+finish rep1 %u/%u/%u rep2+ mean=%u (n=%" PRIu64 ") | GPU thread ended on: %s",
         g_gpu_when, g_gpu_sync, g_gpu_reps, hm, h50, hx, sm, s50, sx, cm, c50, cx, wm, w50, wx, km, k50, kx, dm, d50, dx,
         g_w_rep2_n ? (unsigned)(g_w_rep2_sum / g_w_rep2_n) : 0u, g_w_rep2_n, cpus);
    g_win_n = 0; g_wrap_sum = 0; g_wrap_max = 0; g_w_rep2_sum = 0; g_w_rep2_n = 0; memset(g_w_cpu_n, 0, sizeof(g_w_cpu_n));
}

// Which dmabuf does this native_handle describe? MediaTek: data[0] is an anon_inode:gralloc_extra fd, the dmabuf comes from
// gralloc_extra_query(GET_ION_FD=1) -- a BORROWED fd (owned by the handle's gralloc state; the shim never closes it, the
// ring keeps it for several frames). Fallback: any of the handle's numFds fds that is a dmabuf whose inode matches `want`.
// Returns the fd used (borrowed, do not close) or -1; via: 1 = gralloc_extra, 2 = scanned native_handle fd.
static int handle_dmabuf(buffer_handle_t h, const struct stat& want, struct stat* out, int* via, int* nfds_tried) {
    if (via) *via = 0;
    if (nfds_tried) *nfds_tried = 0;
    if (!h) return -1;
    if (real_gralloc_extra_query) {
        int32_t v = -1;
        if (real_gralloc_extra_query(h, 1, &v) == 0 && v >= 0 && fstat(v, out) == 0) { if (via) *via = 1; return v; }
    }
    for (int i = 0; i < h->numFds; i++) {
        struct stat t;
        if (nfds_tried) (*nfds_tried)++;
        if (h->data[i] >= 0 && fstat(h->data[i], &t) == 0 && t.st_ino == want.st_ino && t.st_dev == want.st_dev) {
            *out = t; if (via) *via = 2; return h->data[i];
        }
    }
    return -1;
}

static void note_skip(int id, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
static void note_skip(int id, const char* fmt, ...) {   // each distinct reason id is logged once, with its numbers
    static uint32_t seen;
    if (seen & (1u << id)) return;
    seen |= 1u << id;
    char b[300]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof(b), fmt, ap); va_end(ap);
    LOGI("gpu shadow: skip detail #%d: %s", id, b);
}

// ---- wrap ladder: which way of presenting the client target's handle to EGL works on this device ----
struct Cand { int kind; int umode; int smode; };   // kind 0 = A (AHardwareBuffer_createFromHandle, CLONE), 1 = B (hand-built ANB)
static bool g_win_ok, g_win_retried; static Cand g_win;   // commit thread
static uint64_t cand_usage(int um, const BufInfo& hb) {
    switch (um) {   // gralloc / AHB usage bits: 0x100 sampled (HW_TEXTURE), 0x200 framebuffer (HW_RENDER), 0x800 composer overlay
        case 0: return hb.q17 ? (uint64_t)(uint32_t)hb.q17 : 0xB00ull;   // gralloc_extra id 17 = the allocation usage (0x1b00 on the client target)
        case 1: return 0xB00ull;
        case 2: return 0x300ull;
        default: return 0x100ull;
    }
}
static uint32_t cand_stride(const Cand& c, const BufInfo& hb) { return (c.kind == 0 && c.smode) ? 0u : (uint32_t)hb.stride; }
static void cand_name(const Cand& c, const BufInfo& hb, char* o, size_t n) {
    snprintf(o, n, "%s usage=0x%llx stride=%u", c.kind == 0 ? "A createFromHandle(CLONE)" : "B hand-built ANativeWindowBuffer",
             (unsigned long long)cand_usage(c.umode, hb), cand_stride(c, hb));
}
static int build_cands(const BufInfo& hb, Cand* out) {   // REGISTER is deliberately absent (it would take ownership of the HAL's handle)
    int n = 0;
    for (int um = 0; um < 4; um++) for (int sm = 0; sm < 2; sm++) {
        bool dup = false;
        for (int i = 0; i < n; i++) if (cand_usage(out[i].umode, hb) == cand_usage(um, hb) && out[i].smode == sm) dup = true;
        if (!dup) out[n++] = Cand{0, um, sm};
    }
    out[n++] = Cand{1, 0, 0};
    return n;
}
// 0 = wrapped (*oa or *oanb set), else an error code. One log line per attempt.
static int try_wrap(const Cand& c, buffer_handle_t h, const BufInfo& hb, AHB** oa, void** oanb) {
    *oa = nullptr; *oanb = nullptr;
    char nm[96]; cand_name(c, hb, nm, sizeof(nm));
    const uint64_t u = cand_usage(c.umode, hb); const uint32_t stride = cand_stride(c, hb);
    if (c.kind == 0) {
        AHBDesc d = {(uint32_t)hb.w, (uint32_t)hb.h, 1, (uint32_t)hb.format, u, stride, 0, 0};
        AHB* a = nullptr;
        int rc = F.AHardwareBuffer_createFromHandle(&d, h, 1 /* CLONE: caller keeps its handle */, &a);
        if (rc != 0 || !a) {
            // lab12: strategy A never works on this device (rc=-22), strategy B wins and is remembered: while the ladder is still being probed (no remembered winner)
            // this failure is expected and logged at I. With a remembered winner (g_win_ok) a failure is NOT expected: stays E. A failure of ALL strategies is
            // reported by disable() ("every wrap strategy failed", E) and the failure of strategy B below ("FAILED calloc", E) is untouched.
            if (g_win_ok) LOGE("gpu shadow: wrap attempt [%s] %ux%u fmt=%u -> FAILED rc=%d (%s)", nm, d.width, d.height, d.format, rc, rc < 0 ? strerror(-rc) : "?");
            else LOGI("gpu shadow: wrap attempt [%s] %ux%u fmt=%u -> FAILED rc=%d (%s) [expected probe failure]", nm, d.width, d.height, d.format, rc, rc < 0 ? strerror(-rc) : "?");
            if (a) F.AHardwareBuffer_release(a);
            return rc ? rc : -1;
        }
        AHBDesc wd = {}; F.AHardwareBuffer_describe(a, &wd);
        LOGI("gpu shadow: wrap attempt [%s] %ux%u fmt=%u -> wrapped rc=0; described %ux%u layers=%u stride=%u fmt=%u usage=0x%llx (EGL stage next)",
             nm, d.width, d.height, d.format, wd.width, wd.height, wd.layers, wd.stride, wd.format, (unsigned long long)wd.usage);
        *oa = a; return 0;
    }
    ANB* b = anb_make(h, hb.w, hb.h, hb.stride, hb.format, u);
    if (!b) { LOGE("gpu shadow: wrap attempt [%s] -> FAILED calloc", nm); return -ENOMEM; }
    LOGI("gpu shadow: wrap attempt [%s] %dx%d fmt=%d -> built ANB %p around handle %p (no AHardwareBuffer; EGL stage next)", nm, hb.w, hb.h, hb.format, (void*)b, (const void*)h);
    *oanb = b; return 0;
}

struct DrawRes { int slot; bool import; uint32_t wrap_us; };
// First use: GPU thread, EGL context, the shadow's output buffer and the table staging copy (one job, ~200 ms). Shared by the shadow and live mode.
// false = not usable now (the reason is logged / the path was disabled).
static bool ensure_init(const BufInfo& bi) {
    g_live = true;
    if (!g_inited) {
        if (bi.w <= 0 || bi.h <= 0 || bi.w > 4096 || bi.h > 4096) { set_state(ST_SKIP_SIZE, "(client target size not usable)"); return false; }
        g_stage = (uint32_t*)malloc(64 * 64 * 64 * 4);
        if (!g_stage) { disable("malloc of the table staging buffer failed", 0); return false; }
        if (!g_started && !start_thread()) { disable("pthread_create failed", errno); return false; }
        Job& j = g_jobmem; memset(&j, 0, sizeof(j)); j.op = OP_INIT; j.w = bi.w; j.h = bi.h;
        j.prio = clampi(prop_int("vendor.debug.hwc.shim.gpu_prio", 0), 0, 2);
        const uint64_t t0 = now_ns(); const int fd_pre = fd_count();
        if (!submit(&j, GPU_INIT_TIMEOUT_MS)) { disable("init timed out", 0); return false; }
        if (j.failed) { disable(j.msg, j.code); return false; }
        g_inited = true; g_out_ahb = W.out; g_out_w = bi.w; g_out_h = bi.h; g_out_stride = j.out_stride;
        LOGI("gpu shadow: init ok in %" PRIu64 " ms: %s; var=%d every=%d cmp=%d when=%d reps=%d sync=%d inval=%d rebind=%d", (now_ns() - t0) / 1000000, j.info, g_gpu_var, g_gpu_every, g_gpu_cmp,
             g_gpu_when, g_gpu_reps, g_gpu_sync, g_gpu_inval, g_gpu_rebind);
        log_out_buffer();
        LOGI("gpu shadow: open fds in this process: %d before init, %d after init (EGL display + context + the output buffer; per-frame paths open none)", fd_pre, fd_count());
    }
    if (bi.w != g_out_w || bi.h != g_out_h) { set_state(ST_SKIP_SIZE, "(client target size differs from the output buffer)"); return false; }
    return true;
}

// Wrap the client target (cached slot, or the wrap ladder for a new buffer) and draw it through the table into output `oidx` (-1 = the shadow's
// single output, 0..2 = a live output buffer) with variant `var`; timings are left in g_jobmem. Shared by the shadow and live mode; the text is the
// shadow's code of lab6 unchanged except oidx / the first-frame test. 0 = drawn (*dr filled), 1 = skipped (state set, nothing drawn), 2 = disabled.
static int draw_frame(int ct_fd, const CtPick& pk, const BufInfo& bi, buffer_handle_t h, uint64_t hseq, const struct stat& st, int var, int oidx, bool due,
                      uint32_t stride, uint32_t height, DrawRes* dr) {
    if (due) fp_take(&g_fp_g0, ct_fd, stride, height);   // client target content right before the GPU job
    // wrap the client target (commit thread; wrapper calls only, no GL; the EGLImage is made by the GPU thread in the same job)
    const uint64_t w0 = now_ns();
    uint64_t job_ns = 0;
    int slot = -1; bool import = false;
    for (int i = 0; i < GPU_SLOTS; i++) if (g_slot[i].used && g_slot[i].ino == st.st_ino && g_slot[i].dev == st.st_dev) slot = i;
    bool upload = false; uint64_t gen = 0; bool upload2d = false; uint64_t gen2 = 0;
    static unsigned s_vars_seen;
    // One job: (optionally import the slot's wrapper as EGLImage + texture), upload the table if changed, draw.
    // 0 = ok, 1 = the EGLImage / texture step failed (nothing of this slot is left on the GPU thread: next strategy may run),
    // 2 = fatal (the path is disabled).
    auto run_job = [&](int sl, bool imp) -> int {
        upload = false; gen = 0; upload2d = false; gen2 = 0;
        {
            MapGuard mg;   // the table may be rebuilt by the pen path under this lock: copy it consistently
            if (g_tab_gen != g_lut_gen_done) { memcpy(g_stage, g_ctab, 64 * 64 * 64 * 4); upload = true; gen = g_tab_gen; }
            if (var == 3 && g_tab_gen != g_lut2d_done) {   // lab9: tile the table (tile = r, x = b, y = g)
                for (int r = 0; r < 64; r++) for (int g = 0; g < 64; g++)
                    memcpy(&g_stage2d[((r >> 3) * 64 + g) * 512 + (r & 7) * 64], &g_ctab[(r << 12) | (g << 6)], 64 * 4);
                upload2d = true; gen2 = g_tab_gen;
            }
        }
        Job& j = g_jobmem; memset(&j, 0, sizeof(j));
        j.op = OP_FRAME; j.slot = sl; j.w = bi.w; j.h = bi.h; j.var = var; j.oidx = oidx; j.import = imp; j.upload = upload; j.lut = g_stage;
        j.reps = oidx >= 0 ? 1 : g_gpu_reps; j.sync = g_gpu_sync || (oidx >= 0 && g_gpu_fence); j.inval = g_gpu_inval; j.rebind = g_gpu_rebind;
        if (oidx >= 0) { j.snap = g_df_snap; j.post = g_df_post; }
        if (oidx >= 0 && g_df_post == 2) { j.mask = kMask255; j.upload_mask = !g_mask_done; }
        j.upload2d = upload2d; j.lut2d = g_stage2d;
        const int vkey = var + ((oidx >= 0 && g_df_post == 2) ? 8 : 0);   // lab10: the fused program compiles on its own first use
        const bool first = (oidx < 0 ? g_frames : g_lv_frames) < 3 || !(s_vars_seen & (1u << vkey));
        const uint64_t q0 = now_ns();
        const bool ok = submit(&j, first ? GPU_FIRST_TIMEOUT_MS : GPU_TIMEOUT_MS);
        job_ns += now_ns() - q0;
        if (!ok) { disable(first ? "frame timed out (first frames, 2000 ms)" : "frame timed out (200 ms)", 0); return 2; }
        if (j.failed) { if (imp && j.stage == 1) return 1; disable(j.msg, j.code); return 2; }
        s_vars_seen |= 1u << vkey;
        if (j.upload_mask) g_mask_done = true;
        if (upload) g_lut_gen_done = gen;
        if (upload2d) g_lut2d_done = gen2;
        return 0;
    };
    if (slot >= 0) {
        if (run_job(slot, false) != 0) return 2;
    } else {
        // The ring stores the fd and the handle in one step under g_lock (hook_setClientTarget: the fd IS gralloc_extra_query(h,1)
        // of that handle), so they describe one buffer. Cheap staleness guard: re-resolve the handle's dmabuf now and compare
        // inode+dev with the client target fd (fd numbers alone could be reused).
        struct stat hs; int via = 0, ntried = 0;
        int hfd = handle_dmabuf(h, st, &hs, &via, &ntried);
        if (hfd < 0 || hs.st_ino != st.st_ino || hs.st_dev != st.st_dev) {
            note_skip(3, "handle %p does not match ct_fd=%d (ino=%llu dev=%llu): resolved via=%d fd=%d ino=%llu; numFds=%d numInts=%d fds_tried=%d data[0]=%d",
                      (const void*)h, ct_fd, (unsigned long long)st.st_ino, (unsigned long long)st.st_dev, via, hfd, (unsigned long long)(hfd >= 0 ? hs.st_ino : 0),
                      h->numFds, h->numInts, ntried, h->data[0]);
            set_state(ST_SKIP_NOCT, "(handle of the ring entry does not match the fd)"); return 1;
        }
        BufInfo hb; query_buf(h, &hb);   // this handle's own geometry (g_ct_buf is only the newest target's)
        if (!hb.valid || hb.w != bi.w || hb.h != bi.h || (hb.format != 1 && hb.format != 2) || hb.stride < hb.w) {
            note_skip(4, "handle geometry unusable: %dx%d stride=%d fmt=%d vs newest %dx%d", hb.w, hb.h, hb.stride, hb.format, bi.w, bi.h);
            set_state(ST_SKIP_SIZE, "(handle geometry differs from the client target)"); return 1;
        }
        static bool s_logged_match;
        if (!s_logged_match) { s_logged_match = true;
            LOGI("gpu shadow: handle<->fd check ok: via=%d (1=gralloc_extra, 2=scanned) hfd=%d ct_fd=%d same_fd_number=%d ino=%llu numFds=%d data[0]=%d; "
                 "handle %dx%d stride=%d vstride=%d fmt=%d usage(q16)=0x%x alloc usage(q17)=0x%x", via, hfd, ct_fd, (int)(hfd == ct_fd), (unsigned long long)st.st_ino, h->numFds, h->data[0],
                 hb.w, hb.h, hb.stride, hb.vstride, hb.format, (unsigned)hb.usage, (unsigned)hb.q17); }
        // Victim slot. Its old wrapper is released only after a job ran (that job destroys the slot's old EGLImage first).
        int v = 0;
        for (int i = 0; i < GPU_SLOTS; i++) { if (!g_slot[i].used) { v = i; break; } if (g_slot[i].use < g_slot[v].use) v = i; }
        AHB* old_a = g_slot[v].used ? g_slot[v].ahb : nullptr; void* old_anb = g_slot[v].used ? g_slot[v].anb : nullptr;
        g_slot[v].used = false; g_slot[v].ahb = nullptr; g_slot[v].anb = nullptr;
        Cand list[16]; int nl = 0; const bool was_win = g_win_ok;
        if (was_win) list[nl++] = g_win; else nl = build_cands(hb, list);
        bool won = false; int last_code = 0, tried = 0;
        for (int pass = 0; !won && pass < 2; pass++) {
            for (int i = 0; i < nl && !won; i++) {
                AHB* a = nullptr; void* anb = nullptr; char nm[96]; cand_name(list[i], hb, nm, sizeof(nm));
                tried++;
                int rc = try_wrap(list[i], h, hb, &a, &anb);
                if (rc != 0) { last_code = rc; continue; }
                g_slot[v].used = true; g_slot[v].ino = st.st_ino; g_slot[v].dev = st.st_dev; g_slot[v].ahb = a; g_slot[v].anb = anb; g_slot[v].seq = hseq;
                g_slot[v].w = bi.w; g_slot[v].h = bi.h;
                const int r = run_job(v, true);
                if (r == 2) return 2;   // disabled; nothing is freed (the GPU thread may still be inside the driver)
                if (old_a || old_anb) { wrapper_release(old_a, old_anb); old_a = nullptr; old_anb = nullptr; }
                if (r == 0) {
                    won = true;
                    LOGI("gpu shadow: attempt [%s] -> EGLImage + GL_TEXTURE_2D bound, first GPU pass drawn: STRATEGY WINNER%s; open fds now %d",
                         nm, (was_win && pass == 0) ? " (remembered one)" : "", fd_count());
                    g_win = list[i]; g_win_ok = true;
                } else {
                    last_code = g_jobmem.code;
                    LOGE("gpu shadow: attempt [%s] -> wrapped but the EGL stage FAILED: %s (code 0x%x)", nm, g_jobmem.msg, g_jobmem.code);
                    g_slot[v].used = false; g_slot[v].ahb = nullptr; g_slot[v].anb = nullptr;
                    wrapper_release(a, anb);   // the failed job left no EGLImage / texture behind
                }
            }
            if (won) break;
            if (pass == 0 && was_win && !g_win_retried) {
                g_win_ok = false; g_win_retried = true;
                LOGW("gpu shadow: the remembered wrap strategy failed on a new buffer: retrying the whole ladder once");
                nl = build_cands(hb, list); continue;
            }
            break;
        }
        if (!won) {
            char b[160]; snprintf(b, sizeof(b), "every wrap strategy failed (%d attempts, last code %d)", tried, last_code);
            disable(b, last_code); return 2;
        }
        slot = v; import = true;
    }
    g_slot[slot].use = ++g_use_clock;
    if (due) fp_take(&g_fp_g1, ct_fd, stride, height);   // client target content right after the GPU job
    const uint32_t wrap_c_us = (uint32_t)((now_ns() - w0 - job_ns) / 1000);
    dr->slot = slot; dr->import = import; dr->wrap_us = wrap_c_us + g_jobmem.wrap_us;
    return 0;
}


// Call site (knob gpu_when): 1 = right after the CPU colour pass, before the ioctl; 0 = after the ioctl. g_commit_lock held.
// ct_fd = the client target the pass read, pk = the ring entry ct_pick returned for it (its handle is the one wrapped here),
// stride / height = the pass geometry, t_pass_end = now_ns() when the CPU pass returned; smooth / text = what that pass did.
static void shadow_commit(int ct_fd, bool smooth, int text, const CtPick& pk, uint32_t stride, uint32_t height, uint64_t t_pass_end) {
    if (g_gpu != 1) { if (g_gpu == 0 && g_live) stop(); return; }   // 2 = live mode: no shadow work
    if (g_dead || ct_fd < 0) return;
    if (g_every_n++ % (uint32_t)g_gpu_every != 0) return;
    if (!g_use3d || !g_ctab) { set_state(ST_SKIP_1D, "(1D curve path active: no 3D table to upload; frames skipped)"); return; }
    BufInfo bi; uint64_t hseq = 0; buffer_handle_t h = handle_for_fd(ct_fd, &bi, &hseq, pk);
    if (!h || !bi.valid || h->numFds < 1) {
        note_skip(1, "no handle for ct_fd=%d: h=%p bi.valid=%d numFds=%d", ct_fd, (const void*)h, (int)bi.valid, h ? h->numFds : -1);
        set_state(ST_SKIP_NOCT, "(no buffer handle known for the client target fd)"); return;
    }
    if (bi.format != 1 && bi.format != 2) {
        note_skip(2, "client target format=%d (need 1 RGBA8888 / 2 RGBX8888) %dx%d stride=%d usage=0x%x", bi.format, bi.w, bi.h, bi.stride, (unsigned)bi.usage);
        set_state(ST_SKIP_FMT, "(client target is not RGBA8888 / RGBX8888)"); return;
    }
    struct stat st;
    if (fstat(ct_fd, &st) != 0) { set_state(ST_SKIP_NOCT, "(fstat of the client target fd failed)"); return; }
    if (!ensure_init(bi)) return;

    const bool due = cmp_due();   // (draw_frame takes the fingerprints around the GPU job)
    DrawRes dr = {};
    { const int rc = draw_frame(ct_fd, pk, bi, h, hseq, st, g_gpu_var, -1, due, stride, height, &dr); if (rc != 0) return; }
    const int slot = dr.slot; const bool import = dr.import; const uint32_t wrap_us = dr.wrap_us;
    const int var = g_gpu_var;
    Job& j = g_jobmem;
    set_state(ST_OK);
    const uint32_t hand_us = j.t_start > j.t_submit ? (uint32_t)((j.t_start - j.t_submit) / 1000) : 0;
    const uint32_t setup_us = j.t_setup_end > j.t_start + (uint64_t)(j.wrap_us + j.lut_us) * 1000 ? (uint32_t)((j.t_setup_end - j.t_start) / 1000 - j.wrap_us - j.lut_us) : 0;   // state setup before the first draw (wrap and LUT upload apart)
    const uint32_t wake_us = j.t_wake > j.t_done ? (uint32_t)((j.t_wake - j.t_done) / 1000) : 0;
    g_draw_us[g_win_n] = j.draw_us; g_wrap_sum += wrap_us; if (wrap_us > g_wrap_max) g_wrap_max = wrap_us;
    g_w_hand[g_win_n] = hand_us; g_w_setup[g_win_n] = setup_us; g_w_call[g_win_n] = j.call_us; g_w_wait[g_win_n] = j.wait_us; g_w_wake[g_win_n] = wake_us;
    for (int r = 1; r < j.reps && r < 8; r++) { g_w_rep2_sum += j.rep_us[r]; g_w_rep2_n++; }
    g_w_cpu_n[(j.cpu1 >= 0 && j.cpu1 < 16) ? j.cpu1 : 15]++;
    g_frames++; g_win_n++;
    if (g_perf >= 2) {
        char reps[80] = ""; size_t rl = 0;
        for (int r = 0; r < j.reps && r < 8; r++) rl += snprintf(reps + rl, sizeof(reps) - rl, "%s%u", r ? "/" : "", (unsigned)j.rep_us[r]);
        LOGI("perf1-gpu var=%d when=%d sync=%d%s reps=%d gpu_wrap_us=%u gpu_draw_us=%u gpu_lut_us=%u handoff_us=%u setup_us=%u call_us=%u wait_us=%u wake_us=%u rep_us=%s cpu=%d/%d gpu=%s slot=%d%s", var, g_gpu_when,
             g_gpu_sync, j.sync_fell_back ? "(fell back to glFinish)" : "", j.reps, (unsigned)wrap_us, (unsigned)j.draw_us, (unsigned)j.lut_us, (unsigned)hand_us, (unsigned)setup_us,
             (unsigned)j.call_us, (unsigned)j.wait_us, (unsigned)wake_us, reps, j.cpu0, j.cpu1, kState[ST_OK], slot, import ? " (new buffer)" : "");
    }
    if (g_gpu_cmp > 0 && (g_frames % (uint32_t)g_gpu_cmp) == 0) g_cmp_pending = true;
    if (g_cmp_pending) {
        struct stat hs; int via = 0, nt = 0;
        CmpCtx cx = {};
        cx.cpu_seq = pk.seq; cx.gpu_seq = g_slot[slot].seq; cx.newest = pk.newest; cx.cpu_ino = st.st_ino; cx.job_ino = g_slot[slot].ino; cx.slot_ino = g_slot[slot].ino;
        cx.ring_idx = pk.idx; cx.fallback = pk.fallback; cx.unfinished = pk.unfinished; cx.slot = slot; cx.imported = import; cx.h = (const void*)h;
        cx.hino_ok = handle_dmabuf(h, st, &hs, &via, &nt) >= 0 && hs.st_ino == st.st_ino && hs.st_dev == st.st_dev;
        cx.ct_fd = ct_fd; cx.stride = stride; cx.height = height; cx.t_pass_end = t_pass_end; cx.t_submit = j.t_submit; cx.t_done = j.t_done;
        if (try_compare(smooth, text, var, cx)) g_cmp_pending = false;
    }
    if (g_win_n >= 60) window_summary();
}

// =============================================================================================================================================
// GPU live mode (gpu = 2; research/phase-d/gpu-live-20261208/DESIGN.md): for a qualifying commit the GPU result is what the kernel reads.
// Everything below runs on the commit thread with g_commit_lock held (hook_mtk_commit); the GPU thread does only draws / the one OP_LOUT job.
// Lock order: g_commit_lock -> g_map_lock (table, caches, client-target mapping) and g_lock (ring), never nested with each other, never held
// across a GPU job.
// =============================================================================================================================================
enum { LV_INIT, LV_ARMING, LV_ARMED, LV_DEAD };
enum { LR_OK, LR_MODE, LR_SPLIT, LR_TEXT, LR_PI, LR_GEOM, LR_PREVIEW, LR_NO3D, LR_PICK, LR_UNARMED, LR_WRAP, LR_GPU, LR_UNVAL, LR_KERNEL, LR_N };
static const char* const kLr[LR_N] = {"live", "mode", "split", "smooth/text", "pixel_interp", "geometry/knob", "preview", "no-3d-table", "pick", "arming", "wrap", "gpu-error", "unvalidated", "kernel-reject"};
#define LR_FIRST_FALLBACK LR_PICK   // reasons below: the commit never qualified by design ("cpu"); from here: a qualifying commit that had to fall back
static int g_lv_state, g_lv_tests, g_lv_try;          // state machine, validated self-test frames, self-test attempts
static AHB* g_lo_ahb[3]; static int g_lo_fd[3] = {-1, -1, -1}; static uint32_t g_lo_stride; static bool g_lo_ready;   // output buffers (never released), borrowed dma-buf fds
static int g_lo_next, g_lo_last = -1;                 // rotation index; the buffer the kernel was last given
static uint32_t g_lv_verified, g_lv_verified_d, g_lv_live_n;   // lab10: g_lv_verified_d = verified dithered live frames
static bool g_lv_dither_ok, g_lv_dither_dead;                // lab10: the fused-dither self-test passed / the dither failed a check (dithered commits then stay on the CPU)
struct LvRec { int oidx, retries; uint32_t draw_us, wrap_us; bool validated; uint32_t blit_us; bool dith; };
static int g_lv_var_eff, g_lv_inconc, g_lv_backoff; static bool g_lv_varchecked;   // lab9: variant actually used by live frames (var-check fallback), inconclusive self-test tries, back-off, variant checked
struct LvCmp { bool ok; int rc; uint64_t px, diff0, sum0, sum2; uint32_t max0, max2; int fy, fx; uint32_t cpu, gpu; };
struct LvWin { uint32_t n, live, why[LR_N], retries, dn, resync; uint32_t dr[60]; uint64_t rs_sum, rs_max; };
static LvWin g_lw;
static uint64_t g_lv_t_n, g_lv_t_live, g_lv_t_resync;

// lab12 idle arming: a commit that needs a self-test (arming, or the fused-dither test) leaves a note here (under g_commit_lock, only while NOT armed: nothing
// is recorded on the armed hot path). g_lv_arm_pending is also peeked at lock-free by the settled-refresh helper thread (gc16_thread); everything else in
// g_lv_arm is read / written under g_commit_lock only.
struct LvArm { uint32_t stride, height; bool dith; int tries, said; };
static int g_lv_arm_pending;   // atomic
static LvArm g_lv_arm;

__attribute__((noinline)) static void lv_dead(const char* what, int code) {
    if (g_lv_state != LV_DEAD) LOGE("gpu live: DISABLED for the life of this process: %s (code 0x%x). Shadow / CPU path continue; the next CPU commit is a full pass.", what, code);
    g_lv_state = LV_DEAD;
}

// The knob left 2 (kill switch): live stops at once, the caches were marked stale by the last GPU frame (lv_invalidate_cpu_caches).
__attribute__((noinline)) static void lv_leave() {
    if (g_lv_state == LV_DEAD || g_lv_state == LV_INIT) return;
    LOGI("gpu live: left (gpu=%d): CPU path again, the next CPU commit is a forced full pass; output buffers kept", g_gpu);
    g_lv_state = LV_INIT; g_lv_tests = 0; g_lv_try = 0; g_lv_inconc = 0; g_lv_backoff = 0;
    __atomic_store_n(&g_lv_arm_pending, 0, __ATOMIC_RELEASE);   // lab12: nothing left for the idle helper to finish
}

// Which part of the design excludes this commit by itself (0 = none)? mode / smooth / text are the final values for this commit.
static int lv_block(uint32_t mode, bool split, int smooth, int text) {
    const uint32_t m = mode & 0xffff;
    if (split) return LR_SPLIT;
    if (smooth == 1 || text > 0) return LR_TEXT;                          // Floyd-Steinberg cannot run on the GPU
    // lab10: smooth 2 (mask dither) is lookup + dither, both on the GPU, only with gpu_post 2, and (the mode check below) only with gpu_modes 1 (177 / 180)
    if (smooth == 2 && (g_gpu_post != 2 || g_lv_dither_dead)) return LR_TEXT;
    if (!(m == 178 || m == 179 || (g_gpu_modes && (m == 177 || m == 180)))) return LR_MODE;
    if (g_commit_stride > 0 || g_commit_height > 0 || g_commit_format >= 0 || g_commit_mode >= 0) return LR_GEOM;
    if (g_preview_budget > 0) return LR_PREVIEW;
    if (__atomic_load_n(&g_pixel_interp, __ATOMIC_RELAXED) == 1 && (g_lv_state == LV_ARMED ? g_lv_var_eff : g_gpu_var) != 2) return LR_PI;
    return 0;
}

// Can this commit be GPU-converted at all? Builds the colour table like color_apply_inc (needs the 3D path). 0 = yes, else the LR_ reason.
__attribute__((noinline)) static int lv_qualify(int ct_fd, const CtPick& pk, uint32_t stride, uint32_t height, uint32_t mode, bool split, int smooth, int text) {
    const int r = lv_block(mode, split, smooth, text);
    if (r) return r;
    if (ct_fd < 0 || pk.seq == 0 || pk.fallback || pk.unfinished) return LR_PICK;
    { MapGuard mg;
      if (memcmp(&g_cp_built, &g_cp_eff, sizeof(ColorParams)) != 0) build_tables();
      if (!g_use3d || !g_ctab) return LR_NO3D; }
    pthread_mutex_lock(&g_lock); const BufInfo bi = g_ct_buf; pthread_mutex_unlock(&g_lock);
    if (!bi.valid || bi.w != (int)stride || bi.h != (int)height || bi.stride != bi.w || (bi.format != 1 && bi.format != 2) || stride == 0 || stride > 2560) return LR_GEOM;
    return 0;
}

static CtVal lv_validate(const CtPick& pk) { pthread_mutex_lock(&g_lock); const CtVal v = ct_validate_locked(pk.seq, pk.ino); pthread_mutex_unlock(&g_lock); return v; }

// The three output buffers (one GPU job) and their dma-buf fds (gralloc_extra id 1, BORROWED from the handle: not dup'ed, not closed). Checks pitch and size.
__attribute__((noinline)) static bool lv_alloc_outputs(const BufInfo& bi) {
    Job& j = g_jobmem; memset(&j, 0, sizeof(j)); j.op = OP_LOUT; j.w = bi.w; j.h = bi.h;
    const int fd_pre = fd_count();
    if (!submit(&j, GPU_INIT_TIMEOUT_MS)) { disable("live output allocation timed out", 0); return false; }
    if (j.failed) { disable(j.msg, j.code); return false; }
    for (int i = 0; i < 3; i++) {
        g_lo_ahb[i] = j.lahb[i]; g_lo_fd[i] = -1;
        if (!g_lo_ahb[i] || j.lstride[i] != (uint32_t)bi.w) { LOGE("gpu live: output %d unusable: ahb=%p stride=%u px (need %d)", i, (void*)g_lo_ahb[i], j.lstride[i], bi.w); return false; }
        const native_handle_t* nh = F.AHardwareBuffer_getNativeHandle(g_lo_ahb[i]);
        int32_t v = -1;
        if (!nh || !real_gralloc_extra_query || real_gralloc_extra_query(nh, 1, &v) != 0 || v < 0) { LOGE("gpu live: output %d: no dma-buf fd (gralloc_extra id 1)", i); return false; }
        struct stat st; const off_t sz = lseek(v, 0, SEEK_END);
        if (fstat(v, &st) != 0 || sz < (off_t)bi.w * bi.h * 4) { LOGE("gpu live: output %d: fd %d size %lld < %lld", i, v, (long long)sz, (long long)bi.w * bi.h * 4); return false; }
        g_lo_fd[i] = v;
        char lnk[96] = "?", pth[40]; snprintf(pth, sizeof(pth), "/proc/self/fd/%d", v);
        const ssize_t n = readlink(pth, lnk, sizeof(lnk) - 1); if (n > 0) lnk[n] = 0;
        LOGI("gpu live: output %d: AHB %p fd=%d (%s) ino=%llu size=%lld stride=%u px (%u B/row)", i, (void*)g_lo_ahb[i], v, lnk, (unsigned long long)st.st_ino, (long long)sz, j.lstride[i], j.lstride[i] * 4);
    }
    g_lo_stride = (uint32_t)bi.w; g_lo_ready = true;
    LOGI("gpu live: 3 output buffers ready (open fds %d -> %d: only the borrowed gralloc fds, nothing dup'ed)", fd_pre, fd_count());
    return true;
}

// Read-back check: 64 rows spread over the frame, the output buffer (CPU lock) against the CPU conversion of the same rows of the client target
// (conv_lookup nearest = exact reference of variant 0; tetra on request for the log). Needs the 3D table. ok = the comparison ran.
__attribute__((noinline)) static bool lv_compare(int oidx, int ct_fd, uint32_t stride, uint32_t height, bool tetra, LvCmp* r, bool dith = false) {
    memset(r, 0, sizeof(*r)); r->fy = -1;
    if (stride == 0 || stride > 2560 || height < 64 || oidx < 0 || oidx > 2 || !g_lo_ahb[oidx]) return false;
    void* pv = nullptr;
    const int rc = F.AHardwareBuffer_lock(g_lo_ahb[oidx], AHB_USAGE_CPU_READ_OFTEN, -1, nullptr, &pv);
    if (rc != 0 || !pv) { r->rc = rc ? rc : -1; return false; }
    const size_t pitch = (size_t)stride * 4, need = pitch * height, op = (size_t)g_lo_stride * 4;
    bool ok = false;
    { MapGuard mg;
      const uint8_t* s = (const uint8_t*)map_dmabuf(ct_fd, need, false);
      if (s && g_use3d && g_ctab) {
        static uint32_t cin[2560], ref0[2560], ref2[2560];
        dmabuf_sync(ct_fd, DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ);
        for (int i = 0; i < 64; i++) {
            const int y = (int)((uint64_t)i * (height - 1) / 63);
            memcpy(cin, s + (size_t)y * pitch, pitch);
            conv_lookup(cin, ref0, (int)stride, false);
            if (tetra) conv_lookup(cin, ref2, (int)stride, true);
            if (dith) {   // lab10: the CPU reference of a dithered frame = table output, then the scalar mask dither of this row (y = screen row)
                static uint32_t dtmp[2560];
                dither_row_scalar(ref0, dtmp, (int)stride, y); memcpy(ref0, dtmp, pitch);
                if (tetra) { dither_row_scalar(ref2, dtmp, (int)stride, y); memcpy(ref2, dtmp, pitch); }
            }
            const uint32_t* g = (const uint32_t*)((const uint8_t*)pv + (size_t)y * op);
            for (uint32_t x = 0; x < stride; x++) {
                r->px++;
                if (g[x] != ref0[x] && r->fy < 0) { r->fy = y; r->fx = (int)x; r->cpu = ref0[x]; r->gpu = g[x]; }
                if (g[x] != ref0[x]) r->diff0++;
                for (int c = 0; c < 24; c += 8) {   // RGB channels (alpha is 0xff on both sides)
                    int d0 = (int)((g[x] >> c) & 255) - (int)((ref0[x] >> c) & 255); if (d0 < 0) d0 = -d0;
                    r->sum0 += (uint64_t)d0; if ((uint32_t)d0 > r->max0) r->max0 = (uint32_t)d0;
                    if (tetra) { int d2 = (int)((g[x] >> c) & 255) - (int)((ref2[x] >> c) & 255); if (d2 < 0) d2 = -d2; r->sum2 += (uint64_t)d2; if ((uint32_t)d2 > r->max2) r->max2 = (uint32_t)d2; }
                }
            }
        }
        dmabuf_sync(ct_fd, DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ);
        ok = true;
      } }
    F.AHardwareBuffer_unlock(g_lo_ahb[oidx], nullptr);
    r->ok = ok;
    return ok;
}

// Judge a validated comparison. var 0 must be exact; other variants only fail on a gross difference (mean |diff| > 12 levels against both
// the nearest and the tetra reference): the numbers are logged either way. true = bad.
__attribute__((noinline)) static bool lv_judge(const LvCmp& c, int var, const char* what, int n) {
    const double m0 = c.px ? (double)c.sum0 / ((double)c.px * 3) : 0, m2 = c.px ? (double)c.sum2 / ((double)c.px * 3) : 0;
    LOGI("gpu live: %s #%d var=%d rows=64 px=%llu exact_diff_vs_cpu_nearest=%llu | vs nearest: max=%u mean=%.3f | vs tetra: max=%u mean=%.3f", what, n, var,
         (unsigned long long)c.px, (unsigned long long)c.diff0, c.max0, m0, c.max2, m2);
    if (var == 0) {
        if (c.diff0 == 0) return false;
        LOGE("gpu live: %s MISMATCH on a validated frame: first at (x=%d,y=%d) cpu=%08x gpu=%08x (memory order R,G,B,A as a little-endian word), %llu of %llu px", what, c.fx, c.fy, c.cpu, c.gpu,
             (unsigned long long)c.diff0, (unsigned long long)c.px);
        return true;
    }
    // lab9: interpolating variants are judged against the CPU tetra reference only. Correct trilinear / tetra / tiled-bilinear differ from it by
    // well under 1 level on the neutral axis and ~0.1-0.5 on colour (host evaluation of the production table); hardware weights: allow more.
    const double thr = var == 2 ? 1.5 : 3.0;
    if (m2 > thr) { LOGE("gpu live: %s variant %d differs from the CPU tetra reference by mean %.2f levels (limit %.1f; vs nearest %.2f)", what, var, m2, thr, m0); return true; }
    return false;
}

// Window / per-commit accounting + log. why = LR_*, total_us = time spent in the live attempt (all of it, also a failed one).
__attribute__((noinline)) static void lv_note(int why, const LvRec& r, uint64_t total_us, int stt) {
    LvWin& w = g_lw;
    w.n++; w.why[why]++; g_lv_t_n++;
    if (why == LR_OK) { w.live++; g_lv_t_live++; w.retries += (uint32_t)r.retries; if (w.dn < 60) w.dr[w.dn++] = r.draw_us; }
    if (g_perf >= 2) {
        char path[48];
        if (why == LR_OK) snprintf(path, sizeof(path), "gpu-live");
        else snprintf(path, sizeof(path), why < LR_FIRST_FALLBACK ? "cpu(%s)" : "cpu-fallback(%s)", kLr[why]);
        LOGI("perf1-live path=%s state=%d buf=%d draw_us=%u wrap_us=%u validated=%d retries=%d live_total_us=%u blit_us=%u snap=%d post=%d dith=%d var=%d", path, stt, r.oidx, (unsigned)r.draw_us, (unsigned)r.wrap_us,
             (int)r.validated, r.retries, (unsigned)total_us, (unsigned)r.blit_us, g_gpu_snap, g_gpu_post, (int)r.dith, g_lv_var_eff);
    }
    if (w.n < 60) return;
    uint32_t v[60]; const uint32_t dn = w.dn; memcpy(v, w.dr, sizeof(v));
    uint64_t sum = 0; uint32_t mx = 0;
    for (uint32_t i = 0; i < dn; i++) { sum += v[i]; if (v[i] > mx) mx = v[i]; }
    for (uint32_t i = 1; i < dn; i++) { const uint32_t k = v[i]; int q = (int)i - 1; while (q >= 0 && v[q] > k) { v[q + 1] = v[q]; q--; } v[q + 1] = k; }
    char hist[260] = ""; size_t hl = 0;
    for (int i = 1; i < LR_N; i++) if (w.why[i]) hl += snprintf(hist + hl, sizeof(hist) - hl, "%s%s=%u", hl ? " " : "", kLr[i], w.why[i]);
    LOGI("perf live n=60 state=%d var=%d: gpu-live %u/60 (%u%%) | fallback/exclusion histogram: %s | draw_us mean=%u p50=%u max=%u (n=%u) | validation retries=%u | forced full CPU passes=%u cost mean=%u max=%u ms"
         " | verified=%u selftests=%d | lifetime live %" PRIu64 "/%" PRIu64 " resync passes=%" PRIu64 " | open fds=%d",
         g_lv_state, g_gpu_var, w.live, w.live * 100 / 60, hl ? hist : "-", dn ? (unsigned)(sum / dn) : 0u, dn ? v[dn / 2] : 0u, (unsigned)mx, dn, w.retries, w.resync,
         w.resync ? (unsigned)(w.rs_sum / w.resync / 1000) : 0u, (unsigned)(w.rs_max / 1000), g_lv_verified, g_lv_tests, g_lv_t_live, g_lv_t_n, g_lv_t_resync, fd_count());
    g_lw = LvWin();
}
// A CPU pass that was the forced full pass after GPU frames (color_apply_inc set g_lv_resync_pass); us = its wall time.
static void lv_note_resync(uint64_t us) {
    g_lw.resync++; g_lv_t_resync++; g_lw.rs_sum += us; if (us > g_lw.rs_max) g_lw.rs_max = us;
}

// The GPU frame of this commit: pick -> draw+finish -> validate (re-pick the newest complete entry and redraw, <= 2 retries) -> optional read-back
// check. Returns LR_OK with *out_fd = the output buffer's dma-buf fd (complete frame, the kernel does not have it yet), else the reason for the CPU path.
// *ct_fd / *pk follow a retry (the CPU fallback then reads the newer target).
__attribute__((noinline)) static int lv_frame(int* ct_fd, CtPick* pk, uint32_t stride, uint32_t height, int* out_fd, LvRec* rec, bool dith) {
    const int var = g_lv_var_eff;
    const int oidx = g_lo_next;
    const bool snap = g_gpu_snap != 0;          // lab9: snapshot-first (blit, validate, colour pass from the snapshot)
    const bool post = g_gpu_post == 1;          // lab9 placeholder Bayer stage (two passes)
    const int fpost = post ? 1 : (dith ? 2 : 0);   // lab10: dith = the mask dither fused into the colour pass (Regal / HD commit, smooth 2, gpu_post 2)
    uint32_t& vcount = dith ? g_lv_verified_d : g_lv_verified;
    const char* vname = dith ? "verify(dither)" : "verify";
    rec->dith = dith;
    BufInfo bi; uint64_t hseq = 0; struct stat st; buffer_handle_t h = nullptr;
    for (int attempt = 0;; attempt++) {
        h = handle_for_fd(*ct_fd, &bi, &hseq, *pk);
        if (!h || !bi.valid || h->numFds < 1 || (bi.format != 1 && bi.format != 2) || fstat(*ct_fd, &st) != 0) return LR_WRAP;
        DrawRes dr = {};
        g_df_snap = snap ? 1 : 0; g_df_post = snap ? 0 : fpost;
        const int rc = draw_frame(*ct_fd, *pk, bi, h, hseq, st, var, oidx, false, stride, height, &dr);   // snap: the blit only
        g_df_snap = 0; g_df_post = 0;
        if (rc == 2) { lv_dead("GPU job failed or timed out", g_jobmem.code); return LR_GPU; }
        if (rc != 0) return LR_WRAP;
        g_lv_frames++;
        if (snap) rec->blit_us += g_jobmem.draw_us; else rec->draw_us = g_jobmem.draw_us;
        rec->wrap_us += dr.wrap_us; rec->oidx = oidx;
        LvCmp c = {}; const bool dov = !snap && !post && vcount < (uint32_t)g_gpu_verify;
        bool ran = false;
        if (dov) ran = lv_compare(oidx, *ct_fd, stride, height, var != 0, &c, dith);   // inside the read window: the validation below covers it
        const CtVal v = lv_validate(*pk);
        if (v.ok) {
            rec->validated = true;
            if (dov) {
                if (!ran) { lv_dead("read-back of the output buffer failed (AHardwareBuffer_lock / mapping)", c.rc); return LR_GPU; }
                vcount++;
                if (lv_judge(c, var, vname, (int)vcount)) {
                    if (dith) { g_lv_dither_dead = true; LOGE("gpu live: the fused dither failed its read-back check: dithered Regal / HD commits stay on the CPU from now on; live mode for the other modes continues"); return LR_GPU; }
                    lv_dead("read-back check failed: the GPU output differs from the CPU conversion", 0); return LR_GPU;
                }
            }
            break;
        }
        if (attempt >= 2) return LR_UNVAL;
        CtPick p2 = {};
        const int fd2 = ct_pick(50, &p2);
        if (fd2 < 0 || p2.seq <= pk->seq || p2.fallback || p2.unfinished) return LR_UNVAL;   // nothing newer and complete: the CPU path decides
        *ct_fd = fd2; *pk = p2; rec->retries++;
    }
    if (snap) {   // the snapshot is validated and private: the colour pass (and the optional post stage) cannot be torn by SurfaceFlinger any more
        DrawRes d2 = {};
        g_df_snap = 2; g_df_post = fpost;
        const int rc2 = draw_frame(*ct_fd, *pk, bi, h, hseq, st, var, oidx, false, stride, height, &d2);
        g_df_snap = 0; g_df_post = 0;
        if (rc2 == 2) { lv_dead("GPU job failed or timed out (colour pass)", g_jobmem.code); return LR_GPU; }
        if (rc2 != 0) return LR_WRAP;
        g_lv_frames++;
        rec->draw_us = g_jobmem.draw_us; rec->wrap_us += d2.wrap_us;
        if (!post && vcount < (uint32_t)g_gpu_verify) {   // read-back check against the CURRENT target: only counts if the target did not change meanwhile
            LvCmp c = {};
            const bool ran = lv_compare(oidx, *ct_fd, stride, height, var != 0, &c, dith);
            const CtVal v3 = lv_validate(*pk);
            if (!ran) { lv_dead("read-back of the output buffer failed (AHardwareBuffer_lock / mapping)", c.rc); return LR_GPU; }
            if (v3.ok) {
                vcount++;
                if (lv_judge(c, var, vname, (int)vcount)) {
                    if (dith) { g_lv_dither_dead = true; LOGE("gpu live: the fused dither failed its read-back check: dithered Regal / HD commits stay on the CPU from now on; live mode for the other modes continues"); return LR_GPU; }
                    lv_dead("read-back check failed: the GPU output differs from the CPU conversion", 0); return LR_GPU;
                }
            }   // else inconclusive (re-rendered after the snapshot): not counted, no verdict
        }
    }
    *out_fd = g_lo_fd[oidx]; g_lo_next = (oidx + 1) % 3;
    return LR_OK;
}

// After the ioctl of a GPU-fed commit: remember which buffer the kernel has; the first 8 frames are logged whatever the log level.
static void lv_after(int oidx, int ret, uint64_t ioctl_us) {
    g_lo_last = oidx; g_lv_live_n++;
    if (g_lv_live_n <= 8 || ret != 0) LOGI("gpu live: frame #%u handed to the kernel: buffer %d fd=%d ret=%d ioctl=%u us (check dmesg of the e-ink driver)", g_lv_live_n, oidx, g_lo_fd[oidx], ret, (unsigned)ioctl_us);
}

// First-use self-test (state INIT / ARMING), called AFTER the ioctl of a qualifying commit that went through the CPU path: draw the client target of
// that commit with variant 0 (nearest) into output 0 and compare 64 rows with the CPU nearest conversion, exact. Counts only when the frame validated
// (no re-render during draw + compare). gpu_selftest validated successes arm live mode. Nothing here reaches the kernel.
__attribute__((noinline)) static void lv_selftest_plain(int ct_fd, CtPick* pk, uint32_t stride, uint32_t height) {
    if (g_lv_state == LV_DEAD || g_lv_state == LV_ARMED) return;
    if (g_lv_state == LV_INIT) {
        g_lv_state = LV_ARMING; g_lv_tests = 0; g_lv_try = 0; g_lv_inconc = 0; g_lv_backoff = 0; g_lv_var_eff = g_gpu_var; g_lv_varchecked = false;
        LOGI("gpu live: arming: %d validated self-test frames (variant 0 exact vs CPU nearest, 64 rows each), those commits are sent via the CPU path; live var=%d verify=%d modes=%d snap=%d fence=%d post=%d", g_gpu_selftest, g_gpu_var, g_gpu_verify, g_gpu_modes, g_gpu_snap, g_gpu_fence, g_gpu_post);
    }
    if (g_lv_backoff > 0) { g_lv_backoff--; return; }   // lab9: after a run of inconclusive tries (fast scrolling) stay out of the way for a while
    BufInfo bi; uint64_t hseq = 0; struct stat st;
    buffer_handle_t h = handle_for_fd(ct_fd, &bi, &hseq, *pk);
    if (!h || !bi.valid || h->numFds < 1 || (bi.format != 1 && bi.format != 2) || fstat(ct_fd, &st) != 0) return;
    if (!ensure_init(bi)) { if (g_dead) lv_dead("GPU init failed", 0); return; }
    if (!g_lo_ready && !lv_alloc_outputs(bi)) { lv_dead("live output buffers unusable", 0); return; }
    g_lv_try++;
    DrawRes dr = {};
    int rc = draw_frame(ct_fd, *pk, bi, h, hseq, st, 0, 0, false, stride, height, &dr);
    if (rc == 2) { lv_dead("GPU job failed or timed out (self-test)", g_jobmem.code); return; }
    if (rc != 0) return;
    g_lv_frames++;
    LvCmp c; const bool ran = lv_compare(0, ct_fd, stride, height, true, &c);
    const CtVal v = lv_validate(*pk);
    if (!ran) { if (c.rc) lv_dead("self-test read-back failed (AHardwareBuffer_lock)", c.rc); return; }
    if (!v.ok) {   // lab9: inconclusive tries do not count towards any limit (only real mismatches and job failures kill live mode)
        g_lv_inconc++;
        if (g_lv_inconc <= 5 || g_lv_inconc % 20 == 0) LOGI("gpu live: self-test try %d inconclusive (#%d): the client target may have been re-rendered (seq=%" PRIu64 " newest=%" PRIu64 " reapp=%d distinct=%d)", g_lv_try, g_lv_inconc, pk->seq, v.newest, (int)v.reapp, v.distinct);
        if (g_lv_inconc % 10 == 0) g_lv_backoff = 30;
        return;
    }
    if (lv_judge(c, 0, "selftest", g_lv_tests + 1)) {
        LOGE("gpu live: self-test evidence: seq=%" PRIu64 " ino=%llu newest=%" PRIu64 " dist=%d distinct=%d validated=1 stride=%u/%u px", pk->seq, (unsigned long long)pk->ino, v.newest, v.dist, v.distinct, stride, g_lo_stride);
        lv_dead("self-test mismatch (GPU nearest != CPU nearest on a validated frame)", 0); return;
    }
    g_lv_tests++;
    if (!g_lv_varchecked && g_lv_var_eff != 0) {   // compile and check the production variant once, outside the live path (output 1)
        DrawRes d2 = {};
        rc = draw_frame(ct_fd, *pk, bi, h, hseq, st, g_lv_var_eff, 1, false, stride, height, &d2);
        if (rc == 2) { lv_dead("GPU job failed or timed out (variant check)", g_jobmem.code); return; }
        bool done = false;
        if (rc == 0) {
            LvCmp c2; const bool ran2 = lv_compare(1, ct_fd, stride, height, true, &c2);
            const CtVal v2 = lv_validate(*pk);
            if (ran2 && v2.ok) {
                done = true;
                if (lv_judge(c2, g_lv_var_eff, "variant-check", 1)) {   // lab9: a bad variant is not fatal: live runs with variant 0 (nearest, bit-exact)
                    LOGE("gpu live: variant %d failed its check: live mode continues with variant 0 (nearest)", g_lv_var_eff);
                    g_lv_var_eff = 0;
                }
            }
        }
        if (!done) return;   // inconclusive: arm only after the variant has been checked
    }
    g_lv_varchecked = true;
    if (g_lv_tests >= g_gpu_selftest) { g_lv_state = LV_ARMED; g_lo_next = 0; LOGI("gpu live: ARMED after %d validated self-tests (%d tries, %d inconclusive): qualifying fast commits now go through the GPU, var=%d (asked %d)", g_lv_tests, g_lv_try, g_lv_inconc, g_lv_var_eff, g_gpu_var); }
}

// lab10: the same self-test for the FUSED DITHER (a Regal / HD commit with smooth 2 and gpu_post 2 that was sent through the CPU path): draw that client target with
// variant 0 and the dither fused, read back 64 rows and compare bit for bit with the CPU nearest conversion + the scalar mask dither. Counts only when the frame
// validated. A mismatch does not kill live mode: dithered commits just stay on the CPU (g_lv_dither_dead). Draws into the NEXT output buffer (g_lo_next: never the one
// the kernel may still read), nothing here reaches the kernel.
__attribute__((noinline)) static void lv_selftest_dither(int ct_fd, CtPick* pk, uint32_t stride, uint32_t height) {
    static int s_inconc;
    BufInfo bi; uint64_t hseq = 0; struct stat st;
    buffer_handle_t h = handle_for_fd(ct_fd, &bi, &hseq, *pk);
    if (!h || !bi.valid || h->numFds < 1 || (bi.format != 1 && bi.format != 2) || fstat(ct_fd, &st) != 0) return;
    if (!ensure_init(bi)) { if (g_dead) lv_dead("GPU init failed", 0); return; }
    if (!g_lo_ready && !lv_alloc_outputs(bi)) { lv_dead("live output buffers unusable", 0); return; }
    const int oidx = g_lo_next;
    DrawRes dr = {};
    g_df_snap = 0; g_df_post = 2;
    const int rc = draw_frame(ct_fd, *pk, bi, h, hseq, st, 0, oidx, false, stride, height, &dr);
    g_df_post = 0;
    if (rc == 2) { lv_dead("GPU job failed or timed out (dither self-test)", g_jobmem.code); return; }
    if (rc != 0) return;
    g_lv_frames++;
    LvCmp c; const bool ran = lv_compare(oidx, ct_fd, stride, height, true, &c, true);
    const CtVal v = lv_validate(*pk);
    if (!ran) { if (c.rc) lv_dead("dither self-test read-back failed (AHardwareBuffer_lock)", c.rc); return; }
    if (!v.ok) { if (++s_inconc <= 5 || s_inconc % 20 == 0) LOGI("gpu live: dither self-test try inconclusive (#%d): the client target may have been re-rendered", s_inconc); return; }
    if (lv_judge(c, 0, "selftest(dither)", 1)) {
        g_lv_dither_dead = true;
        LOGE("gpu live: DITHER self-test mismatch (GPU lookup + fused mask dither != CPU nearest + mask dither on a validated frame): dithered Regal / HD commits stay on the CPU; live mode for the other modes continues");
        return;
    }
    g_lv_dither_ok = true;
    LOGI("gpu live: dither self-test passed (bit-exact on 64 rows): Regal / HD commits with smooth 2 now qualify for live");
}
// Called after the ioctl of a commit that qualified but went through the CPU path. dith: that commit was a smooth-2 (mask dither) commit.
__attribute__((noinline)) static void lv_selftest(int ct_fd, CtPick* pk, uint32_t stride, uint32_t height, bool dith) {
    if (g_lv_state == LV_DEAD) return;
    if (g_lv_state != LV_ARMED) lv_selftest_plain(ct_fd, pk, stride, height);
    if (dith && g_lv_state != LV_DEAD && !g_lv_dither_ok && !g_lv_dither_dead) lv_selftest_dither(ct_fd, pk, stride, height);
}

// lab12: is a self-test still wanted for the commit noted in g_lv_arm? (g_commit_lock held)
static bool lv_arm_needed() {
    if (g_gpu != 2 || g_lv_state == LV_DEAD) return false;
    if (g_lv_state == LV_ARMING) return true;
    return g_lv_state == LV_ARMED && g_lv_arm.dith && !g_lv_dither_ok && !g_lv_dither_dead;
}
// Called by the commit thread right before lv_selftest (under g_commit_lock): remember what the helper needs to repeat the self-test on a static screen.
static void lv_arm_note(uint32_t stride, uint32_t height, bool dith) {
    g_lv_arm.stride = stride; g_lv_arm.height = height; g_lv_arm.dith = dith; g_lv_arm.tries = 0; g_lv_arm.said = 0;
    __atomic_store_n(&g_lv_arm_pending, 1, __ATOMIC_RELEASE);
}

// lab12 idle arming. Without it the self-test runs only after a qualifying commit, so on a static screen (no commits) the 3 validated self-tests took
// 20-50 s. Called every 50 ms by gc16_thread (the settled-refresh helper, an existing thread that already takes g_commit_lock for its re-commits), and
// does nothing unless gpu = 2 and a commit left a note. It runs the SAME lv_selftest as the commit path, under the same g_commit_lock, so it is
// serialized with every commit: the GL / EGL work stays on the one hwcshim-gpu thread (this thread only submits jobs, exactly like the commit thread), the
// self-test state is never touched by two threads, nothing is committed to the panel (no ioctl, no drm_eink_update), and the input is the newest complete
// client target of SurfaceFlinger's ring (what the screen shows; the ring retains it already: no frame copy anywhere). Bounded: only while armed-state is
// ARMING (or the dither test is open), at most one try per 200 ms, at most 40 tries per noted commit, only when the last commit is >= 250 ms old
// (while commits flow the commit path does the work), never with the display off or a pen session; trylock: it never waits behind a commit.
static void lv_idle_arm(uint64_t now_ms) {
    static uint64_t s_last_ms;   // helper thread only
    if (!__atomic_load_n(&g_lv_arm_pending, __ATOMIC_ACQUIRE)) return;
    if (__atomic_load_n(&g_gpu, __ATOMIC_RELAXED) != 2) return;
    if (now_ms - s_last_ms < 200) return;
    if (__atomic_load_n(&g_display_off, __ATOMIC_ACQUIRE) || __atomic_load_n(&g_ink_session, __ATOMIC_ACQUIRE)) return;
    const uint64_t last_ms = __atomic_load_n(&g_last_commit_ms, __ATOMIC_ACQUIRE);
    if (last_ms + 250 > now_ms) return;   // (also true when a commit finished after now_ms was taken)
    if (pthread_mutex_trylock(&g_commit_lock) != 0) return;
    s_last_ms = now_ms;
    if (!lv_arm_needed() || g_lv_arm.tries >= 40) {
        if (g_lv_arm.tries >= 40 && lv_arm_needed()) LOGI("gpu live: idle arming gave up after %d tries (still %d/%d self-tests); the next qualifying commit continues", g_lv_arm.tries, g_lv_tests, g_gpu_selftest);
        __atomic_store_n(&g_lv_arm_pending, 0, __ATOMIC_RELEASE);
        pthread_mutex_unlock(&g_commit_lock);
        return;
    }
    CtPick pk = {};
    const int fd = ct_pick(0, &pk);   // no wait: a target still being rendered (fallback) is not used
    BufInfo bi;
    pthread_mutex_lock(&g_lock); bi = g_ct_buf; pthread_mutex_unlock(&g_lock);
    const uint32_t stride = g_lv_arm.stride, height = g_lv_arm.height;
    g_lv_arm.tries++;   // every look counts (also one that finds no usable target), so the helper cannot poll forever
    // the same geometry gate as lv_qualify: the target must still be the size the noted commit had
    if (fd >= 0 && pk.seq != 0 && !pk.fallback && !pk.unfinished && bi.valid && bi.w == (int)stride && bi.h == (int)height && bi.stride == bi.w
        && (bi.format == 1 || bi.format == 2) && stride > 0 && stride <= 2560) {
        if (!g_lv_arm.said) { g_lv_arm.said = 1; LOGI("gpu live: idle arming: repeating the self-test on the retained client target (screen static, no commit needed; %d/%d done)", g_lv_tests, g_gpu_selftest); }
        lv_selftest(fd, &pk, stride, height, g_lv_arm.dith);
        if (!lv_arm_needed()) __atomic_store_n(&g_lv_arm_pending, 0, __ATOMIC_RELEASE);
    }
    pthread_mutex_unlock(&g_commit_lock);
}

}  // namespace gpush

// mtk_commit(drm_eink_update) -- 68-byte struct, passed by reference per AAPCS64.
static int (*real_mtk_commit)(const drm_eink_update*);
static int hook_mtk_commit(const drm_eink_update* orig) {
    static Limiter L = {0, 40, 120};
    const bool pf = g_perf != 0;
    const uint64_t tc0 = pf ? now_ns() : 0;
    refresh_knobs();
    const uint64_t tc1 = pf ? now_ns() : 0;
    // When SurfaceFlinger dies (init kills it at every shutdown), the composer destroys all layers and performs "a
    // final presentDisplay" with none: the vendor HWC renders that as an empty, black frame, and on power-off the
    // panel keeps it, replacing the shutdown picture (owner 2026-10-19: "black screen at shutdown"). A commit while
    // the display has no layer at all never carries content: skip it. vendor.debug.hwc.shim.keep_empty_commit=1 = off.
    {
        int layers = 0;
        pthread_mutex_lock(&g_lock);
        for (int i = 0; i < MAX_LAYERS; i++) if (g_layers[i].used) layers++;
        pthread_mutex_unlock(&g_lock);
        if (layers == 0 && prop_int("vendor.debug.hwc.shim.keep_empty_commit", 0) == 0) {
            LOGI("e-ink commit with no layers (SurfaceFlinger gone?) skipped: the panel keeps its picture");
            if (g_perf) perf_drop();
            return 0;
        }
    }
    // Pen ink session: hold the vendor's commit; the ink thread re-commits the app's latest frame when it ends.
    if (__atomic_load_n(&g_ink_session, __ATOMIC_ACQUIRE)) {
        pthread_mutex_lock(&g_lock); g_ink_held_u = *orig; g_ink_held++; pthread_mutex_unlock(&g_lock);
        if (g_perf) perf_drop();
        return 0;
    }
    // Sleep picture: nothing may paint over it. During the vendor's OFF after our commit (g_standby_hold) its own
    // commits are dropped; while the panel sleeps a commit would stall 4 s and fail anyway. SF re-presents at the wake.
    if (__atomic_load_n(&g_standby_hold, __ATOMIC_ACQUIRE) || __atomic_load_n(&g_display_off, __ATOMIC_ACQUIRE)) {
        static Limiter LD = {0, 10, 100};
        if (lim(LD)) LOGI("vendor commit dropped: %s", __atomic_load_n(&g_standby_hold, __ATOMIC_ACQUIRE)
                          ? "the sleep picture is on its way to the panel" : "display off");
        if (g_perf) perf_drop();
        return 0;
    }
    __atomic_fetch_add(&g_ink_inflight, 1, __ATOMIC_ACQ_REL);
    drm_eink_update mod = *orig; const drm_eink_update* u = orig;
    bool rewritten = false;
    if (g_commit_stride > 0 && mod.stride != (uint32_t)g_commit_stride) { mod.stride = g_commit_stride; rewritten = true; }
    if (g_commit_height > 0 && mod.height != (uint32_t)g_commit_height) { mod.height = g_commit_height; rewritten = true; }
    if (g_commit_format >= 0 && mod.format != (uint32_t)g_commit_format) { mod.format = g_commit_format; rewritten = true; }
    if (g_commit_mode >= 0 && mod.mode != (uint32_t)g_commit_mode) { mod.mode = g_commit_mode; rewritten = true; }
    // Scrolling (see g_scroll_mode): after the end, the vendor's cleaning GC16 (the first GC16 within 1.5 s of its
    // first commit after the end) either cleans or, if the helper did, goes out in the app's own mode; one that comes
    // while the next drag already runs is redundant too (that scroll gets its own clean) and goes out as the scroll's
    // mode. Then Extreme instead of the scroll's Fast.
    bool scrolling = __atomic_load_n(&g_scrolling, __ATOMIC_ACQUIRE);
    if (__atomic_load_n(&g_scroll_vendor, __ATOMIC_ACQUIRE)) {
        uint64_t ms = now_ns() / 1000000, t1 = __atomic_load_n(&g_scroll_t1_ms, __ATOMIC_ACQUIRE);
        if (!t1) { t1 = ms; __atomic_store_n(&g_scroll_t1_ms, t1, __ATOMIC_RELEASE); }
        if (ms - t1 > 1500) {
            __atomic_store_n(&g_scroll_vendor, 0, __ATOMIC_RELEASE);
        } else if ((mod.mode & 0xffff) == 4) {
            __atomic_store_n(&g_scroll_vendor, 0, __ATOMIC_RELEASE);
            uint32_t base = (uint32_t)g_global_mode & 0xffff;   // another app may be in front by now
            uint32_t to = scrolling ? 178 : base;
            if ((scrolling || __atomic_load_n(&g_scroll_cleaned, __ATOMIC_ACQUIRE)) && (to == 178 || to == 177 || to == 180)) {
                mod.mode = (mod.mode & ~0xffffu) | to;
                rewritten = true;
                LOGI("scroll: the vendor's full refresh after the scroll goes out as 0x%x (%s)", to,
                     scrolling ? "the next scroll runs" : "already cleaned");
            } else {
                __atomic_store_n(&g_scroll_pending, 0, __ATOMIC_RELEASE);
                LOGI("scroll: cleaned by the vendor's full refresh");
            }
        }
    }
    if (g_scroll_mode == 179 && scrolling && (mod.mode & 0xffff) == 178) {
        mod.mode = (mod.mode & ~0xffffu) | 179;
        rewritten = true;
    }
    // Navigation strip / video (see g_nav_mode): what changed since the last vendor commit, by layer
    bool nav_only = false, nav_split = false, video = false;
    hwc_rect_t nav = {0, 0, 0, 0};
    bool ime_only = false;               // see g_ime_mode
    bool ime_split = false;              // a swipe while the app changes too: keyboard area + the rest as 2 updates
    hwc_rect_t ime = {0, 0, 0, 0};       // the keyboard area in panel pixels (empty = none)
    uint32_t ime_mode = 0;
    int scr_w = 2480, scr_h = 1860;
    if ((g_nav_mode > 0 || g_video_mode > 0) && (mod.mode & 0xffff) != 4) {
        uint64_t ms = now_ns() / 1000000;
        pthread_mutex_lock(&g_lock);
        if (g_ct_buf.valid && g_ct_buf.w > 0 && g_ct_buf.h > 0) { scr_w = g_ct_buf.w; scr_h = g_ct_buf.h; }
        uint64_t since = g_commit_layer_seq;
        g_commit_layer_seq = g_layer_seq;
        int nav_i = -1, best = 0;
        for (int i = 0; i < MAX_LAYERS; i++) {
            const LayerState& l = g_layers[i];
            if (!l.used) continue;
            const hwc_rect_t& f = l.frame;
            int fw = f.right - f.left, fh = f.bottom - f.top, th = 0;
            if (f.top <= 0 && f.bottom >= scr_h && (f.left <= 0 || f.right >= scr_w)) th = fw;        // along a side edge
            else if (f.left <= 0 && f.right >= scr_w && (f.top <= 0 || f.bottom >= scr_h)) th = fh;   // along top / bottom
            if (th >= 80 && th <= 400 && th > best) { best = th; nav_i = i; }
            int fmt = l.buf.format;
            bool rgb = fmt == 1 || fmt == 2 || fmt == 3 || fmt == 4 || fmt == 5 || fmt == 0x16 || fmt == 0x2b;
            if (g_video_mode > 0 && l.buf.valid && fmt != 0 && !rgb && (int64_t)fw * fh * 20 >= (int64_t)scr_w * scr_h
                && ms - l.buf_ms < 600) video = true;
        }
        if (nav_i >= 0) nav = g_layers[nav_i].frame;
        // Other changes beside the strip: outside it (they go out as a second update in the app's mode) or small and
        // inside it (our refresh button: they go with the strip). Anything else (an app transition under a transparent
        // taskbar) keeps the one update in the app's mode, so app content is never drawn in the strip's mode.
        bool nav_chg = false, other = false, mixed = false;
        int64_t nav_area = (int64_t)(nav.right - nav.left) * (nav.bottom - nav.top);
        auto classify = [&](const hwc_rect_t& f) {
            bool apart = f.right <= nav.left || f.left >= nav.right || f.bottom <= nav.top || f.top >= nav.bottom;
            bool within = f.left >= nav.left && f.right <= nav.right && f.top >= nav.top && f.bottom <= nav.bottom;
            if (apart) other = true;
            else if (!within || (int64_t)(f.right - f.left) * (f.bottom - f.top) * 4 > nav_area) mixed = true;
        };
        char why[160]; int wl = 0; why[0] = 0;
        for (int i = 0; i < MAX_LAYERS; i++)
            if (g_layers[i].used && g_layers[i].chg_seq > since) {
                if (i == nav_i) { nav_chg = true; continue; }
                const hwc_rect_t& f = g_layers[i].frame;
                if (nav_i >= 0) classify(f); else mixed = true;
                if (wl < (int)sizeof(why) - 40) wl += snprintf(why + wl, sizeof(why) - wl, " [%d,%d,%d,%d]", f.left, f.top, f.right, f.bottom);
            }
        if (g_layer_gone_seq > since) {
            if (nav_i >= 0 && g_gone_box.right > g_gone_box.left) classify(g_gone_box); else mixed = true;
        }
        // Keyboard area: panel x = display y, panel y = panel height - display x (rotation 0; as the nav strip).
        bool ime_any = false, ime_out = false;
        pthread_mutex_lock(&g_ime_lock);
        if (g_ime_ok) { ime.left = g_ime_t; ime.right = g_ime_b; ime.top = scr_h - g_ime_r; ime.bottom = scr_h - g_ime_l; }
        pthread_mutex_unlock(&g_ime_lock);
        if (ime.left < 0) ime.left = 0;
        if (ime.top < 0) ime.top = 0;
        if (ime.right > scr_w) ime.right = scr_w;
        if (ime.bottom > scr_h) ime.bottom = scr_h;
        if (ime.right - ime.left >= 64 && ime.bottom - ime.top >= 64) {
            const int m = 8;   // a layer may overhang the window by a few pixels (rounding, shadows)
            auto touch = [&](const hwc_rect_t& f) {
                bool apart = f.right <= ime.left || f.left >= ime.right || f.bottom <= ime.top || f.top >= ime.bottom;
                bool within = f.left >= ime.left - m && f.right <= ime.right + m && f.top >= ime.top - m && f.bottom <= ime.bottom + m;
                if (!apart) ime_any = true;
                if (!within) ime_out = true;
            };
            // A window's layer can be far larger than what it draws (the keyboard window covers the screen below the
            // status bar, transparent above the keys): judge its new buffer by SF's damage in it, mapped to the panel
            // (no transform only; anything else, a geometry change or no damage known, by its frame).
            auto changed_box = [](const LayerState& l) -> hwc_rect_t {
                const hwc_rect_t& f = l.frame;
                float cw = l.crop.right - l.crop.left, ch = l.crop.bottom - l.crop.top;
                const hwc_rect_t& d = l.dmg;
                if (l.transform != 0 || l.dmg_buf != l.buffer || !l.buffer || cw <= 0 || ch <= 0
                    || d.right <= d.left || d.bottom <= d.top) return f;
                float sx = (f.right - f.left) / cw, sy = (f.bottom - f.top) / ch;
                hwc_rect_t r;
                r.left = f.left + (int32_t)floorf((d.left - l.crop.left) * sx);
                r.top = f.top + (int32_t)floorf((d.top - l.crop.top) * sy);
                r.right = f.left + (int32_t)ceilf((d.right - l.crop.left) * sx);
                r.bottom = f.top + (int32_t)ceilf((d.bottom - l.crop.top) * sy);
                if (r.left < f.left) r.left = f.left;
                if (r.top < f.top) r.top = f.top;
                if (r.right > f.right) r.right = f.right;
                if (r.bottom > f.bottom) r.bottom = f.bottom;
                return r.right > r.left && r.bottom > r.top ? r : f;
            };
            for (int i = 0; i < MAX_LAYERS; i++)
                if (g_layers[i].used && g_layers[i].chg_seq > since) touch(changed_box(g_layers[i]));
            if (g_layer_gone_seq > since && g_gone_box.right > g_gone_box.left) touch(g_gone_box);
        } else {
            ime.left = ime.top = ime.right = ime.bottom = 0;
        }
        g_gone_box.left = g_gone_box.top = g_gone_box.right = g_gone_box.bottom = 0;
        if (nav_chg && mixed) {
            static Limiter LW = {0, 20, 200};
            if (lim(LW)) LOGI("navigation strip changed with the screen under it:%s%s", why, g_layer_gone_seq > since ? " + a removed layer" : "");
        }
        pthread_mutex_unlock(&g_lock);
        nav_only = g_nav_mode > 0 && nav_i >= 0 && nav_chg && !mixed && !video && !scrolling;
        nav_split = nav_only && other;
        if (ime_any && !video) {
            // a key, the trail or the suggestion strip changed: clean the area once typing pauses
            pthread_mutex_lock(&g_ime_lock);
            g_ime_last_ms = ms;
            g_ime_clean_rect = ime;
            pthread_mutex_unlock(&g_ime_lock);
            if (g_ime_clean_ms > 0) __atomic_store_n(&g_ime_clean, 1, __ATOMIC_RELEASE);
        }
        static uint64_t s_ime_prev_ms;
        static int s_ime_burst;
        if (ime_any && !video) {
            // A swipe (gesture typing): einkd reports the drag as a scroll, or the keyboard area changes in a quick
            // run of commits (the trail). Apps that update while you swipe (live search results) change the screen
            // too: then the keyboard area and the rest go out as two updates, the rest in the app's mode.
            s_ime_burst = ms - s_ime_prev_ms <= (uint64_t)g_ime_swipe_gap ? s_ime_burst + 1 : 1;
            s_ime_prev_ms = ms;
            bool swipe = (scrolling && !ime_out) || s_ime_burst >= 3;
            if (!ime_out) {
                ime_mode = swipe && g_ime_swipe_mode > 0 ? (uint32_t)g_ime_swipe_mode : (uint32_t)(g_ime_mode > 0 ? g_ime_mode : 0);
                ime_only = ime_mode > 0;
            } else if (swipe && g_ime_swipe_mode > 0 && !scrolling) {
                ime_mode = (uint32_t)g_ime_swipe_mode;
                ime_only = ime_split = true;
            }
            if (ime_only) { nav_only = false; nav_split = false; }
        }
        if (video) {
            static uint64_t s_video_said;
            if (ms - __atomic_load_n(&g_video_ms, __ATOMIC_ACQUIRE) > 5000 && ms - s_video_said > 5000) {
                s_video_said = ms;
                LOGI("video playing: the screen goes out as 0x%x", g_video_mode);
            }
            __atomic_store_n(&g_video_ms, ms, __ATOMIC_RELEASE);
            mod.mode = (mod.mode & ~0xffffu) | (uint32_t)g_video_mode;
            rewritten = true;
        }
    }
    // (a swipe in the keyboard area is no scroll to clean: the keyboard area's own clean-up follows it)
    if ((scrolling || video) && !ime_only && ((mod.mode & 0xffff) == 178 || (mod.mode & 0xffff) == 179)) __atomic_store_n(&g_scroll_fast, 1, __ATOMIC_RELEASE);
    // Regal requested but the HWC fell back to 177: commit 180 (dither and flag bits kept). Logged at the
    // normal rate, not as a rewrite, since it happens on every commit while Regal is on.
    bool regal = false;
    {
        static bool s_regal_said = false;
        if (g_force_regal && (g_global_mode & 0xffff) == 180 && (mod.mode & 0xffff) == 177) {
            mod.mode = (mod.mode & ~0xffffu) | 180;
            regal = true;
            if (!s_regal_said) { s_regal_said = true; LOGI("Regal: HWC committed 177, forcing 180"); }
        } else if (s_regal_said && (g_global_mode & 0xffff) != 180) {
            s_regal_said = false;
        }
    }
    // Client target to read: the newest complete one (a frame still being rendered by the GPU is never read; with
    // nothing complete, wait up to 50 ms for the newest). Our own commit buffer below holds the processed frame, so
    // an older complete target is always a correct picture.
    // lab9 pace_ms: minimum gap between two scroll commits (Fast 0xb2 / Extreme 0xb3 while a scroll runs). Sleeps BEFORE the client target is picked, outside every
    // lock, so the frame committed is the newest one after the pause. The vendor's own frame wait (hook_usleep / scroll_wait_ms) only ever shortens the 120 / 80 ms
    // sleep of the NON-fast modes: base modes 0xb2 / 0xb3 have delay 0, so scroll_wait_ms does not pace them and pace_ms is not redundant with it.
    if (g_pace_ms > 0 && scrolling && ((mod.mode & 0xffff) == 178 || (mod.mode & 0xffff) == 179)) {
        const uint64_t last = __atomic_load_n(&g_last_commit_ms, __ATOMIC_ACQUIRE), nowms = now_ns() / 1000000;
        if (last && nowms < last + (uint64_t)g_pace_ms) { const useconds_t w = (useconds_t)((last + (uint64_t)g_pace_ms - nowms) * 1000); if (real_usleep) real_usleep(w); else usleep(w); }
    }
    const uint64_t tp0 = pf ? now_ns() : 0;
    CtPick ct_pk = {};
    int ct_fd = ct_pick(50, &ct_pk);
    const uint64_t tp1 = pf ? now_ns() : 0;
    // The colour pass writes our buffer; the settled-GC16 helper re-sends it: one at a time.
    __atomic_fetch_add(&g_commit_waiting, 1, __ATOMIC_ACQ_REL);   // a running retetra pass stops between bands
    pthread_mutex_lock(&g_commit_lock);
    __atomic_fetch_sub(&g_commit_waiting, 1, __ATOMIC_ACQ_REL);
    const uint64_t tl1 = pf ? now_ns() : 0;
    if (g_auto_gc16 && g_clean_freq > 0) {
        static uint64_t s_last_ms = 0;
        if ((mod.mode & 0xffff) == 4) {
            __atomic_store_n(&g_turns, 0, __ATOMIC_RELAXED);   // any full refresh (manual clear too) restarts the count
        } else if (g_check_commit) {
            uint64_t ms = now_ns() / 1000000;
            int pct = 100;
            const bool fskip = g_fcp_skip && scrolling;   // lab9 fcp_skip: no page-change sampling while a scroll runs (6-8 ms of every scroll commit in lab8 logs)
            if (fskip) pct = 0;
            if (!fskip && ms - s_last_ms >= 800 && g_page_min_pct > 0) {
                pct = frame_change_pct(ct_fd, g_ct_buf.w, g_ct_buf.h, g_ct_buf.stride > 0 ? g_ct_buf.stride : g_ct_buf.w);
                static Limiter LS = {0, 20, 100};
                if (pct < g_page_min_pct && lim(LS)) LOGI("page update not counted: %d%% changed (< %d%%)", pct, g_page_min_pct);
            }
            if (!fskip && ms - s_last_ms >= 800 && pct >= g_page_min_pct) {
                s_last_ms = ms;
                int n = __atomic_add_fetch(&g_turns, 1, __ATOMIC_RELAXED);
                static Limiter LP = {0, 20, 50};
                if (lim(LP)) LOGI("page update counted: %d%% changed (%d/%d)", pct, n, g_clean_freq);
                if (n >= g_clean_freq) {
                    __atomic_store_n(&g_turns, 0, __ATOMIC_RELAXED);
                    if (g_auto_gc16 == 2) {
                        mod.mode = 4;
                        rewritten = true;
                        LOGI("auto full refresh: GC16 after %d page updates", g_clean_freq);
                    } else {
                        __atomic_store_n(&g_gc16_internal, 1, __ATOMIC_RELEASE);
                        LOGI("auto full refresh: GC16 requested after %d page updates", g_clean_freq);
                    }
                }
            }
        }
    }
    bool colored = false;
    uint64_t color_us = 0;
    int rows = 0, copied = 0, out_fd = -1;
    uint64_t gp_pass_end = 0;            // GPU shadow: now_ns() when the CPU colour pass returned
    int pf_cs = 0;                       // perf: 0 no colour pass tried, 1 done, 2 pass failed (fell back to the raw client target)
    __atomic_store_n(&g_last_vendor_mode, mod.mode, __ATOMIC_RELAXED);
    color_select(mod.mode);
    // Fast / Extreme: the kernel dither the knob asks for (the vendor sends 3, or 6 with colour restoration)
    bool dith = false;
    if (g_fast_dither >= 0 && ((mod.mode & 0xffff) == 178 || (mod.mode & 0xffff) == 179) && mod.dither != (uint32_t)g_fast_dither) {
        mod.dither = (uint32_t)g_fast_dither;
        dith = true;
    }
    const int smooth = smooth_mode(mod.mode);   // lab10: kind 0 / 1 (Floyd-Steinberg) / 2 (mask dither)
    const int text = text_mode(mod.mode);
    const uint64_t tpr1 = pf ? now_ns() : 0;
    // GPU live mode (gpu = 2): lv_why = -1 not applicable / LR_OK the GPU converted this commit / else the reason for the CPU path; lv_selftest_due: arming
    bool lv_live = false, lv_selftest_due = false;
    int lv_why = -1;
    uint64_t lv_us = 0;
    gpush::LvRec lv_rec = {};
    lv_rec.oidx = -1;
    if (__builtin_expect(gpush::g_lv_state != 0 && g_gpu != 2, 0)) gpush::lv_leave();   // the kill switch: live stops at this commit
    if (g_commit_use_ct && ct_fd >= 0) {
        // Colour pipeline: the processed client target in one of our own commit buffers (only the changed rows
        // converted), committed instead of the HWC's buffer.
        if ((color_active() || smooth || text > 0) && mod.format != 0 && mod.fd >= 0 && mod.fd != ct_fd) {
            if (__builtin_expect(g_gpu == 2 && gpush::g_lv_state != gpush::LV_DEAD, 0)) {   // live: qualify -> (armed) GPU frame, or the self-test is due after this commit's CPU pass + ioctl
                const uint64_t l0 = now_ns();
                lv_why = gpush::lv_qualify(ct_fd, ct_pk, mod.stride, mod.height, mod.mode, nav_only || nav_split || ime_only || ime_split, smooth, text);
                // lab10: a smooth-2 commit also needs the fused-dither self-test (once); until then it goes through the CPU path and the self-test follows
                if (lv_why == 0 && (gpush::g_lv_state != gpush::LV_ARMED || (smooth == 2 && !gpush::g_lv_dither_ok))) { lv_why = gpush::LR_UNARMED; lv_selftest_due = true; }
                else if (lv_why == 0) {
                    lv_why = gpush::lv_frame(&ct_fd, &ct_pk, mod.stride, mod.height, &out_fd, &lv_rec, smooth == 2);
                    lv_live = lv_why == 0;
                }
                lv_us = (now_ns() - l0) / 1000;
            }
            if (lv_live) {   // the GPU frame is complete and validated: it replaces the CPU pass; the CPU caches are stale from now on
                lv_invalidate_cpu_caches();
                colored = true; mod.fd = out_fd; color_us = lv_us; pf_cs = 1; gp_pass_end = now_ns();
                if (smooth == 2) mod.dither = 0;   // dithered values are panel levels already (what the CPU path does for any smooth commit)
                if (g_perf) { g_pfi = PfInc{0, 0, 0, 0, 0, -1, 0, false, false, 0, 0}; g_snc = SnapPass{false, false, false, false, 0, 0, -1, -1, 0, 0, 0, -1, 0}; }
            } else {
            const bool gp_fp = __builtin_expect(g_gpu != 0, 0) && gpush::cmp_due();   // GPU shadow compare frame: fingerprints of the source around the pass
            if (gp_fp) gpush::fp_take(&gpush::g_fp_pre, ct_fd, mod.stride, mod.height);
            uint64_t c0 = now_ns();
            int ct_used = ct_fd;
            g_lv_resync_pass = false;
            colored = color_apply_inc(ct_fd, mod.stride, mod.height, &out_fd, &rows, &copied, smooth, text,
                                      (mod.mode & 0xffff) == 4 && !scrolling, &ct_pk, &ct_used);   // the vendor's own GC16: retetra rides on it
            if (ct_used != ct_fd) ct_fd = ct_used;   // ct_snap re-scanned a newer client target: the GPU shadow reads the same one (ct_pk updated too)
            gp_pass_end = now_ns();
            color_us = (gp_pass_end - c0) / 1000;
            if (gp_fp) gpush::fp_take(&gpush::g_fp_post, ct_fd, mod.stride, mod.height);
            pf_cs = colored ? 1 : 2;
            if (colored) { mod.fd = out_fd; if (smooth) mod.dither = 0; }   // smoothed values are panel levels already
            if (g_lv_resync_pass && colored) gpush::lv_note_resync(color_us);   // the forced full pass after GPU frames (live mode instrumentation)
            }
        }
        if (!colored && mod.fd != ct_fd) { mod.fd = ct_fd; rewritten = true; }
    }
    if (colored && !lv_live) {
        g_cstat_frames++; g_cstat_rows += (uint64_t)rows; g_cstat_us += color_us;
        static Limiter LC = {0, 10, 200};
        if (lim(LC) || (g_cstat_frames % 100) == 0)
            LOGI("colour: vivid=%d contrast=%d brightness=%d mode=%d text=%d rows=%d/%u copied=%d %s %" PRIu64 "us (text filter %" PRIu64 "us thread time) fd=%d (e-ink mode 0x%x) [frames=%" PRIu64 " mean rows=%" PRIu64 " mean %" PRIu64 "us, text frames=%" PRIu64 " mean filter %" PRIu64 "us]",
                 g_cp_built.sat, g_cp_built.con, g_cp_built.bri, g_cp_built.mode, text, rows, mod.height, copied,
                 g_use3d ? "3D" : "1D", color_us, g_cte_us, out_fd, mod.mode, g_cstat_frames, g_cstat_rows / g_cstat_frames, g_cstat_us / g_cstat_frames,
                 g_cstat_te_frames, g_cstat_te_frames ? g_cstat_te_us / g_cstat_te_frames : 0);
    }
    // GPU shadow, placement 1 (knob gpu_when, default): right after the CPU pass, before the ioctl (the GPU time delays this commit).
    if (__builtin_expect(g_gpu != 0 || gpush::g_live, 0) && colored && !lv_live && g_gpu_when != 0) gpush::shadow_commit(ct_fd, smooth, text, ct_pk, mod.stride, mod.height, gp_pass_end);
    // Navigation strip: the same pixels (stages and smoothing of the app's mode above), its own mode and area; with
    // changes elsewhere too, the rest of the screen follows as a second update in the app's mode.
    drm_eink_update rest;
    if (nav_split) {
        rest = mod;
        rest.left = 0; rest.top = 0; rest.right = scr_w - 1; rest.bottom = scr_h - 1;
        if (nav.right >= scr_w && nav.left > 0) rest.right = nav.left - 1;        // strip on the right edge
        else if (nav.left <= 0 && nav.right < scr_w) rest.left = nav.right;       // left edge
        else if (nav.bottom >= scr_h && nav.top > 0) rest.bottom = nav.top - 1;   // bottom
        else rest.top = nav.bottom;                                               // top
    }
    if (nav_only) {
        mod.mode = (mod.mode & ~0xffffu) | (uint32_t)g_nav_mode;
        mod.dither = 0;
        mod.left = nav.left > 0 ? nav.left : 0;
        mod.top = nav.top > 0 ? nav.top : 0;
        mod.right = (nav.right < scr_w ? nav.right : scr_w) - 1;
        mod.bottom = (nav.bottom < scr_h ? nav.bottom : scr_h) - 1;
        rewritten = true;
        static Limiter LN = {0, 10, 200};
        if (lim(LN)) LOGI("navigation strip: [%d,%d,%d,%d] as 0x%x%s", mod.left, mod.top, mod.right, mod.bottom, g_nav_mode,
                          nav_split ? ", the rest of the screen in the app's mode" : " alone");
    }
    if (ime_split) {   // the rest of the screen: the app's mode, everything outside the keyboard band
        rest = mod;
        rest.left = 0; rest.top = 0; rest.right = scr_w - 1; rest.bottom = scr_h - 1;
        if (ime.right >= scr_w && ime.left > 0) rest.right = ime.left - 1;          // the keyboard along the right edge
        else if (ime.left <= 0 && ime.right < scr_w) rest.left = ime.right;         // left edge
        else if (ime.bottom >= scr_h && ime.top > 0) rest.bottom = ime.top - 1;     // bottom
        else if (ime.top <= 0 && ime.bottom < scr_h) rest.top = ime.bottom;         // top
        else ime_split = false;                                                     // not a band: one update
        if (!ime_split) {
            ime_only = false;
        } else {   // the rest waits for the swipe to pause (see g_ime_rest_ms); the panel is the trail's meanwhile
            hwc_rect_t rr = {rest.left, rest.top, rest.right + 1, rest.bottom + 1};
            pthread_mutex_lock(&g_ime_lock);
            g_ime_rest_rect = rr;
            g_ime_rest_mode = rest.mode & 0xffff;
            g_ime_rest_dither = (int)rest.dither;
            pthread_mutex_unlock(&g_ime_lock);
            __atomic_store_n(&g_ime_rest, 1, __ATOMIC_RELEASE);
        }
    }
    if (ime_only) {
        mod.mode = (mod.mode & ~0xffffu) | ime_mode;
        mod.dither = 0;
        mod.left = ime.left;
        mod.top = ime.top;
        mod.right = ime.right - 1;
        mod.bottom = ime.bottom - 1;
        rewritten = true;
        static Limiter LK = {0, 10, 200};
        if (lim(LK)) LOGI("keyboard area: [%d,%d,%d,%d] as 0x%x%s%s%s", mod.left, mod.top, mod.right, mod.bottom, ime_mode,
                          ime_mode == (uint32_t)g_ime_swipe_mode && ime_mode != (uint32_t)g_ime_mode ? " (swipe trail)" : "",
                          scrolling ? ", einkd drag" : "", ime_split ? ", the rest of the screen after the swipe" : "");
    }
    bool use_mod = rewritten || regal || colored || dith;
    if (use_mod) u = &mod;
    bool pv = take_preview();
    if (pv) preview_commit_buffer(u);
    uint64_t t0 = now_ns();
    int ret = real_mtk_commit(u);
    if (nav_split) { int r2 = real_mtk_commit(&rest); if (ret == 0) ret = r2; }
    uint64_t t1 = now_ns(), dt = (t1 - t0) / 1000;
    if (lv_live) {   // GPU-fed commit: the kernel's answer is checked; on any error this commit is redone through the CPU path (forced full pass, the caches are stale)
        gpush::lv_after(lv_rec.oidx, ret, dt);
        if (ret != 0) {
            char why[96]; snprintf(why, sizeof(why), "the kernel refused the GPU-fed commit (ret=%d, buffer %d): this commit is redone through the CPU path", ret, lv_rec.oidx);
            gpush::lv_dead(why, ret);
            lv_why = gpush::LR_KERNEL; lv_live = false;
            int f_rows = 0, f_cp = 0, f_fd = -1;
            g_lv_resync_pass = false;
            mod.fd = color_apply_inc(ct_fd, mod.stride, mod.height, &f_fd, &f_rows, &f_cp, smooth, 0, false, &ct_pk, nullptr) ? f_fd : ct_fd;   // lab10: smooth (only kind 2 can be live)
            const uint64_t r0 = now_ns();
            ret = real_mtk_commit(&mod);
            t1 = now_ns(); dt = (t1 - r0) / 1000;
            LOGI("gpu live: redo through the CPU path (fd=%d): ret=%d %u us", mod.fd, ret, (unsigned)dt);
        }
    }
    pthread_mutex_lock(&g_lock); g_last_update = nav_split ? rest : *u; g_last_update_seq++; pthread_mutex_unlock(&g_lock);
    __atomic_store_n(&g_last_commit_ms, t1 / 1000000, __ATOMIC_RELEASE);
    // GPU shadow (knob gpu, default 0): after the ioctl, still under g_commit_lock; the kernel got the CPU pass output above.
    if (__builtin_expect(g_gpu != 0 || gpush::g_live, 0) && colored && !lv_live && g_gpu_when == 0) gpush::shadow_commit(ct_fd, smooth, text, ct_pk, mod.stride, mod.height, gp_pass_end);
    if (lv_selftest_due && colored) {
        gpush::lv_arm_note(mod.stride, mod.height, smooth == 2);   // lab12: lets the helper thread finish the arming if no further commit comes
        gpush::lv_selftest(ct_fd, &ct_pk, mod.stride, mod.height, smooth == 2);
    }   // arming: after the panel got this commit's CPU frame
    if (lv_why >= 0) gpush::lv_note(lv_why, lv_rec, lv_us, gpush::g_lv_state);
    pthread_mutex_unlock(&g_commit_lock);
    if (lim(L) || pv || rewritten) {
        if (use_mod) log_eink_update("EINK_UPDATE(mtk_commit) ORIGINAL", orig, 0, 0);
        log_eink_update(use_mod ? "EINK_UPDATE(mtk_commit) REWRITTEN" : "EINK_UPDATE(mtk_commit)", u, ret, dt);
    }
    // First commit after a wake from the sleep picture: the screen change happened in the app's own mode, so one
    // settled GC16 cleans the keyguard (vendor.debug.hwc.shim.standby_wake_gc16=0 turns this off).
    if (ret == 0 && __atomic_exchange_n(&g_wake_gc16, 0, __ATOMIC_ACQ_REL)) {
        __atomic_store_n(&g_gc16_internal, 1, __ATOMIC_RELEASE);
        LOGI("wake after the sleep picture: one settled full refresh requested");
    }
    __atomic_fetch_sub(&g_ink_inflight, 1, __ATOMIC_ACQ_REL);
    if (pf && g_perf) perf_commit(tc0, tc1, tp0, tp1, tl1, tpr1, t0, t1, dt, color_us, u->mode, colored ? g_cte_us : 0, rows, copied, pf_cs);
    return ret;
}

// Settled full refresh (see g_commit_lock above): re-send the last commit as GC16 (mode 4), or after a scroll in
// the app's own mode (no flash). stage_mode = the mode whose colour stages the frame gets.
static void recommit(const char* why, uint32_t stage_mode, uint32_t mode, const hwc_rect_t* area = nullptr, int dither = -1,
                     bool retetra = false) {
    pthread_mutex_lock(&g_commit_lock);
    if (__atomic_load_n(&g_display_off, __ATOMIC_ACQUIRE)) {   // the panel sleeps (sleep picture): nothing goes out
        pthread_mutex_unlock(&g_commit_lock);
        LOGI("full refresh (%s) skipped: display off", why);
        return;
    }
    pthread_mutex_lock(&g_lock); drm_eink_update u = g_last_update; uint64_t seq = g_last_update_seq; pthread_mutex_unlock(&g_lock);
    // The fd must still be a buffer of the committed size (the HWC keeps its commit buffers; SF keeps the client
    // target while the screen is static) -- otherwise skip rather than show something else.
    off_t size = u.fd >= 0 ? lseek(u.fd, 0, SEEK_END) : -1;
    if (seq == 0 || !real_mtk_commit || size < (off_t)u.stride * u.height) {
        pthread_mutex_unlock(&g_commit_lock);
        LOGW("full refresh (%s) skipped: no usable last commit (seq %" PRIu64 ", fd %d, size %lld)", why, seq, u.fd, (long long)size);
        return;
    }
    // Wave 3: the colour knobs may have changed since that frame (E-Ink Control or adb sets a prop and asks for a
    // full refresh): run the pass again on the newest complete client target, so the GC16 shows the new look. With
    // the pipeline off, the raw client target goes out. The app's own mode decides the stages, not the GC16.
    int rows = 0, copied = 0;
    g_pi_last_rt = -1;
    const char* src = "last commit";
    if (g_commit_use_ct && u.stride > 0 && u.height > 0) {
        refresh_knobs();
        color_select(stage_mode);
        CtPick rpk = {};
        int ct = ct_pick(50, &rpk);
        if (ct >= 0 && lseek(ct, 0, SEEK_END) >= (off_t)u.stride * u.height * 4) {
            int fd = -1;
            const int smooth = smooth_mode(stage_mode);
            const int text = text_mode(stage_mode);
            if (color_active() || smooth || text > 0) {
                if (color_apply_inc(ct, u.stride, u.height, &fd, &rows, &copied, smooth, text,
                                    retetra && !__atomic_load_n(&g_scrolling, __ATOMIC_ACQUIRE), &rpk)) { u.fd = fd; src = "colour pass"; }
            } else {
                u.fd = ct; src = "client target";
            }
        }
    }
    // The GC16 re-sends the last commit, dither field included: after Fast (3) / Extreme (6) the full refresh came out
    // 1-bit (dmesg 2026-10-26 22:4x: mode 0x4 dither=6(def=6), also after a GU16 with dither 0, so the kernel takes
    // the field, it does not inherit the last update's dither as KERNEL-DITHER.md assumed). gc16_prep 1: the GC16
    // gets dither 0 after a fast-mode update; 2: also one GU16 with dither 0 before it (the first attempt).
    uint32_t lm = u.mode & 0xffff;
    bool fast_last = lm == 178 || lm == 179 || lm == 0x10 || lm == 0x2;
    if (mode == 4 && g_gc16_prep >= 2 && fast_last) {
        drm_eink_update pu = u;
        pu.mode = 0x84; pu.dither = 0;
        int pr = real_mtk_commit(&pu);
        LOGI("full refresh (%s): GU16 dither 0 first (last update 0x%x) ret=%d", why, lm, pr);
    }
    if ((mode != 4 || g_gc16_prep >= 1) && fast_last) u.dither = 0;   // the fast commit's 3 / 6 would be 1-bit
    u.mode = mode;
    u.left = 0; u.top = 0; u.right = (int32_t)u.stride - 1; u.bottom = (int32_t)u.height - 1;   // the last may be the nav strip
    if (dither >= 0) u.dither = (uint32_t)dither;   // a deferred app update keeps the app's own dither
    if (area && area->right > area->left && area->bottom > area->top) {   // one part of the screen (the keyboard area)
        u.left = area->left > 0 ? area->left : 0;
        u.top = area->top > 0 ? area->top : 0;
        if (area->right - 1 < u.right) u.right = area->right - 1;
        if (area->bottom - 1 < u.bottom) u.bottom = area->bottom - 1;
    }
    uint64_t t0 = now_ns();
    int ret = real_mtk_commit(&u);
    uint64_t t1 = now_ns();
    if (g_perf) __atomic_fetch_add(&g_pf_recommits, 1, __ATOMIC_RELAXED);
    pthread_mutex_lock(&g_lock); g_last_update = u; g_last_update_seq++; pthread_mutex_unlock(&g_lock);
    __atomic_store_n(&g_last_commit_ms, t1 / 1000000, __ATOMIC_RELEASE);
    if (mode == 4) __atomic_store_n(&g_turns, 0, __ATOMIC_RELAXED);
    pthread_mutex_unlock(&g_commit_lock);
    LOGI("full refresh (%s): %s re-sent as 0x%x area=[%d,%d,%d,%d] fd=%d rows=%d/%d ret=%d %" PRIu64 "us retetra=%d",
         why, src, mode, u.left, u.top, u.right, u.bottom, u.fd, rows, copied, ret, (t1 - t0) / 1000, g_pi_last_rt);
}

static void recommit_gc16(const char* why) { recommit(why, __atomic_load_n(&g_last_vendor_mode, __ATOMIC_RELAXED), 4, nullptr, -1, true); }

// ---------------------------------------------------------------- sleep picture (standby frame)
static void standby_path(char* out, size_t cap) {
    char v[PROP_VALUE_MAX] = {0};
    if (__system_property_get("vendor.debug.hwc.shim.standby_path", v) > 0 && v[0]) snprintf(out, cap, "%s", v);
    else snprintf(out, cap, "%s", "/data/vendor/b1051c/sleep/frame.rgbx");
}

// Page pixel (x right, y down on the portrait page) -> byte offset in the raw frame (see Lock & Sleep's Renderer).
static size_t clock_raw_off(uint32_t flags, int x, int y) {
    int X = (flags & 2) ? STANDBY_W - 1 - y : y, Y = (flags & 2) ? x : STANDBY_H - 1 - x;
    return ((size_t)Y * STANDBY_W + X) * 4;
}

static void clock_free_locked() {
    free(g_clock.file); free(g_clock.bg);
    g_clock.file = nullptr; g_clock.bg = nullptr; g_clock.valid = false;
}

// Validate a clock.bin image of `len` bytes for frame #seq (pure: no globals, no allocation, no IO). Every offset and
// size is bounds-checked against `len` before it is used; nullptr = accepted, else the reason it is ignored.
static const char* clock_parse(const uint8_t* f, size_t len, int seq, ClockParsed* o) {
    memset(o, 0, sizeof(*o));
    if (len < 8) return "too short";
    size_t hsz;
    if (memcmp(f, CLOCK_MAGIC, 8) == 0) { o->ver = 1; hsz = sizeof(ClockHdr); }
    else if (memcmp(f, CLOCK2_MAGIC, 8) == 0) { o->ver = 2; hsz = sizeof(ClockHdr2); }
    else return "bad magic";
    if (len < hsz) return "short header";
    ClockHdr& h = o->h;
    if (o->ver == 1) memcpy(&h, f, sizeof(h));
    else {
        ClockHdr2 h2; memcpy(&h2, f, sizeof(h2));
        memcpy(h.magic, h2.magic, 8); h.seq = h2.seq; h.flags = h2.flags; h.off_s = h2.off_s; h.off2_s = h2.off2_s;
        h.trans_s = h2.trans_s; h.fg = h2.fg; h.box_x = h2.box_x; h.box_y = h2.box_y; h.box_w = h2.box_w; h.box_h = h2.box_h;
        h.x0 = h2.x0; h.nglyph = h2.nglyph; h.reserved = 0;
        o->hc = h2.hc; o->hpad = h2.hpad;
        if (h2.hpad < 0 || h2.hpad > 128) return "halo padding";
    }
    if ((int)h.seq != seq) return "written for another frame";
    if (h.nglyph < 1 || h.nglyph > CLOCK_MAX_GLYPHS) return "glyph table";
    size_t need = hsz + (size_t)h.nglyph * sizeof(ClockGlyph);
    if (need > len) return "glyph table";
    if (h.box_w < 1 || h.box_h < 1 || h.box_w > PAGE_W || h.box_h > 512 || h.box_x < 0 || h.box_y < 0
        || h.box_x > PAGE_W || h.box_y > PAGE_H || h.box_x + h.box_w > PAGE_W || h.box_y + h.box_h > PAGE_H
        || h.x0 < -PAGE_W || h.x0 > 2 * PAGE_W) return "box outside the page";   // bounds first: no int overflow
    memcpy(o->g, f + hsz, (size_t)h.nglyph * sizeof(ClockGlyph));
    size_t at = need;
    for (int i = 0; i < h.nglyph; i++) {
        const ClockGlyph& g = o->g[i];
        if (g.w < 1 || g.w > 1024 || g.left < -512 || g.left > 512 || g.adv_q6 < 0 || g.adv_q6 > 1024 * 64) return "glyph size";
        size_t sz = (size_t)g.w * (size_t)h.box_h;   // <= 1024 * 512
        if (at > len || sz > len - at) return "glyph bitmaps truncated";
        if (o->ver == 2) {              // CK2: the halo plane comes first, then the fill plane
            if (sz > len - at) return "halo bitmaps truncated";
            o->hbits[i] = f + at;
            at += sz;
            if (sz > len - at) return "glyph bitmaps truncated";
        }
        o->bits[i] = f + at;
        at += sz;
    }
    if (at != len) return "trailing bytes";
    return nullptr;
}

// clock.bin for frame #seq, right after the frame itself was loaded. Caller holds g_standby_lock. No file = no time.
static void clock_load_locked(int seq) {
    clock_free_locked();
    char path[PROP_VALUE_MAX + 16];
    standby_path(path, sizeof(path));
    char* slash = strrchr(path, '/');
    if (!slash) return;
    snprintf(slash + 1, sizeof(path) - (size_t)(slash + 1 - path), "clock.bin");
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        if (errno != ENOENT) LOGW("standby clock: open(%s): %s", path, strerror(errno));
        return;
    }
    struct stat st; memset(&st, 0, sizeof(st));
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < (off_t)sizeof(ClockHdr) || st.st_size > (off_t)CLOCK_FILE_MAX) {
        LOGW("standby clock: %s is not a clock file (%lld B)", path, (long long)st.st_size);
        close(fd);
        return;
    }
    size_t len = (size_t)st.st_size, got = 0;
    uint8_t* f = (uint8_t*)malloc(len);
    while (f && got < len) {
        ssize_t n = read(fd, f + got, len - got);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        got += (size_t)n;
    }
    close(fd);
    if (!f || got != len) { free(f); LOGW("standby clock: short read of %s", path); return; }
    ClockParsed* cp = (ClockParsed*)malloc(sizeof(ClockParsed));
    if (!cp) { free(f); return; }
    const char* bad = clock_parse(f, len, seq, cp);
    if (bad) { free(cp); free(f); LOGW("standby clock: %s ignored (%s)", path, bad); return; }
    const ClockHdr& h = cp->h;
    uint8_t* bg = (uint8_t*)malloc((size_t)h.box_w * h.box_h * 4);
    if (!bg) { free(cp); free(f); return; }
    dmabuf_sync(g_standby.fd, DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ);
    for (int y = 0; y < h.box_h; y++)
        for (int x = 0; x < h.box_w; x++)
            memcpy(bg + ((size_t)y * h.box_w + x) * 4, g_standby.map + clock_raw_off(h.flags, h.box_x + x, h.box_y + y), 4);
    dmabuf_sync(g_standby.fd, DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ);
    g_clock.p = *cp; g_clock.file = f; g_clock.bg = bg; g_clock.valid = true;
    free(cp);
    LOGI("standby clock: CK%d, %d glyphs for #%d, box [%d,%d %dx%d] x0=%d %s", g_clock.p.ver, h.nglyph, seq, h.box_x, h.box_y,
         h.box_w, h.box_h, h.x0, (h.flags & 1) ? "24h" : "12h");
}

// One glyph plane (w * box_h bytes of 8-bit alpha) composited src-over in colour c at pen position gx, clipped to the box.
static void clock_plane(uint8_t* m, const ClockHdr& h, const uint8_t* plane, int w, int gx, const uint32_t c[3]) {
    for (int y = 0; y < h.box_h; y++) {
        const uint8_t* row = plane + (size_t)y * w;
        for (int x = 0; x < w; x++) {
            uint32_t a = row[x];
            int px = gx + x;
            if (!a || px < h.box_x || px >= h.box_x + h.box_w) continue;
            uint8_t* d = m + clock_raw_off(h.flags, px, h.box_y + y);
            for (int k = 0; k < 3; k++) d[k] = (uint8_t)((d[k] * (255 - a) + c[k] * a + 127) / 255);
        }
    }
}

// Write the local time into the frame's box, just before the sleep commit. Caller holds g_standby_lock.
static void clock_draw_locked(const char* why) {
    if (!g_clock.valid || (int)g_clock.p.h.seq != g_standby.loaded_seq || !g_standby.valid) return;
    if (!prop_int("vendor.debug.hwc.shim.standby_clock", 1)) return;
    uint64_t t0 = now_ns();
    const ClockParsed& cp = g_clock.p;
    const ClockHdr& h = cp.h;
    int64_t t = (int64_t)time(nullptr);
    time_t lt = (time_t)(t + ((h.trans_s && t >= h.trans_s) ? h.off2_s : h.off_s));
    struct tm tm; memset(&tm, 0, sizeof(tm));
    gmtime_r(&lt, &tm);
    char s[16];
    if (h.flags & 1) snprintf(s, sizeof(s), "%02d:%02d", tm.tm_hour, tm.tm_min);
    else snprintf(s, sizeof(s), "%d:%02d %s", (tm.tm_hour + 11) % 12 + 1, tm.tm_min, tm.tm_hour < 12 ? "AM" : "PM");
    const uint32_t fc[3] = {h.fg & 0xff, (h.fg >> 8) & 0xff, (h.fg >> 16) & 0xff};
    const uint32_t hcol[3] = {cp.hc & 0xff, (cp.hc >> 8) & 0xff, (cp.hc >> 16) & 0xff};
    int gi[16], gx[16], n = 0;       // glyph index and bitmap x of each character (pen positions first)
    int64_t pen = (int64_t)h.x0 * 64;
    for (const char* c = s; *c && n < 16; c++) {
        int k = -1;
        for (int i = 0; i < h.nglyph; i++) if (cp.g[i].ch == (uint8_t)*c) { k = i; break; }
        if (k < 0) continue;
        gi[n] = k; gx[n] = (int)((pen + 32) / 64) + cp.g[k].left;
        pen += cp.g[k].adv_q6;
        n++;
    }
    uint8_t* m = g_standby.map;
    dmabuf_sync(g_standby.fd, DMA_BUF_SYNC_START | DMA_BUF_SYNC_RW);
    for (int y = 0; y < h.box_h; y++)   // the previous sleep's time goes first
        for (int x = 0; x < h.box_w; x++)
            memcpy(m + clock_raw_off(h.flags, h.box_x + x, h.box_y + y), g_clock.bg + ((size_t)y * h.box_w + x) * 4, 4);
    if (cp.ver == 2)                    // every halo first (they overlap between neighbours), then every fill
        for (int i = 0; i < n; i++) clock_plane(m, h, cp.hbits[gi[i]], cp.g[gi[i]].w, gx[i], hcol);
    for (int i = 0; i < n; i++) clock_plane(m, h, cp.bits[gi[i]], cp.g[gi[i]].w, gx[i], fc);
    dmabuf_sync(g_standby.fd, DMA_BUF_SYNC_END | DMA_BUF_SYNC_RW);
    g_clock.draws++;
    LOGI("standby clock (%s): \"%s\" drawn (CK%d), %d glyphs, %" PRIu64 " us", why, s, cp.ver, n, (now_ns() - t0) / 1000);
}

// Load frame #seq from the file into our buffer. Caller holds g_standby_lock.
static bool standby_load_locked(int seq) {
    char path[PROP_VALUE_MAX + 1];
    standby_path(path, sizeof(path));
    uint64_t t0 = now_ns();
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        g_standby.last_errno = errno; g_standby.fails++;
        LOGW("standby: #%d not loaded: open(%s): %s", seq, path, strerror(errno));
        return false;
    }
    struct stat st; memset(&st, 0, sizeof(st));
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || (size_t)st.st_size != STANDBY_BYTES) {
        LOGW("standby: #%d not loaded: %s is %s %lld B (need a regular file of %zu B)", seq, path,
             S_ISREG(st.st_mode) ? "a file of" : "not a regular file,", (long long)st.st_size, STANDBY_BYTES);
        close(fd); g_standby.fails++;
        return false;
    }
    if (g_standby.fd < 0) {
        int bfd = dmabuf_alloc(STANDBY_BYTES, ION_FLAG_CACHED_);
        void* m = bfd >= 0 ? mmap(nullptr, STANDBY_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED, bfd, 0) : MAP_FAILED;
        if (m == MAP_FAILED) {
            if (bfd >= 0) close(bfd);
            close(fd); g_standby.fails++;
            LOGE("standby: no buffer for the sleep picture (%zu B): %s", STANDBY_BYTES, strerror(errno));
            return false;
        }
        g_standby.fd = bfd; g_standby.map = (uint8_t*)m;
        LOGI("standby: buffer %dx%d RGBA, dma-buf fd %d", STANDBY_W, STANDBY_H, bfd);
    }
    g_standby.valid = false;
    dmabuf_sync(g_standby.fd, DMA_BUF_SYNC_START | DMA_BUF_SYNC_WRITE);
    size_t got = 0;
    while (got < STANDBY_BYTES) {
        size_t want = STANDBY_BYTES - got; if (want > (2u << 20)) want = 2u << 20;
        ssize_t n = read(fd, g_standby.map + got, want);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        got += (size_t)n;
    }
    dmabuf_sync(g_standby.fd, DMA_BUF_SYNC_END | DMA_BUF_SYNC_WRITE);
    close(fd);
    if (got != STANDBY_BYTES) {
        g_standby.fails++;
        LOGW("standby: #%d not loaded: short read %zu/%zu B from %s", seq, got, STANDBY_BYTES, path);
        return false;
    }
    g_standby.loaded_seq = seq; g_standby.valid = true; g_standby.load_ms = now_ns() / 1000000;
    LOGI("standby: loaded #%d from %s (%zu B) in %" PRIu64 " ms", seq, path, got, (now_ns() - t0) / 1000000);
    clock_load_locked(seq);
    return true;
}

// The counter changed: load the new frame, or drop it at 0. False = try again at the next poll.
static bool standby_poll(int seq) {
    pthread_mutex_lock(&g_standby_lock);
    bool done = true;
    if (seq <= 0) {
        if (g_standby.valid) LOGI("standby: off (frame #%d dropped)", g_standby.loaded_seq);
        g_standby.valid = false; g_standby.loaded_seq = 0;
    } else if (g_standby.commit_ns && now_ns() - g_standby.commit_ns < 1500ull * 1000000) {
        done = false;   // the kernel may still read the buffer of the last standby commit
    } else {
        standby_load_locked(seq);   // a failure is final for this value: the app bumps the counter at its next publish
    }
    pthread_mutex_unlock(&g_standby_lock);
    return done;
}

// Commit the loaded frame as one GC16 of the whole panel: at setPowerMode(OFF), and for standby_test while on.
static bool standby_commit(const char* why) {
    int seq = prop_int("vendor.debug.hwc.shim.standby", 0);
    if (seq <= 0) return false;
    char sd[PROP_VALUE_MAX] = {0};
    if (__system_property_get("sys.shutdown.requested", sd) > 0 && sd[0]) {
        LOGI("standby (%s): shutdown/reboot in progress (%s): the sleep picture is not shown", why, sd);
        return false;
    }
    refresh_knobs();   // the preview budget
    uint64_t t0 = now_ns();
    pthread_mutex_lock(&g_standby_lock);
    if (!g_standby.valid || g_standby.loaded_seq != seq) standby_load_locked(seq);   // the poll has not caught up yet
    if (!g_standby.valid) {
        int fails = g_standby.fails, err = g_standby.last_errno;
        pthread_mutex_unlock(&g_standby_lock);
        static Limiter L = {0, 10, 50};
        if (lim(L)) LOGW("standby (%s): frame #%d requested but none loaded (%d failures, last errno %d)", why, seq, fails, err);
        return false;
    }
    if (g_standby.commit_ns && now_ns() - g_standby.commit_ns < 1500ull * 1000000) {
        // the kernel may still read the buffer of the last standby commit (see standby_poll): no clock rewrite now
    } else {
        clock_draw_locked(why);
    }
    drm_eink_update u;
    memset(&u, 0, sizeof(u));
    pthread_mutex_lock(&g_commit_lock);
    uint64_t t1 = now_ns();
    pthread_mutex_lock(&g_lock); uint32_t last_dither = g_last_update.dither; pthread_mutex_unlock(&g_lock);
    int dither = prop_int("vendor.debug.hwc.shim.standby_dither", -1);
    u.mode = 4; u.left = 0; u.top = 0; u.right = STANDBY_W - 1; u.bottom = STANDBY_H - 1;
    u.dither = dither >= 0 ? (uint32_t)dither : last_dither;
    u.fd = g_standby.fd; u.format = 2; u.stride = STANDBY_W; u.height = STANDBY_H;
    if (take_preview()) preview_rgba_lum("standby frame", g_standby.map, STANDBY_BYTES, STANDBY_W * 4, STANDBY_W, STANDBY_H);
    uint64_t t2 = now_ns();
    int ret = real_mtk_commit ? real_mtk_commit(&u) : -1;
    int err = ret != 0 ? errno : 0;
    uint64_t t3 = now_ns();
    pthread_mutex_lock(&g_lock); g_last_update = u; g_last_update_seq++; pthread_mutex_unlock(&g_lock);
    __atomic_store_n(&g_last_commit_ms, t3 / 1000000, __ATOMIC_RELEASE);
    __atomic_store_n(&g_turns, 0, __ATOMIC_RELAXED);
    pthread_mutex_unlock(&g_commit_lock);
    g_standby.commit_ns = t3; g_standby.commits++; g_standby.last_ret = ret; g_standby.last_errno = err;
    pthread_mutex_unlock(&g_standby_lock);
    LOGI("standby (%s): GC16 committed #%d fd=%d dither=%u ret=%d%s lock-wait %" PRIu64 " us, ioctl %" PRIu64 " us",
         why, seq, u.fd, u.dither, ret, ret ? " FAILED" : "", (t1 - t0) / 1000, (t3 - t2) / 1000);
    return ret == 0;
}

static void* gc16_thread(void*) {
    int seen = prop_int("vendor.debug.hwc.shim.gc16_req", 0);   // a value left from before a restart is not a request
    uint64_t req_ms = 0;                                         // 0 = nothing pending
    int standby_seen = 0;                                        // a value present at start IS a request (the frame outlives a composer restart)
    int test_seen = prop_int("vendor.debug.hwc.shim.standby_test", 0);
    for (;;) {
        usleep(50 * 1000);
        uint64_t now = now_ns() / 1000000;
        gpush::lv_idle_arm(now);   // lab12: finishes the GPU self-tests on a static screen (no-op unless gpu = 2 and an arming note exists)
        // sleep picture: load a newly published frame (or drop it at 0); standby_test commits it while the display is on
        int sb = prop_int("vendor.debug.hwc.shim.standby", 0);
        if (sb != standby_seen && standby_poll(sb)) standby_seen = sb;
        int st = prop_int("vendor.debug.hwc.shim.standby_test", 0);
        if (st != test_seen) {
            test_seen = st;
            if (st > 0) {
                if (__atomic_load_n(&g_display_off, __ATOMIC_ACQUIRE)) LOGI("standby (test): display off, skipped");
                else standby_commit("test");
            }
        }
        // scrolling (see g_scroll_mode): clean the end of a scroll once, unless the vendor's own GC16 did
        int sc = prop_int("vendor.xrz.is_scrolling", 0) == 1;
        int was = __atomic_exchange_n(&g_scrolling, sc, __ATOMIC_ACQ_REL);
        uint64_t vms = __atomic_load_n(&g_video_ms, __ATOMIC_ACQUIRE);
        bool vid = vms && now - vms < 1000;                     // a video played in the last second
        static bool s_vid, s_sc;                                // s_sc: the vendor's is_scrolling was part of it
        bool vid_was = s_vid;
        s_vid = vid;
        if (sc || vid) {
            __atomic_store_n(&g_scroll_pending, 0, __ATOMIC_RELEASE);   // a new drag: its own end counts
            if (sc) s_sc = true;
        } else if (was || vid_was) {
            uint32_t base = (uint32_t)prop_int("vendor.xrz.global_refresh_mode", 0) & 0xffff;
            bool fast = __atomic_exchange_n(&g_scroll_fast, 0, __ATOMIC_ACQ_REL);   // a drag at the end of a list: nothing
            bool quality = (base == 177 || base == 180) && fast;
            int kind = !fast ? 0 : quality ? (g_scroll_clean == 1 ? 4 : g_scroll_clean == 2 ? (int)base : 0)
                               : (g_scroll_mode == 179 ? 178 : 0);   // an Extreme scroll in a Fast app: Fast again
            __atomic_store_n(&g_scroll_cleaned, 0, __ATOMIC_RELEASE);
            __atomic_store_n(&g_scroll_t1_ms, 0, __ATOMIC_RELEASE);
            __atomic_store_n(&g_scroll_end_ms, now, __ATOMIC_RELEASE);
            __atomic_store_n(&g_scroll_vendor, quality && s_sc ? 1 : 0, __ATOMIC_RELEASE);   // the vendor cleans only scrolls
            s_sc = false;
            __atomic_store_n(&g_scroll_pending, kind, __ATOMIC_RELEASE);
        }
        int sp = __atomic_load_n(&g_scroll_pending, __ATOMIC_ACQUIRE);
        if (sp && !__atomic_load_n(&g_display_off, __ATOMIC_ACQUIRE) && !__atomic_load_n(&g_ink_session, __ATOMIC_ACQUIRE)) {
            uint64_t quiet = (uint64_t)prop_int("vendor.debug.hwc.shim.gc16_quiet_ms", 350);
            uint64_t last = __atomic_load_n(&g_last_commit_ms, __ATOMIC_ACQUIRE);
            if (now - __atomic_load_n(&g_scroll_end_ms, __ATOMIC_ACQUIRE) >= 700 && now - last >= quiet
                && __atomic_exchange_n(&g_scroll_pending, 0, __ATOMIC_ACQ_REL)) {
                uint32_t base = (uint32_t)prop_int("vendor.xrz.global_refresh_mode", 0) & 0xffff;
                recommit("scroll end", base == 177 || base == 180 ? base : 178, (uint32_t)sp, nullptr, -1, true);
                __atomic_store_n(&g_scroll_cleaned, 1, __ATOMIC_RELEASE);
            }
        }
        if (__atomic_load_n(&g_ime_rest, __ATOMIC_ACQUIRE) && !__atomic_load_n(&g_display_off, __ATOMIC_ACQUIRE)
            && !__atomic_load_n(&g_ink_session, __ATOMIC_ACQUIRE)) {
            uint64_t last = __atomic_load_n(&g_last_commit_ms, __ATOMIC_ACQUIRE);
            if (now - last >= (uint64_t)g_ime_rest_ms && __atomic_exchange_n(&g_ime_rest, 0, __ATOMIC_ACQ_REL)) {
                pthread_mutex_lock(&g_ime_lock);
                hwc_rect_t rr = g_ime_rest_rect;
                uint32_t rm = g_ime_rest_mode ? g_ime_rest_mode : 178;
                int rd = g_ime_rest_dither;
                pthread_mutex_unlock(&g_ime_lock);
                recommit("after the swipe", rm, rm, &rr, rd);
            }
        }
        if (g_ime_clean_ms > 0 && __atomic_load_n(&g_ime_clean, __ATOMIC_ACQUIRE)
            && !__atomic_load_n(&g_display_off, __ATOMIC_ACQUIRE) && !__atomic_load_n(&g_ink_session, __ATOMIC_ACQUIRE)) {
            pthread_mutex_lock(&g_ime_lock);
            uint64_t il = g_ime_last_ms;
            hwc_rect_t ir = g_ime_clean_rect;
            pthread_mutex_unlock(&g_ime_lock);
            uint64_t quiet = (uint64_t)prop_int("vendor.debug.hwc.shim.gc16_quiet_ms", 350);
            uint64_t last = __atomic_load_n(&g_last_commit_ms, __ATOMIC_ACQUIRE);
            if (now - il >= (uint64_t)g_ime_clean_ms && now - last >= quiet
                && __atomic_exchange_n(&g_ime_clean, 0, __ATOMIC_ACQ_REL)) {
                uint32_t base = (uint32_t)prop_int("vendor.xrz.global_refresh_mode", 0) & 0xffff;
                recommit("keyboard pause", base == 177 || base == 180 ? base : 178, 4, &ir);
            }
        }
        int r = prop_int("vendor.debug.hwc.shim.gc16_req", 0);
        if (r != seen) { seen = r; if (!req_ms) req_ms = now; }
        if (__atomic_exchange_n(&g_gc16_internal, 0, __ATOMIC_ACQ_REL) && !req_ms) req_ms = now;
        if (!req_ms) continue;
        if (__atomic_load_n(&g_display_off, __ATOMIC_ACQUIRE)) { req_ms = now; continue; }   // asleep: after the wake, once settled
        uint64_t quiet = (uint64_t)prop_int("vendor.debug.hwc.shim.gc16_quiet_ms", 350);
        uint64_t last = __atomic_load_n(&g_last_commit_ms, __ATOMIC_ACQUIRE);
        bool settled = now - req_ms >= quiet && now - last >= quiet;
        if (__atomic_load_n(&g_ink_session, __ATOMIC_ACQUIRE)) continue;   // pen session: its settle commit first
        if (!settled && now - req_ms < 2500) continue;
        req_ms = 0;
        recommit_gc16(settled ? "settled" : "timeout");
    }
    return nullptr;
}

static void start_gc16_thread() {
    static bool started;
    if (started) return;
    pthread_t th;
    started = pthread_create(&th, nullptr, gc16_thread, nullptr) == 0;
    if (started) pthread_detach(th);
    LOGI("settled full refresh helper %s", started ? "running" : "NOT started");
}

// ---------------------------------------------------------------- pen ink layer
// "Pen" refresh mode (owner 2026-10-20; stock parity with handwrittenservice and the Launcher's ink layer over WPS
// & co.). AOSP draws a stroke through app -> SurfaceFlinger -> vendor HWC -> full-screen commit, which on this
// panel is far too slow to write with (Keep: 13 commits in a 9.6 s stroke, research/phase-d/pen/). Like stock, ink
// reaches the panel on its own fast path instead:
//   - einkd (root) forwards every Wacom report over the abstract seqpacket socket "b1051c_ink" while
//     vendor.debug.hwc.shim.ink is 1 (E-Ink Control sets it while the app in front uses the Pen mode);
//   - pen in range: copy the picture on the panel into our own RGBA ION canvas, keep a copy of SF's raw client
//     target (what the settle compares against) and warm the kernel's handwriting path up with an 8x8 commit of
//     unchanged pixels (the first 1029 update takes ~110 ms, later ones ~13 ms);
//   - pen down: draw black, pressure-width segments into the canvas and commit only their box in the stock
//     handwriting mode 1029 (DU waveform, no colour conversion); what arrives during one ioctl goes into the next;
//     the vendor's commits are held meanwhile (see g_ink_session);
//   - while writing (owner 2026-10-20: "can it draw with the app's own pen?"), every ink_real_every_ms the stroke
//     parts the app has had ink_real_lag_ms to draw, and that lie at least ink_real_gap_px from the pen, are taken
//     from SF's latest client target (colour pipeline) and committed as one box in Fast (0xb2, dither 3): the app's
//     own colour, width and brush replace our black preview behind the pen. Far from the pen, so that box never
//     collides in the kernel with the ink being written (owner: "slower than before"; ~500 collisions seen). Newer
//     preview inside the box is drawn again on top; the app's stroke width measured there becomes the preview width;
//   - pen lifted for ink_idle_ms: settle only what changed, not the whole screen (a full-screen settle took 270-450
//     ms and kept the panel busy under the next word): 32 px tiles where SF's raw client target differs from the
//     copy taken when the pen came in, plus every tile our commits touched, as up to 8 boxes, each through the
//     colour pipeline and committed in the held vendor mode. A new pen contact interrupts the settle: the pen first,
//     the remaining boxes are worked out again at the next pause.
// Knobs (vendor.debug.hwc.shim.*): ink 0/1, ink_mode (1029), ink_idle_ms (2000), ink_wmin / ink_wmax (stroke width
// in px at no / full pressure: 2 / 5), ink_map (pen -> framebuffer: bit 0 mirror x, bit 1 mirror y, bit 2 swap),
// ink_start_px (4: movement before a contact draws, so taps on buttons leave no dot), ink_thread (0 = off),
// ink_real (1; 0 = preview only until the pen rests), ink_real_lag_ms (300), ink_real_every_ms (100),
// ink_real_gap_px (150), ink_real_mode (178) + ink_real_dither (3), ink_auto_w (1 = preview width measured from the
// app's stroke).
struct InkSample {                  // = work/einkd/einkd.c; one per Wacom SYN_REPORT
    uint32_t ver;                   // 1
    uint32_t flags;                 // INK_*
    int32_t x, y, p;                // raw ABS_X (0..2480), ABS_Y (0..1860), ABS_PRESSURE (0..4095)
    uint32_t rsvd;
};
enum { INK_TOUCH = 1, INK_RANGE = 2, INK_RUBBER = 4, INK_BUTTON = 8 };
#define INK_W 2480
#define INK_H 1860
#define INK_PMAX 4095
#define INK_TILE 32
#define INK_TW ((INK_W + INK_TILE - 1) / INK_TILE)
#define INK_TH ((INK_H + INK_TILE - 1) / INK_TILE)
#define INK_MAX_BOXES 8

struct InkBox { int l, t, r, b; };   // inclusive; empty while r < l
static void box_clear(InkBox& b) { b = {INK_W, INK_H, -1, -1}; }
static void box_add(InkBox& b, int l, int t, int r, int bt) {
    if (l < b.l) b.l = l; if (t < b.t) b.t = t; if (r > b.r) b.r = r; if (bt > b.b) b.b = bt;
}
static float box_dist2(const InkBox& b, float x, float y) {   // squared distance from (x, y) to the box (0 inside)
    float dx = x < b.l ? b.l - x : (x > b.r ? x - b.r : 0.0f), dy = y < b.t ? b.t - y : (y > b.b ? y - b.b : 0.0f);
    return dx * dx + dy * dy;
}

// The kernel needs a dma-buf; this kernel's ION only takes the legacy handle API (alloc + share), see work/inktest.
static int dmabuf_alloc(size_t len, uint32_t flags) {
    int ion = open("/dev/ion", O_RDONLY | O_CLOEXEC);
    if (ion < 0) { LOGE("pen ink layer: open /dev/ion: %s", strerror(errno)); return -1; }
    struct { size_t len, align; uint32_t heap_id_mask, flags; int32_t handle; } a = {len, 4096, 1u << 0, flags, 0};   // ion_system_heap
    struct { int32_t handle; int32_t fd; } share = {0, -1};
    int fd = -1;
    if (ioctl(ion, _IOWR('I', 0, a), &a) == 0) {
        share.handle = a.handle;
        if (ioctl(ion, _IOWR('I', 4, share), &share) == 0) fd = share.fd;
        struct { int32_t handle; } fr = {a.handle};
        ioctl(ion, _IOWR('I', 1, fr), &fr);   // the dma-buf fd keeps the buffer
    }
    if (fd < 0) LOGE("pen ink layer: ION alloc of %zu B failed: %s", len, strerror(errno));
    close(ion);
    return fd;
}
static int ink_alloc(size_t len) { return dmabuf_alloc(len, 0); }   // uncached, as the pen canvas always was

static int ink_commit_u(drm_eink_update& u, uint64_t* us) {
    if (__atomic_load_n(&g_display_off, __ATOMIC_ACQUIRE)) { *us = 0; return -1; }   // the panel sleeps (sleep picture)
    pthread_mutex_lock(&g_commit_lock);
    uint64_t t0 = now_ns();
    int ret = real_mtk_commit ? real_mtk_commit(&u) : -1;
    *us = (now_ns() - t0) / 1000;
    pthread_mutex_unlock(&g_commit_lock);
    return ret;
}

static int ink_commit(int fd, uint32_t mode, uint32_t dither, const InkBox& b, uint64_t* us) {
    drm_eink_update u;
    memset(&u, 0, sizeof(u));
    u.mode = mode; u.dither = dither; u.left = b.l; u.top = b.t; u.right = b.r; u.bottom = b.b;
    u.fd = fd; u.format = 2; u.stride = INK_W; u.height = INK_H;
    return ink_commit_u(u, us);
}

static int ink_ct_fd() {   // SF's newest complete client target (raw, before the colour pipeline); caller holds g_lock
    return ct_pick_locked();
}

// Copy a whole RGBA dma-buf of our geometry into memory (the canvas or the raw copy).
static bool ink_copy_buf(int src_fd, uint8_t* dst, int dst_fd) {
    size_t len = (size_t)INK_W * INK_H * 4;
    if (src_fd < 0 || lseek(src_fd, 0, SEEK_END) < (off_t)len) return false;
    void* m = mmap(nullptr, len, PROT_READ, MAP_SHARED, src_fd, 0);
    if (m == MAP_FAILED) return false;
    dmabuf_sync(src_fd, DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ);
    if (dst_fd >= 0) dmabuf_sync(dst_fd, DMA_BUF_SYNC_START | DMA_BUF_SYNC_WRITE);
    memcpy(dst, m, len);
    if (dst_fd >= 0) dmabuf_sync(dst_fd, DMA_BUF_SYNC_END | DMA_BUF_SYNC_WRITE);
    dmabuf_sync(src_fd, DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ);
    munmap(m, len);
    return true;
}

// Round-capped black segment of radius r.
static void ink_segment(uint8_t* px, float x0, float y0, float x1, float y1, float r, InkBox& dirty) {
    int l = clampi((int)floorf(fminf(x0, x1) - r), 0, INK_W - 1), rr = clampi((int)ceilf(fmaxf(x0, x1) + r), 0, INK_W - 1);
    int t = clampi((int)floorf(fminf(y0, y1) - r), 0, INK_H - 1), b = clampi((int)ceilf(fmaxf(y0, y1) + r), 0, INK_H - 1);
    float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy, r2 = r * r;
    for (int y = t; y <= b; y++) {
        uint8_t* row = px + (size_t)y * INK_W * 4;
        for (int x = l; x <= rr; x++) {
            float fx = x + 0.5f - x0, fy = y + 0.5f - y0;
            float k = l2 > 0 ? clampf01((fx * dx + fy * dy) / l2) : 0.0f;
            float ex = fx - k * dx, ey = fy - k * dy;
            if (ex * ex + ey * ey <= r2) { uint8_t* q = row + x * 4; q[0] = q[1] = q[2] = 0; q[3] = 0xff; }
        }
    }
    box_add(dirty, l, t, rr, b);
}

struct InkState {
    int fd = -1;                    // canvas dma-buf: what the panel shows (+ our preview)
    uint8_t* px = nullptr;
    uint8_t* raw = nullptr;         // SF's raw client target when the pen came in (the settle diffs against it)
    bool raw_ok = false;
    uint64_t seq = 0;               // g_last_update_seq the canvas was copied at (0 = stale)
    bool session = false, in_range = false, down = false, drawing = false;
    float down_x = 0, down_y = 0, last_x = 0, last_y = 0, pen_x = -1e6f, pen_y = -1e6f;
    uint64_t up_ms = 0, warm_ms = 0, start_ns = 0;
    uint64_t sample_ms = 0;          // last report from einkd (pen-up watchdog)
    uint64_t begin_fail_ms = 0;      // ink_begin found no picture: no new try for a second
    drm_eink_update pre;            // last commit before the session (settle-mode fallback)
    InkBox dirty;
    int commits = 0; uint64_t commit_us = 0, commit_max_us = 0;
    // the session's preview segments, for handing each part over to the app's own stroke (ink_realize)
    struct Seg { float x0, y0, x1, y1, r; uint64_t ms; uint8_t state; };   // 0 preview, 1 being handed over, 2 app's
    static const int kSegs = 8192;
    Seg segs[kSegs];
    int nseg = 0;
    uint64_t real_ms = 0;
    int reals = 0;
    float meas[9]; int nmeas = 0, imeas = 0;   // widths of the app's stroke (px), newest last; median -> preview
    uint8_t touched[INK_TH][INK_TW];           // tiles our commits changed in this session
    // settle, one box per step so that the pen can interrupt it
    bool settling = false;
    InkBox sreg[INK_MAX_BOXES];
    int nsreg = 0, sidx = 0, sct = -1, sheld = 0, spx = 0, sbreaks = 0;
    drm_eink_update su;
    uint64_t s0_ns = 0;
    const char* swhy = "";
};

struct InkKnobs { int enable, mode, idle_ms, wmin, wmax, map, start_px, real, real_lag_ms, real_every_ms, real_gap_px,
                  real_mode, real_dither, auto_w; };
static InkKnobs ink_knobs() {
    InkKnobs k;
    pixel_interp_poll();   // g_ink_mode / g_pixel_interp for the settle: the HWC thread may be idle
    k.enable = prop_int("vendor.debug.hwc.shim.ink", 0);
    k.mode = prop_int("vendor.debug.hwc.shim.ink_mode", 1029);
    k.idle_ms = prop_int("vendor.debug.hwc.shim.ink_idle_ms", 2000);
    k.wmin = prop_int("vendor.debug.hwc.shim.ink_wmin", 2);
    k.wmax = prop_int("vendor.debug.hwc.shim.ink_wmax", 5);
    k.map = prop_int("vendor.debug.hwc.shim.ink_map", 0);
    k.start_px = prop_int("vendor.debug.hwc.shim.ink_start_px", 4);
    k.real = prop_int("vendor.debug.hwc.shim.ink_real", 1);
    k.real_lag_ms = prop_int("vendor.debug.hwc.shim.ink_real_lag_ms", 300);
    k.real_every_ms = prop_int("vendor.debug.hwc.shim.ink_real_every_ms", 100);
    k.real_gap_px = prop_int("vendor.debug.hwc.shim.ink_real_gap_px", 150);
    k.real_mode = prop_int("vendor.debug.hwc.shim.ink_real_mode", 178);
    k.real_dither = prop_int("vendor.debug.hwc.shim.ink_real_dither", 3);
    k.auto_w = prop_int("vendor.debug.hwc.shim.ink_auto_w", 1);
    return k;
}

static void ink_touch_tiles(InkState& st, const InkBox& b) {
    for (int ty = b.t / INK_TILE; ty <= b.b / INK_TILE && ty < INK_TH; ty++)
        for (int tx = b.l / INK_TILE; tx <= b.r / INK_TILE && tx < INK_TW; tx++) st.touched[ty][tx] = 1;
}

// Canvas = the panel's picture (last commit buffer), raw = SF's latest client target; both only when stale.
static bool ink_prepare(InkState& st) {
    pthread_mutex_lock(&g_lock); drm_eink_update u = g_last_update; uint64_t seq = g_last_update_seq; int ct = ink_ct_fd(); pthread_mutex_unlock(&g_lock);
    if (st.seq != seq) {
        if (seq == 0 || u.format == 0 || u.stride != INK_W || u.height != INK_H || !ink_copy_buf(u.fd, st.px, st.fd)) return false;
        st.seq = seq;
        st.raw_ok = false;
    }
    if (!st.raw_ok && st.raw) st.raw_ok = ink_copy_buf(ct, st.raw, -1);
    return true;
}

// Vendor commits the session held and nothing showed (review 2026-10-21: a frame drawn while the settle ran, or
// while a failed begin waited, was lost until the next redraw): the last one goes out now through the normal path,
// which takes the newest client target. Called with the session already over.
static void ink_replay_held(const char* why) {
    pthread_mutex_lock(&g_lock); int held = g_ink_held; drm_eink_update u = g_ink_held_u; g_ink_held = 0; pthread_mutex_unlock(&g_lock);
    if (!held) return;
    int ret = hook_mtk_commit(&u);
    LOGI("pen session %s: %d vendor commit(s) held meanwhile, the newest frame sent now (mode 0x%x) ret=%d", why, held, u.mode, ret);
}

// Hold the vendor's commits; wait (<= 100 ms) for one already past the hold check, then make sure the canvas
// shows what the panel shows.
static bool ink_begin(InkState& st) {
    __atomic_store_n(&g_ink_session, 1, __ATOMIC_RELEASE);
    for (int i = 0; i < 50 && __atomic_load_n(&g_ink_inflight, __ATOMIC_ACQUIRE) > 0; i++) usleep(2000);
    pthread_mutex_lock(&g_lock); st.pre = g_last_update; g_ink_held = 0; pthread_mutex_unlock(&g_lock);
    if (!ink_prepare(st)) {
        __atomic_store_n(&g_ink_session, 0, __ATOMIC_RELEASE);
        st.begin_fail_ms = now_ns() / 1000000;
        ink_replay_held("not started");
        static Limiter L = {0, 5, 100};
        if (lim(L)) LOGW("pen ink layer: no usable picture of the panel to draw on (last commit fd %d format %u) -> stroke left to the app",
             st.pre.fd, st.pre.format);
        return false;
    }
    st.session = true;
    st.start_ns = now_ns();
    st.commits = 0; st.commit_us = st.commit_max_us = 0;
    st.nseg = 0; st.reals = 0; st.sheld = 0; st.sbreaks = 0;
    st.real_ms = st.start_ns / 1000000;
    st.su.stride = 0;   // no settle mode yet
    memset(st.touched, 0, sizeof(st.touched));
    return true;
}

// Median of the app-stroke widths measured so far (0 = none yet).
static float ink_measured_w(const InkState& st) {
    if (st.nmeas == 0) return 0.0f;
    float v[9];
    int n = st.nmeas;
    memcpy(v, st.meas, sizeof(float) * n);
    for (int i = 1; i < n; i++) for (int j = i; j > 0 && v[j - 1] > v[j]; j--) { float t = v[j]; v[j] = v[j - 1]; v[j - 1] = t; }
    return v[n / 2];
}

// Settle, step 1: what changed (see the header comment) as up to INK_MAX_BOXES boxes.
static void ink_settle_start(InkState& st, const char* why) {
    pthread_mutex_lock(&g_lock);
    int held = g_ink_held; g_ink_held = 0;
    drm_eink_update u = held ? g_ink_held_u : (st.su.stride ? st.su : st.pre);
    int ct = ink_ct_fd();
    pthread_mutex_unlock(&g_lock);
    if ((u.mode & 0xffff) == 4 || (u.mode & 0xff) == 5 || u.stride != INK_W || u.height != INK_H) {   // GC16 / ours / none
        memset(&u, 0, sizeof(u));
        u.mode = 178; u.dither = 3; u.format = 2; u.stride = INK_W; u.height = INK_H;
    }
    st.su = u; st.sheld += held; st.sct = ct; st.swhy = why; st.s0_ns = now_ns();
    static uint8_t mark[INK_TH][INK_TW], grow[INK_TH][INK_TW];
    memcpy(mark, st.touched, sizeof(mark));
    bool diffed = false;
    size_t len = (size_t)INK_W * INK_H * 4;
    if (st.raw_ok && ct >= 0 && lseek(ct, 0, SEEK_END) >= (off_t)len) {
        void* m = mmap(nullptr, len, PROT_READ, MAP_SHARED, ct, 0);
        if (m != MAP_FAILED) {
            dmabuf_sync(ct, DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ);
            const uint8_t* now = (const uint8_t*)m;
            for (int y = 0; y < INK_H; y++) {
                uint8_t* trow = mark[y / INK_TILE];
                size_t o = (size_t)y * INK_W * 4;
                for (int tx = 0; tx < INK_TW; tx++) {
                    if (trow[tx]) continue;
                    size_t a = o + (size_t)tx * INK_TILE * 4, n = (size_t)(tx == INK_TW - 1 ? INK_W - tx * INK_TILE : INK_TILE) * 4;
                    if (memcmp(now + a, st.raw + a, n) != 0) trow[tx] = 1;
                }
            }
            dmabuf_sync(ct, DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ);
            munmap(m, len);
            diffed = true;
        }
    }
    if (!diffed) memset(mark, 1, sizeof(mark));   // nothing to compare with: the whole screen
    // boxes = groups of marked tiles at most one tile apart (flood fill over the grid grown by one tile)
    memset(grow, 0, sizeof(grow));
    for (int ty = 0; ty < INK_TH; ty++) for (int tx = 0; tx < INK_TW; tx++) if (mark[ty][tx])
        for (int yy = ty - 1; yy <= ty + 1; yy++) for (int xx = tx - 1; xx <= tx + 1; xx++)
            if (yy >= 0 && yy < INK_TH && xx >= 0 && xx < INK_TW) grow[yy][xx] = 1;
    static uint16_t stack[INK_TH * INK_TW];
    st.nsreg = 0; st.sidx = 0; st.spx = 0;
    for (int ty = 0; ty < INK_TH; ty++) for (int tx = 0; tx < INK_TW; tx++) {
        if (grow[ty][tx] != 1) continue;
        InkBox t; box_clear(t);
        int sp = 0;
        stack[sp++] = (uint16_t)(ty * INK_TW + tx); grow[ty][tx] = 2;
        while (sp) {
            int c = stack[--sp], cy = c / INK_TW, cx = c % INK_TW;
            if (mark[cy][cx]) box_add(t, cx, cy, cx, cy);
            for (int yy = cy - 1; yy <= cy + 1; yy++) for (int xx = cx - 1; xx <= cx + 1; xx++)
                if (yy >= 0 && yy < INK_TH && xx >= 0 && xx < INK_TW && grow[yy][xx] == 1) { grow[yy][xx] = 2; stack[sp++] = (uint16_t)(yy * INK_TW + xx); }
        }
        if (t.r < t.l) continue;
        InkBox px = {t.l * INK_TILE, t.t * INK_TILE, clampi((t.r + 1) * INK_TILE - 1, 0, INK_W - 1), clampi((t.b + 1) * INK_TILE - 1, 0, INK_H - 1)};
        if (st.nsreg < INK_MAX_BOXES) st.sreg[st.nsreg++] = px;
        else box_add(st.sreg[INK_MAX_BOXES - 1], px.l, px.t, px.r, px.b);   // too many groups: merge the rest
    }
    st.settling = true;
}

// Settle, one step: the next box; after the last one the vendor's commits flow again.
static void ink_settle_step(InkState& st) {
    if (st.sidx < st.nsreg) {
        InkBox b = st.sreg[st.sidx++];
        const int pi = __atomic_load_n(&g_pixel_interp, __ATOMIC_RELAXED);   // knob 2: tetra at the settle, not in Pen mode
        const bool tetra = pi == 1 || (pi == 2 && !__atomic_load_n(&g_ink_mode, __ATOMIC_RELAXED));
        bool ok = st.sct >= 0 && (color_active() ? color_apply(st.sct, st.fd, INK_W, INK_H, b.l, b.t, b.r, b.b, tetra)
                                                 : [&]() {
                                                       size_t len = (size_t)INK_W * INK_H * 4;
                                                       if (lseek(st.sct, 0, SEEK_END) < (off_t)len) return false;
                                                       void* m = mmap(nullptr, len, PROT_READ, MAP_SHARED, st.sct, 0);
                                                       if (m == MAP_FAILED) return false;
                                                       dmabuf_sync(st.sct, DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ);
                                                       dmabuf_sync(st.fd, DMA_BUF_SYNC_START | DMA_BUF_SYNC_WRITE);
                                                       for (int y = b.t; y <= b.b; y++) {
                                                           size_t o = ((size_t)y * INK_W + b.l) * 4;
                                                           memcpy(st.px + o, (const uint8_t*)m + o, (size_t)(b.r - b.l + 1) * 4);
                                                       }
                                                       dmabuf_sync(st.fd, DMA_BUF_SYNC_END | DMA_BUF_SYNC_WRITE);
                                                       dmabuf_sync(st.sct, DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ);
                                                       munmap(m, len);
                                                       return true;
                                                   }());
        if (ok) {
            drm_eink_update u = st.su;
            u.left = b.l; u.top = b.t; u.right = b.r; u.bottom = b.b; u.fd = st.fd; u.format = 2;
            uint64_t us; ink_commit_u(u, &us);
            st.spx += (b.r - b.l + 1) * (b.b - b.t + 1);
        }
        if (st.sidx < st.nsreg) return;
    }
    // done: the canvas is now the panel's picture
    drm_eink_update u = st.su;
    u.left = 0; u.top = 0; u.right = INK_W - 1; u.bottom = INK_H - 1; u.fd = st.fd; u.format = 2;
    pthread_mutex_lock(&g_commit_lock);
    pthread_mutex_lock(&g_lock); g_last_update = u; st.seq = ++g_last_update_seq; pthread_mutex_unlock(&g_lock);
    __atomic_store_n(&g_last_commit_ms, now_ns() / 1000000, __ATOMIC_RELEASE);
    __atomic_store_n(&g_ink_session, 0, __ATOMIC_RELEASE);   // inside the lock: the next vendor commit goes after ours
    pthread_mutex_unlock(&g_commit_lock);
    ink_replay_held("end");                                    // a frame the app drew while the boxes went out
    uint64_t t1 = now_ns();
    LOGI("pen session %s: %d ink commits (avg %" PRIu64 " us, max %" PRIu64 " us) + %d app-stroke commits over %" PRIu64 " ms, "
         "%d vendor commits held, preview width %.1f px; settle %d boxes / %d px mode=0x%x dither=%u%s in %" PRIu64 " ms%s",
         st.swhy, st.commits, st.commits ? st.commit_us / st.commits : 0, st.commit_max_us, st.reals, (st.s0_ns - st.start_ns) / 1000000,
         st.sheld, ink_measured_w(st), st.nsreg, st.spx, st.su.mode, st.su.dither, color_active() ? " (colour)" : "",
         (t1 - st.s0_ns) / 1000000, st.sbreaks ? " (resumed after the pen)" : "");
    st.session = st.settling = st.down = st.drawing = false;
    st.nseg = 0;
    st.raw_ok = false;   // the next pen-in copies SF's picture again
}

static void ink_settle_abort(InkState& st) {
    if (!st.settling) return;
    st.settling = false;
    st.sbreaks++;
    LOGV("pen settle interrupted after %d/%d boxes: the pen comes first", st.sidx, st.nsreg);
}

static void ink_sample(InkState& st, const InkKnobs& k, const InkSample& s) {
    if (__atomic_load_n(&g_display_off, __ATOMIC_ACQUIRE)) return;   // a pen on the sleeping panel starts nothing
    float x = (float)s.x, y = (float)s.y;
    if (k.map & 4) { float t = x; x = y * INK_W / INK_H; y = t * INK_H / INK_W; }
    if (k.map & 1) x = INK_W - 1 - x;
    if (k.map & 2) y = INK_H - 1 - y;
    x = fminf(fmaxf(x, 0.0f), INK_W - 1.0f); y = fminf(fmaxf(y, 0.0f), INK_H - 1.0f);
    bool rubber = s.flags & INK_RUBBER, range = s.flags & INK_RANGE;
    bool touch = (s.flags & INK_TOUCH) && s.p > 0 && !rubber;
    uint64_t ms = now_ns() / 1000000;
    if (range || touch) { st.pen_x = x; st.pen_y = y; }
    if (rubber && st.session && !st.settling) { ink_settle_start(st, "eraser"); return; }   // erasing is the app's job
    if (range && !st.in_range && !st.session) {
        // pen coming in: have the panel's picture ready and the handwriting path warm before the first contact
        if (ink_prepare(st) && ms - st.warm_ms > 2000) {
            InkBox w = {(int)x & ~7, (int)y & ~7, ((int)x & ~7) + 7, ((int)y & ~7) + 7};
            uint64_t us; int ret = ink_commit(st.fd, (uint32_t)k.mode, 0, w, &us);
            st.warm_ms = ms;
            LOGV("pen in range: warm-up commit ret=%d %" PRIu64 " us", ret, us);
        }
    }
    st.in_range = range;
    if (touch) {
        ink_settle_abort(st);
        if (!st.down) {
            if (!st.session && (ms - st.begin_fail_ms < 1000 || !ink_begin(st))) return;
            st.down = true; st.drawing = false;
            st.down_x = st.last_x = x; st.down_y = st.last_y = y;
            return;
        }
        float r = (k.wmin + (k.wmax - k.wmin) * (float)clampi(s.p, 0, INK_PMAX) / INK_PMAX) * 0.5f;   // a bogus p never paints the screen
        float mw = k.auto_w ? ink_measured_w(st) : 0.0f;
        if (mw > 0) r = mw * 0.5f;
        if (!st.drawing) {
            float dx = x - st.down_x, dy = y - st.down_y;
            if (dx * dx + dy * dy < (float)(k.start_px * k.start_px)) return;
            st.drawing = true;
            st.last_x = st.down_x; st.last_y = st.down_y;
        }
        if (st.dirty.r < st.dirty.l) dmabuf_sync(st.fd, DMA_BUF_SYNC_START | DMA_BUF_SYNC_WRITE);
        if (r < 0.5f) r = 0.5f;
        ink_segment(st.px, st.last_x, st.last_y, x, y, r, st.dirty);
        if (st.nseg < InkState::kSegs) st.segs[st.nseg++] = {st.last_x, st.last_y, x, y, r, ms, 0};
        st.last_x = x; st.last_y = y;
    } else if (st.down) {
        st.down = st.drawing = false;
        st.up_ms = ms;
    }
}

static void ink_flush(InkState& st, const InkKnobs& k) {
    if (st.dirty.r < st.dirty.l) return;
    dmabuf_sync(st.fd, DMA_BUF_SYNC_END | DMA_BUF_SYNC_WRITE);
    InkBox b = {clampi((st.dirty.l - 1) & ~7, 0, INK_W - 1), clampi((st.dirty.t - 1) & ~7, 0, INK_H - 1),
                clampi(((st.dirty.r + 1) | 7), 0, INK_W - 1), clampi(((st.dirty.b + 1) | 7), 0, INK_H - 1)};
    box_clear(st.dirty);
    ink_touch_tiles(st, b);
    uint64_t us;
    int ret = ink_commit(st.fd, (uint32_t)k.mode, 0, b, &us);
    st.commits++; st.commit_us += us; if (us > st.commit_max_us) st.commit_max_us = us;
    static Limiter L = {0, 10, 200};
    if (ret != 0 || lim(L)) LOGI("ink commit mode=0x%x area=[%d,%d,%d,%d] ret=%d %" PRIu64 " us", k.mode, b.l, b.t, b.r, b.b, ret, us);
}

static int ink_luma(const uint8_t* q) { return (q[0] * 77 + q[1] * 150 + q[2] * 29) >> 8; }

// Width of the app's stroke across the middle of segment g (canvas now holds the app's pixels there): walk both
// ways along the normal while the luma stays within 48 of the centre. 0 = no stroke there (or not measurable).
static float ink_measure(const InkState& st, const InkState::Seg& g) {
    float dx = g.x1 - g.x0, dy = g.y1 - g.y0, len = sqrtf(dx * dx + dy * dy);
    if (len < 3.0f) return 0.0f;
    float nx = -dy / len, ny = dx / len, cx = (g.x0 + g.x1) * 0.5f, cy = (g.y0 + g.y1) * 0.5f;
    auto at = [&](float d) -> const uint8_t* {
        int x = (int)(cx + nx * d), y = (int)(cy + ny * d);
        return (x < 0 || y < 0 || x >= INK_W || y >= INK_H) ? nullptr : st.px + ((size_t)y * INK_W + x) * 4;
    };
    const uint8_t* c = at(0);
    if (!c) return 0.0f;
    int lc = ink_luma(c), side[2] = {0, 0};
    for (int k = 0; k < 2; k++) {
        float sgn = k ? -1.0f : 1.0f;
        int d = 1;
        for (; d <= 40; d++) { const uint8_t* q = at(sgn * d); if (!q || abs(ink_luma(q) - lc) > 48) break; }
        if (d > 40) return 0.0f;   // no edge: no stroke, or a fill
        side[k] = d;
    }
    const uint8_t* o1 = at(side[0] + 3.0f); const uint8_t* o2 = at(-(side[1] + 3.0f));
    if (!o1 || !o2 || abs(ink_luma(o1) - lc) <= 48 || abs(ink_luma(o2) - lc) <= 48) return 0.0f;   // ink on both sides
    return (float)(side[0] + side[1] - 1);
}

// Hand the stroke parts the app has drawn by now, away from the pen, over to the app's own pixels.
static void ink_realize(InkState& st, const InkKnobs& k) {
    pthread_mutex_lock(&g_lock);
    int ct = ink_ct_fd();
    uint64_t ct_ms = g_ct_ms;
    pthread_mutex_unlock(&g_lock);
    if (ct < 0 || ct_ms < (uint64_t)k.real_lag_ms) return;
    uint64_t cutoff = ct_ms - (uint64_t)k.real_lag_ms;
    float mw = ink_measured_w(st);
    int pad = 4 + (int)(mw > 0 ? mw : (float)k.wmax);   // the app's stroke may be wider than our preview
    float gap2 = (float)k.real_gap_px * k.real_gap_px;
    InkBox b; box_clear(b);
    int picked = 0;
    for (int i = 0; i < st.nseg; i++) {
        InkState::Seg& g = st.segs[i];
        if (g.state != 0 || g.ms > cutoff) continue;
        InkBox nb = b;
        box_add(nb, (int)fminf(g.x0, g.x1) - pad, (int)fminf(g.y0, g.y1) - pad, (int)fmaxf(g.x0, g.x1) + pad, (int)fmaxf(g.y0, g.y1) + pad);
        if (box_dist2(nb, st.pen_x, st.pen_y) < gap2) continue;   // would reach the pen: later, or at the settle
        b = nb; g.state = 1; picked++;
    }
    if (!picked) return;
    b = {clampi(b.l & ~7, 0, INK_W - 1), clampi(b.t & ~7, 0, INK_H - 1), clampi(b.r | 7, 0, INK_W - 1), clampi(b.b | 7, 0, INK_H - 1)};
    bool ok = color_active() ? color_apply(ct, st.fd, INK_W, INK_H, b.l, b.t, b.r, b.b, __atomic_load_n(&g_pixel_interp, __ATOMIC_RELAXED) == 1) : false;   // nearest with knob 2
    if (!color_active()) {
        size_t len = (size_t)INK_W * INK_H * 4;
        void* m = lseek(ct, 0, SEEK_END) >= (off_t)len ? mmap(nullptr, len, PROT_READ, MAP_SHARED, ct, 0) : MAP_FAILED;
        if (m != MAP_FAILED) {
            dmabuf_sync(ct, DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ);
            dmabuf_sync(st.fd, DMA_BUF_SYNC_START | DMA_BUF_SYNC_WRITE);
            for (int y = b.t; y <= b.b; y++) {
                size_t o = ((size_t)y * INK_W + b.l) * 4;
                memcpy(st.px + o, (const uint8_t*)m + o, (size_t)(b.r - b.l + 1) * 4);
            }
            dmabuf_sync(st.fd, DMA_BUF_SYNC_END | DMA_BUF_SYNC_WRITE);
            dmabuf_sync(ct, DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ);
            munmap(m, len);
            ok = true;
        }
    }
    if (!ok) { for (int i = 0; i < st.nseg; i++) if (st.segs[i].state == 1) st.segs[i].state = 0; return; }
    dmabuf_sync(st.fd, DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ | DMA_BUF_SYNC_WRITE);
    int got = 0;
    for (int i = st.nseg - 1; i >= 0; i--) {
        InkState::Seg& g = st.segs[i];
        if (g.state != 1) continue;
        g.state = 2;
        if (k.auto_w && got < 3) {   // the app's width, on up to 3 of the newest segments just handed over
            float w = ink_measure(st, g);
            if (w >= 1.0f && w <= 40.0f) { st.meas[st.imeas] = w; st.imeas = (st.imeas + 1) % 9; if (st.nmeas < 9) st.nmeas++; got++; }
        }
    }
    InkBox junk; box_clear(junk);
    for (int i = 0; i < st.nseg; i++) {   // the preview the app has not caught up with yet stays on top
        const InkState::Seg& g = st.segs[i];
        if (g.state != 0) continue;
        if (fmaxf(g.x0, g.x1) + g.r < b.l || fminf(g.x0, g.x1) - g.r > b.r || fmaxf(g.y0, g.y1) + g.r < b.t || fminf(g.y0, g.y1) - g.r > b.b) continue;
        ink_segment(st.px, g.x0, g.y0, g.x1, g.y1, g.r, junk);
    }
    dmabuf_sync(st.fd, DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ | DMA_BUF_SYNC_WRITE);
    ink_touch_tiles(st, b);
    uint64_t us;
    int ret = ink_commit(st.fd, (uint32_t)k.real_mode, (uint32_t)k.real_dither, b, &us);
    st.reals++;
    static Limiter L = {0, 10, 100};
    if (ret != 0 || lim(L)) LOGI("app-stroke commit mode=0x%x area=[%d,%d,%d,%d] %d segments, %.0f px from the pen, width %.1f px, ret=%d %" PRIu64 " us",
                                 k.real_mode, b.l, b.t, b.r, b.b, picked, sqrtf(box_dist2(b, st.pen_x, st.pen_y)), ink_measured_w(st), ret, us);
}

// ~250 KB of segments and tiles: not on the thread stack; ink thread only. lab7: InkState has a non-zero default (fd = -1), so a plain static object
// is constant-initialised into .data = 332 KB of zeros inside the unstripped .so (the 1 MB size check of check_no_lut.py was hit by that, not by code).
// The storage is .bss now and the object is constructed once, by ink_thread, with the same initial values (value-initialisation zero-fills it first).
alignas(InkState) static unsigned char g_ink_state_mem[sizeof(InkState)];

static void* ink_thread(void*) {
    struct sockaddr_un a;
    memset(&a, 0, sizeof(a));
    a.sun_family = AF_UNIX;
    static const char kName[] = "b1051c_ink";   // abstract: sun_path[0] = 0
    memcpy(a.sun_path + 1, kName, sizeof(kName) - 1);
    socklen_t alen = (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1 + sizeof(kName) - 1);
    // Abstract names are first come, first served (review 2026-10-21): an app may hold it while the composer restarts.
    // Retry every 5 s instead of leaving the pen layer off until the next restart.
    int lfd = -1;
    for (int tries = 0; lfd < 0; tries++) {
        lfd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
        if (lfd >= 0 && bind(lfd, (struct sockaddr*)&a, alen) == 0 && listen(lfd, 2) == 0) break;
        if (tries == 0 || tries % 60 == 0) LOGE("pen ink layer waiting: socket @%s: %s (taken? sepolicy?)", kName, strerror(errno));
        if (lfd >= 0) close(lfd);
        lfd = -1;
        sleep(5);
    }
    LOGI("pen ink layer: listening on @%s", kName);
    InkState& st = *new (g_ink_state_mem) InkState();   // same initial state as the former static object (see g_ink_state_mem)
    box_clear(st.dirty);
    InkKnobs k = ink_knobs();
    uint64_t knobs_ms = 0;
    int cfd = -1;
    bool no_canvas = false;
    for (;;) {
        struct pollfd p[2] = {{lfd, POLLIN, 0}, {cfd, POLLIN, 0}};
        poll(p, cfd >= 0 ? 2 : 1, st.session ? 20 : 250);
        uint64_t ms = now_ns() / 1000000;
        if (ms - knobs_ms >= 250) { k = ink_knobs(); knobs_ms = ms; }
        if (no_canvas) k.enable = 0;
        if (p[0].revents & POLLIN) {
            int n = accept4(lfd, nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK);
            struct ucred cr; socklen_t crl = sizeof(cr);
            if (n >= 0 && (getsockopt(n, SOL_SOCKET, SO_PEERCRED, &cr, &crl) != 0 || cr.uid != 0)) {   // only einkd (root)
                LOGW("pen ink layer: refused a peer that is not root (pid %d uid %d)", (int)cr.pid, (int)cr.uid);
                close(n);
                n = -1;
            }
            if (n >= 0) { if (cfd >= 0) close(cfd); cfd = n; LOGI("pen ink layer: einkd connected"); }
        }
        if (k.enable && st.fd < 0) {
            size_t len = (size_t)INK_W * INK_H * 4;
            st.fd = ink_alloc(len);
            void* m = st.fd >= 0 ? mmap(nullptr, len, PROT_READ | PROT_WRITE, MAP_SHARED, st.fd, 0) : MAP_FAILED;
            st.raw = (uint8_t*)malloc(len);
            if (m == MAP_FAILED || !st.raw) {
                if (m != MAP_FAILED) munmap(m, len);
                if (st.fd >= 0) close(st.fd);
                free(st.raw); st.raw = nullptr;
                st.fd = -1;
                LOGE("pen ink layer: no canvas; ink off until the composer restarts");
                no_canvas = true;
                k.enable = 0;
            } else {
                st.px = (uint8_t*)m;
                LOGI("pen ink layer: canvas %dx%d RGBA, dma-buf fd %d", INK_W, INK_H, st.fd);
            }
        }
        if (cfd >= 0 && (p[1].revents & (POLLIN | POLLHUP | POLLERR))) {
            InkSample smp;
            ssize_t r;
            while ((r = recv(cfd, &smp, sizeof(smp), MSG_DONTWAIT)) == (ssize_t)sizeof(smp)) {
                st.sample_ms = ms;
                if (k.enable && st.px && smp.ver == 1) ink_sample(st, k, smp);
            }
            if (r == 0 || (r < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
                close(cfd); cfd = -1; LOGI("pen ink layer: einkd gone");
                if (st.down) { st.down = st.drawing = false; st.up_ms = ms; LOGI("pen session: no more reports, pen treated as lifted"); }
            }
        }
        // review 2026-10-21: the session (and the hold on every vendor commit) ended only with a pen-up report. A lost
        // one (einkd killed, kernel SYN_DROPPED) froze the panel. The Wacom digitizer reports continuously while the pen
        // touches, so a silent "down" pen is treated as lifted after max(ink_idle_ms, 3 s).
        if (st.session && st.down && ms - st.sample_ms >= (uint64_t)(k.idle_ms > 3000 ? k.idle_ms : 3000)) {
            st.down = st.drawing = false; st.up_ms = ms;
            LOGI("pen session: no report for %" PRIu64 " ms while down, pen treated as lifted", ms - st.sample_ms);
        }
        if (st.px) ink_flush(st, k);
        if (st.session && !st.settling && k.real && ms - st.real_ms >= (uint64_t)k.real_every_ms) { st.real_ms = ms; ink_realize(st, k); }
        if (!k.enable) st.nmeas = st.imeas = 0;   // another app, maybe another pen
        if (__atomic_exchange_n(&g_ink_cancel, 0, __ATOMIC_ACQ_REL) && st.session) {
            __atomic_store_n(&g_ink_session, 0, __ATOMIC_RELEASE);
            st.session = st.settling = st.down = st.drawing = false;
            st.seq = 0; st.raw_ok = false;
            pthread_mutex_lock(&g_lock); g_ink_held = 0; pthread_mutex_unlock(&g_lock);   // asleep: SF presents again at the wake
            LOGI("pen session dropped: display off");
        }
        if (st.session && !st.settling && ((!st.down && ms - st.up_ms >= (uint64_t)k.idle_ms) || !k.enable))
            ink_settle_start(st, k.enable ? "settled" : "ink off");
        while (st.settling) {   // box by box; the pen first
            if (__atomic_load_n(&g_display_off, __ATOMIC_ACQUIRE)) { ink_settle_abort(st); break; }   // the cancel above drops the session next
            if (cfd >= 0 && k.enable) { struct pollfd q = {cfd, POLLIN, 0}; if (poll(&q, 1, 0) > 0) break; }
            ink_settle_step(st);
        }
    }
    return nullptr;
}

static void start_ink_thread() {
    if (prop_int("vendor.debug.hwc.shim.ink_thread", 1) == 0) return;
    pthread_t th;
    if (pthread_create(&th, nullptr, ink_thread, nullptr) == 0) pthread_detach(th);
    else LOGE("pen ink layer: thread not started");
}

// ioctl -- catches the eink ioctls whether or not they go through mtk_commit.
static int (*real_ioctl)(int, int, ...);
static int hook_ioctl(int fd, int req, ...) {
    va_list ap; va_start(ap, req); void* arg = va_arg(ap, void*); va_end(ap);
    uint32_t r = (uint32_t)req;
    if (r == DRM_IOCTL_EINK_UPDATE) {
        static Limiter L = {0, 4, 600};
        uint64_t t0 = now_ns();
        int ret = real_ioctl(fd, req, arg);
        __atomic_fetch_add(&g_ct.eink_update, 1, __ATOMIC_RELAXED);
        if (lim(L)) log_eink_update("EINK_UPDATE(ioctl)", (const drm_eink_update*)arg, ret, (now_ns() - t0) / 1000);
        return ret;
    }
    if (r == DRM_IOCTL_EINK_WAIT_VSYNC) {
        const uint64_t v0 = g_perf ? now_ns() : 0;
        int ret = real_ioctl(fd, req, arg);
        if (v0) perf_vs(now_ns() - v0);
        __atomic_fetch_add(&g_ct.eink_vsync, 1, __ATOMIC_RELAXED);
        LOGV("EINK_WAIT_VSYNC: id=%d ret=%d", arg ? *(int*)arg : -1, ret);
        return ret;
    }
    // Other MTK/eink private DRM ioctls (nr 0x8f..0x9f) -- count and show once.
    if ((r & 0xff00) == 0x6400 && (r & 0xff) >= 0x8f && (r & 0xff) <= 0x9f) {
        static Limiter L = {0, 16, 1000};
        int ret = real_ioctl(fd, req, arg);
        __atomic_fetch_add(&g_ct.eink_other, 1, __ATOMIC_RELAXED);
        if (lim(L)) LOGI("DRM private ioctl 0x%08x (nr 0x%x size %u) ret=%d", r, r & 0xff, (r >> 16) & 0x3fff, ret);
        return ret;
    }
    return real_ioctl(fd, req, arg);
}

// libdrm
static int (*real_drmModeAddFB2WithModifiers)(int, uint32_t, uint32_t, uint32_t, const uint32_t*, const uint32_t*, const uint32_t*, const uint64_t*, uint32_t*, uint32_t);
static int hook_drmModeAddFB2WithModifiers(int fd, uint32_t w, uint32_t h, uint32_t fmt, const uint32_t* handles,
                                           const uint32_t* pitches, const uint32_t* offsets, const uint64_t* mods,
                                           uint32_t* id, uint32_t flags) {
    static Limiter L = {0, 40, 200};
    int ret = real_drmModeAddFB2WithModifiers(fd, w, h, fmt, handles, pitches, offsets, mods, id, flags);
    __atomic_fetch_add(&g_ct.addfb2, 1, __ATOMIC_RELAXED);
    if (lim(L)) {
        char fc[5]; fourcc_str(fmt, fc);
        LOGI("drmModeAddFB2: %ux%u fmt=%s(0x%08x) handles=[%u,%u] pitches=[%u,%u] offsets=[%u,%u] mod=0x%" PRIx64 " flags=0x%x -> fb_id=%u ret=%d  (pitch/w=%.2f B/px)",
             w, h, fc, fmt, handles ? handles[0] : 0, handles ? handles[1] : 0, pitches ? pitches[0] : 0, pitches ? pitches[1] : 0,
             offsets ? offsets[0] : 0, offsets ? offsets[1] : 0, mods ? mods[0] : 0, flags, id ? *id : 0, ret,
             (pitches && w) ? (double)pitches[0] / w : 0.0);
    }
    return ret;
}

// libdrm's drmModeAtomicReq is private but stable: {cursor, size_items, items*}, item = {obj, prop, u64 value}.
struct AtomicItem { uint32_t object_id, property_id; uint64_t value; };
struct AtomicReq { uint32_t cursor, size_items; AtomicItem* items; };
static int (*real_drmModeAtomicCommit)(int, AtomicReq*, uint32_t, void*);
static int hook_drmModeAtomicCommit(int fd, AtomicReq* req, uint32_t flags, void* ud) {
    static Limiter L = {0, 20, 300};
    int ret = real_drmModeAtomicCommit(fd, req, flags, ud);
    __atomic_fetch_add(&g_ct.atomic_commit, 1, __ATOMIC_RELAXED);
    if (lim(L)) {
        char line[1536]; int n = snprintf(line, sizeof(line), "drmModeAtomicCommit flags=0x%x ret=%d items=%u:", flags, ret, req ? req->cursor : 0);
        for (uint32_t i = 0; req && i < req->cursor && n < (int)sizeof(line) - 48; i++)
            n += snprintf(line + n, sizeof(line) - n, " %u.%u=%" PRIu64, req->items[i].object_id, req->items[i].property_id, req->items[i].value);
        LOGI("%s", line);
    }
    return ret;
}

static int (*real_drmModeSetCrtc)(int, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t*, int, void*);
static int hook_drmModeSetCrtc(int fd, uint32_t crtc, uint32_t fb, uint32_t x, uint32_t y, uint32_t* conns, int count, void* mode) {
    int ret = real_drmModeSetCrtc(fd, crtc, fb, x, y, conns, count, mode);
    __atomic_fetch_add(&g_ct.set_crtc, 1, __ATOMIC_RELAXED);
    LOGI("drmModeSetCrtc crtc=%u fb=%u pos=%u,%u conns=%d ret=%d", crtc, fb, x, y, count, ret);
    return ret;
}

// property_set -- the vendor HWC writes three status props for Bigme's own framework layer, which the GSI does not have:
// vendor.xrz.fps_limit on almost every commit (AnTuTu frame cap), hwc_idle (DisplayPolicyService's 4 s wakelock while
// a panel update runs) and gray_256_dither (the stock pen service). Nobody reads them here and SELinux denies them; each
// attempt cost an init round trip plus three log lines (kernel avc, init, libc). Allowing them was measured as no gain
// (2026-10-21). Dropped before the call; every other property passes through.
static int (*real_property_set)(const char*, const char*);
static int hook_property_set(const char* key, const char* value) {
    if (key && (!strcmp(key, "vendor.xrz.fps_limit") || !strcmp(key, "vendor.xrz.hwc_idle")
                || !strcmp(key, "vendor.xrz.gray_256_dither"))) {
        if (__atomic_fetch_add(&g_ct.status_props_dropped, 1, __ATOMIC_RELAXED) == 0)
            LOGI("status prop writes dropped (first: %s=%s); nothing on the GSI reads them", key, value ? value : "");
        return 0;
    }
    return real_property_set ? real_property_set(key, value) : -1;
}

static void install_out_hooks() {
    real_gralloc_extra_query = (int (*)(buffer_handle_t, int, void*))dlsym(g_real_handle, "gralloc_extra_query");
    if (!real_gralloc_extra_query) LOGW("gralloc_extra_query not resolvable; buffer geometry logging disabled");

    if (g_perf_hooks) {   // perf originals first: a hook with a null original would crash the composer
        real_memcpy = (void* (*)(void*, const void*, size_t))dlsym(g_real_handle, "memcpy");
        real_memcmp = (int (*)(const void*, const void*, size_t))dlsym(g_real_handle, "memcmp");
        real_sync_wait = (int (*)(int, int))dlsym(g_real_handle, "sync_wait");
        if (!real_memcpy || !real_memcmp || !real_sync_wait) {
            LOGW("perf hooks off: dlsym failed (memcpy=%p memcmp=%p sync_wait=%p)", (void*)real_memcpy, (void*)real_memcmp, (void*)real_sync_wait);
            g_perf_hooks = 0;
        }
    }
    HookSpec specs[] = {
        {"_ZN3xrz13EffectHandler13convertToGrayEPvS1_N7android4RectEii", (void*)hook_convertToGray, (void**)&real_convertToGray, 0},
        {"_ZN3xrz13EffectHandler14imageSmoothingEPvS1_S1_S1_N7android4RectEii", (void*)hook_imageSmoothing, (void**)&real_imageSmoothing, 0},
        {"_ZN13OverlayEngine18convertLayerToGrayEP16OverlayPortParamP10CommitInfo", (void*)hook_convertLayerToGray, (void**)&real_convertLayerToGray, 0},
        {"_ZN13OverlayEngine12processImageEP16OverlayPortParamP10CommitInfo", (void*)hook_processImage, (void**)&real_processImage, 0},
        {"_Z10mtk_commit15drm_eink_update", (void*)hook_mtk_commit, (void**)&real_mtk_commit, 0},
        {"ioctl", (void*)hook_ioctl, (void**)&real_ioctl, 0},
        {"drmModeAddFB2WithModifiers", (void*)hook_drmModeAddFB2WithModifiers, (void**)&real_drmModeAddFB2WithModifiers, 0},
        {"drmModeAtomicCommit", (void*)hook_drmModeAtomicCommit, (void**)&real_drmModeAtomicCommit, 0},
        {"drmModeSetCrtc", (void*)hook_drmModeSetCrtc, (void**)&real_drmModeSetCrtc, 0},
        {"property_set", (void*)hook_property_set, (void**)&real_property_set, 0},
        {"usleep", (void*)hook_usleep, (void**)&real_usleep, 0},
        // keep last: only the first n - 3 are used when perf is off at start (knob perf)
        {"memcpy", (void*)hook_memcpy, (void**)&real_memcpy, 0},
        {"memcmp", (void*)hook_memcmp, (void**)&real_memcmp, 0},
        {"sync_wait", (void*)hook_sync_wait, (void**)&real_sync_wait, 0},
    };
    const size_t n = sizeof(specs) / sizeof(specs[0]) - (g_perf_hooks ? 0 : 3);
    // Originals via dlsym on the real handle (searches it and its DT_NEEDED
    // closure), never via the GOT slot, so BIND_NOW vs lazy does not matter.
    for (size_t i = 0; i < n; i++) {
        *specs[i].orig = dlsym(g_real_handle, specs[i].sym);
        if (!*specs[i].orig) LOGW("dlsym(%s) failed: %s", specs[i].sym, dlerror());
    }
    GotCtx ctx = {specs, n, 0};
    dl_iterate_phdr(got_cb, &ctx);
    for (size_t i = 0; i < n; i++)
        LOGI("hook %-70s slots=%d orig=%p", specs[i].sym, specs[i].hits, *specs[i].orig);
    if (ctx.specs[n - 1 - (g_perf_hooks ? 3 : 0)].hits == 0 || !real_usleep)
        LOGW("wait hook: usleep GOT slot not found/patched in %s; scroll_wait_ms / wait_ms unavailable", REAL_HWC_BASENAME);
    LOGI("GOT hooks installed: %d slots%s", ctx.total, g_perf_hooks ? " (incl. perf hooks memcpy/memcmp/sync_wait)" : "");
}

// ---------------------------------------------------------------- IN hooks (HWC2)

static LayerState* find_layer(hwc2_layer_t id, bool create) {
    for (int i = 0; i < MAX_LAYERS; i++) if (g_layers[i].used && g_layers[i].id == id) return &g_layers[i];
    if (!create) return nullptr;
    for (int i = 0; i < MAX_LAYERS; i++) if (!g_layers[i].used) { memset(&g_layers[i], 0, sizeof(LayerState)); g_layers[i].used = true; g_layers[i].id = id; g_layers[i].refresh_mode = -1; return &g_layers[i]; }
    return nullptr;
}

static LayerState* get_layer(hwc2_display_t display, hwc2_layer_t id) {
    LayerState* l = find_layer(id, true);
    if (l) l->display = display;
    return l;
}

static void push_refresh_mode(hwc2_display_t display, LayerState* l, int mode, const char* why) {
    PFN_bigmeSetLayerRefreshMode fn = (PFN_bigmeSetLayerRefreshMode)g_real_fn[FN_BIGME_SET_LAYER_REFRESH_MODE];
    if (!fn) return;
    int32_t err = fn(g_dev, display, l->id, mode);
    l->refresh_mode = mode;
    LOGI("setLayerRefreshMode(display=%" PRIu64 " layer=%" PRIu64 " mode=%d) [%s] -> %d", display, l->id, mode, why, err);
}

static int32_t hook_createLayer(hwc2_device_t* dev, hwc2_display_t display, hwc2_layer_t* out) {
    int32_t err = ((PFN_createLayer)g_real_fn[FN_CREATE_LAYER])(dev, display, out);
    __atomic_fetch_add(&g_ct.create_layer, 1, __ATOMIC_RELAXED);
    if (err == 0 && out) {
        pthread_mutex_lock(&g_lock);
        LayerState* l = find_layer(*out, true);
        if (l) { l->display = display; l->comp_changed_to = -1; l->chg_seq = ++g_layer_seq; }
        LOGV("createLayer display=%" PRIu64 " -> layer=%" PRIu64, display, *out);
        if (l && g_refresh_mode >= 0) push_refresh_mode(display, l, g_refresh_mode, "create");
        pthread_mutex_unlock(&g_lock);
    }
    return err;
}

static int32_t hook_destroyLayer(hwc2_device_t* dev, hwc2_display_t display, hwc2_layer_t layer) {
    pthread_mutex_lock(&g_lock);
    LayerState* l = find_layer(layer, false);
    if (l) {
        l->used = false;
        g_layer_gone_seq = ++g_layer_seq;
        const hwc_rect_t& f = l->frame;
        if (g_gone_box.right <= g_gone_box.left) g_gone_box = f;
        else {
            if (f.left < g_gone_box.left) g_gone_box.left = f.left;
            if (f.top < g_gone_box.top) g_gone_box.top = f.top;
            if (f.right > g_gone_box.right) g_gone_box.right = f.right;
            if (f.bottom > g_gone_box.bottom) g_gone_box.bottom = f.bottom;
        }
    }
    pthread_mutex_unlock(&g_lock);
    __atomic_fetch_add(&g_ct.destroy_layer, 1, __ATOMIC_RELAXED);
    LOGV("destroyLayer display=%" PRIu64 " layer=%" PRIu64, display, layer);
    return ((PFN_destroyLayer)g_real_fn[FN_DESTROY_LAYER])(dev, display, layer);
}

static int32_t hook_setLayerBuffer(hwc2_device_t* dev, hwc2_display_t display, hwc2_layer_t layer, buffer_handle_t buf, int32_t fence) {
    pthread_mutex_lock(&g_lock);
    LayerState* l = get_layer(display, layer);
    if (l) {
        BufInfo bi; query_buf(buf, &bi);
        bool changed = !l->buf.valid || bufinfo_differs(&l->buf, &bi);
        if (changed && buf) {
            char what[64]; snprintf(what, sizeof(what), "layer %" PRIu64 " buffer", layer);
            log_bufinfo(what, &bi);
            if (g_log >= 2 || l->buffer_changes < 2) log_handle_raw(what, buf);
            l->buffer_changes++;
        }
        if (buf != l->buffer) { l->chg_seq = ++g_layer_seq; l->buf_ms = now_ns() / 1000000; }
        l->buffer = buf; l->buf = bi;
    }
    pthread_mutex_unlock(&g_lock);
    return ((PFN_setLayerBuffer)g_real_fn[FN_SET_LAYER_BUFFER])(dev, display, layer, buf, fence);
}

static int32_t hook_setLayerCompositionType(hwc2_device_t* dev, hwc2_display_t display, hwc2_layer_t layer, int32_t type) {
    pthread_mutex_lock(&g_lock);
    LayerState* l = get_layer(display, layer); if (l) l->comp_requested = type;
    pthread_mutex_unlock(&g_lock);
    return ((PFN_setLayerCompositionType)g_real_fn[FN_SET_LAYER_COMPOSITION_TYPE])(dev, display, layer, type);
}
static int32_t hook_setLayerDataspace(hwc2_device_t* dev, hwc2_display_t display, hwc2_layer_t layer, int32_t ds) {
    pthread_mutex_lock(&g_lock); LayerState* l = get_layer(display, layer); if (l) l->dataspace = ds; pthread_mutex_unlock(&g_lock);
    return ((PFN_setLayerDataspace)g_real_fn[FN_SET_LAYER_DATASPACE])(dev, display, layer, ds);
}
static int32_t hook_setLayerDisplayFrame(hwc2_device_t* dev, hwc2_display_t display, hwc2_layer_t layer, hwc_rect_t f) {
    pthread_mutex_lock(&g_lock); LayerState* l = get_layer(display, layer);
    if (l && memcmp(&l->frame, &f, sizeof(f)) != 0) { l->frame = f; l->chg_seq = ++g_layer_seq; }
    pthread_mutex_unlock(&g_lock);
    return ((PFN_setLayerDisplayFrame)g_real_fn[FN_SET_LAYER_DISPLAY_FRAME])(dev, display, layer, f);
}
static int32_t hook_setLayerSourceCrop(hwc2_device_t* dev, hwc2_display_t display, hwc2_layer_t layer, hwc_frect_t c) {
    pthread_mutex_lock(&g_lock); LayerState* l = get_layer(display, layer);
    if (l && memcmp(&l->crop, &c, sizeof(c)) != 0) { l->crop = c; l->chg_seq = ++g_layer_seq; }
    pthread_mutex_unlock(&g_lock);
    return ((PFN_setLayerSourceCrop)g_real_fn[FN_SET_LAYER_SOURCE_CROP])(dev, display, layer, c);
}
// HWC2: "If damage.numRects == 0, then the whole source buffer must be treated as if it has been modified"; one
// empty rect means unchanged. The vendor HWC treats 0 rects as no change ("[POLICY] skip: No dirty region find for
// commit", dirty ratio 0), so CPU-drawn windows that post full damage (KOReader: ANativeWindow lock/unlockAndPost)
// never reached the panel (owner 2026-10-18). Hand it the whole source crop instead.
// vendor.debug.hwc.shim.full_damage 0 = pass through.
static int32_t hook_setLayerSurfaceDamage(hwc2_device_t* dev, hwc2_display_t display, hwc2_layer_t layer, hwc_region_t damage) {
    PFN_setLayerSurfaceDamage real = (PFN_setLayerSurfaceDamage)g_real_fn[FN_SET_LAYER_SURFACE_DAMAGE];
    hwc_rect_t whole = {0, 0, 16384, 16384};
    pthread_mutex_lock(&g_lock);
    LayerState* l = find_layer(layer, false);
    if (l && l->crop.right > l->crop.left && l->crop.bottom > l->crop.top)
        whole = {(int32_t)l->crop.left, (int32_t)l->crop.top, (int32_t)ceilf(l->crop.right), (int32_t)ceilf(l->crop.bottom)};
    else if (l && l->buf.valid && l->buf.w > 0 && l->buf.h > 0)
        whole = {0, 0, l->buf.w, l->buf.h};
    if (l) {   // what changed in this buffer: the keyboard area tells a key or a swipe trail from a popup above it
        hwc_rect_t u = whole;
        if (damage.numRects > 0 && damage.rects) {
            u = damage.rects[0];
            for (size_t i = 1; i < damage.numRects; i++) {
                const hwc_rect_t& r = damage.rects[i];
                if (r.left < u.left) u.left = r.left;
                if (r.top < u.top) u.top = r.top;
                if (r.right > u.right) u.right = r.right;
                if (r.bottom > u.bottom) u.bottom = r.bottom;
            }
        }
        l->dmg = u;
        l->dmg_buf = l->buffer;
    }
    pthread_mutex_unlock(&g_lock);
    if (damage.numRects != 0 || prop_int("vendor.debug.hwc.shim.full_damage", 1) == 0) return real(dev, display, layer, damage);
    static Limiter L = {0, 5, 600};
    if (lim(L)) LOGI("surface damage L%" PRIu64 ": full (0 rects) -> [%d,%d,%d,%d]", layer, whole.left, whole.top, whole.right, whole.bottom);
    hwc_region_t full = {1, &whole};
    return real(dev, display, layer, full);
}

static int32_t hook_setLayerTransform(hwc2_device_t* dev, hwc2_display_t display, hwc2_layer_t layer, int32_t t) {
    pthread_mutex_lock(&g_lock); LayerState* l = get_layer(display, layer); if (l) l->transform = t; pthread_mutex_unlock(&g_lock);
    return ((PFN_setLayerTransform)g_real_fn[FN_SET_LAYER_TRANSFORM])(dev, display, layer, t);
}
static int32_t hook_setLayerBlendMode(hwc2_device_t* dev, hwc2_display_t display, hwc2_layer_t layer, int32_t b) {
    pthread_mutex_lock(&g_lock); LayerState* l = get_layer(display, layer); if (l) l->blend = b; pthread_mutex_unlock(&g_lock);
    return ((PFN_setLayerBlendMode)g_real_fn[FN_SET_LAYER_BLEND_MODE])(dev, display, layer, b);
}
static int32_t hook_setLayerPlaneAlpha(hwc2_device_t* dev, hwc2_display_t display, hwc2_layer_t layer, float a) {
    pthread_mutex_lock(&g_lock); LayerState* l = get_layer(display, layer);
    if (l && l->alpha != a) { l->alpha = a; l->chg_seq = ++g_layer_seq; }
    pthread_mutex_unlock(&g_lock);
    return ((PFN_setLayerPlaneAlpha)g_real_fn[FN_SET_LAYER_PLANE_ALPHA])(dev, display, layer, a);
}
static int32_t hook_setLayerZOrder(hwc2_device_t* dev, hwc2_display_t display, hwc2_layer_t layer, uint32_t z) {
    pthread_mutex_lock(&g_lock); LayerState* l = get_layer(display, layer);
    if (l && l->z != z) { l->z = z; l->chg_seq = ++g_layer_seq; }
    pthread_mutex_unlock(&g_lock);
    return ((PFN_setLayerZOrder)g_real_fn[FN_SET_LAYER_Z_ORDER])(dev, display, layer, z);
}

static int32_t hook_setClientTarget(hwc2_device_t* dev, hwc2_display_t display, buffer_handle_t target, int32_t fence, int32_t dataspace, hwc_region_t damage) {
    static Limiter L = {0, 20, 300};
    BufInfo bi; query_buf(target, &bi);
    pthread_mutex_lock(&g_lock);
    // SF cycles through ~3 client-target buffers, so a new handle every frame is normal: log only when the
    // buffer geometry/format or dataspace changes (logging every handle flooded logcat in ~1 min).
    bool changed = !g_ct_buf.valid || bufinfo_differs(&g_ct_buf, &bi) || dataspace != g_ct_dataspace ||
                   (g_log >= 2 && target != g_ct_handle);
    g_ct_handle = target; g_ct_buf = bi; g_ct_dataspace = dataspace;
    { int32_t v = -1; g_ct_ion_fd = (target && real_gralloc_extra_query && real_gralloc_extra_query(target, 1, &v) == 0 && v >= 0) ? v : -1; }
    g_ct_handle_fd0 = (target && target->numFds > 0) ? target->data[0] : -1;
    g_ct_ms = now_ns() / 1000000;
    {   // remember this target with its acquire fence (the device owns `fence` itself: keep a dup)
        CtRef& old = g_ctring[CT_RING - 1];
        if (old.fence >= 0) close(old.fence);
        for (int i = CT_RING - 1; i > 0; i--) g_ctring[i] = g_ctring[i - 1];
        struct stat ist; ino_t ino = (g_ct_ion_fd >= 0 && fstat(g_ct_ion_fd, &ist) == 0) ? ist.st_ino : 0;   // dma-buf inode = buffer identity (ct_snap)
        g_ctring[0] = {g_ct_ion_fd, (fence >= 0 && g_ct_ion_fd >= 0) ? dup(fence) : -1, ++g_ct_seq, target, ino};
    }
    pthread_mutex_unlock(&g_lock);
    __atomic_fetch_add(&g_ct.set_client_target, 1, __ATOMIC_RELAXED);
    bool say = lim(L);
    if (changed || say) {
        LOGI("setClientTarget display=%" PRIu64 " handle=%p fence=%d dataspace=0x%x damage=%zu rects",
             display, target, fence, dataspace, damage.numRects);
        if (damage.numRects && damage.rects)
            LOGI("  damage[0]=[%d,%d,%d,%d]", damage.rects[0].left, damage.rects[0].top, damage.rects[0].right, damage.rects[0].bottom);
        log_bufinfo("client target", &bi);
        if (changed) log_handle_raw("client target", target);
        if (changed) LOGI("ct fd sources: gralloc_ion_fd=%d handle_fd0=%d ct_src=%d build_id_ok=%d", g_ct_ion_fd, g_ct_handle_fd0, g_ct_src, g_build_id_ok);
    }
    return ((PFN_setClientTarget)g_real_fn[FN_SET_CLIENT_TARGET])(dev, display, target, fence, dataspace, damage);
}

static int32_t hook_getClientTargetSupport(hwc2_device_t* dev, hwc2_display_t display, uint32_t w, uint32_t h, int32_t format, int32_t dataspace) {
    int32_t err = ((PFN_getClientTargetSupport)g_real_fn[FN_GET_CLIENT_TARGET_SUPPORT])(dev, display, w, h, format, dataspace);
    LOGI("getClientTargetSupport display=%" PRIu64 " %ux%u fmt=0x%x(%s) dataspace=0x%x -> %d", display, w, h, format, hal_format_name(format), dataspace, err);
    return err;
}

static void log_layer_table(hwc2_display_t display, const char* when) {
    pthread_mutex_lock(&g_lock);
    int count = 0;
    for (int i = 0; i < MAX_LAYERS; i++) if (g_layers[i].used && g_layers[i].display == display) count++;
    LOGI("--- %s: display %" PRIu64 " %d layers; client target %p %dx%d s=%d fmt=0x%x(%s) ds=0x%x", when, display, count,
         g_ct_handle, g_ct_buf.w, g_ct_buf.h, g_ct_buf.stride, g_ct_buf.format, hal_format_name(g_ct_buf.format), g_ct_dataspace);
    for (int i = 0; i < MAX_LAYERS; i++) {
        const LayerState* l = &g_layers[i];
        if (!l->used || l->display != display) continue;
        LOGI("  L%-4" PRIu64 " z=%-3u req=%-6s got=%-6s buf=%p %dx%d s=%d fmt=0x%x(%s) u=0x%x ds=0x%x tr=%d bl=%d a=%.2f "
             "frame=[%d,%d,%d,%d] crop=[%.0f,%.0f,%.0f,%.0f] rm=%d",
             l->id, l->z, comp_name(l->comp_requested), l->comp_changed_to < 0 ? "-" : comp_name(l->comp_changed_to),
             l->buffer, l->buf.w, l->buf.h, l->buf.stride, l->buf.format, hal_format_name(l->buf.format), l->buf.usage,
             l->dataspace, l->transform, l->blend, l->alpha,
             l->frame.left, l->frame.top, l->frame.right, l->frame.bottom,
             l->crop.left, l->crop.top, l->crop.right, l->crop.bottom, l->refresh_mode);
    }
    pthread_mutex_unlock(&g_lock);
}

// Boot only (vendor.debug.hwc.shim.boot_damage=1, set by the module's post-fs-data and cleared at boot_completed):
// for its first ~2 s SurfaceFlinger sends no surface damage for a new layer, so the vendor HWC saw "No dirty region"
// and skipped the first boot-animation frames (2026-10-19: frames 1-2 of 4 never reached the panel). Every layer that
// got a new buffer since the last validate gets the whole source as damage. Off after boot: normal partial updates.
static void force_boot_damage(hwc2_device_t* dev, hwc2_display_t display) {
    PFN_setLayerSurfaceDamage real = (PFN_setLayerSurfaceDamage)g_real_fn[FN_SET_LAYER_SURFACE_DAMAGE];
    if (!real) return;
    hwc2_layer_t ids[MAX_LAYERS];
    hwc_rect_t rects[MAX_LAYERS];
    int n = 0;
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < MAX_LAYERS; i++) {
        LayerState* l = &g_layers[i];
        if (!l->used || l->display != display || !l->buffer || l->buffer == l->damaged_for) continue;
        l->damaged_for = l->buffer;
        hwc_rect_t whole = {0, 0, 16384, 16384};
        if (l->crop.right > l->crop.left && l->crop.bottom > l->crop.top)
            whole = {(int32_t)l->crop.left, (int32_t)l->crop.top, (int32_t)ceilf(l->crop.right), (int32_t)ceilf(l->crop.bottom)};
        else if (l->buf.valid && l->buf.w > 0 && l->buf.h > 0)
            whole = {0, 0, l->buf.w, l->buf.h};
        ids[n] = l->id; rects[n] = whole; n++;
    }
    pthread_mutex_unlock(&g_lock);
    static Limiter L = {0, 6, 600};
    for (int i = 0; i < n; i++) {
        hwc_region_t full = {1, &rects[i]};
        real(dev, display, ids[i], full);
        if (lim(L)) LOGI("boot damage L%" PRIu64 ": new buffer -> [%d,%d,%d,%d]", ids[i], rects[i].left, rects[i].top, rects[i].right, rects[i].bottom);
    }
}

static int32_t hook_validateDisplay(hwc2_device_t* dev, hwc2_display_t display, uint32_t* outNumTypes, uint32_t* outNumRequests) {
    static Limiter L = {0, 12, 240};
    refresh_knobs();
    // Apply/refresh the Bigme per-layer refresh mode if the knob changed.
    if (g_refresh_mode != g_refresh_mode_applied) {
        pthread_mutex_lock(&g_lock);
        if (g_refresh_mode >= 0)
            for (int i = 0; i < MAX_LAYERS; i++) if (g_layers[i].used) push_refresh_mode(g_layers[i].display, &g_layers[i], g_refresh_mode, "knob");
        g_refresh_mode_applied = g_refresh_mode;
        pthread_mutex_unlock(&g_lock);
        LOGI("refresh_mode knob now %d", g_refresh_mode);
    }
    bool say = lim(L);
    if (g_boot_damage) force_boot_damage(dev, display);
    if (say) log_layer_table(display, "validateDisplay IN");
    int32_t err = ((PFN_validateDisplay)g_real_fn[FN_VALIDATE_DISPLAY])(dev, display, outNumTypes, outNumRequests);
    __atomic_fetch_add(&g_ct.validate, 1, __ATOMIC_RELAXED);
    if (say) LOGI("validateDisplay OUT: err=%d (5=HAS_CHANGES) numTypes=%u numRequests=%u", err, outNumTypes ? *outNumTypes : 0, outNumRequests ? *outNumRequests : 0);
    return err;
}

static int32_t hook_getChangedCompositionTypes(hwc2_device_t* dev, hwc2_display_t display, uint32_t* outNum, hwc2_layer_t* outLayers, int32_t* outTypes) {
    static Limiter L = {0, 12, 240};
    int32_t err = ((PFN_getChangedCompositionTypes)g_real_fn[FN_GET_CHANGED_COMPOSITION_TYPES])(dev, display, outNum, outLayers, outTypes);
    if (err == 0 && outNum && outLayers && outTypes) {
        pthread_mutex_lock(&g_lock);
        for (int i = 0; i < MAX_LAYERS; i++) if (g_layers[i].used && g_layers[i].display == display) g_layers[i].comp_changed_to = -1;
        for (uint32_t i = 0; i < *outNum; i++) { LayerState* l = find_layer(outLayers[i], false); if (l) l->comp_changed_to = outTypes[i]; }
        pthread_mutex_unlock(&g_lock);
        if (lim(L)) {
            char line[1024]; int n = snprintf(line, sizeof(line), "changedCompositionTypes display=%" PRIu64 " n=%u:", display, *outNum);
            for (uint32_t i = 0; i < *outNum && n < (int)sizeof(line) - 40; i++)
                n += snprintf(line + n, sizeof(line) - n, " L%" PRIu64 "->%s", outLayers[i], comp_name(outTypes[i]));
            LOGI("%s", line);
        }
    }
    return err;
}

static int32_t hook_presentDisplay(hwc2_device_t* dev, hwc2_display_t display, int32_t* outFence) {
    static Limiter L = {0, 12, 240};
    uint64_t t0 = now_ns();
    int32_t err = ((PFN_presentDisplay)g_real_fn[FN_PRESENT_DISPLAY])(dev, display, outFence);
    uint64_t dt = (now_ns() - t0) / 1000;
    __atomic_fetch_add(&g_ct.present, 1, __ATOMIC_RELAXED);
    __atomic_store_n(&g_ct.last_present_ns, t0, __ATOMIC_RELAXED);
    if (g_ct_fp > 0 || g_perf >= 2) {   // evidence for the client-target release rule: is the present fence the vendor returns already signalled?
        __atomic_fetch_add(&g_pres_n, 1, __ATOMIC_RELAXED);
        if (err == 0 && outFence && *outFence >= 0) {
            struct pollfd pf = {*outFence, POLLIN, 0};
            if (poll(&pf, 1, 0) > 0) __atomic_fetch_add(&g_pres_sig, 1, __ATOMIC_RELAXED);
        } else __atomic_fetch_add(&g_pres_none, 1, __ATOMIC_RELAXED);
    }
    if (dt > g_ct.present_max_us) g_ct.present_max_us = dt;
    if (lim(L)) LOGI("presentDisplay display=%" PRIu64 " err=%d fence=%d %" PRIu64 "us  [totals: validate=%" PRIu64 " present=%" PRIu64 " eink_update=%" PRIu64 " c2g=%" PRIu64 " cl2g=%" PRIu64 " pimg=%" PRIu64 " addfb2=%" PRIu64 " atomic=%" PRIu64 "]",
                    display, err, outFence ? *outFence : -1, dt, g_ct.validate, g_ct.present, g_ct.eink_update,
                    g_ct.convert_to_gray, g_ct.convert_layer_to_gray, g_ct.process_image, g_ct.addfb2, g_ct.atomic_commit);
    return err;
}

// HWC2 PowerMode: 0 OFF, 1 DOZE, 2 ON, 3 DOZE_SUSPEND. No lock of ours is held across the vendor call: its OFF path
// waits for the OverlayEngine job, which may be inside mtk_commit (g_commit_lock).
static int32_t hook_setPowerMode(hwc2_device_t* dev, hwc2_display_t display, int32_t mode) {
    LOGI("setPowerMode display=%" PRIu64 " mode=%d", display, mode);
    if (mode != 2) __atomic_store_n(&g_ink_cancel, 1, __ATOMIC_RELEASE);
    PFN_setPowerMode real = (PFN_setPowerMode)g_real_fn[FN_SET_POWER_MODE];
    if (display != 0) return real(dev, display, mode);
    if (mode == 0) {
        // Sleep picture first (one GC16 the kernel waits for in eink_suspend), then the vendor's OFF with its own
        // commits dropped. Without a frame the vendor's OFF runs as before and the panel keeps the last screen.
        bool shown = standby_commit("sleep");
        __atomic_store_n(&g_standby_shown, shown ? 1 : 0, __ATOMIC_RELEASE);
        if (shown) {
            __atomic_store_n(&g_display_off, 1, __ATOMIC_RELEASE);
            __atomic_store_n(&g_standby_hold, 1, __ATOMIC_RELEASE);
            int hold = prop_int("vendor.debug.hwc.shim.standby_hold_ms", 0);
            if (hold > 0) usleep((useconds_t)hold * 1000);
        }
        uint64_t t0 = now_ns();
        int32_t err = real(dev, display, mode);
        __atomic_store_n(&g_standby_hold, 0, __ATOMIC_RELEASE);
        __atomic_store_n(&g_display_off, 1, __ATOMIC_RELEASE);
        LOGI("setPowerMode OFF: %s, vendor OFF %" PRIu64 " ms err=%d", shown ? "sleep picture shown" : "no sleep picture",
             (now_ns() - t0) / 1000000, err);
        return err;
    }
    if (mode == 2) {
        // Commits the vendor makes inside its ON path must pass: the gates open before the call.
        __atomic_store_n(&g_display_off, 0, __ATOMIC_RELEASE);
        if (__atomic_exchange_n(&g_standby_shown, 0, __ATOMIC_ACQ_REL) && prop_int("vendor.debug.hwc.shim.standby_wake_gc16", 1))
            __atomic_store_n(&g_wake_gc16, 1, __ATOMIC_RELEASE);
        uint64_t t0 = now_ns();
        int32_t err = real(dev, display, mode);
        LOGI("setPowerMode ON: vendor ON %" PRIu64 " ms err=%d", (now_ns() - t0) / 1000000, err);
        return err;
    }
    return real(dev, display, mode);
}

// Append our state to the HWC's dump so it shows up in `dumpsys SurfaceFlinger`.
static int render_summary(char* buf, size_t cap) {
    pthread_mutex_lock(&g_lock);
    drm_eink_update u = g_last_update; uint64_t seq = g_last_update_seq;
    pthread_mutex_unlock(&g_lock);
    pthread_mutex_lock(&g_standby_lock);
    Standby sb = g_standby;
    pthread_mutex_unlock(&g_standby_lock);
    uint64_t sb_age_s = sb.commit_ns ? (now_ns() - sb.commit_ns) / 1000000000ull : 0;
    return snprintf(buf, cap,
        "\n[hwcshim] build_id_ok=%d log=%d refresh_mode=%d(applied %d) fn71=%p\n"
        "[hwcshim] counts: validate=%" PRIu64 " present=%" PRIu64 " (max %" PRIu64 "us) setCT=%" PRIu64 " layers +%" PRIu64 "/-%" PRIu64 "\n"
        "[hwcshim] out: eink_update=%" PRIu64 " vsync=%" PRIu64 " other=%" PRIu64 " convertToGray=%" PRIu64 " imageSmoothing=%" PRIu64
        " convertLayerToGray=%" PRIu64 " processImage=%" PRIu64 " addfb2=%" PRIu64 " atomic=%" PRIu64 " setcrtc=%" PRIu64 "\n"
        "[hwcshim] client target: %dx%d stride=%d fmt=0x%x(%s) usage=0x%x alloc=%d ds=0x%x\n"
        "[hwcshim] last EINK_UPDATE #%" PRIu64 ": mode=0x%x area=[%d,%d,%d,%d] dither=%u fd=%d format=%u stride=%u height=%u\n"
        "[hwcshim] colour: b1051c_build=%d own_fd=%d frames=%" PRIu64 " rows=%" PRIu64 " avg=%" PRIu64 "us vivid_fast=%d eff=%d/%d/%d/%d text=%d te_avg=%" PRIu64 "us"
        " ct_waits=%" PRIu64 " ct_older=%" PRIu64 "\n"
        "[hwcshim] standby: knob=%d loaded=#%d valid=%d fd=%d commits=%d last_ret=%d errno=%d fails=%d last_commit=%" PRIu64 "s ago"
        " display_off=%d hold=%d wake_gc16=%d\n"
        "[hwcshim] perf: perf_hooks=%d perf=%d commits=%" PRIu64 " recommits=%" PRIu64 "\n",
        g_build_id_ok, g_log, g_refresh_mode, g_refresh_mode_applied, (void*)g_real_fn[FN_BIGME_SET_LAYER_REFRESH_MODE],
        g_ct.validate, g_ct.present, g_ct.present_max_us, g_ct.set_client_target, g_ct.create_layer, g_ct.destroy_layer,
        g_ct.eink_update, g_ct.eink_vsync, g_ct.eink_other, g_ct.convert_to_gray, g_ct.image_smoothing,
        g_ct.convert_layer_to_gray, g_ct.process_image, g_ct.addfb2, g_ct.atomic_commit, g_ct.set_crtc,
        g_ct_buf.w, g_ct_buf.h, g_ct_buf.stride, g_ct_buf.format, hal_format_name(g_ct_buf.format), g_ct_buf.usage, g_ct_buf.alloc_size, g_ct_dataspace,
        seq, u.mode, u.left, u.top, u.right, u.bottom, u.dither, u.fd, u.format, u.stride, u.height,
        g_b1051c_ok, g_cout_last, g_cstat_frames, g_cstat_rows, g_cstat_frames ? g_cstat_us / g_cstat_frames : 0, g_vivid_fast,
        g_cp_eff.sat, g_cp_eff.con, g_cp_eff.bri, g_cp_eff.mode, g_text, g_cstat_te_frames ? g_cstat_te_us / g_cstat_te_frames : 0, g_ct_waits, g_ct_fallbacks,
        prop_int("vendor.debug.hwc.shim.standby", 0), sb.loaded_seq, sb.valid ? 1 : 0, sb.fd, sb.commits, sb.last_ret, sb.last_errno, sb.fails,
        sb_age_s, __atomic_load_n(&g_display_off, __ATOMIC_ACQUIRE), __atomic_load_n(&g_standby_hold, __ATOMIC_ACQUIRE),
        __atomic_load_n(&g_wake_gc16, __ATOMIC_ACQUIRE),
        g_perf_hooks, g_perf, __atomic_load_n(&g_pf_total, __ATOMIC_RELAXED), __atomic_load_n(&g_pf_recommits, __ATOMIC_RELAXED));
}

static void hook_dump(hwc2_device_t* dev, uint32_t* outSize, char* outBuffer) {
    PFN_dump real = (PFN_dump)g_real_fn[FN_DUMP];
    char ours[3072]; int ourLen = render_summary(ours, sizeof(ours));
    if (ourLen < 0) ourLen = 0; if (ourLen >= (int)sizeof(ours)) ourLen = sizeof(ours) - 1;
    if (!outBuffer) {
        uint32_t realLen = 0; if (real) real(dev, &realLen, nullptr);
        *outSize = realLen + (uint32_t)ourLen;
        return;
    }
    uint32_t cap = *outSize, realLen = 0;
    if (real) { realLen = cap > (uint32_t)ourLen ? cap - (uint32_t)ourLen : 0; real(dev, &realLen, outBuffer); if (realLen > cap) realLen = cap; }
    uint32_t room = cap - realLen; uint32_t n = (uint32_t)ourLen < room ? (uint32_t)ourLen : room;
    memcpy(outBuffer + realLen, ours, n);
    *outSize = realLen + n;
}

// ---------------------------------------------------------------- getFunction

static hwc2_function_pointer_t shim_getFunction(hwc2_device_t* dev, int32_t desc) {
    hwc2_function_pointer_t real = g_real_getFunction(dev, desc);
    if (desc >= 0 && desc < FN_MAX_PROBE) g_real_fn[desc] = real;
    LOGV("getFunction(%d) -> %p", desc, (void*)real);
    if (g_disabled || !real) return real;
    switch (desc) {
        case FN_CREATE_LAYER:                 return (hwc2_function_pointer_t)hook_createLayer;
        case FN_DESTROY_LAYER:                return (hwc2_function_pointer_t)hook_destroyLayer;
        case FN_DUMP:                         return (hwc2_function_pointer_t)hook_dump;
        case FN_GET_CHANGED_COMPOSITION_TYPES:return (hwc2_function_pointer_t)hook_getChangedCompositionTypes;
        case FN_GET_CLIENT_TARGET_SUPPORT:    return (hwc2_function_pointer_t)hook_getClientTargetSupport;
        case FN_PRESENT_DISPLAY:              return (hwc2_function_pointer_t)hook_presentDisplay;
        case FN_SET_CLIENT_TARGET:            return (hwc2_function_pointer_t)hook_setClientTarget;
        case FN_SET_LAYER_BLEND_MODE:         return (hwc2_function_pointer_t)hook_setLayerBlendMode;
        case FN_SET_LAYER_BUFFER:             return (hwc2_function_pointer_t)hook_setLayerBuffer;
        case FN_SET_LAYER_COMPOSITION_TYPE:   return (hwc2_function_pointer_t)hook_setLayerCompositionType;
        case FN_SET_LAYER_DATASPACE:          return (hwc2_function_pointer_t)hook_setLayerDataspace;
        case FN_SET_LAYER_DISPLAY_FRAME:      return (hwc2_function_pointer_t)hook_setLayerDisplayFrame;
        case FN_SET_LAYER_PLANE_ALPHA:        return (hwc2_function_pointer_t)hook_setLayerPlaneAlpha;
        case FN_SET_LAYER_SOURCE_CROP:        return (hwc2_function_pointer_t)hook_setLayerSourceCrop;
        case FN_SET_LAYER_SURFACE_DAMAGE:     return g_real_fn[FN_SET_LAYER_SURFACE_DAMAGE] ? (hwc2_function_pointer_t)hook_setLayerSurfaceDamage : nullptr;
        case FN_SET_LAYER_TRANSFORM:          return (hwc2_function_pointer_t)hook_setLayerTransform;
        case FN_SET_LAYER_Z_ORDER:            return (hwc2_function_pointer_t)hook_setLayerZOrder;
        case FN_SET_POWER_MODE:               return (hwc2_function_pointer_t)hook_setPowerMode;
        case FN_VALIDATE_DISPLAY:             return (hwc2_function_pointer_t)hook_validateDisplay;
        default:                              return real;
    }
}

static void probe_functions(hwc2_device_t* dev) {
    char line[1024]; int n = snprintf(line, sizeof(line), "real HWC descriptors present:");
    int extra = 0;
    for (int d = 1; d < FN_MAX_PROBE; d++) {
        hwc2_function_pointer_t f = g_real_getFunction(dev, d);
        g_real_fn[d] = f;
        if (!f) continue;
        if (d > 61) { n += snprintf(line + n, sizeof(line) - n, " %d", d); extra++; }
    }
    LOGI("%s%s (beyond composer-2.3's 61: %d; 71 = Bigme setLayerRefreshMode is %s)", line, extra ? "" : " (none beyond 61)", extra,
         g_real_fn[FN_BIGME_SET_LAYER_REFRESH_MODE] ? "PRESENT" : "ABSENT");
    g_probed = true;
}

// ---------------------------------------------------------------- module entry

static int shim_open(const hw_module_t* /*module*/, const char* name, hw_device_t** device) {
    refresh_knobs();
    g_disabled = prop_int("vendor.debug.hwc.shim.disable", 0) != 0;
    g_perf_hooks = prop_int("vendor.debug.hwc.shim.perf", 0) != 0;   // latched: see knob perf
    LOGI("hwcshim loading real HWC %s (name=%s, log=%d, refresh_mode=%d, disabled=%d)", REAL_HWC, name ? name : "?", g_log, g_refresh_mode, g_disabled);

    g_real_handle = dlopen(REAL_HWC, RTLD_NOW | RTLD_LOCAL);
    if (!g_real_handle) { LOGE("dlopen(%s) failed: %s", REAL_HWC, dlerror()); return -ENOENT; }
    g_real_module = (hw_module_t*)dlsym(g_real_handle, "HMI");
    if (!g_real_module) { LOGE("real HMI not found: %s", dlerror()); return -EINVAL; }
    LOGI("real module id=%s name=%s author=%s api=0x%x hal=0x%x", g_real_module->id, g_real_module->name,
         g_real_module->author, g_real_module->module_api_version, g_real_module->hal_api_version);

    uint8_t bid[21] = {0};
    if (dl_iterate_phdr(buildid_cb, bid) == 1) {
        char hex[41]; for (int i = 0; i < 16; i++) snprintf(hex + 2*i, 3, "%02x", bid[i]); hex[32] = 0;
        g_build_id_ok = bid[20] >= 16 && memcmp(bid, KNOWN_BUILD_ID, 16) == 0;
        g_b1051c_ok = bid[20] >= 16 && memcmp(bid, KNOWN_BUILD_ID_B1051C, 16) == 0;
        LOGI("real HWC BuildID %s -> struct peeks %s, B1051C processImage guard %s", hex,
             g_build_id_ok ? "ENABLED" : "DISABLED (unknown build)", g_b1051c_ok ? "ENABLED" : "DISABLED (not the B1051C 4.9.0 build)");
    } else {
        LOGW("could not read real HWC BuildID; struct peeks disabled");
    }

    hw_device_t* dev = nullptr;
    int err = g_real_module->methods->open(g_real_module, name, &dev);
    if (err != 0 || !dev) { LOGE("real open failed: %d", err); return err ? err : -EINVAL; }
    g_dev = (hwc2_device_t*)dev;
    LOGI("real device version=0x%x (major %u)", dev->version, (dev->version >> 24) & 0xf);

    if (!g_disabled) {
        g_real_getFunction = g_dev->getFunction;
        g_dev->getFunction = shim_getFunction;
        probe_functions(g_dev);
        install_out_hooks();
        start_gc16_thread();
        start_ink_thread();
    }
    *device = dev;
    return 0;
}

static hw_module_methods_t shim_methods = { shim_open };

extern "C" __attribute__((visibility("default"))) hw_module_t HMI = {
    HARDWARE_MODULE_TAG,
    /*module_api_version*/ 0x0300,     // HWC_MODULE_API_VERSION_0_1 semantics are unused by hwc2 loaders
    /*hal_api_version*/    0x0100,
    "hwcomposer",
    "hwcshim interposer for hwcomposer.mt6877.so",
    "hibreak",
    &shim_methods,
    nullptr,
    {0},
};
