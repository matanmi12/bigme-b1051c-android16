import sys,re,statistics as st,collections
def f(a): a=sorted(a); return "%d/%d/%d"%(sum(a)/len(a),a[len(a)//2],a[-1]) if a else "-"
for n in sys.argv[2:]:
    L=[l for l in open(sys.argv[1]+'/'+n+'.log',errors='replace') if 'hwcshim' in l]
    G=[l for l in L if 'perf1-gpu' in l]; P=[l for l in L if ' perf1 ' in l]
    d=collections.defaultdict(list)
    for l in G:
        for k in ('handoff','setup','call','wait','wake'): d[k].append(int(re.search(k+r'_us=(\d+)',l).group(1)))
        m=re.search(r'rep_us=([\d/]+)',l).group(1).split('/'); d['rep1'].append(int(m[0])); d['rep23'].extend(int(x) for x in m[1:])
        d['tot'].append(sum(d[k][-1] for k in ('handoff','setup','call','wait','wake')))
        d['cpu'].append(re.search(r'cpu=(\d+/\d+)',l).group(1))
    col=[int(re.search(r'color=(\d+)',l).group(1))/1000 for l in P]; gaps=[int(re.search(r'gap=(\d+)',l).group(1))/1000 for l in P if int(re.search(r'gap=(\d+)',l).group(1))<1e6]
    print(f"{n}: gpuframes={len(G)} (mean/p50/max us) handoff {f(d['handoff'])} setup {f(d['setup'])} call {f(d['call'])} wait {f(d['wait'])} wake {f(d['wake'])} | total {f(d['tot'])} | rep1 {f(d['rep1'])} rep2+ {f(d['rep23'])}")
    c=collections.Counter(x.split('/')[1] for x in d['cpu']); print("   GPU thread end CPU:",dict(c.most_common(6)),"| CPU colour pass median %.1f ms, commit gap median %.0f ms n=%d"%(st.median(col),st.median(gaps),len(P)))
