r"""Room for 48 people instead of 28 in default.xbe's battle character slots (24 Dec 2026).

    py -3 more_units_xbe.py <default.xbe> [more .xbe ...]      (in place, after items_xbe.py and weapons_xbe.py)

A player's slots (0x3B0770 + 4 * player, 0x1280 bytes each): 28 people, 14 mounts, 5 more mounts = 47. This makes them
48 + 14 + 5 = 67, and the same for the bodies' table 0x3AE2E0 (0x70 bytes each), which moves into a section of its own.
So does the table of the names and life bars over the units (0x411930, a player: 2 frames x 28 names, 2 x 28 bars, 0x140
bytes each, then 0x10 more): a 29th unit's name was written over the background colours of the others' bars.
Only numbers in instructions change, never their length; each is checked against the stock value first. How many people
are shown is still the limit 0x21FD0C (src/game/mods.cpp); one swing's hits, a bit a person: Dw3HitBit there."""
import sys
import weapons_xbe as w

P, M = 48, 19                       # people, mounts (14 + 5)
N, SLOT, BODY = P + M, 0x1280, 0x70
OLD_BODIES, OLD_N = 0x3AE2E0, 47

COUNT = {28: P, 42: P + 14, 47: N, 46: N - 1, 27: P - 1}
SITES = {
    28: """16BAF 16BFA 16416 45924 4592B 45D10 46137 46367 469DE 46B4B 46B64 750CF 751E8 75712 78B8C 856D9 8A734 8BAC3
           8BE92 B0658 B070C B0715""",
    42: '45DAD 4613C 4614B',
    47: '315FD 31E54 44ED7 457FF 45857 45930 45E01 45E5A 45EB1 46150 46C02 75153 75528 75D8F 75DBE 7606C 8BB47',
    46: '469BF 75094',
    27: '7891B 78F7C'}
BYTES = {                           # address: (stock, new)
    0x45C94: (47 * SLOT, N * SLOT), 0x45CB4: (47 * SLOT, N * SLOT),
    0x469C4: (46 * SLOT, (N - 1) * SLOT), 0x7508E: (46 * SLOT, (N - 1) * SLOT),
    0x75DB5: (46 * SLOT + 0xD2, (N - 1) * SLOT + 0xD2), 0x894BF: (28 * SLOT, P * SLOT),
    0x78BA0: (28 * BODY, P * BODY), 0x78CF6: (28 * BODY + 0xC, P * BODY + 0xC),
    0x78920: (27 * BODY + 0xC, (P - 1) * BODY + 0xC), 0x78F76: (27 * BODY + 0xC, (P - 1) * BODY + 0xC),
    # 0x8BAF0 sorts the slots in a list on its stack: 47 -> 67 pointers
    0x8BAF0: (0xCC, 0xCC + 4 * (N - 47)), 0x8BEDC: (0xCC, 0xCC + 4 * (N - 47))}
DISPS = {0x75522: (46 * SLOT, (N - 1) * SLOT)}
for a, d in ((0x8BAFE, 0xD4), (0x8BE78, 0xE0), (0x8BEA5, 0xE0), (0x8BEC8, 0xE0)): DISPS[a] = (d, d + 4 * (N - 47))
TABLE = {0x1692A: 0xC, 0x16A41: 0xC, 0x16C0B: 0, 0x16C3E: 0, 0x16C48: 0, 0x44ED2: 0, 0x44F04: 0, 0x44FE6: 'end',
         0x45001: 'last', 0x45028: 0, 0x4593A: 0, 0x713CB: 0}

OLD_TAGS, TAG, OLD_TAG_END = 0x411930, 0x140, 0x411930 + 2 * 0x8C10
TAGS_AT = 0x2000                    # in the new section, after the bodies (N * BODY = 0x1D50)
def tags(c): return 4 * c * TAG     # one player's names and bars; the 0x10 bytes after them: button, unit, side


def patch_tags(x, va):
    """the names and bars: the setup 0x87B60, the button 0x87CC0, a name 0x87D00, a bar 0x886F0, the loop 0x89140"""
    a28, a48, half28, half48, n = tags(28), tags(P), tags(28) // 2, tags(P) // 2, 0
    for a, old, new in ((0x87B66, OLD_TAGS + 0x60, va + 0x60), (0x87B92, 28, P), (0x87C98, a28 + 0x10, a48 + 0x10),
                        (0x87C9D, OLD_TAG_END + 0x60, va + 2 * (a48 + 0x10) + 0x60), (0x87CC6, a28 + 0x10, a48 + 0x10),
                        (0x87CDE, OLD_TAGS, va), (0x87D17, 28, P), (0x8870A, 28, P), (0x8916A, a28 + 0x10, a48 + 0x10),
                        (0x89183, OLD_TAGS, va)):
        n += w.imm_patch(x, a, old, new)
    for a, d in ((0x87C16, 0x45A0), (0x87C33, 0x45B0), (0x87C4D, 0x4630), (0x87C56, 0x4618), (0x87C5C, 0x4619),
                 (0x87C62, 0x461A), (0x87C68, 0x461B), (0x87C6F, 0x461C)):   # the bars' setup, from a name's (esi - 0x60)
        n += w.disp_patch(x, a, d, d - half28 + half48)
    n += w.disp_patch(x, 0x87B80, a28 - 0x60, a48 - 0x60)
    for a, d in ((0x87CE8, 0), (0x87CF5, 0), (0x89189, 4), (0x891A2, 8), (0x89306, 4), (0x89319, 8), (0x8932A, 0),
                 (0x8935A, 0), (0x89370, 8), (0x89445, 0)):
        n += w.disp_patch(x, a, a28 + d, a48 + d)
    assert n == 29, n
    return n


def patch(data):
    x = bytearray(data)
    if any(s[0] == '.units' for s in w.sections(x)): return None
    assert any(s[0] == '.xlweap' for s in w.sections(x)), 'run weapons_xbe.py first'
    size = (TAGS_AT + 2 * (tags(P) + 0x10) + 0xFFF) & ~0xFFF
    w.NAME, w.MEMORY, w.SIZE = b'.units\0\0', size, 0x1000          # zeros: the rest is only memory
    va, raw = w.add_section(x, max((s[1] + s[2] + 0xFFF) & ~0xFFF for s in w.sections(x)))
    x += bytes(w.SIZE)
    n = 0
    for old, at in SITES.items():
        for a in at.split(): n += w.imm_patch(x, int(a, 16), old, COUNT[old])
    for a, (old, new) in BYTES.items(): n += w.imm_patch(x, a, old, new)
    for a, (old, new) in DISPS.items(): n += w.disp_patch(x, a, old, new)
    for a, k in TABLE.items():
        off = lambda c: c * BODY if k == 'end' else (c - 1) * BODY if k == 'last' else k
        n += w.imm_patch(x, a, OLD_BODIES + off(OLD_N), va + off(N))
    want = sum(len(s.split()) for s in SITES.values()) + len(BYTES) + len(DISPS) + len(TABLE)
    assert n == want, (n, want)
    n += patch_tags(x, va + TAGS_AT)
    print(f'{n} numbers changed; bodies table at {va:#x}, names and bars at {va + TAGS_AT:#x}, section {size:#x}')
    return bytes(x)


if __name__ == '__main__':
    for path in sys.argv[1:]:
        out = patch(open(path, 'rb').read())
        if out is None:
            print(path, 'has it already')
            continue
        open(path, 'wb').write(out)
