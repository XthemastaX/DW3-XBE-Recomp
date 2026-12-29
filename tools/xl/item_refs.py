"""Every instruction in default.xbe's code that addresses the Xbox's item tables, with where its address sits in the
file (for tools\\xl\\items_xbe.py, which moves the tables to a 40-item section). py -3 item_refs.py [default.xbe]

Tables (VA, bytes): the owned items 0x26430C (a word an item, 25), the per-item info 0x2654C0 (8 bytes an item: effect mask, kind, picture, levels; 25),
the battle's "new item" flags 0x3F37A0 (a byte an item, 25), the item names 0x237ED0 and texts 0x237F38 (a pointer an item, 25).
An address counts when it falls in a table or up to 3 bytes before it (code reads a field at base + index * size +
offset with a negative offset, e.g. [eax*2 + 0x26430D] for an item's level), or up to 3 bytes past its end (a
loop's end)."""
import os, struct, sys
import capstone
from capstone import x86

TABLES = {  # name: (va, entry bytes, entries)
    'owned': (0x26430C, 2, 25),
    'info': (0x2654C0, 8, 25),
    'new': (0x3F37A0, 1, 25),
    'names': (0x237ED0, 4, 25),
    'texts': (0x237F38, 4, 25),
}
CODE_SECTIONS = ['.text']


def sections(x):
    base, = struct.unpack_from('<I', x, 0x104)
    n, sh = struct.unpack_from('<II', x, 0x11C)
    out = []
    for i in range(n):
        fl, va, vs, ra, rs, na = struct.unpack_from('<6I', x, sh - base + i * 56)
        o = na - base
        out.append((x[o:x.find(b'\0', o)].decode(), va, vs, ra, rs))
    return out


def table_of(v):
    for name, (va, size, n) in TABLES.items():
        if va - 3 <= v <= va + size * n + 3:
            return name
    return None


def refs(x):
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    md.detail = True
    md.skipdata = True
    out = []
    for name, va, vs, ra, rs in sections(x):
        if name not in CODE_SECTIONS:
            continue
        for i in md.disasm(x[ra:ra + rs], va):
            if i.id == 0 or not i.operands:
                continue
            for op in i.operands:
                vals = []
                if op.type == x86.X86_OP_MEM and op.mem.base == 0 and op.mem.disp:
                    vals.append(('disp', op.mem.disp & 0xFFFFFFFF))
                elif op.type == x86.X86_OP_MEM and op.mem.disp and op.mem.disp & 0xFFFFFFFF > 0x100000:
                    vals.append(('disp', op.mem.disp & 0xFFFFFFFF))
                elif op.type == x86.X86_OP_IMM:
                    vals.append(('imm', op.imm & 0xFFFFFFFF))
                for kind, v in vals:
                    t = table_of(v)
                    if not t:
                        continue
                    off = (i.disp_offset if kind == 'disp' else i.imm_offset)
                    fo = ra + (i.address - va) + off
                    assert struct.unpack_from('<I', x, fo)[0] == v, (hex(i.address), i.mnemonic, i.op_str)
                    out.append((i.address, fo, v, t, f'{i.mnemonic} {i.op_str}'))
    return out


if __name__ == '__main__':
    x = open(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.environ.get('DW3_XBOX_DIR') or os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'dw3', 'assets'), 'default.xbe'), 'rb').read()
    rs = refs(x)
    for a, fo, v, t, s in rs:
        print(f'{a:06X} file {fo:06X} {t:6} {v:08X}  {s}')
    from collections import Counter
    print(Counter(r[3] for r in rs))
