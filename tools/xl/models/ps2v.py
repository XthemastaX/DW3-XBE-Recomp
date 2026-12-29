import struct,sys
import numpy as np
from ps2m import batches
from collections import Counter
def parse_ps2(d):
    out=[]
    for g,off,n in batches(d):
        I=lambda i: struct.unpack_from('<4I',d,off+16*i); F=lambda i: struct.unpack_from('<4f',d,off+16*i)
        a=I(1); b=I(2); vt=I(3); nl=vt[0]&0x7fff; prim=(vt[1]>>15)&0x7ff
        q=4; vs=[]
        for k in range(nl):
            s,t,_,_=F(q); fl,ni=I(q)[2],I(q)[3]; q+=1
            infl=[]
            for j in range(ni):
                nx,ny,nz,_=F(q); addr=I(q)[3]; x,y,z,w=F(q+1); q+=2
                infl.append((addr,(x,y,z),(nx,ny,nz),w))
            vs.append(dict(st=(s,t),adc=fl,infl=infl))
        assert q==n,(q,n)
        out.append(dict(group=g,prim=prim,clamp=a,tex2=b,verts=vs,tex2raw=(b[0]|b[1]<<32)))
    return out
if __name__=='__main__':
    d=open(sys.argv[1],'rb').read(); B=parse_ps2(d)
    c=Counter(); addrs=Counter(); uniq=set(); kicks=0; tris=0
    for b in B:
        for i,v in enumerate(b['verts']):
            c[(b['group'],len(v['infl']))]+=1
            for a in v['infl']: addrs[a[0]]+=1
            uniq.add((round(v['st'][0],5),round(v['st'][1],5),tuple((a[0],tuple(round(x,4) for x in a[1])) for a in v['infl'])))
            if not v['adc']&0x8000: tris+=1
    print('batches',len(B),Counter(b['group'] for b in B),'prims',Counter((b['group'],hex(b['prim'])) for b in B))
    print('verts by group,ninfl',sorted(c.items()))
    print('unique verts',len(uniq),'kicked tris',tris)
    print('addrs',sorted(addrs.items()))
    print('palette sel', Counter(hex(b['tex2raw']) for b in B))
