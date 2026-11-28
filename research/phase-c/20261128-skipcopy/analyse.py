import re,glob,statistics as st,collections,sys,struct
def ts(l):
    m=re.match(r"\d+-\d+ (\d+):(\d+):(\d+)\.(\d+)",l); return int(m[1])*3600+int(m[2])*60+int(m[3])+int(m[4])/1000
def q(v,p): v=sorted(v); return v[min(len(v)-1,int(p*len(v)))]
rows=collections.OrderedDict()
for f in sorted(glob.glob("drag_*_stats.txt"))+sorted(glob.glob("idle_*_stats.txt")):
    L=f[:-10]; kind,M,sc=L.split("_")[:3]
    t=open(f).read()
    if "wall_ms" not in t: continue
    wall=int(re.search(r"wall_ms=(\d+)",t)[1]); c=int(re.search(r"composer_cpu_ms=(\d+)",t)[1]); s=int(re.search(r"sf_cpu_ms=(\d+)",t)[1])
    lines=open(L+"_hwcshim.log",errors="replace").read().splitlines()
    cm=[ts(l) for l in lines if "REWRITTEN" in l]
    gaps=[(b-a)*1000 for a,b in zip(cm,cm[1:]) if b-a<0.3]
    perf=[l for l in lines if "perf n=60" in l]
    col=[int(re.search(r"color=(\d+)/",l)[1]) for l in perf if re.search(r"color=(\d+)/",l)]
    pg=[int(re.search(r" gap=(\d+)/",l)[1]) for l in perf]; pg=[x for x in pg if x<100000]
    cnt=[tuple(map(int,re.search(r"skipcopy=(\d+)/(\d+)/(\d+) kill=(\d+)",l).groups())) for l in perf if "skipcopy=" in l]
    r=dict(wall=wall/1000,comp=c/wall,sf=s/wall,commits=len(cm),cps=(1e6/st.mean(pg) if pg else 0),gmed=st.median(pg)/1000 if pg else 0,g90=q(pg,.9)/1000 if pg else 0,
      col=st.mean(col)/1000 if col else 0,nl=len(pg),pgap=st.mean(pg)/1000 if pg else 0,cnt=cnt[-1] if cnt else None,kill=any(x[3] for x in cnt))
    rows.setdefault((kind,M,sc),[]).append(r)
print("kind mode sc | n | comp_cores sf_cores commits/s gap_med gap_p90 colour_ms perfgap_ms | final counters S/P/D kill")
for k,v in rows.items():
    m=lambda x:st.median(r[x] for r in v)
    print(*k,"|",len(v),"|","%.2f %.2f %.1f %.1f %.1f %.1f %.1f"%(m("comp"),m("sf"),m("cps"),m("gmed"),m("g90"),m("col"),m("pgap")),"|",[r["cnt"] for r in v][-1],any(r["kill"] for r in v))
print("per round comp cores:")
for k,v in rows.items(): print(k,["%.2f"%r["comp"] for r in v],["%.1f"%r["cps"] for r in v])
# screencap compare
def rd(p):
    d=open(p,"rb").read(); w,h,fmt=struct.unpack("<III",d[:12]); return w,h,d[12:]
for a in sorted(glob.glob("drag_*_a.raw")):
    b=a.replace("_a.raw","_b.raw"); w,h,x=rd(a); _,_,y=rd(b)
    n=w*h; diff=0; big=0; blk=0; tot=0
    step=4  # sample every pixel row-wise, stride 1 over bytes of R
    for i in range(0,len(x)-3,16*4 if False else 4*7):
        dd=abs(x[i]-y[i]); tot+=1
        if dd>0: diff+=1
        if dd>48: big+=1
        if x[i]<8: blk+=1
    print(a[:-6],"sampled",tot,"diff>0 %.3f%%"%(100*diff/tot),"diff>48 %.3f%%"%(100*big/tot),"dark(a) %.1f%%"%(100*blk/tot),"identical" if x==y else "")
