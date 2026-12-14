import re,statistics as st,sys
R='.'
def pct(a,p): a=sorted(a); return a[min(len(a)-1,int(p*len(a)))]
for n in ('base0','live1','drag2'):
    w=dict(kv.split('=') for kv in open(f'{n}.win').read().split()); t0=float(w['t0']);t1=float(w['t1'])
    L=[l.split() for l in open(f'{n}.seq')]
    rows=[(float(l[0]),l[1],l[2],int(l[3][4:]),int(l[7][4:])) for l in L if len(l)>7]
    d=[r for r in rows if t0-0.2<=r[0]<=t1+0.3]
    b2=[r for r in d if r[1]=='0xb2']
    gaps=[r[4]/1000 for r in b2[1:]]
    ts=[r[0] for r in b2]; g2=[(ts[i+1]-ts[i])*1000 for i in range(len(ts)-1)]
    print(n,'n',len(b2),'gap(ms) p10 %.1f p50 %.1f p90 %.1f max %.1f stdev %.1f CV %.2f; >60ms %d'%(pct(g2,.1),st.median(g2),pct(g2,.9),max(g2),st.pstdev(g2),st.pstdev(g2)/st.mean(g2),sum(1 for g in g2 if g>60)))
    # tail: modes after the drag
    tail=[r for r in rows if r[0]>t1-0.3 and r[0]<t1+6]
    print('  after drag end (first 12 commits): ',' '.join('%s@%.2f'%(r[1],r[0]-t1) for r in tail[:12]))
    from collections import Counter
    print('  modes in window',dict(Counter(r[1] for r in d)))
    if n!='base0':
        bufs=[r[3] for r in b2 if r[2]=='gpu-live']; print('  buf pattern ok (0,1,2 rotation):',all((bufs[i+1]-bufs[i])%3==1 for i in range(len(bufs)-1)),'n',len(bufs))
