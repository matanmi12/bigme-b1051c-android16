import re,glob,statistics as st,sys,collections
def kv(l): return dict(re.findall(r'(\w+)=(-?\d+)',l))
rows=[]
for f in sorted(glob.glob('[a-e]_s*_r*.log')):
    c,s,r=re.match(r'(\w)_s(\d)_r(\d)',f).groups()
    for l in open(f):
        if 'perf1 mode=' not in l: continue
        d=kv(l); m=re.search(r'mode=(0x\w+)',l).group(1)
        rows.append(dict(cell=c,s=int(s),r=int(r),mode=m,**{k:int(v) for k,v in d.items() if k in('rows','copied','full','color','commit','ioctl','ts_conv_us','ts_scan_us','sm','sm_us','soft')}))
import json;json.dump(rows,open('/private/tmp/claude-501/s/482405371213/scratchpad/rows.json','w'))
def med(x): return (round(st.median(x)/1000,1) if x else None)
for c in 'abcde':
  for s in (1,2):
    for mode in ('0xb4','0xb1','0xb2'):
      for full in (1,0):
        sel=[x for x in rows if x['cell']==c and x['s']==s and x['mode']==mode and x['full']==full]
        if not sel: continue
        print(c,'s%d'%s,mode,'full=%d'%full,'n=%d'%len(sel),*[ '%s=%s'%(k,med([x[k] for x in sel])) for k in('sm_us','color','commit','ioctl','ts_conv_us','ts_scan_us')],'rows',sorted(set(x['rows'] for x in sel)),'sm',sorted(set(x['sm'] for x in sel)))
