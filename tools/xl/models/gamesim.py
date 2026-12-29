"""Render an XKMD the way the game does (GUESS of the runtime): bone worlds from the .INI skeleton (+ optional
per-bone local rotations), rigid vertices * W_bone, skinned vertices * pair-slot matrix * W_bone."""
import os, sys, struct, numpy as np
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); import arch
import skel_convert as sc
from xkmd import parse
from xkv import verts
from render import render, tex_rgb
from tx2 import tm3_decode
from PIL import Image, ImageDraw
def ini_worlds(ini, pose=None):
    fake=bytes(16)+ini
    nn,nb,par,N=sc.ps2_nodes(fake)
    W={}
    def w(i):
        if i not in W:
            L=sc.compose(N[i][0:3],N[i][3:6],N[i][6:9])
            if pose is not None and i in pose: L=pose[i]@L
            W[i]=L if par[i]<0 else L@w(par[i])
        return W[i]
    for i in range(nn): w(i)
    Wx={b: sc.F@W[b]@sc.F for b in range(nb)}
    # XKMD bone 0 is the identity at rest: keep the root offset out (node 0 local translation)
    root=sc.F@sc.compose(N[0][0:3],N[0][3:6],N[0][6:9])@sc.F
    inv=np.linalg.inv(root)
    return {b: Wx[b] if b else np.eye(4) for b in Wx}
def game_tris(x, ini, pose=None):
    R=parse(x); V=verts(x,R); st,M=sc.xk_slots(x); W=ini_worlds(ini,pose); out=[]
    for bo,h,ext,recs in R['batches']:
        gi=struct.unpack_from('<I',x,bo+16)[0]; G=V[gi]; bt=(h[1]>>1)&3; sl=struct.unpack_from('<4H',x,bo+8); pal=h[3]>>8
        def pos(vi):
            p=np.r_[G['pos'][vi],1]
            if bt==0: return (p@W[h[0]])[:3]
            ws=list(G['w'][vi]); ws=[ws[0],1-ws[0]] if bt==1 else ws[:3]; mats=sl[:2] if bt==1 else sl[:3]
            return sum(w*(p@M[s]@W[st[s][1]]) for s,w in zip(mats,ws))[:3]
        for prim,mn,nv,start,pc in recs:
            ib=G['ib']; tri=[ib[start+i:start+i+3] for i in range(pc)] if prim==6 else [ib[start+3*i:start+3*i+3] for i in range(pc)]
            for t in tri:
                if len(set(t.tolist()))<3: continue
                out.append((np.array([pos(v) for v in t]),G['uv'][t],pal))
    return out
if __name__=='__main__':
    X,L=arch.xbox(),arch.xl()
    w,h,pix,pals=tm3_decode(L.get(2128)); tex=tex_rgb(pix,pals)
    x=open('out/shoukou_tactics.xkm','rb').read()
    ini_old=X.get(309); ini_new=open('out/shoukou_tactics.ini','rb').read()
    rng=np.random.default_rng(3)
    pose={i: sc.compose(rng.normal(0,0.3,3),(1,1,1),(0,0,0)) for i in (1,2,3,10,11,12,13,51,52)}
    from render import ps2_tris
    ref=ps2_tris(L.get(2130))
    panels=[('XL 2130 as authored (reference)',ref),('game now: tactics XKMD + SHOUKOU.INI 309',game_tris(x,ini_old)),('fixed: tactics XKMD + shoukou_tactics.ini',game_tris(x,ini_new)),
            ('posed: + INI 309',game_tris(x,ini_old,pose)),('posed: + shoukou_tactics.ini',game_tris(x,ini_new,pose))]
    c=np.array([0,95,0.]); rows=[]
    for yaw in (180,215,90):
        ims=[]
        for lab,t in panels:
            im=Image.fromarray(render(t,tex,yaw,c,55,85,3)); d=ImageDraw.Draw(im); d.rectangle([0,0,im.width,14],fill=(0,0,0)); d.text((3,2),'%s yaw %d'%(lab,yaw),fill=(255,255,255))
            ims.append(np.pad(np.asarray(im),((2,2),(2,2),(0,0)),constant_values=90))
        rows.append(np.concatenate(ims,1))
    Image.fromarray(np.concatenate(rows,0)).save('ssx_tactics_backflap.png'); print('ok')
