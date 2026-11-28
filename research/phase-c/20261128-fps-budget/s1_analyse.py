import re,glob,os,statistics as st,collections
FIELDS=["gap","e2e","p2pi","pi","cmp","cpy","fence","pi2c","knobs","cls","ctpick","lock","prep","color","post","ioctl","commit","vs"]
CNT={"cmp","cpy","fence","vs","color"}
def parse(line):
    d={}
    for m in re.finditer(r"(\w+)=(-?[\d.]+)/(-?[\d.]+)(?:\((\d+)(?:,(\d+))?\))?",line):
        k=m.group(1); d[k]=(float(m.group(2)),float(m.group(3)),m.group(4),m.group(5))
    return d
def cond(f):
    b=os.path.basename(f)[3:-len("_hwcshim.log")]
    return re.sub(r"_r\d+$","",b)
groups=collections.OrderedDict()
order=["B1_178","B1_179","B2_180","C1","C2","C3","C4","C5"]
files=sorted(glob.glob("s1_*_hwcshim.log"))
files=[f for f in files if "perf2" not in f]
files.sort(key=lambda f:(next((i for i,o in enumerate(order) if cond(f).startswith(o)),99),cond(f),f))
for f in files: groups.setdefault(cond(f),[]).append(f)
print("%-18s %5s %5s"%("cond","lines","rnds"),"cpu(composer ms/round, sf ms/round)")
for c,fs in groups.items():
    rows=[]
    for f in fs:
        for l in open(f,errors="replace"):
            if "perf n=60" in l: rows.append(parse(l))
    cpu=[];
    for f in fs:
        s=f.replace("_hwcshim.log","_stats.txt")
        if os.path.exists(s):
            t=open(s).read(); cpu.append((int(re.search(r"composer_cpu_ms=(\d+)",t).group(1)),int(re.search(r"sf_cpu_ms=(\d+)",t).group(1)),int(re.search(r"wall_ms=(\d+)",t).group(1))))
    out=[]
    for k in FIELDS:
        a=[r[k][0] for r in rows if k in r]; m=[r[k][1] for r in rows if k in r]
        if not a: continue
        s=f"{k}={st.mean(a):.0f}/{max(m):.0f}"
        if k in CNT:
            s+=f"(cnt={sum(int(r[k][2] or 0) for r in rows if k in r)}"
            if k in("cmp","cpy"): s+=f",maxn={max(int(r[k][3] or 0) for r in rows if k in r)}"
            s+=")"
        out.append(s)
    gap=[r['gap'][0] for r in rows if 'gap' in r]
    cps=1e6/st.mean(gap) if gap else 0
    dropped=sum(int(x) for f in fs for x in re.findall(r"dropped=(\d+)",open(f,errors="replace").read()))
    print(f"\n{c}: lines={len(rows)} rounds={len(fs)} commits/s(1e6/mean gap)={cps:.1f} dropped_sum={dropped}")
    print("  composer_cpu_ms per round:",[x[0] for x in cpu]," sf_cpu_ms per round:",[x[1] for x in cpu]," wall_ms:",[x[2] for x in cpu])
    print("  "+" ".join(out))
# perf=2
p2="s1_B3_178_perf2_hwcshim.log"
if os.path.exists(p2):
    rows=[]
    for l in open(p2,errors="replace"):
        if "perf1 " in l:
            rows.append({m.group(1):(float(m.group(2)),float(m.group(2)),None,None) for m in re.finditer(r"(\w+)=(-?\d+)",l)})
    print("\nperf1 lines:",len(rows))
    def q(v,p): s=sorted(v); return s[min(len(s)-1,int(p*len(s)))]
    for k in ["gap","e2e","color","ioctl","p2pi","pi","pi2c"]:
        v=[r[k][0] for r in rows if k in r]
        if v: print(f"{k:6s} n={len(v)} median={st.median(v):.0f} p90={q(v,.9):.0f} max={max(v):.0f} us")
    g=[r['gap'][0]/1000 for r in rows if 'gap' in r]
    h=collections.Counter(min(int(x//5),12) for x in g)
    for b in range(13): print(f"gap {b*5:2d}-{b*5+5 if b<12 else 'inf'} ms: {h[b]}" if b<12 else f"gap >=60 ms: {h[b]}")
