import re,sys,statistics as st
R=sys.argv[1]
def pct(a,p): a=sorted(a); return a[min(len(a)-1,int(p*len(a)))]
for n in sys.argv[2:]:
    w=dict(kv.split('=') for kv in open(f'{R}/{n}.win').read().split())
    t0=float(w['t0']);t1=float(w['t1'])
    import datetime,time
    rows=[]
    for l in open(f'{R}/{n}.log',errors='ignore'):
        if ' perf1 mode=' not in l: continue
        m=re.match(r'(\d+)-(\d+) (\d+):(\d+):(\d+)\.(\d+)',l)
        ts=time.mktime((2026,int(m[1]),int(m[2]),int(m[3]),int(m[4]),int(m[5]),0,0,-1))+int(m[6])/1000
        if not(t0-0.5<=ts<=t1+0.5): continue
        d=dict(re.findall(r'(\w+)=([-\w.]+)',l)); 
        rows.append((d['mode'],int(d['gap']),int(re.match(r'\d+',d['color'])[0]),int(d['ioctl']),int(d['commit'])))
    dur=t1-t0
    print(n,'commits',len(rows),'per s %.1f'%(len(rows)/dur),'cpu cores comp %.2f sf %.2f'%((int(w['comp1'])-int(w['comp0']))/dur/100,(int(w['sf1'])-int(w['sf0']))/dur/100))
    for md in sorted(set(r[0] for r in rows)):
        s=[r for r in rows if r[0]==md]
        for i,nm in ((1,'gap'),(2,'color'),(3,'ioctl'),(4,'commit')):
            a=[r[i] for r in s]; print('  ',md,nm,'n=%d med=%d p10=%d p90=%d max=%d'%(len(a),st.median(a),pct(a,.1),pct(a,.9),max(a)))
