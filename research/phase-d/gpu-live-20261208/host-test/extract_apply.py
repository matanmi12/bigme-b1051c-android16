#!/opt/homebrew/bin/python3.14 -I
"""Extract the REAL cache / pass block of hwcshim.cpp that the host state test compiles: from '// dma-buf mappings, cached per buffer'
up to (excluding) '// Full pass of one box into a caller's buffer' = map_dmabuf .. color_apply_inc incl. lv_invalidate_cpu_caches. The shim's own
worker pool (pthread based) is cut out and replaced by the harness' thread stand-in (same pool_run contract)."""
import sys, re
SRC = sys.argv[1]
lines = open(SRC).read().split('\n')
def find(pref):
    h = [i for i, l in enumerate(lines) if l.startswith(pref)]
    assert len(h) == 1, (pref, h)
    return h[0]
a = find("// dma-buf mappings, cached per buffer")
b = find("// Full pass of one box into a caller's buffer")
blk = lines[a:b]
# cut the pool
p0 = next(i for i, l in enumerate(blk) if l.startswith("// Persistent worker pool"))
p1 = next(i for i, l in enumerate(blk) if l.startswith("static void color_rows_job"))
blk = blk[:p0] + blk[p1:]
open(sys.argv[2], 'w').write('\n'.join(blk) + '\n')
print("apply block: source lines %d-%d, pool cut %d lines" % (a + 1, b, p1 - p0))
