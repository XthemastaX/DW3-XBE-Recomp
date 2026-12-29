import os, sys, numpy as np
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); import arch
from render import *
from tricmp import tri_compare
import skel_convert as sc
X=arch.xbox()
for name,ref,conv in (('LuBu',218,'out/ryofu_conv.xkm'),('SSX',220,'out/shoukou_conv.xkm')):
    x=X.get(ref); c=open(conv,'rb').read()
    tri_compare(xkmd_tris(c),xkmd_tris(x),label=name+' conv vs xbox')
    tri_compare(xkmd_tris(x),xkmd_tris(c),label=name+' xbox vs conv')
    # bones
    Bx=sc.xk_bones(x); Bc=sc.xk_bones(c)
    worst=[]
    for b in range(len(Bx)):
        Lx=sc.compose(Bx[b][5:8],Bx[b][2:5],Bx[b][8:11]); Lc=sc.compose(Bc[b][5:8],Bc[b][2:5],Bc[b][8:11])
        worst.append((b,np.abs(Lx[:3,:3]-Lc[:3,:3]).max(),np.abs(Lx[3,:3]-Lc[3,:3]).max(),Bx[b][:2]==Bc[b][:2]))
    bad=[(b,'%.1e'%r,'%.1e'%t,ok) for b,r,t,ok in worst if r>1e-2 or t>1e-3 or not ok]
    print(name,'bones outside 1e-2 rot / 1e-3 trans or slot/parent differ:',bad)
