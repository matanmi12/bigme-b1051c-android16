#!/usr/bin/env python3
"""List every system-property string reference in the annotated HWC disassembly
(research/phase-d/pen/hwc/ann/ALL_hwcomposer.ann) with the enclosing function.
Usage: python3 -I propsites.py [ann-file]"""
import re, sys
ann = sys.argv[1] if len(sys.argv) > 1 else "~/Desktop/Bigme/research/phase-d/pen/hwc/ann/ALL_hwcomposer.ann"
fn = None
pat = re.compile(r'^\s+([0-9a-f]+):.*// "((?:vendor|persist|ro|sys|debug)\.[A-Za-z0-9_.@-]+)"')
hdr = re.compile(r'^==== (.*?)\s+\[(0x[0-9a-f]+)-(0x[0-9a-f]+)\] ====')
rows = []
for line in open(ann, errors="replace"):
    m = hdr.match(line)
    if m: fn = m.group(1)[:90]; continue
    m = pat.match(line)
    if m: rows.append((m.group(2), m.group(1), fn))
rows.sort()
for p, a, f in rows:
    print(f"{p}\t0x{a.lstrip('0')}\t{f}")
