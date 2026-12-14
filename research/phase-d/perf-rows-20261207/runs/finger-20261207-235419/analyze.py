import re,statistics as st,collections,datetime
rows=[]
for l in open('full.log',errors='replace'):
    if 'perf1' not in l: continue
    m=re.match(r'\d\d-\d\d (\d\d):(\d\d):(\d\d\.\d+)',l)
    t=int(m[1])*3600+int(m[2])*60+float(m[3])
    d=dict(re.findall(r'(\w+)=(\S+)',l.split('perf1')[1]))
    rows.append((t,d['mode'],int(re.match(r'\d+',d['color'])[0])/1000,int(d['ioctl'])/1000,int(d['commit'])/1000))
print(len(rows),'commits')
def pc(v,p):
    v=sorted(v);return v[min(len(v)-1,int(p*len(v)))]
def s(v): return f"n={len(v)} med={st.median(v):.1f} p10={pc(v,.1):.1f} p90={pc(v,.9):.1f}" if v else "n=0"
gaps=[(rows[i][0]-rows[i-1][0])*1000 for i in range(1,len(rows))]
print('all gaps ms',s(gaps))
bym=collections.defaultdict(list)
for i,r in enumerate(rows): bym[r[1]].append((i,r))
for m,l in bym.items():
    g=[(rows[i][0]-rows[i-1][0])*1000 for i,_ in l if i>0 and (rows[i][0]-rows[i-1][0])<0.5]
    print(m,'commits',len(l),'gap<500',s(g),'color ms',s([r[2] for _,r in l]),'ioctl ms',s([r[3] for _,r in l]),'commit ms',s([r[4] for _,r in l]))
# histogram of gaps<1000
h=collections.Counter(int(g//25)*25 for g in gaps if g<1000);print('gap hist(25ms bins):',sorted(h.items()))
# stretches
st_=[];cur=[0]
for i in range(1,len(rows)):
    if rows[i][0]-rows[i-1][0]<0.5: cur.append(i)
    else: st_.append(cur);cur=[i]
st_.append(cur)
st_=[c for c in st_ if len(c)>1]
st_.sort(key=lambda c:-(rows[c[-1]][0]-rows[c[0]][0]))
for c in st_[:8]:
    d=rows[c[-1]][0]-rows[c[0]][0]
    print(f"stretch start {rows[c[0]][0]:.1f} dur {d:.2f}s n={len(c)} rate={(len(c)-1)/d:.1f}/s modes={dict(collections.Counter(rows[i][1] for i in c))}")
sc=[l.split()[1] if len(l.split())>1 else '' for l in open('state.txt')]
print('is_scrolling=1 frac',sc.count('1')/len(sc),len(sc),'samples')
