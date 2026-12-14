import re,sys,time,statistics as st,collections
R=sys.argv[1]
def pct(a,p): a=sorted(a); return a[min(len(a)-1,int(p*len(a)))] if a else 0
def tsof(l):
    m=re.match(r'(\d+)-(\d+) (\d+):(\d+):(\d+)\.(\d+)',l)
    return time.mktime((2026,int(m[1]),int(m[2]),int(m[3]),int(m[4]),int(m[5]),0,0,-1))+int(m[6])/1000
def S(a): return 'n=%d med=%.1f p10=%.1f p90=%.1f max=%.1f'%(len(a),st.median(a)/1000,pct(a,.1)/1000,pct(a,.9)/1000,max(a)/1000) if a else 'n=0'
for n in sys.argv[2:]:
    w=dict(kv.split('=') for kv in open(f'{R}/{n}.win').read().split())
    t0=float(w['t0']);t1=float(w['t1']);dur=t1-t0
    rows=[];lastlive=None;seq=[]
    for l in open(f'{R}/{n}.log',errors='ignore'):
        if ' perf1-live ' in l:
            m=re.search(r'path=(\S+)',l); lastlive=(m[1],int(re.search(r'draw_us=(\d+)',l)[1]),int(re.search(r'buf=(-?\d+)',l)[1]));continue
        if ' perf1 mode=' not in l: continue
        ts=tsof(l); d=dict(re.findall(r'(\w+)=([-\w./()]+)',l))
        path,dr,buf=lastlive if lastlive else ('none',0,-1); lastlive=None
        r=dict(ts=ts,mode=d['mode'],path=path,draw=dr,buf=buf,gap=int(d['gap']),color=int(re.match(r'\d+',d['color'])[0]),ioctl=int(d['ioctl']),commit=int(d['commit']))
        seq.append(r)
        if t0-0.5<=ts<=t1+0.5: rows.append(r)
    print('==',n,'window commits',len(rows),'%.1f/s'%(len(rows)/dur),'comp %.2f cores sf %.2f cores'%((int(w['comp1'])-int(w['comp0']))/dur/100,(int(w['sf1'])-int(w['sf0']))/dur/100),'dur %.1fs'%dur)
    allp=collections.Counter(r['path'] for r in seq); print(' all commits in log by path:',dict(allp), ' by mode:',dict(collections.Counter(r['mode'] for r in seq)))
    for md in sorted(set(r['mode'] for r in rows)):
        for pa in sorted(set(r['path'] for r in rows if r['mode']==md)):
            s=[r for r in rows if r['mode']==md and r['path']==pa]
            print(' window mode',md,'path',pa,'n=%d'%len(s))
            for k in ('color','commit','ioctl','gap'): print('    ',k,'ms',S([r[k] for r in s]))
            if pa=='gpu-live': print('     gpu draw ms',S([r['draw'] for r in s]))
    g=[r['gap'] for r in rows if r['mode']=='0xb2']
    # gaps within drag
    open(f'{R}/{n}.seq','w').write('\n'.join('%.3f %s %s buf=%d color=%d ioctl=%d commit=%d gap=%d'%(r['ts'],r['mode'],r['path'],r['buf'],r['color'],r['ioctl'],r['commit'],r['gap']) for r in seq))
