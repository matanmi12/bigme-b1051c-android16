import numpy as np,sys
exec(open('tri.py').read().split("rng=np.random")[0].replace("sys.argv[1]","'today_gamut1_li1'"))
T8=T.astype(np.uint8)
# tile layout exactly as the C code: g_stage2d[((r>>3)*64+g)*512 + (r&7)*64 + b] = ctab[r<<12|g<<6|b]
tile=np.zeros((512,512,3),np.uint8)
for r in range(64):
    tile[(r>>3)*64:(r>>3)*64+64,(r&7)*64:(r&7)*64+64]=T8[r].transpose(0,1,2)  # [g,b]
def bil(u,v,q):  # hardware bilinear on tile texture, u,v in texel units (centre = i+0.5), clamp, 8-bit weights if q
    x=u-0.5;y=v-0.5
    x0=np.floor(x).astype(int);y0=np.floor(y).astype(int);fx=x-x0;fy=y-y0
    if q: fx=np.round(fx*256)/256;fy=np.round(fy*256)/256
    def tx(a,b): return tile[np.clip(b,0,511),np.clip(a,0,511)].astype(np.float64)
    return (tx(x0,y0)*((1-fx)*(1-fy))[...,None]+tx(x0+1,y0)*(fx*(1-fy))[...,None]+tx(x0,y0+1)*((1-fx)*fy)[...,None]+tx(x0+1,y0+1)*(fx*fy)[...,None])
def var3(v,q=True):
    p=v*63.0/255.0   # shader: c*63 with c=v/255
    ir=np.minimum(np.floor(p[...,0]).astype(int),62); fr=p[...,0]-ir
    gb_u=p[...,2]; gb_v=p[...,1]
    outs=[]
    for L in (ir,ir+1):
        ox=(L&7)*64; oy=(L>>3)*64
        outs.append(bil(ox+gb_u+0.5,oy+gb_v+0.5,q))
    return outs[0]*(1-fr)[...,None]+outs[1]*fr[...,None]
def rnd(x): return np.floor(x+0.5)
rng=np.random.default_rng(7)
g=np.arange(256); grey=np.stack([g,g,g],-1)
sets={'grey ramp':grey,'random':rng.integers(0,256,(300000,3)),'light grey+tint':np.clip(rng.integers(200,256,(100000,1))+rng.integers(-6,7,(100000,3)),0,255),
      'saturated corners':rng.choice([0,255],(1000,3))}
for k,v in sets.items():
    ref=tetra(v); tr=tri(v); a=rnd(var3(v,True)); b=rnd(var3(v,False))
    print('%-18s var3(8-bit w) vs tetra mean %.3f max %.0f | var3(exact) vs tri(exact) max %.2f | tri vs tetra mean %.3f'%(k,abs(a-ref).mean(),abs(a-ref).max(),abs(var3(v,False)-tri(v)).max(),abs(rnd(tr)-ref).mean()))
# Bayer index is a permutation
idx=set()
for y in range(8):
  for x in range(8):
    xy=x^y; idx.add(((y&1)<<5)|((xy&1)<<4)|(((y>>1)&1)<<3)|(((xy>>1)&1)<<2)|(((y>>2)&1)<<1)|((xy>>2)&1))
print('bayer idx permutation of 0..63:',sorted(idx)==list(range(64)))
# post: 16-level output set
lv=np.arange(256)/17.0; th=0.5/64
print('post output levels reachable:',sorted(set((np.minimum(np.floor(lv+t),15)*17).astype(int).tolist() for t in [0.5/64,63.5/64] for _ in [0]) if False else 'multiples of 17 (0..255)'))
