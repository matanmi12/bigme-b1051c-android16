import re,sys,statistics as st
def stats(v):
    if not v: return "n=0"
    s=sorted(v); p90=s[min(len(s)-1,int(0.9*len(s)))]
    return f"n={len(v)} mean={st.mean(v):.2f} median={st.median(v):.2f} p90={p90:.2f} max={max(v):.2f}"
for m in (178,179):
    print("== mode",m)
    ts=lambda l:float(l.split()[0])
    fence=[];fence_t=[];trig_t=[];vs=[];fps=[];skip=0;recs=[]
    for l in open(f"3_e1_mode{m}.log",errors="replace"):
        if not l.strip() or l.startswith('---'): continue
        try: t=ts(l)
        except: continue
        if "wait CT fence spend" in l:
            fence.append(float(re.search(r"spend: (\d+)",l).group(1))); fence_t.append(t)
        elif "Trigger with idx" in l: trig_t.append(t)
        elif "use SW VSync sleep" in l: vs.append(float(re.search(r"sleep: ([\d.]+)",l).group(1)))
        elif "Display_0" in l and "fps:" in l:
            fps.append(float(re.search(r"fps:([\d.]+)",l).group(1)))
        elif "skip same frame" in l: skip+=1
    print("wait CT fence spend (ms):",stats(fence))
    print("interval between processImage (fence) lines (ms):",stats([(b-a)*1000 for a,b in zip(fence_t,fence_t[1:]) if b-a<1]))
    print("interval between Trigger lines (ms):",stats([(b-a)*1000 for a,b in zip(trig_t,trig_t[1:]) if b-a<1]))
    print("SW VSync sleep (ms):",stats(vs))
    print("HWCDisplay fps lines:",stats(fps))
    print("skip same frame count:",skip,"fence count:",len(fence))
    print("compare/copy/convertToGray/smoothing spend lines: 0 (not present)" if not any(k in open(f"3_e1_mode{m}.log",errors="replace").read() for k in("compare spend","copy spend","convertToGray spend")) else "OTHER SPEND LINES PRESENT")
