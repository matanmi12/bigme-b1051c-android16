import sys,re,statistics as st,datetime,collections
# args: log winfile isc [tail_s]
log,win,isc=sys.argv[1:4]
w=dict(kv.split('=') for kv in open(win).read().split())
t0,t1=float(w['t0']),float(w['t1']); tck=float(w['tck']) if w['tck'] not in('','None') else 100.
year=datetime.datetime.now().year
def ep(s):
    d=datetime.datetime.strptime(f"{year} {s}","%Y %m-%d %H:%M:%S.%f"); return d.timestamp()
rows=[]
for l in open(log,errors='replace'):
    if ' perf1 ' not in l or 'hwcshim' not in l: continue
    t=ep(l[:18])
    g=lambda k:(re.search(k+r'=(-?\w+)',l) or [None,None])[1]
    rows.append(dict(t=t,mode=g('mode'),gap=int(g('gap') or 0),color=int(re.search(r'color=(\d+)',l).group(1)),ioctl=int(g('ioctl') or 0),full=g('full'),wait=re.search(r'wait=(\S+)',l).group(1),line=l))
def pct(a,p): a=sorted(a); return a[min(len(a)-1,int(len(a)*p))] if a else float('nan')
def rep(name,rs,dur):
    if not rs: print(name,'no commits'); return
    gaps=[r['gap']/1000 for r in rs if 0<r['gap']<1e6]
    modes=collections.Counter(r['mode'] for r in rs)
    print(f"{name}: commits={len(rs)} rate={len(rs)/dur:.1f}/s gap med={st.median(gaps):.0f} p10={pct(gaps,.1):.0f} p90={pct(gaps,.9):.0f} ms | color med={st.median([r['color'] for r in rs])/1000:.1f}ms ioctl med={st.median([r['ioctl'] for r in rs])/1000:.1f}ms | modes={dict(modes)} full!=0:{sum(1 for r in rs if r['full'] not in('0',None))}")
    wc=collections.Counter(r['wait'] for r in rs); print("  wait= counters:",dict(wc.most_common(6)))
dur=t1-t0
rep('DRAG',[r for r in rows if t0<=r['t']<=t1],dur)
iv=[l.split() for l in open(isc) if len(l.split())==2]
n1=sum(1 for a,b in iv if t0<=float(a)<=t1 and b=='1'); nt=sum(1 for a,b in iv if t0<=float(a)<=t1)
print(f"is_scrolling=1 fraction during drag: {n1}/{nt}")
drop=[float(a) for a,b in iv if float(a)>t0 and b=='0' and float(a)>=t1-0.5]
# first time is_scrolling==0 after last 1
last1=max([float(a) for a,b in iv if b=='1'] or [t1])
post=[r for r in rows if r['t']>t1-0.3 and r['t']<last1+3]
print(f"last is_scrolling=1 sample at +{last1-t1:.2f}s after gesture end; commits after gesture end ({len(post)}):",[(round(r['t']-t1,2),r['mode']) for r in post][:20])
tail=[r for r in rows if t1<r['t']<=t1+2.5]
print("commits in 2.5s after end:",[(round(r['t']-t1,2),r['mode'],r['full']) for r in tail][:25])
cc=(int(w['comp1'])-int(w['comp0']))/tck/dur; sc=(int(w['sf1'])-int(w['sf0']))/tck/dur
print(f"CPU cores during drag ({dur:.1f}s): composer={cc:.2f} surfaceflinger={sc:.2f}")
th=[l for l in open(log,errors='replace') if 'threshold=' in l and ep(l[:18])>=t0 and ep(l[:18])<=t1]
cur=[int(re.search(r'cur=(\d+)',l).group(1)) for l in th]
print(f"vendor clean counter lines={len(th)} ({len(th)/dur:.1f}/s), cur max={max(cur) if cur else None}, resets(cur drop)={sum(1 for a,b in zip(cur,cur[1:]) if b<a)}")
