import sys,re,bisect
D=sys.argv[1];L=sys.argv[2]
isc=[]
for l in open(f"{D}/{L}.isc"):
    p=l.split()
    if len(p)==2:isc.append((float(p[0]),p[1]))
    elif len(p)==1:pass
ts=[t for t,_ in isc]
# dmesg time -> epoch: use logcat hwcshim perf1 epoch vs kernel? align via first commit; simpler: use shim lines for epoch
shim=[]
for l in open(f"{D}/{L}.full.log",errors='replace'):
    m=re.match(r'\s*(\d+\.\d+)\s.*perf1 mode=(0x[0-9a-f]+)',l)
    if m:shim.append((float(m.group(1)),m.group(2)))
def isat(t):
    i=bisect.bisect_right(ts,t)-1
    return isc[i][1] if i>=0 else '?'
from collections import Counter
c=Counter();
for t,m in shim:
    if isc and ts[0]-1<=t<=ts[-1]+1: c[(m,isat(t))]+=1
print("shim perf1 (mode, is_scrolling)->n:",dict(c))
if shim:
    inw=[t for t,m in shim if ts[0]<=t<=ts[-1]]
    print("shim commits in window",len(inw),"span %.1fs"%(inw[-1]-inw[0]) if inw else '')
# kernel
k=[];
for l in open(f"{D}/{L}.dmesg.txt",errors='replace'):
    m=re.match(r'\[\s*([\d.]+)\].*update image:order=(\d+),.*mode=(0x[0-9a-f]+)',l)
    if m:k.append((float(m.group(1)),m.group(3)))
kc=Counter(m for _,m in k)
print("kernel update image modes:",dict(kc),"n",len(k),"span %.1fs"%(k[-1][0]-k[0][0]) if k else '')
