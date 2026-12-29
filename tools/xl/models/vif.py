import struct,sys
def walk(d,o,end,log=None):
    ops=[]
    while o<end:
        w=struct.unpack_from('<I',d,o)[0]; cmd=(w>>24)&0x7f; num=(w>>16)&0xff; imm=w&0xffff
        o+=4
        if cmd>=0x60:
            vn=(cmd>>2)&3; vl=cmd&3
            size=((32>>vl)*(vn+1)*(num or 256)+31)//32*4
            ops.append(('UNPACK',hex(cmd),num,hex(imm),o,size)); o+=size
        elif cmd in (0x50,0x51):
            n=(imm or 65536)*16; ops.append(('DIRECT',imm,o)); o+=n
        elif cmd==0x20: ops.append(('STMASK',)); o+=4
        elif cmd in (0x30,0x31): ops.append(('STROW' if cmd==0x30 else 'STCOL',)); o+=16
        elif cmd==0x4a: o+=num*8 or 256*8; ops.append(('MPG',))
        else: ops.append((hex(cmd),num,hex(imm)))
    return ops
if __name__=='__main__':
    d=open(sys.argv[1],'rb').read()
    o=int(sys.argv[2],16); n=int(sys.argv[3])
    ops=walk(d,o,o+n)
    for op in ops[:80]: print(op)
