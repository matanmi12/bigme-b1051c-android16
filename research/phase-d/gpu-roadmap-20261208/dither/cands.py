"""Candidate quantisers. All take the colour-converted frame (uint8 [H,W,3], what the shim's FS pass receives) and return uint8
frames whose values are the 16 panel levels 0,17,..,255 (same quantiser targets as the shim's FS output)."""
import ctypes, os
import numpy as np
import common as C
from common import H, W

HERE = os.path.dirname(os.path.abspath(__file__))
_ed = ctypes.CDLL(os.path.join(HERE, "build", "libedvar.dylib"))
_ed.fs_tiled.argtypes = [ctypes.c_void_p] * 2 + [ctypes.c_int] * 5
_ed.dot_diff.argtypes = [ctypes.c_void_p] * 2 + [ctypes.c_int] * 2 + [ctypes.c_void_p] + [ctypes.c_int] * 2
import masks as MK

_cache = {}


def mask_u8(name):
    if name in _cache: return _cache[name]
    if name.startswith("bayer"):
        n = int(name[5:]); m = MK.to_u8(MK.bayer(n))
    elif name.startswith("bn255cfa"):
        m = np.fromfile(os.path.join(HERE, "masks", "bn255cfa_a%s.r8" % name.split("_a")[1]), np.uint8).reshape(255, 255)
    elif name.startswith("bn"):
        n, s = name[2:].split("_s"); m = np.fromfile(os.path.join(HERE, "masks", "bn%s_s%s.r8" % (n, s)), np.uint8).reshape(int(n), int(n))
    _cache[name] = m
    return m


def thresholds(m, h=H, w=W, off=(0, 0)):
    n = m.shape[0]
    yy = (np.arange(h) + off[1]) % n; xx = (np.arange(w) + off[0]) % n
    return m[yy[:, None], xx[None, :]]


def mask_quant(img, thr):
    """Exact integer rule (also the GLSL one): b = v/17; r = v - 17b; up iff 512*r > 17*(2*m+1). thr: uint8 [H,W] or [H,W,3]."""
    v = img.astype(np.int32)
    b = v // 17; r = v - 17 * b
    t = thr.astype(np.int32)
    if t.ndim == 2: t = t[..., None]
    up = (512 * r) > 17 * (2 * t + 1)
    return ((b + up) * 17).astype(np.uint8)


def nearest(img):
    return C.q16(img)


def fs_real(img, fs=None):
    return (fs or C.FS()).full(img)


def fs_tiled(img, nstrip=8, rowchunk=0, serp=0):
    a = np.ascontiguousarray(img); o = np.empty_like(a)
    _ed.fs_tiled(a.ctypes.data, o.ctypes.data, a.shape[1], a.shape[0], nstrip, rowchunk, serp)
    return o


def dot_diffusion(img, cls, tile=0):
    a = np.ascontiguousarray(img); o = np.empty_like(a); c = np.ascontiguousarray(cls, np.int32)
    _ed.dot_diff(a.ctypes.data, o.ctypes.data, a.shape[1], a.shape[0], c.ctypes.data, c.shape[0], tile)
    return o


def ign_thr(h=H, w=W, off=(0, 0)):
    x = (np.arange(w) + off[0])[None, :].astype(np.float64); y = (np.arange(h) + off[1])[:, None].astype(np.float64)
    f = (0.06711056 * x + 0.00583715 * y) % 1.0
    return np.floor(((52.9829189 * f) % 1.0) * 256).astype(np.uint8)


def edge_s40(img, lo=24, span=40):
    """integer edge strength 0..span: clamp(range - lo, 0, span), range = max - min of the luma Y = (54R + 183G + 19B + 128) >> 8 over the 3x3
    window (clamp-to-edge). Same as the shader."""
    y = (54 * img[..., 0].astype(np.int32) + 183 * img[..., 1].astype(np.int32) + 19 * img[..., 2].astype(np.int32) + 128) >> 8
    p = np.pad(y, 1, mode="edge")
    st = np.stack([p[i:i + y.shape[0], j:j + y.shape[1]] for i in range(3) for j in range(3)])
    return np.clip(st.max(0) - st.min(0) - lo, 0, span)


