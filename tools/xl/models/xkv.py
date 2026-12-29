import struct,numpy as np
from xkmd import parse
def verts(d,R):
    out=[]
    for g in R['grps']:
        fvf,stride,n,off=g[:4]
        raw=np.frombuffer(d[off:off+n*stride],np.uint8).reshape(n,stride)
        f=raw.view(np.float32) if stride%4==0 else None
        nw={2:0,6:1,8:2,0xa:3,0xc:4}[fvf&0xe]
        pos=f[:,0:3]; w=f[:,3:3+nw]; nrm=f[:,3+nw:6+nw]; col=raw[:,(6+nw)*4:(7+nw)*4]; uv=f[:,7+nw:9+nw]
        ib=np.frombuffer(d[g[9]:g[9]+2*g[8]],np.uint16)
        out.append(dict(pos=pos,w=w,nrm=nrm,col=col,uv=uv,ib=ib))
    return out
if __name__=='__main__':
    import sys
    d=open(sys.argv[1],'rb').read(); R=parse(d); V=verts(d,R)
    for i,v in enumerate(V):
        print('grp',i,len(v['pos']),'pos min',v['pos'].min(0),'max',v['pos'].max(0))
        print('  w',v['w'][:3].tolist(),'nrm',v['nrm'][:2].tolist(),'|n|',np.linalg.norm(v['nrm'],axis=1)[:3])
        print('  col',v['col'][:3].tolist(), 'uv',v['uv'][:3].tolist(),'uv range',v['uv'].min(0),v['uv'].max(0))
        print('  ib',len(v['ib']),v['ib'].min(),v['ib'].max())
    print([ (b[1][0],b[1][1],b[1][3]) for b in R['batches'] if b[1][1]&3==... ][:0])
