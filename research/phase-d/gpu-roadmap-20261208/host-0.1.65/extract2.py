#!/opt/homebrew/bin/python3.14 -I
"""extract2.py SRC OUTDIR [--inject]: colour pipeline block through the end of color_apply_inc, plus ColorParams line, verbatim.
--inject: add BENCH_MARK(n) stage marks (for the unmodified 0.1.63 source; the wip source carries them natively)."""
import re, sys, os
src, out = sys.argv[1], sys.argv[2]
inject = "--inject" in sys.argv
os.makedirs(out, exist_ok=True)
lines = open(src, encoding="utf-8").read().split("\n")
def find(pred, what):
    h = [i for i, l in enumerate(lines) if pred(l)]
    if len(h) != 1: sys.exit(f"marker {what}: {len(h)} hits")
    return h[0]
s = find(lambda l: re.match(r"^// -+ colour pipeline\s*$", l), "colour")
e = find(lambda l: l.startswith("// Full pass of one box into a caller's buffer"), "full pass")
sp = find(lambda l: l.startswith("struct ColorParams {"), "params")
blk = "\n".join(lines[s:e]) + "\n"
if inject:
    def rep(anchor, mark, pre=True):
        global blk
        if blk.count(anchor) != 1: sys.exit("anchor not unique: " + anchor)
        blk = blk.replace(anchor, ("    BENCH_MARK(%d);\n" % mark + anchor) if pre else anchor + "\n    BENCH_MARK(%d);" % mark)
    rep("    refresh_pixel_interp();\n    *rows = 0; *copied = 0;", 0)
    rep("    const int pi = __atomic_load_n(&g_pixel_interp, __ATOMIC_RELAXED);\n    bool tetra = pi == 1;", 7)
    rep("    int cur_fd = src_fd; bool src_open = true;", 1)
    rep("    dmabuf_sync(cur_fd, DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ);   // the client target is not read again by this pass", 2)
    rep("    if (used_fd) *used_fd = cur_fd;", 3)
    rep("        CopyJob cj[8];", 4)
    rep("    dmabuf_sync(k.fd, DMA_BUF_SYNC_END | DMA_BUF_SYNC_WRITE);\n    if (src_open)", 5)
    rep("    *rows = conv; *copied = cp; *fd = k.fd;", 6)
open(out + "/color_core.inc", "w").write(blk)
open(out + "/color_params.inc", "w").write(lines[sp] + "\n")
print("lines", s + 1, e, "params", sp + 1)