def hybrid_edge(img, m, lo=24, span=40):
    """blue-noise threshold whose amplitude shrinks to zero at strong luma edges (-> plain rounding there, crisp text).
    Integer rule (bit-exact in the shader): s = edge_s40; t2 = (t*(span - s) + 128*s + span/2) / span."""
    s = edge_s40(img, lo, span)
    t = thresholds(m, img.shape[0], img.shape[1]).astype(np.int32)
    t2 = ((t * (span - s) + 128 * s + span // 2) // span).astype(np.uint8)
    return mask_quant(img, t2)


OFFS = [(0, 0), (37, 91), (151, 29)]   # per-channel mask offsets (any values; chosen coprime-ish to the mask sizes)


def candidates():
    """name -> function(img, fs_state)."""
    c = {}
    c["nearest"] = lambda im: nearest(im)
    c["bayer8"] = lambda im: mask_quant(im, thresholds(mask_u8("bayer8")))
    c["bayer16"] = lambda im: mask_quant(im, thresholds(mask_u8("bayer16")))
    c["ign"] = lambda im: mask_quant(im, ign_thr())
    for n in (64, 256):
        m = mask_u8("bn%d_s1" % n)
        c["bn%d_same" % n] = (lambda m: lambda im: mask_quant(im, thresholds(m)))(m)
        c["bn%d_off" % n] = (lambda m: lambda im: mask_quant(im, np.stack([thresholds(m, off=o) for o in OFFS], -1)))(m)
    for n, ss in ((64, (1, 2, 3)), (256, (1, 2, 3))):
        ms = [mask_u8("bn%d_s%d" % (n, s)) for s in ss if os.path.exists(os.path.join(HERE, "masks", "bn%d_s%d.r8" % (n, s)))]
        if len(ms) == 3:
            c["bn%d_indep" % n] = (lambda ms: lambda im: mask_quant(im, np.stack([thresholds(m) for m in ms], -1)))(ms)
    cls8 = MK.bayer(8); cls_vc8 = np.load(os.path.join(HERE, "masks", "vc8_s3_rank.npy")).astype(np.int32)
    cls_vc16 = np.load(os.path.join(HERE, "masks", "vc16_s11_rank.npy")).astype(np.int32)
    c["dot8_vc_t32"] = lambda im: dot_diffusion(im, cls_vc8, 32)
    c["dot16_vc_t32"] = lambda im: dot_diffusion(im, cls_vc16, 32)
    c["dot16_vc_free"] = lambda im: dot_diffusion(im, cls_vc16, 0)
    c["fs_strips8"] = lambda im: fs_tiled(im, 8, 0)               # own C = the shim's FS (no reuse): sanity
    c["fs_wave_r256"] = lambda im: fs_tiled(im, 8, 256)          # wavefront tiles, error restarted every 256 rows
    c["fs_wave_r64"] = lambda im: fs_tiled(im, 8, 64)
    c["fs_tile64"] = lambda im: fs_tiled(im, 40, 64)             # 62 x 64 tiles (compute-shader workgroup tile)
    c["bn255cfa_a1.5"] = lambda im: mask_quant(im, thresholds(mask_u8("bn255cfa_a1.5")))
    c["bn255cfa_a4"] = lambda im: mask_quant(im, thresholds(mask_u8("bn255cfa_a4")))
    c["hyb_cfa_edge"] = lambda im: hybrid_edge(im, mask_u8("bn255cfa_a4"))
    c["hyb2_cfa_edge"] = lambda im: hybrid_edge(im, mask_u8("bn255cfa_a4"), 8, 24)
    c["hyb3_cfa_edge"] = lambda im: hybrid_edge(im, mask_u8("bn255cfa_a4"), 0, 12)
    c["hyb_bn256_edge"] = lambda im: hybrid_edge(im, mask_u8("bn256_s1"))
    return c
