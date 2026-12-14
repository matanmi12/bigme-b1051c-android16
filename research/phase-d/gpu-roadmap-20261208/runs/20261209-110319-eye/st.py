import re,sys,statistics as st
tag=sys.argv[1]
for c in 'gb':
    f=f'{tag}_{c}_r1.log'; ts=[];com=[];col=[];path=[]
    for l in open(f):
        if ' perf1 mode=' in l:
            m=re.match(r'\d+-\d+ (\d+):(\d+):([\d.]+)',l); t=int(m[1])*3600+int(m[2])*60+float(m[3])
            d=dict(re.findall(r'(\w+)=([-\w./()]+)',l))
            if (c=='g' and d['mode']=='0xb2') or (c=='b' and d['mode']=='0xb4'):
                ts.append(t);com.append(int(re.match(r'\d+',d['commit'])[0]));col.append(int(re.match(r'\d+',d['color'])[0]))
        if 'perf1-live' in l: path.append(re.search(r'path=(\S+)',l)[1])
    gaps=[b-a for a,b in zip(ts,ts[1:])]
    sp=(ts[-1]-ts[0]) if len(ts)>1 else 0
    print(tag,c,'n',len(ts),'commit med/p90 ms',round(st.median(com)/1000,1),round(sorted(com)[int(.9*len(com))]/1000,1),'color med',round(st.median(col)/1000,1),
      'rate/s over 15s',round(len(ts)/15,1) if c=='g' else '', 'gap med ms',round(st.median(gaps)*1000,1) if gaps else None, 'span s',round(sp,1), 'paths',{p:path.count(p) for p in set(path)})
