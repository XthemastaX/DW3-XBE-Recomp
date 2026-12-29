import struct,sys
import numpy as np
def parse(d,verbose=True):
    u=lambda o:struct.unpack_from('<I',d,o)[0]
    nmat,omat,nbone,obone=struct.unpack_from('<4I',d,0x30)
    ngrp=u(0x50); a,b=u(0x54),u(0x58)
    grps=[struct.unpack_from('<13I',d,0x5c+i*0x34) for i in range(ngrp)]
    o=0x5c+ngrp*0x34
    nb=a  # guess
    offs=[]
    while True:
        v=u(o)
        if v==0 or v>len(d): break
        offs.append(v); o+=4
        if len(offs)>2000: break
    R={'hdr':struct.unpack_from('<4I',d,0x8)+(struct.unpack_from('<6f',d,0x18),),'nmat':nmat,'omat':omat,'nbone':nbone,'obone':obone,
       '40':struct.unpack_from('<4I',d,0x40),'a':a,'b':b,'grps':grps,'nbatch':len(offs),'offs_at':0x5c+ngrp*0x34}
    batches=[]
    for bo in offs:
        h=struct.unpack_from('<HHHH',d,bo); ext=struct.unpack_from('<3I',d,bo+8); n=u(bo+0x14)
        recs=[struct.unpack_from('<5I',d,bo+0x18+20*k) for k in range(n)]
        batches.append((bo,h,ext,recs))
    R['batches']=batches
    return R
if __name__=='__main__':
    d=open(sys.argv[1],'rb').read(); R=parse(d)
    for k,v in R.items():
        if k!='batches': print(k,v)
    for bo,h,ext,recs in R['batches'][:12]+R['batches'][-3:]:
        print(hex(bo),[hex(x) for x in h],ext,len(recs),recs[:2])
    import collections
    print(collections.Counter((b[1][1],b[1][3]&0xff00) for b in R['batches']))
    print('sum prims', sum(r[4] for b in R['batches'] for r in b[3]), 'types',collections.Counter(r[0] for b in R['batches'] for r in b[3]))
