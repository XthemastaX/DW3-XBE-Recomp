import struct,sys
from vif import walk
from collections import Counter
def batches(d):
    o=struct.unpack_from('<I',d,8)[0]; ng=struct.unpack_from('<I',d,o)[0]; o+=16
    out=[]
    for g in range(ng):
        t,a,b,c=struct.unpack_from('<4I',d,o)
        for op in walk(d,o+16,o+16+a*16):
            if op[0]=='UNPACK':
                _,cmd,n,imm,off,size=op
                out.append((g,off,n))
        o=o+16+a*16
    return out
def decode(d,off,n):
    q=lambda i: d[off+16*i:off+16*i+16]
    I=lambda i: struct.unpack('<4I',q(i)); F=lambda i: struct.unpack('<4f',q(i))
    tag=I(0); nl=tag[0]&0x7fff
    # find vertex giftag: scan header qwords
    hdr=[I(i) for i in range(4)]
    vt=I(3); nloop=vt[0]&0x7fff; nreg=vt[1]>>28
    k=(n-4)//nloop if nloop else 0
    return hdr,nloop,k
if __name__=='__main__':
    d=open(sys.argv[1],'rb').read()
    B=batches(d); c=Counter()
    for g,off,n in B:
        hdr,nloop,k=decode(d,off,n)
        c[(g,k,(n-4)%max(nloop,1), hex(hdr[3][1]), hex(hdr[3][2]))]+=1
    for k,v in sorted(c.items()): print(k,v)
