import re,sys,time,statistics as st,collections
R='~/Desktop/Bigme/research/phase-d/lab8-20261208/runs/20261208-101305-gpulive3'
def pct(a,p):
    a=sorted(a); return a[min(len(a)-1,int(p*len(a)))] if a else 0
def tsof(l):
    m=re.match(r'(\d+)-(\d+) (\d+):(\d+):(\d+)\.(\d+)',l)
    return time.mktime((2026,int(m[1]),int(m[2]),int(m[3]),int(m[4]),int(m[5]),0,0,-1))+int(m[6])/1000
def load(n):
    w=dict(kv.split('=') for kv in open(f'{R}/{n}.win').read().split())
    t0=float(w['t0']);t1=float(w['t1'])
    rows=[];lv=None
    for l in open(f'{R}/{n}.log',errors='ignore'):
        if ' perf1-live ' in l:
            lv=dict(re.findall(r'(\w+)=([-\w./()]+)',l));continue
        if ' perf1 mode=' not in l: continue
        ts=tsof(l); d=dict(re.findall(r'(\w+)=([-\w./()]+)',l))
        r={k:(int(re.match(r'-?\d+',v)[0]) if re.match(r'-?\d+',v) else 0) for k,v in d.items() if k in('gap','e2e','p2pi','pi','pi2c','knobs','cls','ctpick','lock','prep','color','post','ioctl','commit','rows','copied','full','nt')}
        r['ts']=ts; r['mode']=d['mode']
        if lv: r['path']=lv['path']; r['draw']=int(lv['draw_us']); r['wrap']=int(lv['wrap_us']); r['retries']=int(lv['retries']); r['live_total']=int(lv['live_total_us']); r['buf']=int(lv['buf'])
        else: r['path']='cpu'
        lv=None
        rows.append(r)
    sel=[r for r in rows if t0-0.2<=r['ts']<=t1+0.3]
    return sel,t1-t0,w
def S(a): return 'med %.1f p90 %.1f (n=%d)'%(st.median(a)/1000,pct(a,.9)/1000,len(a)) if a else '-'
for n in sys.argv[1:]:
    sel,dur,w=load(n)
    sel=[r for r in sel if r['mode']=='0xb2']
    print('==',n,'0xb2 commits',len(sel),'%.1f/s'%(len(sel)/dur))
    for k in ('gap','knobs','cls','ctpick','lock','prep','color','post','ioctl','commit','e2e','pi','p2pi','pi2c'):
        print('  %-7s'%k,S([r[k] for r in sel]))
    if 'draw' in sel[0] or any('draw' in r for r in sel):
        L=[r for r in sel if r['path']=='gpu-live']
        print('  live n',len(L),'draw',S([r['draw'] for r in L]),'wrap',S([r['wrap'] for r in L]))
        rc=collections.Counter(r['retries'] for r in L); print('  retries hist',dict(rc),'mean %.2f'%(sum(r['retries'] for r in L)/len(L)))
        for k in sorted(rc):
            g=[r for r in L if r['retries']==k]; print('   retries=%d n=%d color %s draw %s ioctl %s commit %s'%(k,len(g),S([r['color'] for r in g]),S([r['draw'] for r in g]),S([r['ioctl'] for r in g]),S([r['commit'] for r in g])))
        # decomposition of live_total
        print('  live_total',S([r['live_total'] for r in L]),' color(=live_total)',S([r['color'] for r in L]))
        un=[r['live_total']-r['draw']*(1+r['retries']) for r in L]
        print('  live_total - draw*(1+retries) (qualify+validate+ct_pick+wrap+lock+other)',S([max(0,x) for x in un]))
        # prep large?
        print('  prep>1ms:',sum(1 for r in L if r['prep']>1000),'of',len(L), ' tl..prep med of those',S([r['prep'] for r in L if r['prep']>1000]))
        sm=[r['commit']-(r['knobs']+r['cls']+r['ctpick']+r['lock']+r['prep']+r['color']+r['post']+r['ioctl']) for r in L]
        print('  commit - sum(stages) (unaccounted: tail after ioctl incl selftest/lv_note/perf)',S(sm))
        print('  paths',dict(collections.Counter(r['path'] for r in sel)))
    else:
        sm=[r['commit']-(r['knobs']+r['cls']+r['ctpick']+r['lock']+r['prep']+r['color']+r['post']+r['ioctl']) for r in sel]
        print('  commit - sum(stages)',S(sm))
