import json,statistics as st
R=json.load(open('/private/tmp/claude-501/s/482405371213/scratchpad/rows.json'))
def med(x): return round(st.median(x)/1000,1)
def mx(x): return round(max(x)/1000,1)
K=('sm_us','color','commit','ioctl','ts_conv_us','ts_scan_us')
print('--- 0xb4/0xb1 by cell, full(copied>=1780) vs partial')
for c in 'abce':
  for s in (1,2):
    for fl,name in ((True,'FULL'),(False,'PART')):
      sel=[x for x in R if x['cell']==c and x['s']==s and x['mode'] in('0xb4','0xb1') and ((x['copied']>=1780)==fl)]
      if sel: print(c,s,name,'n=%d'%len(sel),*['%s=%s(max %s)'%(k,med([x[k] for x in sel]),mx([x[k] for x in sel])) for k in K])
print('--- pooled a,b,c (not e) 0xb4')
for s in (1,2):
  for fl,name in ((True,'FULL'),(False,'PART')):
    sel=[x for x in R if x['cell'] in 'abc' and x['s']==s and x['mode'] in('0xb4','0xb1') and ((x['copied']>=1780)==fl)]
    print(s,name,'n=%d'%len(sel),*['%s=%s'%(k,med([x[k] for x in sel])) for k in K])
print('--- pooled all cells incl e')
for s in (1,2):
  sel=[x for x in R if x['s']==s and x['mode'] in('0xb4','0xb1') and x['copied']>=1780]
  print(s,'FULL n=%d'%len(sel),*['%s=%s'%(k,med([x[k] for x in sel])) for k in K])
print('--- Fast 0xb2 pooled (a,d), color')
for s in (1,2):
  for c in 'ad':
    sel=[x for x in R if x['s']==s and x['cell']==c and x['mode']=='0xb2']
    print(c,s,'n=%d'%len(sel),*['%s=%s'%(k,med([x[k] for x in sel])) for k in K])
print('--- e first 0xb4 per rep')
seen=set()
for x in R:
  k=(x['cell'],x['s'],x['r'])
  if x['cell']=='e' and x['mode']=='0xb4' and k not in seen:
    seen.add(k); print(k,{q:x[q] for q in ('copied','full','sm','sm_us','color','commit','ioctl','ts_conv_us','ts_scan_us')})
