import sys,struct,re; import os; sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),'..')); import arch
import numpy as np
from make_soldier_tex import morton, SWZ, TRXREG
P,L,X=arch.ps2() if arch.has_ps2() else None,arch.xl(),arch.xbox()
def xftx_decode(d):
    w,h,fmt=struct.unpack_from('<HHB',d,0x80); n=d[0x80+0xB]; po=struct.unpack_from('<I',d,0x80+0xC)[0]
    pal_offs=struct.unpack_from('<%dI'%n,d,0x80+0x10)
    sw=d[0x80+po:0x80+po+w*h]
    lin=np.zeros(w*h,np.uint8); M=morton(w,h)
    idx=np.array([y*w+x for x,y in M]); lin[idx]=np.frombuffer(sw,np.uint8)
    pals=[np.frombuffer(d[0x80+o:0x80+o+1024],np.uint8).reshape(256,4) for o in pal_offs]
    return w,h,lin.reshape(h,w),pals
def tm3_decode(d):
    w,h=struct.unpack_from('<HH',d,4)[0],None
    w,h=struct.unpack_from('<II',d,4)
    pix=np.frombuffer(d[0xA0:0xA0+w*h],np.uint8).reshape(h,w)
    blocks=[m.start()+0x28 for m in re.finditer(re.escape(TRXREG),d) if d[m.start()-8]==32 and d[m.start()-4]==32]
    pals=[]
    for b in blocks:
        for k in range(4):
            x0,y0=(k%2)*16,(k//2)*16
            p=b''.join(d[b+((y0+r)*32+x0)*4:b+((y0+r)*32+x0+16)*4] for r in range(16))
            a=np.frombuffer(p,np.uint8).reshape(256,4)[SWZ]
            pals.append(a)
    return w,h,pix,pals
if __name__=='__main__':
    w,h,xp,xpal=xftx_decode(X.get(108)); print('xbox',w,h,len(xpal))
    tw,th,tp,tpal=tm3_decode(P.get(162)); print('tm3',tw,th,len(tpal))
    print('top rows equal', (xp[:th]==tp).mean(), 'bottom unique', np.unique(xp[th:])[:10])
    for i in range(min(len(xpal),len(tpal))):
        a=xpal[i]; b=tpal[i]
        conv=np.stack([b[:,2],b[:,1],b[:,0],np.minimum(255,b[:,3].astype(int)*2)],1)
        print('pal',i,(a==conv).all(), a[:2].tolist(), b[:2].tolist())
    # 2P
    w2,h2,xp2,xpal2=xftx_decode(X.get(165)); print('2P xft pixels same as 1P', (xp2==xp).mean())
