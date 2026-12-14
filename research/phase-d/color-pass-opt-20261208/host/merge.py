import re,sys
def load(f):
    d={}
    for l in open(f):
        if l.startswith('scenario'): continue
        name=l[:22].strip(); parts=l[22:].split()
        impl,mode,thr=parts[0],parts[1],parts[2]
        nums=[float(x) for x in re.findall(r'-?\d+\.\d+|\d+',l.split('|',2)[2])]
        # after second '|': total prep rt scan conv smooth copy end
        d[(name,mode)]=nums
    return d
for t in (4,1):
    o=load(f'final_orig_t{t}.txt'); n=load(f'final_opt_t{t}.txt')
    print(f"\n== {t} thread(s): median ms per commit, orig 0.1.63 -> wip 0.1.64 (stage columns: scan | convert | smooth | copy-out)")
    print(f"{'scenario':20s} {'mode':>4s} | {'orig':>6s} {'wip':>6s} {'x':>5s} | orig: scan conv smooth copy | wip: scan conv smooth copy")
    for k in o:
        a=o[k]; b=n[k]
        print(f"{k[0]:20s} {k[1]:>4s} | {a[0]:6.2f} {b[0]:6.2f} {a[0]/b[0]:5.2f} | {a[3]:5.2f} {a[4]:5.2f} {a[5]:6.2f} {a[6]:5.2f} | {b[3]:5.2f} {b[4]:5.2f} {b[5]:6.2f} {b[6]:5.2f}")
