import sys,struct,numpy as np,os
HERE=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,HERE); sys.path.insert(0,os.path.dirname(HERE))
import arch
from wconvert import convert_weapon, unpack, tex_xftx
from render import xkmd_tris
from scipy.spatial import cKDTree
X,L,P=arch.xbox(),arch.xl(),arch.ps2()
xb=unpack(X.get(669)); ps=unpack(L.get(542)); tex=P.get(628)
def match(a,b,tol=0.01):
    cb=np.array([t[0].mean(0) for t in b]); T=cKDTree(cb); ok=0; uv=[]; alpha=0
    for P_,UV,pal in a:
        cand=T.query_ball_point(P_.mean(0),0.02)
        for i in cand:
            Q,U2,_=b[i]; D=np.linalg.norm(P_[:,None]-Q[None],axis=2); perm=D.argmin(1)
            if D[np.arange(3),perm].max()<tol and len(set(perm))==3:
                ok+=1; uv.append(np.abs(UV-U2[perm]).max()); break
    return ok,uv
def alpha_tris(x):
    from xkmd import parse
    R=parse(x); n=0
    for bo,h,ext,recs in R['batches']:
        if h[1]&0x8000: n+=sum(r[4] for r in recs)
    return n
exact=[];diff=[];uvall=[];alpha_ok=0
for k in range(87):
    c=convert_weapon(ps[k],tex); a=xkmd_tris(c); b=xkmd_tris(xb[k])
    m1,uv=match(a,b); m2,_=match(b,a)
    uvall+=uv
    al=(alpha_tris(c),alpha_tris(xb[k]))
    if m1==len(a)==len(b)==m2: exact.append(k)
    else: diff.append((k,len(a),len(b),m1,m2))
    alpha_ok+= (al[0]>0)==(al[1]>0)
    if (al[0]>0)!=(al[1]>0) or abs(al[0]-al[1])>2: print('alpha tris',k,al)
uvall=np.array(uvall)
print('meshes with all triangles matching both ways (0.01):',len(exact),'/ 87')
print('differing meshes (k, conv tris, xbox tris, conv->xbox matched, xbox->conv matched):',diff)
print('UV diff over matched triangles: median %.4f p99 %.4f max %.4f (1 texel u = %.4f)'%(np.median(uvall),np.percentile(uvall,99),uvall.max(),1/256))
print('alpha batch presence agrees:',alpha_ok,'/ 87')
t=tex_xftx(tex); print('PS2 weapon texture (PS2 linkdata 628) -> XFTX == Xbox 668:',t==X.get(668))
