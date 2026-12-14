import re,sys,time,bisect,statistics as st
D=sys.argv[1]
# isc
isc=[]
for l in open(D+'/isc.txt'):
    p=l.split()
    if len(p)==3:isc.append((float(p[0]),float(p[1]),int(p[2])))
off=st.median(w-u for u,w,_ in isc)   # wall = uptime+off
iu=[u for u,_,_ in isc]
# ge
ev=[];cur=[]
for l in open(D+'/ge.txt'):
    m=re.match(r'\[\s*([\d.]+)\]\s+(\S+)\s+(\S+)\s+(\S+)',l)
    if m: ev.append((float(m.group(1)),m.group(3),m.group(4)))
frames=[];fr=[]
for t,c,v in ev:
    fr.append((t,c,v))
    if c=='SYN_REPORT': frames.append(fr);fr=[]
gest=[];g=None
for f in frames:
    t=f[0][0]
    d={c:v for _,c,v in f}
    for _,c,v in f:
        if c=='BTN_TOUCH':
            if v=='DOWN': g=dict(t0=t,pts=[],nmax=0,pr=[],fr=[]);gest.append(g)
            elif g: g['t1']=t
    if g and 't1' not in g or (g and f[0][0]==g.get('t1')):
        n=sum(1 for _,c,_ in f if c=='SYN_MT_REPORT')
        g['nmax']=max(g['nmax'],n)
        xs=[int(v,16) for _,c,v in f if c=='ABS_MT_POSITION_X']; ys=[int(v,16) for _,c,v in f if c=='ABS_MT_POSITION_Y']
        pr=[int(v,16) for _,c,v in f if c=='ABS_MT_PRESSURE']
        if xs: g['pts'].append((t,xs[0],ys[0])); g['pr'].append(pr[0])
        g['fr'].append(t)
# shim
shim=[];orig=[]
for l in open(D+'/logcat.txt',errors='replace'):
    m=re.match(r'12-08 (\d\d):(\d\d):(\d\d)\.(\d+)\s',l)
    if not m: continue
    if 'hwcshim' not in l: continue
    w=time.mktime((2026,12,8,int(m.group(1)),int(m.group(2)),int(m.group(3)),0,0,-1))+int(m.group(4))/1000
    u=w-off
    if 'perf1 mode=' in l:
        kv=dict(re.findall(r'(\w+)=(-?\d+)',l.split('perf1')[1]))
        mm=re.search(r'mode=(0x[0-9a-f]+)',l).group(1)
        shim.append((u,mm,int(kv['gap']),int(kv['e2e']),int(kv['color']),int(kv['ioctl']),int(kv['commit']),int(kv.get('prep',0))))
    elif 'ORIGINAL' in l:
        orig.append((u,re.search(r'mode=(0x[0-9a-f]+)',l).group(1)))
ker=[]
import glob
seen=set()
for fn in sorted(glob.glob(D+'/dmesg_*.txt')):
    for l in open(fn,errors='replace'):
        m=re.match(r'\[\s*([\d.]+)\].*update image:order=(\d+),.*mode=(0x[0-9a-f]+)',l)
        if m and m.group(2) not in seen: seen.add(m.group(2)); ker.append((float(m.group(1)),m.group(3)))
ker.sort()
print('wall-uptime off',off,'isc range',iu[0],iu[-1],'shim n',len(shim),'orig',len(orig),'ker',len(ker),'ker range',ker[0][0],ker[-1][0])
print('isc sample interval median ms',1000*st.median(iu[i+1]-iu[i] for i in range(len(iu)-1)))
def isv(t):
    i=bisect.bisect_right(iu,t)-1
    return isc[i][2] if i>=0 else -1
# isc transitions
tr=[];p=None
for u,w,v in isc:
    if v!=p: tr.append((u,v));p=v
print('isc transitions',len(tr))
# gestures
print('gestures',len(gest))
for i,g in enumerate(gest):
    if 't1' not in g: g['t1']=g['t0']
    pts=g['pts'];
    if not pts: continue
    x0,y0=pts[0][1],pts[0][2]
    mx=max(((x-x0)**2+(y-y0)**2)**.5 for _,x,y in pts)
    path=sum(((pts[j+1][1]-pts[j][1])**2+(pts[j+1][2]-pts[j][2])**2)**.5 for j in range(len(pts)-1))
    tm=None
    for t,x,y in pts:
        if ((x-x0)**2+(y-y0)**2)**.5>10: tm=t;break
    fd=[b-a for a,b in zip(g['fr'],g['fr'][1:])]
    g.update(x0=x0,y0=y0,mx=mx,path=path,tm=tm,fd=fd,dur=g['t1']-g['t0'])
    g['travel']=mx

print('ISC transitions rel:',[(round(u,2),v) for u,v in tr])
import collections
rows=[]
for i,g in enumerate(gest):
    if 'mx' not in g: continue
    a,b=g['t0'],g['t1']
    sc=[s for s in shim if a<=s[0]<=b]
    ms=collections.Counter(s[1] for s in sc)
    gaps=[ (sc[j+1][0]-sc[j][0])*1000 for j in range(len(sc)-1)]
    on0=None;
    for t,v in tr:
        if v==1 and a-0.5<=t<=b+0.2: on0=t;break
    # isc state at down
    sdown=isv(a)
    first=[s for s in shim if s[0]>=a and s[1]=='0xb3']
    print('G%02d down=%.2f dur=%.2f mx=%4.0f nfr=%3d isc@down=%d on_rel=%s mv10_rel=%.3f | commits %2d (%.0f/s) %s gap med %.0f max %.0f ms col %.1f ioc %.1f first_b3=+%s'%(i,a,g['dur'],g['mx'],len(g['fr']),sdown,'%.3f'%(on0-a) if on0 else '-',(g['tm']-a) if g['tm'] else -1,len(sc),len(sc)/max(g['dur'],.01),dict(ms),st.median(gaps) if gaps else 0,max(gaps) if gaps else 0,st.median(s[4] for s in sc)/1000 if sc else 0,st.median(s[5] for s in sc)/1000 if sc else 0,'%.3f'%(first[0][0]-a) if first else '-'))
print('ker lines by time:',[(round(t,1),m) for t,m in ker])
allm=collections.Counter(s[1] for s in shim); print('all shim modes',allm); print('orig modes',collections.Counter(m for _,m in orig))
lift=[g['t1'] for g in gest]
print('isc=1 total s',sum(iu[j+1]-iu[j] for j in range(len(isc)-1) if isc[j][2]==1))
