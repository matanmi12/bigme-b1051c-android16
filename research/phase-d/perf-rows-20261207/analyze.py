#!/usr/bin/env python3
"""Fit colour_us = a + b*rows from hwcshim perf1 lines (stdlib only).

usage: analyze.py [--y color|ts_scan_us|ts_conv_us|ts_cpy_us|ioctl|commit] [--gap-us 100000] [--skip-after-gap 2]
                  [--edges 0,50,200,500,1000,2000] FILE...
Dropped: GC16 / INIT / CLEAN commits (mode 4, 1, 176), full passes (full=1), retetra commits (rt>=0 or rtstate!=none),
commits without a colour pass (cstate != ok), and the commit with a gap > --gap-us plus the next --skip-after-gap ones.
Groups: file label (name without .log) x mode x nt x text. Prints a, b (us per changed row), R^2, n and bucket medians.
"""
import argparse, re, statistics, sys, os
from collections import defaultdict

KV = re.compile(r'(\w+)=(\S+)')
FULL_MODES = {4, 1, 176}

def parse(path):
    rows = []
    for line in open(path, errors='replace'):
        if 'perf1 ' not in line: continue
        d = {k: v for k, v in KV.findall(line.split('perf1 ', 1)[1])}
        try:
            c = re.match(r'(\d+)', d['color']).group(1)   # "color=NNN(1)" -> NNN
            rows.append(dict(mode=int(d['mode'], 16), gap=int(d['gap']), color=int(c), rows=int(d['rows']),
                             cstate=d['cstate'], nt=int(d['nt']), full=int(d['full']), text=int(d['text']),
                             rt=int(d['rt']), rtstate=d['rtstate'], ioctl=int(d['ioctl']), commit=int(d['commit']),
                             ts_scan_us=int(d['ts_scan_us']), ts_conv_us=int(d['ts_conv_us']), ts_cpy_us=int(d['ts_cpy_us'])))
        except (KeyError, AttributeError, ValueError):
            continue   # an old-format line (no rows=) or a cut line
    return rows

def ols(xs, ys):
    n = len(xs); mx = sum(xs) / n; my = sum(ys) / n
    sxx = sum((x - mx) ** 2 for x in xs); sxy = sum((x - mx) * (y - my) for x, y in zip(xs, ys))
    syy = sum((y - my) ** 2 for y in ys)
    if n < 3 or sxx == 0: return my, 0.0, 0.0
    b = sxy / sxx; a = my - b * mx
    return a, b, (sxy * sxy / (sxx * syy) if syy else 1.0)

def main():
    ap = argparse.ArgumentParser(); ap.add_argument('files', nargs='+')
    ap.add_argument('--y', default='color'); ap.add_argument('--gap-us', type=int, default=100000)
    ap.add_argument('--skip-after-gap', type=int, default=2); ap.add_argument('--pool', action='store_true', help='one group per mode/threads/text over all files (fix 2026-12-07)'); ap.add_argument('--edges', default='0,50,200,500,1000,2000')
    a = ap.parse_args(); edges = [int(e) for e in a.edges.split(',')]
    groups = defaultdict(list); dropped = defaultdict(int)
    for f in a.files:
        label = 'ALL' if a.pool else os.path.basename(f).rsplit('.', 1)[0]; skip = 0
        for r in parse(f):
            if r['gap'] > a.gap_us: skip = a.skip_after_gap + 1
            if skip: skip -= 1; dropped['after-gap'] += 1; continue
            if r['mode'] in FULL_MODES: dropped['gc16/full mode'] += 1; continue
            if r['full']: dropped['full pass'] += 1; continue
            if r['rt'] >= 0 or r['rtstate'] != 'none': dropped['retetra'] += 1; continue
            if r['cstate'] != 'ok': dropped['no colour pass'] += 1; continue
            groups[(label, hex(r['mode']), r['nt'], r['text'])].append(r)
    print('dropped:', dict(dropped) or 'none')
    for key in sorted(groups):
        g = groups[key]; xs = [r['rows'] for r in g]; ys = [r[a.y] for r in g]
        a0, b, r2 = ols(xs, ys)
        print(f"\n{key[0]} mode={key[1]} threads={key[2]} text={key[3]}  y={a.y}_us  n={len(g)}  rows min/med/max={min(xs)}/{int(statistics.median(xs))}/{max(xs)}")
        print(f"  OLS: y = {a0:.0f} + {b:.2f} * rows   R^2={r2:.3f}   (a = fixed cost us, b = us per changed row)")
        def pct(v, p): v = sorted(v); return v[min(len(v) - 1, int(p * len(v)))]
        n = len(g); m = lambda k: sum(r[k] for r in g) / n
        io = [r['ioctl'] for r in g]; co = [r['color'] for r in g]; cm = [r['commit'] for r in g]
        print(f"  mean per commit (thread-summed us): ts_scan={m('ts_scan_us'):.0f} ts_conv={m('ts_conv_us'):.0f} ts_cpy={m('ts_cpy_us'):.0f} | mean color(wall)={m('color'):.0f} commit={m('commit'):.0f} ioctl={m('ioctl'):.0f}")
        print(f"  ioctl us p10/p50/p90/max = {pct(io,.1)}/{pct(io,.5)}/{pct(io,.9)}/{max(io)}   color p50/p90 = {pct(co,.5)}/{pct(co,.9)}   commit p50/p90 = {pct(cm,.5)}/{pct(cm,.9)}")
        for lo, hi in zip(edges, edges[1:] + [10 ** 9]):
            ys_b = [y for x, y in zip(xs, ys) if lo <= x < hi]
            if ys_b: print(f"  rows {lo:>4}-{hi if hi < 10**9 else 'max':<5} n={len(ys_b):<4} median={statistics.median(ys_b):.0f}us")
if __name__ == '__main__': main()
