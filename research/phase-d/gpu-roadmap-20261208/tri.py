import numpy as np,sys
T=np.load('/private/tmp/claude-501/s/497387657035/scratchpad/host-lab8/golden/'+sys.argv[1]+'.npy').astype(np.float64)  # [r,g,b,3]
N=64
def nearest(v):
    q=(v*63+127)//255
    return T[q[...,0],q[...,1],q[...,2]]
def tri(v,half=0.0):
    p=v*63/255.0
    i=np.minimum(np.floor(p).astype(int),62); f=p-i
    out=0
    for dr in (0,1):
      for dg in (0,1):
        for db in (0,1):
            w=(f[...,0] if dr else 1-f[...,0])*(f[...,1] if dg else 1-f[...,1])*(f[...,2] if db else 1-f[...,2])
            out=out+w[...,None]*T[i[...,0]+dr,i[...,1]+dg,i[...,2]+db]
    return out
def tetra(v):
    p=v*63/255.0
    i=np.minimum(np.floor(p).astype(int),62); f=p-i
    sh=v.shape[:-1]
    cur=i.copy(); prev=T[cur[...,0],cur[...,1],cur[...,2]]; val=prev.copy(); ff=f.copy()
    for k in range(3):
        a=np.argmax(ff,axis=-1)
        fa=np.take_along_axis(ff,a[...,None],-1)[...,0]
        np.put_along_axis(ff,a[...,None],-1.0,-1)
        idx=np.arange(3)
        cur=cur+(a[...,None]==idx).astype(int)
        c=T[cur[...,0],cur[...,1],cur[...,2]]
        val=val+(c-prev)*fa[...,None]; prev=c
    return val
rng=np.random.default_rng(1)
g=np.arange(256); grey=np.stack([g,g,g],-1)
for name,v in (('grey',grey),('rand',rng.integers(0,256,(200000,3))),('lightgrey+tint',np.clip(rng.integers(200,256,(100000,1))+rng.integers(-6,7,(100000,3)),0,255))):
    a,b,c=nearest(v),tri(v),tetra(v)
    print(name,'nearest-tetra mean %.2f max %.0f | tri-nearest mean %.2f max %.0f | tri-tetra mean %.2f max %.0f'%(abs(a-c).mean(),abs(a-c).max(),abs(b-a).mean(),abs(b-a).max(),abs(b-c).mean(),abs(b-c).max()))
print('grey 190 -> nearest',nearest(grey)[190],'tri',tri(grey)[190].round(1),'tetra',tetra(grey)[190].round(1))
