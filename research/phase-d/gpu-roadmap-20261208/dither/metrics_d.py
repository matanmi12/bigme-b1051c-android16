"""Metrics for dither candidates (host). HVS: 300 ppi at ~35 cm = 72 px/degree. CFA model: the Kaleido panel shows ONE channel per
pixel (period-3 diagonal stripes, rows [0,2,1],[1,0,2],[2,1,0]; research/phase-d/color/KERNEL-DITHER.md), so the colour a viewer sees is the
normalised local average of each channel over the pixels that carry it (Gaussian sigma 1.2 px)."""
import numpy as np
from scipy import fft as sfft
from scipy.ndimage import gaussian_filter, uniform_filter, binary_dilation, binary_erosion

PPD = 72.0
CFA = np.array([[0, 2, 1], [1, 0, 2], [2, 1, 0]])


def cfa_index(h, w):
    return CFA[np.arange(h)[:, None] % 3, np.arange(w)[None, :] % 3]


def cfa_recon(img, sigma=1.2):
    img = img.astype(np.float32); idx = cfa_index(*img.shape[:2]); out = np.empty_like(img)
    for c in range(3):
        m = (idx == c).astype(np.float32)
        out[..., c] = gaussian_filter(m * img[..., c], sigma, mode="reflect") / gaussian_filter(m, sigma, mode="reflect")
    return out


def srgb_to_lab(rgb):
    c = rgb.astype(np.float32) / 255.0
    lin = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4).astype(np.float32)
    M = np.array([[0.4124, 0.3576, 0.1805], [0.2126, 0.7152, 0.0722], [0.0193, 0.1192, 0.9505]], np.float32)
    xyz = lin @ M.T / np.array([0.95047, 1.0, 1.08883], np.float32)
    f = np.where(xyz > 0.008856, np.cbrt(xyz), 7.787 * xyz + 16 / 116).astype(np.float32)
    return np.stack([116 * f[..., 1] - 16, 500 * (f[..., 0] - f[..., 1]), 200 * (f[..., 1] - f[..., 2])], -1)


def _freq(h, w):
    fy = sfft.fftfreq(h)[:, None]; fx = sfft.rfftfreq(w)[None, :]
    return np.hypot(fy, fx) * PPD          # cycles per degree


def csf_lum(f):
    """Mannos-Sakrison, plateau below its peak (8 cpd), normalised to 1 at the peak."""
    a = lambda x: 2.6 * (0.0192 + 0.114 * x) * np.exp(-(0.114 * x) ** 1.1)
    fp = 8.0
    return np.where(f < fp, 1.0, a(f) / a(fp))


def csf_chroma(f):
    return np.exp(-(f / 4.0) ** 2)


_filt = {}


def hvs_filter(lab_err):
    h, w = lab_err.shape[:2]
    if (h, w) not in _filt:
        f = _freq(h, w); _filt[(h, w)] = (csf_lum(f).astype(np.float32), csf_chroma(f).astype(np.float32))
    hl, hc = _filt[(h, w)]
    out = np.empty_like(lab_err)
    for k in range(3):
        F = sfft.rfft2(lab_err[..., k], workers=4)
        out[..., k] = sfft.irfft2(F * (hl if k == 0 else hc), s=(h, w), workers=4)
    return out


def hvs_error(ref_lab, out_lab):
    e = hvs_filter(out_lab - ref_lab)
    return float(np.sqrt((e[..., 0] ** 2).mean())), float(np.sqrt((e[..., 1] ** 2 + e[..., 2] ** 2).mean()))


def flat_mask(ref, k=7):
    r = ref.astype(np.int16)
    from scipy.ndimage import maximum_filter, minimum_filter
    d = (maximum_filter(r, size=(k, k, 1)) - minimum_filter(r, size=(k, k, 1))).max(-1)
    return binary_erosion(d == 0, iterations=10)


def flat_tone(ref_lab, out_lab, mask):
    """HVS-scale (sigma 8 px) mean colour difference over flat reference regions: tone accuracy. returns (mean dE, signed dL)."""
    if mask.sum() < 5000: return None, None
    d = gaussian_filter(out_lab - ref_lab, (8, 8, 0), mode="reflect")[mask]
    return float(np.sqrt((d ** 2).sum(-1)).mean()), float(d[:, 0].mean())


def edge_band(ref, dil=3):
    y = (54 * ref[..., 0].astype(np.int32) + 183 * ref[..., 1].astype(np.int32) + 19 * ref[..., 2].astype(np.int32) + 128) >> 8
    gy, gx = np.abs(np.diff(y, axis=0, prepend=y[:1])), np.abs(np.diff(y, axis=1, prepend=y[:, :1]))
    e = (gx + gy) > 40
    return binary_dilation(e, iterations=dil), e


def edge_metrics(ref, out, ref_rec_lab, out_rec_lab, band):
    """(RMS dL* in the edge band at pixel resolution, edge slope ratio out/ref)."""
    rl, ol = srgb_to_lab(ref)[..., 0], srgb_to_lab(out)[..., 0]
    rms = float(np.sqrt(((rl - ol)[band] ** 2).mean()))
    def g(L):
        gy, gx = np.gradient(L); return np.hypot(gx, gy)[band].mean()
    return rms, float(g(out_rec_lab[..., 0]) / max(g(ref_rec_lab[..., 0]), 1e-6))


def raps(patch, nb=48):
    """radially averaged power spectrum of a [h,w] patch (cyc/px), anisotropy over 12 sectors in the main annulus."""
    p = patch.astype(np.float64) - patch.mean()
    h, w = p.shape
    p = p * np.hanning(h)[:, None] * np.hanning(w)[None, :]
    P = np.abs(np.fft.fftshift(np.fft.fft2(p))) ** 2
    fy = np.fft.fftshift(np.fft.fftfreq(h))[:, None]; fx = np.fft.fftshift(np.fft.fftfreq(w))[None, :]
    r = np.hypot(fy, fx); th = np.arctan2(fy, fx) % np.pi
    bins = np.minimum((r / 0.5 * nb).astype(int), nb)
    keep = r < 0.5
    rad = np.bincount(bins[keep], P[keep], nb) / np.maximum(np.bincount(bins[keep], minlength=nb), 1)
    return rad, r, th, P


def bn_stats(patch, frac):
    """lf = share of non-DC power below 0.5 * principal frequency sqrt(min(f,1-f)); aniso = std/mean of the 12 angular sector powers
    in the annulus 0.7-1.4 x principal frequency (0 = isotropic); peak = radius (cyc/px) of the strongest annulus bin."""
    rad, r, th, P = raps(patch)
    fp = np.sqrt(min(frac, 1 - frac))
    tot = P[(r > 0.004) & (r < 0.5)].sum()
    lf = P[(r > 0.004) & (r < 0.5 * fp)].sum() / tot
    ann = (r > 0.7 * fp) & (r < 1.4 * fp)
    sec = np.minimum((th / np.pi * 12).astype(int), 11)
    sp = np.array([P[ann & (sec == s)].mean() if (ann & (sec == s)).any() else np.nan for s in range(12)])
    an = float(np.nanstd(sp) / np.nanmean(sp))
    peak = (np.argmax(rad[2:]) + 2 + 0.5) / len(rad) * 0.5
    return float(lf), an, float(peak)
