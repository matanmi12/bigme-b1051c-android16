import re,glob,statistics as st,collections,sys
def med(x): return round(st.median(x)/1000,1) if x else None
def p90(x):
    x=sorted(x); return round(x[min(len(x)-1,int(.9*len(x)))]/1000,1) if x else None
ticks={}
for l in open('ticks.txt'):
    m=re.match(r'(\w+) ticks=(\d+) dur=([\d.]+)',l)
    if m: ticks[m[1]]=(int(m[2]),float(m[3]))
def parse(f):
    rows=[];last=None;nlive=0
    for l in open(f):
        if ' perf1-live ' in l:
            d=dict(re.findall(r'(\w+)=(\S+)',l)); last=d; continue
        if ' perf1 mode=' not in l: continue
        d=dict(re.findall(r'(\w+)=([-\w./()]+)',l))
        r=dict(mode=d['mode'],color=int(re.match(r'\d+',d['color'])[0]),ioctl=int(d['ioctl']),commit=int(d['commit']),sm_us=int(d.get('sm_us',0)),rows=int(d['rows']),copied=int(d['copied']),full=d['full'],gap=int(d['gap']))
        if last: r.update(path=last['path'],draw=int(last['draw_us']),retries=int(last['retries']),blit=int(last['blit_us']),lt=int(last['live_total_us']))
        else: r.update(path='cpu',draw=0,retries=0,blit=0,lt=0)
        last=None; rows.append(r)
    return rows
for tag in sys.argv[1:]:
  for c in 'bcg':
    R=[];tk=[];dur=[]
    for r in [r for r in (1,2,3) if f"{tag}_{c}_r{r}" in ticks]:
        n=f'{tag}_{c}_r{r}'; R+=parse(n+'.log'); tk.append(ticks[n][0]); dur.append(ticks[n][1])
    if not tk: continue
    print(f'== {tag} cell {c}: reps={len(tk)} commits={len(R)} ticks/rep={tk} (per s {[round(a/b,1) for a,b in zip(tk,dur)]}) ticks/commit={round(sum(tk)/len(R),1)}')
    print('   paths:',dict(collections.Counter((x["mode"],x["path"]) for x in R)))
    for md in sorted(set(x['mode'] for x in R)):
      for pa in sorted(set(x['path'] for x in R if x['mode']==md)):
        s=[x for x in R if x['mode']==md and x['path']==pa]
        line=f'   {md} {pa} n={len(s)} color={med([x["color"] for x in s])}/{p90([x["color"] for x in s])} commit={med([x["commit"] for x in s])}/{p90([x["commit"] for x in s])} ioctl={med([x["ioctl"] for x in s])} sm_us={med([x["sm_us"] for x in s])}'
        if pa.startswith('gpu'): line+=f' draw={med([x["draw"] for x in s])}/{p90([x["draw"] for x in s])} live_total={med([x["lt"] for x in s])} blit={med([x["blit"] for x in s])} retries_sum={sum(x["retries"] for x in s)} redraws/commit={round(sum(x["retries"] for x in s)/len(s),2)}'
        print(line)
    if c=='g':
        b2=[len([x for x in parse(f'{tag}_g_r{r}.log') if x['mode']=='0xb2']) for r in (1,2,3) if f'{tag}_g_r{r}' in ticks]
        print('   0xb2 commits per rep',b2,'-> /s over 15 s drag',[round(v/15,1) for v in b2])
# gpu freq per tag/cell
for tag in sys.argv[1:]:
  for c in 'bcg':
    fr=collections.Counter();ut=[]
    for f in sorted(glob.glob(f'{tag}_{c}_r*.gpu')):
        for l in open(f):
            m=re.search(r'util=(\d+) (\d+) (\d+).*freq=(\d+) (\d+)',l)
            if m: fr[m[5]]+=1; ut.append(int(m[1]))
    print(tag,c,'GPU freq kHz hist',dict(fr),'util med',st.median(ut) if ut else None,'max',max(ut) if ut else None)
