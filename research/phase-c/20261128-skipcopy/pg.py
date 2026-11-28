import re,sys,statistics as st
f=sys.argv[1]; rows=[]
for l in open(f,errors="replace"):
    if "perf1 " not in l: continue
    d={k:int(v) for k,v in re.findall(r"(\w+)=(-?\d+)",l)}
    d["mode"]=int(re.search(r"mode=0x(\w+)",l)[1],16); rows.append(d)
reg=[r for r in rows if r["mode"]==0xb4]
print(f,"total",len(rows),"regal 0xb4",len(reg))
def s(k,rs): v=[r[k]/1000 for r in rs]; return "%s med %.1f mean %.1f p90 %.1f max %.1f"%(k,st.median(v),st.mean(v),sorted(v)[int(.9*len(v))-1] if len(v)>1 else v[0],max(v)) if v else k+" none"
for name,rs in (("regal all",reg),("regal full-ish (color>25ms)",[r for r in reg if r["color"]>25000])):
    print(name,len(rs)); 
    for k in("color","te","ioctl","commit","e2e"): print("  ",s(k,rs))
