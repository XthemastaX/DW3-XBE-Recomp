r"""drop a rebuilt xbe.ovl's new runs at 0x205D60-0x206000 (the voice table, notes\xl_stage_template.md), keeping any the
previous xbe.ovl had:  py -3 drop_voice_runs.py <new xbe.ovl> <previous xbe.ovl> <out>"""
import struct, sys
LO, HI = 0x205D60, 0x206000


def read(p):
    d = open(p, 'rb').read(); assert d[:4] == b'XLOV'
    n, = struct.unpack_from('<I', d, 4); o, out = 8, []
    for _ in range(n):
        at, ln = struct.unpack_from('<QI', d, o); o += 12
        out.append((at, d[o:o + ln])); o += ln
    return out


new, old = read(sys.argv[1]), read(sys.argv[2])
old_set = {(at, d) for at, d in old}
keep, dropped = [], []
for at, d in new:
    inside = at < HI and at + len(d) > LO
    if inside and (at, d) not in old_set:
        assert LO <= at and at + len(d) <= HI, hex(at)   # a run reaching past the range: look at it by hand
        dropped.append(at)
    else:
        keep.append((at, d))
with open(sys.argv[3], 'wb') as f:
    f.write(b'XLOV' + struct.pack('<I', len(keep)))
    for at, d in keep: f.write(struct.pack('<QI', at, len(d)) + d)
print(f'{len(new)} runs, dropped {len(dropped)} in the voice range ({hex(min(dropped)) if dropped else "-"}-'
      f'{hex(max(dropped)) if dropped else "-"}), kept {len(keep)}')
