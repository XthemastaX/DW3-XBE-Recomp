"""PS2 rigid weapon mesh ("PS2 ", 1 node): per batch [GIFtag, CLAMP, TEX2, vertex GIFtag(NLOOP n)], n x (s,t,r,a),
then n x {(nx,ny,nz, ADC flag), (x,y,z,1)}; VIF MSCAL 0x0A. Groups like characters (0 strips, 1 lists, 2 strips)."""
import struct
from vif import walk
def batches(d):
    o=struct.unpack_from('<I',d,8)[0]; ng=struct.unpack_from('<I',d,o)[0]; o+=16; out=[]
    for g in range(ng):
        t,a,b,c=struct.unpack_from('<4I',d,o)
        for op in walk(d,o+16,o+16+a*16):
            if op[0]=='UNPACK': out.append((g,op[4],op[2]))
        o=o+16+a*16
    return out
def parse_weapon(d):
    out=[]
    for g,off,n in batches(d):
        I=lambda i: struct.unpack_from('<4I',d,off+16*i); F=lambda i: struct.unpack_from('<4f',d,off+16*i)
        tex2=I(2); vt=I(3); nl=vt[0]&0x7fff; prim=(vt[1]>>15)&0x7ff
        assert 4+3*nl==n,(4+3*nl,n)
        vs=[]
        for k in range(nl):
            s,t,_,_=F(4+k); col=I(4+k)[2:4]
            nx,ny,nz,_=F(4+nl+2*k); adc=I(4+nl+2*k)[3]; x,y,z,w=F(5+nl+2*k)
            vs.append(dict(st=(s,t),col=col,n=(nx,ny,nz),p=(x,y,z),adc=adc&0x8000))
        out.append(dict(group=g,prim=prim,tex2raw=tex2[0]|tex2[1]<<32,verts=vs))
    return out
def weapon_tris(d):
    """(P 3x3 PS2 frame, ST 3x2, palette, normals 3x3) per triangle"""
    out=[]
    for b in parse_weapon(d):
        cbp=(b['tex2raw']>>37)&0x3fff; pal=cbp//4
        vs=b['verts']
        if (b['prim']&7)==4:
            idx=[(i-2,i-1,i) for i in range(2,len(vs)) if not vs[i]['adc']]
        else:
            idx=[(i,i+1,i+2) for i in range(0,len(vs)-2,3)]
        for t in idx:
            out.append(([vs[k]['p'] for k in t],[vs[k]['st'] for k in t],pal,[vs[k]['n'] for k in t]))
    return out
