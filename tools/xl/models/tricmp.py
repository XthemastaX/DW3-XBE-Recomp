import os, sys, numpy as np
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); import arch
from render import *
from scipy.spatial import cKDTree
FACE=set(range(34,51))
def tri_compare(ta,tb,tol=0.01,label=''):
    ca=np.array([t[0].mean(0) for t in ta]); cb=np.array([t[0].mean(0) for t in tb])
    T=cKDTree(cb); d,i=T.query(ca)
    ok=0; uvbad=0; palbad=0
    for k,(P,UV,pal) in enumerate(ta):
        Q,UVb,palb=tb[i[k]]
        # vertex correspondence by nearest
        D=np.linalg.norm(P[:,None]-Q[None],axis=2); perm=D.argmin(1)
        if D[np.arange(3),perm].max()<tol and len(set(perm))==3:
            ok+=1
            if np.abs(UV-UVb[perm]).max()>1/256+1e-4: uvbad+=1
            if pal!=palb: palbad+=1
    print(label,'tris',len(ta),len(tb),'matched',ok,'(%.1f%%)'%(100*ok/len(ta)),'uv>1/256:',uvbad,'pal diff:',palbad)
if __name__=='__main__':
    X,L=arch.xbox(),arch.xl()
    for name,xn,ln in (('LuBu',218,144),('SSX',220,146)):
        x=X.get(xn); p=L.get(ln); Wx=xkmd_worlds(x); W=sc.ps2_worlds(p)
        d=Wx[11][3,:3]-(sc.F@W[11]@sc.F)[3,:3]
        tb=xkmd_tris(x)
        tri_compare(ps2_tris(p),tb,label=name+' raw')
        tri_compare(ps2_tris(p,lambda n: d if n in FACE else np.zeros(3)),tb,label=name+' face-shift %.3f'%np.linalg.norm(d))
