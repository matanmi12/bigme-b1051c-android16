"""Threshold masks of our own authorship: Bayer, void-and-cluster blue noise (Ulichney 1993), dot-diffusion class matrices.
CLI: python3.14 -I masks.py   -> writes masks/*.npy (+ .r8 raw bytes) and prints generation times."""
import os, sys, time
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))


def bayer(n):
    m = np.zeros((1, 1), np.int64)
    while m.shape[0] < n:
        m = np.block([[4 * m, 4 * m + 2], [4 * m + 3, 4 * m + 1]])
    return m  # ranks 0..n*n-1


def void_cluster(n, sigma=1.5, seed=1, init_frac=0.1, kernel=None):
    """Rank matrix 0..n*n-1 (tileable, toroidal Gaussian energy). Our implementation of the published algorithm."""
    rng = np.random.default_rng(seed)
    N = n * n
    d = np.minimum(np.arange(n), n - np.arange(n)).astype(float)
    k1 = np.exp(-(d[:, None] ** 2 + d[None, :] ** 2) / (2 * sigma ** 2)) if kernel is None else kernel
    k1[k1 < 1e-7] = 0
    K = np.tile(k1, (2, 2))                                # K[n-y+i, n-x+j] = k1 centred at (y,x)
    pat = np.zeros((n, n), bool)
    en = np.zeros((n, n))

    def add(y, x, s):
        en[...] += s * K[n - y:2 * n - y, n - x:2 * n - x]

    def tight():   # most clustered 1
        e = np.where(pat, en, -np.inf); return np.unravel_index(np.argmax(e), e.shape)

    def void():    # largest void (lowest energy among 0s)
        e = np.where(~pat, en, np.inf); return np.unravel_index(np.argmin(e), e.shape)
    ones = int(N * init_frac)
    for i in rng.choice(N, ones, replace=False):
        y, x = divmod(int(i), n); pat[y, x] = True; add(y, x, 1)
    for _ in range(10 * N):                                  # relax the initial pattern
        c = tight(); pat[c] = False; add(c[0], c[1], -1)
        v = void()
        if v == c:
            pat[c] = True; add(c[0], c[1], 1); break
        pat[v] = True; add(v[0], v[1], 1)
    rank = np.zeros((n, n), np.int64)
    p0, en0 = pat.copy(), en.copy()
    for r in range(ones - 1, -1, -1):                        # phase 1
        c = tight(); rank[c] = r; pat[c] = False; add(c[0], c[1], -1)
    pat, en = p0.copy(), en0.copy()
    for r in range(ones, N):                                 # phases 2+3: the zero with the lowest ones-energy (= tightest zero cluster late on)
        v = void(); rank[v] = r; pat[v] = True; add(v[0], v[1], 1)
    return rank


def cfa_kernel(n, sigma=1.5, sigma_sub=2.6, a=1.5):
    """Energy kernel for a CFA-aware mask (n multiple of 3). The panel shows channel (y - x) mod 3 at pixel (x, y); a threshold at
    (x, y) is only used for that channel. Besides the usual full-lattice Gaussian, ones that sit on the SAME sub-lattice repel with a
    wider Gaussian (sigma * sqrt 3), so every channel's sub-lattice is blue noise as well as the union."""
    assert n % 3 == 0
    sg = np.arange(n); dd = np.minimum(sg, n - sg).astype(float)
    sy, sx = np.meshgrid(sg, sg, indexing="ij")
    same = ((sy - sx) % 3 == 0)
    r2 = dd[:, None] ** 2 + dd[None, :] ** 2
    return np.exp(-r2 / (2 * sigma ** 2)) + a * same * np.exp(-r2 / (2 * sigma_sub ** 2))


def to_u8(rank):
    return ((rank * 256) // rank.size).astype(np.uint8)       # uniform: every value exactly size/256 times


def dot_class_knuthlike():
    """8x8 class matrix of our own design: a void-and-cluster style spiral order is not required by dot diffusion; we use the
    8x8 V&C ranks (tileable) and let evaluate.py compare it with the Bayer ranks as class matrices."""
    return void_cluster(8, sigma=1.2, seed=3, init_frac=0.15)


if __name__ == "__main__":
    od = os.path.join(HERE, "masks"); os.makedirs(od, exist_ok=True)
    for n, seeds in ((8, (3,)), (16, (11,)), (64, (1, 2, 3)), (256, (1,))):
        for s in seeds:
            t = time.time(); r = void_cluster(n, seed=s); dt = time.time() - t
            assert sorted(r.ravel()) == list(range(n * n))
            np.save(os.path.join(od, "vc%d_s%d_rank.npy" % (n, s)), r.astype(np.uint16))
            u = to_u8(r); u.tofile(os.path.join(od, "bn%d_s%d.r8" % (n, s)))
            print("void-cluster n=%d seed=%d: %.1f s" % (n, s, dt), flush=True)
