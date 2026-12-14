#!/usr/bin/env python3
"""List BL call sites to selected kernel functions (sleep/wait/wake) inside an Image offset range, with enclosing symbol.
usage: kcalls.py IMAGE KALLSYMS LO HI [regex]   (LO/HI = Image file offsets, hex)"""
import sys, re, bisect, struct
from capstone import Cs, CS_ARCH_ARM64, CS_MODE_ARM
img=open(sys.argv[1],'rb').read(); lo=int(sys.argv[3],16); hi=int(sys.argv[4],16)
pat=re.compile(sys.argv[5] if len(sys.argv)>5 else r'^(msleep|usleep_range|schedule_timeout.*|wait_for_completion.*|complete|__wake_up.*|wake_up_process|kthread_.*|wait_event.*|ssleep|__udelay|__const_udelay|mdelay|mutex_lock|down.*|up|hrtimer_.*|mod_timer|queue_work|schedule_work|queue_delayed_work.*|__init_waitqueue_head|add_wait_queue|prepare_to_wait.*|finish_wait|msecs_to_jiffies|__msecs_to_jiffies|schedule)$')
base=0xffffffa6ea080000
syms=[];
for l in open(sys.argv[2],errors='replace'):
    p=l.split()
    if len(p)==3:
        try: syms.append((int(p[0],16),p[2].split('$')[0]))
        except: pass
syms.sort(); addrs=[s[0] for s in syms]
def name(a):
    i=bisect.bisect_right(addrs,a)-1
    return (syms[i][1],a-syms[i][0]) if i>=0 else ('?',0)
md=Cs(CS_ARCH_ARM64,CS_MODE_ARM)
for ins in md.disasm(img[lo:hi],base+lo):
    if ins.mnemonic=='bl':
        t=int(ins.op_str.lstrip('#'),16)
        n,_=name(t)
        if pat.match(n):
            f,o=name(ins.address)
            print('%07x %s+0x%x -> %s'%(ins.address-base,f,o,n))
