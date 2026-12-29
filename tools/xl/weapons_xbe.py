r"""DRAFT (not installed): room for XL's 5th weapons (ids 130-170) in default.xbe.

    py -3 weapons_xbe.py <default.xbe> [--dry]      (run after tools\xl\items_xbe.py: needs .xlitem's header layout)

Design: side-session-notes xl_5th_weapons_port.md. In short, as XL (SLUS_206.17):
  * the Xbox's 0x82 "not owned" / empty cell and its NPC weapon codes 0x82 / 0x83 (soldier bow / crossbow) become
    XL's 0xAB / 0xAC, so ids 130-170 are free (every site: IMM below);
  * a new section .xlweap holds the grown tables, every instruction addressing the old ones is repointed (the same
    instruction length, only the 32-bit address changes):

  owned records 0x264340  16 bytes x 130 (+0xB = id, 0x82 none) -> .xlweap + OWNED, 256 records (codes up to 0xDC
                          index it at the box spawn 0x79D12, as XL indexes its own table by code); 171-255 stay none
  weapon names  0x237FA0  4 x 130 (0x2381A8 = another table)    -> + NAMES, 256 (130-170 XL's, 171-255 "?")
  "new" flags   0x3F3578  1 x 130 (0x3F35FC = another field)    -> + NEWF, 256 (+ 16 bytes slack: the clear at
                                                                   0x7A672 is rep stosd ecx dwords + one stosw)
  picture tex   0x423198  4 x 90 (0x89E60 builds them)          -> + PIC_TEX, 131
  picture pal   0x423560  4 x 90                                -> + PIC_PAL, 131
  Weapon page   0x277EC4  4 dwords (0x277ED4 / 0x277ED8 follow) -> + WLIST, 5 (+ 3 spare)

  new data: + PRESET5 the 41 5th records in the Xbox's 16-byte format (from XL 0x28A9A0, converted), + INFO5 their
  41 info entries (0x38 bytes: the 3rd weapon's entry; mesh index the 3rd's until the meshes are converted),
  + XLFLAGS XL's raw u64 flags per 5th (for the C side: bits that don't fit the Xbox's u32), + STRINGS the names,
  + PICS the 41 pictures (LINKDAT2 2264-2304, the exact format of linkdataUS 1266's entries).

The stock info 0x266E10 (89) and 4th presets 0x268C00 (41) stay where they are: the getters / record makers are
hooked for 0x82-0xAA (src/game/xl_weapons.cpp draft).

Unlike items_xbe.py nothing here back-dates files; --dry patches a copy in memory and only reports."""
import os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import capstone
from capstone import x86

NAME = b'.xlweap\0'
VA_EXPECTED = 0x640000        # after .xlitem (0x5B2000 + 0x8E000)
NREC = 256
OWNED, PRESET5, INFO5, NAMES, NEWF, WLIST = 0x0000, 0x1000, 0x1300, 0x1C00, 0x2000, 0x2110
PIC_TEX, PIC_PAL, XLFLAGS, STRINGS, STRINGS_END = 0x2200, 0x2500, 0x2800, 0x2A00, 0x3000
CELL4 = 0x3000                                 # the Weapon page cell 4's packets (2 x 0x150), filled at run time
SPARK19 = 0x3F00                               # XL's hit effect type 0x19 (0x30 bytes), written at run time
                                               # (src/game/xl_weapon_fx.cpp); no bytes needed here
PICS, PIC_SIZE, FIFTH = 0x4000, 0x6440, 41
SIZE = PICS + FIFTH * PIC_SIZE                 # file data
# The weapon detail panel (draw 0x2D1A0, set up at 0x2DE60; the Weapon page, the Database, the results' All Weapons
# and GET WEAPON): one draw packet a player, 0x6030 bytes, in an array at 0x359C20 with other data right after it. Its
# 5 attribute names get 15 letters each (from + 0x1940, 0xC30 apart), so XL's "Meat Bun Recovery" (17; XL's own
# string, 0x252F80[0x1A]) was cut to "Meat Bun Recove". XL's panel draw (SLUS_206.17 0x1FEDA0) gives each name 18
# letters (0x1FF3EC / 0x1FF488 / 0x1FF570: 0x12, rows 0xEA0 apart, the values after them at + 0x6400), with the same
# width test (0x78) and two-line wrap. Here the same: the array moves to .xlweap's memory past its file data, each
# packet 3 x 5 letters (0xC30) longer, everything after the names moved down (patch_panel).
PANEL = (SIZE + 0xFFF) & ~0xFFF                # .xlweap + PANEL: 2 packets
PANEL_OLD, LETTER = 0x6030, 0xD0
PANEL_GROW = 5 * 3 * LETTER
PANEL_SIZE = PANEL_OLD + PANEL_GROW
PANEL_END = (PANEL + 2 * PANEL_SIZE + 0xFFF) & ~0xFFF
# + ITEM_TEXT: memory for tools\xl\items_xbe.py (the item detail box and the Personal page packets, grown for the PAL
# packs' longer item names and descriptions: .xlitem has no room left); items_xbe.py's DETAIL is VA_EXPECTED + ITEM_TEXT
ITEM_TEXT, ITEM_TEXT_SIZE = PANEL_END, 0x2F000
MEMORY = ITEM_TEXT + ITEM_TEXT_SIZE
NONE, BOW, XBOW = 0xAB, 0xAB, 0xAC             # XL's codes
STOCK_PICS, PICS_TOTAL = 90, 90 + FIFTH        # 0-88 + "?" (89), then 90 + (id - 130)

# old table: (va, entry bytes, entries, new offset). An address counts only inside [va, va + size * n): the neighbours
# (0x2381A8 BG kind names, 0x264B60 unlock flags, 0x3F35FC, 0x423300/0x423304, 0x4236C8, 0x277ED4/8) are other data.
TABLES = {
    'owned': (0x264340, 16, 130, OWNED),
    'names': (0x237FA0, 4, 130, NAMES),
    'newf': (0x3F3578, 1, 130, NEWF),
    'pictex': (0x423198, 4, 90, PIC_TEX),
    'picpal': (0x423560, 4, 90, PIC_PAL),
    'wlist': (0x277EC4, 4, 4, WLIST),
}
KEEP = {0x87C9D}   # cmp eax, 0x4231B0: the end of a 0x8C10-stride loop (0x87B79), not the picture array
EXTRA = {0xBAA89: (0x264B6B, OWNED + NREC * 16 + 0xB)}   # new game's loop end: cmp esi, 0x264B6B (owned + 130 * 16 + 0xB)

# immediates: (va of the instruction): (old, new, what). Patched through capstone's imm offset/size, checked.
IMM = {
    # unit +0x257 soldier codes (0x11AB0, NPC branch)
    0x11BF5: (0x83, XBOW, 'crossbow soldier: mov byte [eax+0x257], 0x83'),
    0x11CAA: (0x82, BOW, 'bow soldier: mov byte [eax+0x257], 0x82'),
    # Weapon page (0x1E100 draw, 0x1E910 select, 0x1E970 equip, 0x1E9E0 fill)
    0x1E218: (0x82, NONE, 'cell: 4th mark unless "?" (XL marks 5th too: 0x20B2BC)'),
    0x1E922: (0x82, NONE, 'cell >= none: no detail'),
    0x1E978: (0x82, NONE, 'cell >= none: cannot equip'),
    0x1EA1E: (0x82, NONE, 'fill: none value + owned compare (dl)'),
    # Database (0x24290 grid, 0x247A0 usable-by, 0x24B00 detail, 0x24B60 fill, 0x24C00.. moves)
    0x244E1: (0x82, NONE, 'grid: 4th mark unless "?"'),
    0x247BB: (0x82, NONE, 'usable-by: id < none'),
    0x24B1C: (0x82, NONE, 'detail: id < none'),
    0x24B8D: (0x82, NONE, 'fill: mov ecx, 0x82 = none value AND id bound (XL: 0xAB = 171 both)'),
    0x24C6B: (0x82, NONE, 'move: cell < none'),
    0x24CE4: (0x82, NONE, 'open: cell < none'),
    0x24E6F: (0x82, NONE, 'up: cell < none'),
    0x24EE2: (0x82, NONE, 'down: cell < none'),
    0x2D1B5: (0x82, NONE, 'detail box 0x2D1A0: [0x3443A0] < none'),
    0x2F01A: (0x82, NONE, 'stat bars: id == none -> skip'),
    0x2F43A: (0x82, NONE, 'stat bars (2): id == none -> skip'),
    # stage boxes
    0x7974D: (0x82, NONE, 'pickup 0x796E0: owned? cmp bl, 0x82'),
    0x79D12: (0x82, NONE, 'spawn: cmp byte [code*16 + owned+0xB], 0x82'),
    # results / GET ITEM
    0x7A45C: (0x82, NONE, 'results grid: cell < none'),
    0x7ABB4: (0x82, NONE, 'results page: id loop bound over new flags'),
    0x7AC39: (0x82, NONE, 'results grid'),
    0x7AC98: (0x82, NONE, 'results page: id loop bound'),
    0x7AD06: (0x82, NONE, 'results grid'),
    0x7AED6: (0x82, NONE, 'results grid'),
    0x7B4D3: (0x82, NONE, 'GET ITEM owned: cmp [owned+0xB], 0x82; sbb (owned = byte < none)'),
    # pictures
    0x89E06: (0x82, NONE, '0x89E00: none -> "?" picture 89 (hooked before: Dw3XlBgWeaponPicture)'),
    # new game 0xBAA50
    0xBAA82: (0x82, NONE, 'mov byte [esi], 0x82'),
    # info getters / apply
    0xE7404: (0x82, NONE, '0xE7400: id >= none -> NPC info'),
    0xE740B: (0xFFFFFF7E, 0x100000000 - NONE, '0xE7400: add eax, -0x82'),
    0xE7780: (0x82, NONE, '0xE7780: id >= none -> NPC info'),
    0xE7787: (0xFFFFFF7E, 0x100000000 - NONE, '0xE7780: add eax, -0x82'),
    0xE7834: (0x82, NONE, '0xE7830: id >= none -> NPC'),
    0xE783B: (0xFFFFFF7E, 0x100000000 - NONE, '0xE7830: add eax, -0x82'),
    # page counts 5 -> 6 (Database and the results' All Weapons view share 0x24B60 / 0x24290)
    0x1DAFC: (4, 5, 'Database WEAPONS: last page (L from page 0)'),
    0x1DB40: (4, 5, 'Database WEAPONS: past the last page (R)'),
    0x24312: (5, 6, 'grid label "%d/%d" page count'),
    0x7ADD0: (4, 5, 'results All Weapons: last page'),
    0x7AE2F: (4, 5, 'results All Weapons: past the last page'),
    # new flags clear (0x7A670: rep stosd 0x20 dwords + stosw = 0x82 bytes) -> 0x40 dwords + stosw (0x102: NEWF slack)
    0x7A672: (0x20, 0x40, 'new flags clear'),
    # picture builder / release: 90 -> 131 (byte offsets; the 0x5A count at 0x89F28 is an imm8, a hook)
    0x89EA7: (0x168, 4 * PICS_TOTAL, 'builder alloc loop'),
    0x89FDD: (0x168, 4 * PICS_TOTAL, 'release loop'),
    # Weapon page: 4 -> 5 (the cursor's "outside the list" value 4 becomes 5). GUESS-level: needs the layout step
    0x1E2DA: (4, 5, 'draw loop over the cells'),
    0x1E910: (4, 5, 'select: cursor >= 5 = none'),
    0x1E68B: (4, 5, 'init cursor = none'),
    0x1EC14: (4, 5, 'cursor = none'),
    0x1EDB1: (4, 5, 'cursor = none'),
    0x1EA4C: (4, 5, 'fill loop (the C fill replaces it anyway)'),
}
# .data: 0xE7920's NPC rows (0x23C6C4 + kind * 16, 4 ids): kind 14 = bow soldiers, 15 = crossbow (XL: 0xAB.. / 0xAC..)
DATA = {0x23C6C4 + 14 * 16: (b'\x82' * 4, bytes([BOW]) * 4), 0x23C6C4 + 15 * 16: (b'\x83' * 4, bytes([XBOW]) * 4)}

PANEL_VA = VA_EXPECTED + PANEL
_g = lambda v: v + PANEL_GROW                  # an offset after the names, moved down
# the panel: (va of the instruction): (old, new, what), an immediate (PANEL_IMM) or a displacement (PANEL_DISP)
PANEL_IMM = {
    0x2D1DB: (PANEL_OLD, PANEL_SIZE, 'draw: imul ecx, player, size'),
    0x2D1E1: (0x359C20, PANEL_VA, 'draw: add ecx, array'),
    0x2D8A1: (15, 18, "draw: an empty row's letters"),
    0x2D8A8: (15 * LETTER, 18 * LETTER, "draw: an empty row's name (imul row)"),
    0x2DA8F: (15, 18, "draw: a row's letters"),
    0x2DA96: (15 * LETTER, 18 * LETTER, "draw: a row's name (imul row)"),
    0x2DC56: (PANEL_OLD // 16, PANEL_SIZE // 16, 'draw: the length drawn, 16 bytes'),
    0x2DE6A: (0x359C20 + 0x380, PANEL_VA + 0x380, 'setup: the walk (from + 0x380)'),
    0x2DE76: (PANEL_OLD // 16 - 1, PANEL_SIZE // 16 - 1, "setup: the packet's length after its header"),
    0x2E0C5: (15, 18, "setup: a row's letters"),
    0x2E0FC: (15 * LETTER, 18 * LETTER, "setup: the next row's name"),
    0x2E14B: (PANEL_OLD, PANEL_SIZE, "setup: the walk's step"),
    0x2E154: (0x359C20 + 0x380 + 2 * PANEL_OLD, PANEL_VA + 0x380 + 2 * PANEL_SIZE, 'setup: its end'),
}
PANEL_DISP = {
    0x2D8E7: (0x5630, _g(0x5630), "draw: an empty row's value"),
    0x2DB34: (0x5630, _g(0x5630), "draw: a row's value"),
    0x2DB64: (0x6010, _g(0x6010), 'draw: the cursor box'), 0x2DB74: (0x6012, _g(0x6012), ''),
    0x2DB7E: (0x6014, _g(0x6014), ''), 0x2DB94: (0x6020, _g(0x6020), ''), 0x2DBA7: (0x6022, _g(0x6022), ''),
    0x2DBB1: (0x6024, _g(0x6024), ''), 0x2DC15: (0x6003, _g(0x6003), ''), 0x2DC20: (0x6003, _g(0x6003), ''),
    0x2E054: (0x52B0, _g(0x52B0), 'setup: the values (from + 0x380)'),
    0x2E13F: (0x5C10, _g(0x5C10), 'setup: the cursor box (from + 0x380)'),
}

XL_PRESET5, XL_NAMES, XL_INFO = 0x28A9A0, 0x253080, 0x283270
XB_INFO, XB_PRESET4 = 0x266E10, 0x268C00


def u32(x, o): return struct.unpack_from('<I', x, o)[0]


def sections(x):
    base, n, sh = u32(x, 0x104), u32(x, 0x11C), u32(x, 0x120)
    out = []
    for i in range(n):
        fl, va, vs, ra, rs, na = struct.unpack_from('<6I', x, sh - base + i * 56)
        out.append((x[na - base:x.find(b'\0', na - base)].decode(), va, vs, ra, rs, sh - base + i * 56))
    return out


def fo(x, va):
    for n, v, vs, ra, rs, h in sections(x):
        if v <= va < v + rs: return ra + va - v
    raise KeyError(hex(va))


# ---- XL data ----
def xl_elf():
    import arch
    return open(os.path.join(arch.XD, 'SLUS_206.17'), 'rb').read()


def xl_off(e, va):
    phoff, phn, phs = u32(e, 0x1C), struct.unpack_from('<H', e, 0x2C)[0], struct.unpack_from('<H', e, 0x2A)[0]
    for i in range(phn):
        t, off, v, pa, fs, ms = struct.unpack_from('<6I', e, phoff + i * phs)
        if t == 1 and v <= va < v + fs: return va - v + off
    raise KeyError(hex(va))


def xl_str(e, va): o = xl_off(e, va); return e[o:e.index(b'\0', o)]


def convert(rec24):
    """XL 24-byte weapon record -> (Xbox 16-byte record, XL u64 flags, effect items that don't fit)"""
    out = bytearray(16)
    for s in range(5):
        k, lv = rec24[2 * s], rec24[2 * s + 1]
        out[2 * s] = 0x19 if k == 0x28 else (k if k < 25 else k + 2)   # XL items 25-39 = port 27-41
        out[2 * s + 1] = lv                                              # (an empty slot keeps its byte: Xbox 0x19 01)
    out[0xA], out[0xB] = rec24[0xA], rec24[0xB]
    fl, = struct.unpack_from('<Q', rec24, 0x10)
    xb = (fl & 0x1FFFFFF) | (((fl >> 40) & 0x1F) << 25)            # items 0-24; XL 40-44 -> 25-29
    struct.pack_into('<I', out, 0xC, xb)
    lost = [b for b in range(25, 40) if fl >> b & 1] + [b for b in (45, 46) if fl >> b & 1] \
        + [b for b in range(47, 64) if fl >> b & 1]
    return bytes(out), fl, lost


def check_4th(x, e):
    """the converter on XL's 4th presets (0x28A5C0) against the Xbox's 0x268C00: must be exact"""
    bad = 0
    for i in range(41):
        r, _, lost = convert(e[xl_off(e, 0x28A5C0 + 24 * i):][:24])
        xb = x[fo(x, XB_PRESET4 + 16 * i):][:16]
        if r != xb or lost: bad += 1; print('4th mismatch', 89 + i, r.hex(), xb.hex(), lost)
    return bad


def section_data(x, e, ld_xl, va):
    d = bytearray(SIZE)
    # owned: the stock 130 (0x82 -> 0xAB), 130-255 empty
    for i in range(NREC):
        r = bytearray([0x19, 0] * 5 + [0, NONE]) + bytes(4)
        if i < 130:
            r = bytearray(x[fo(x, 0x264340 + 16 * i):][:16])
            if r[0xB] == 0x82: r[0xB] = NONE
        elif i < 171:
            r[0xA] = i                                   # as XL's 5th presets: +0xA = id (0xE7400 hook maps it)
        d[OWNED + 16 * i:OWNED + 16 * i + 16] = r
    # 5th presets, XL flags
    for c in range(FIFTH):
        r, fl, lost = convert(e[xl_off(e, XL_PRESET5 + 24 * c):][:24])
        assert r[0xB] == 130 + c and r[0xA] == 130 + c, (c, r.hex())
        d[PRESET5 + 16 * c:PRESET5 + 16 * c + 16] = r
        struct.pack_into('<Q', d, XLFLAGS + 8 * c, fl)
    # 5th info: the 3rd's entry (XL: same floats, same attack; flags 0x04000000). +0x30 mesh index: the 3rd's for now
    for c in range(FIFTH):
        d[INFO5 + 0x38 * c:INFO5 + 0x38 * (c + 1)] = x[fo(x, XB_INFO + 0x38 * (48 + c)):][:0x38]
    # names: stock 0-129, XL's 130-170, "?" for 171-255
    s_at = STRINGS
    def put(text):
        nonlocal s_at
        assert s_at + len(text) + 1 <= STRINGS_END
        d[s_at:s_at + len(text) + 1] = text + b'\0'; a = va + s_at; s_at += (len(text) + 4) & ~3; return a
    q = put(b'?')
    for i in range(NREC):
        if i < 130: p = u32(x, fo(x, 0x237FA0 + 4 * i))
        elif i < 171: p = put(xl_str(e, u32(e, xl_off(e, XL_NAMES + 4 * i))))
        else: p = q
        struct.pack_into('<I', d, NAMES + 4 * i, p)
    # pictures
    for c in range(FIFTH):
        pic = ld_xl.get(2264 + c)
        assert len(pic) == PIC_SIZE and pic[:4] == b'TIM2'
        d[PICS + PIC_SIZE * c:PICS + PIC_SIZE * (c + 1)] = pic
    return d


def refs(x):
    """(insn va, file offset of its 32-bit address, old value, table) for every instruction addressing a TABLES table"""
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32); md.detail = True; md.skipdata = True
    out = []
    for name, va, vs, ra, rs, h in sections(x):
        if name != '.text': continue
        for i in md.disasm(x[ra:ra + rs], va):
            if i.id == 0 or i.address in KEEP: continue
            for op in i.operands:
                if op.type == x86.X86_OP_MEM and op.mem.disp: v, off = op.mem.disp & 0xFFFFFFFF, i.disp_offset
                elif op.type == x86.X86_OP_IMM: v, off = op.imm & 0xFFFFFFFF, i.imm_offset
                else: continue
                for t, (a, sz, n, new) in TABLES.items():
                    if a <= v < a + sz * n and (off and (op.type != x86.X86_OP_IMM or i.imm_size == 4)):
                        o = ra + i.address - va + off
                        assert u32(x, o) == v, hex(i.address)
                        out.append((i.address, o, v, t, f'{i.mnemonic} {i.op_str}'))
    return out


def imm_patch(x, a, old, new):
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32); md.detail = True
    o = fo(x, a)
    i = next(md.disasm(bytes(x[o:o + 16]), a, 1))
    imms = [op for op in i.operands if op.type == x86.X86_OP_IMM]
    assert len(imms) == 1, (hex(a), i.op_str)
    size, at = i.imm_size, o + i.imm_offset
    cur = int.from_bytes(x[at:at + size], 'little')
    neww = new & ((1 << 8 * size) - 1)
    if cur == neww: return 0
    assert cur == old & ((1 << 8 * size) - 1), (hex(a), i.mnemonic, i.op_str, hex(cur))
    if size == 1 and i.mnemonic not in ('mov',) and not i.op_str.startswith(('byte', 'al', 'bl', 'cl', 'dl')):
        assert new < 0x80, (hex(a), 'imm8 sign-extends: needs a hook')
    x[at:at + size] = neww.to_bytes(size, 'little')
    return 1


def disp_patch(x, a, old, new):
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32); md.detail = True
    o = fo(x, a)
    i = next(md.disasm(bytes(x[o:o + 16]), a, 1))
    mems = [op for op in i.operands if op.type == x86.X86_OP_MEM]
    assert len(mems) == 1 and i.disp_size == 4, (hex(a), i.op_str)
    at = o + i.disp_offset
    cur = u32(x, at)
    if cur == new: return 0
    assert cur == old, (hex(a), i.mnemonic, i.op_str, hex(cur))
    struct.pack_into('<I', x, at, new)
    return 1


def patch_panel(x):
    """the detail panel's 18-letter names (PANEL_IMM / PANEL_DISP), on a file with .xlweap from before them too: .xlweap's
    size in memory to MEMORY, the patches it doesn't have yet. The count changed"""
    base, nsec, sec_addr = u32(x, 0x104), u32(x, 0x11C), u32(x, 0x120)
    n = 0
    for i in range(nsec):
        h = sec_addr - base + 56 * i
        va, vsize, name_at = u32(x, h + 4), u32(x, h + 8), u32(x, h + 20)
        if x[name_at - base:name_at - base + len(NAME)] != NAME: continue
        assert va == VA_EXPECTED, hex(va)   # PANEL_VA is in it
        if vsize < MEMORY:
            struct.pack_into('<I', x, h + 8, MEMORY)
            struct.pack_into('<I', x, 0x10C, max(u32(x, 0x10C), va + MEMORY - base))   # image size
            n += 1
        break
    else:
        raise ValueError('no .xlweap')
    n += sum(imm_patch(x, a, old, new) for a, (old, new, why) in PANEL_IMM.items())
    n += sum(disp_patch(x, a, old, new) for a, (old, new, why) in PANEL_DISP.items())
    return n


def add_section(x, va_hint):
    base, hsize, nsec, sec_addr = u32(x, 0x104), u32(x, 0x108), u32(x, 0x11C), u32(x, 0x120)
    secs = [struct.unpack_from('<9I20s', x, sec_addr - base + 56 * i) for i in range(nsec)]
    va = (max(s[1] + s[2] for s in secs) + 0xFFF) & ~0xFFF
    assert va == va_hint, hex(va)
    raw = (len(x) + 0xFFF) & ~0xFFF
    # items_xbe.py left: rows at sec_addr (after 0x10A64), then .xlitem's name (8) and page refs (4) = the header's end.
    # The 16th row goes where .xlitem's name is; that name and its refs move after it, then .xlweap's.
    rows_end = sec_addr + 56 * (nsec + 1)
    secs = [list(s) for s in secs]
    moved = []
    for s in secs:                                        # anything the new row would cover: its name + page refs
        if sec_addr + 56 * nsec <= s[5] < rows_end:
            moved.append(s)
    at = rows_end
    for s in moved:
        nm = bytes(x[s[5] - base:x.index(b'\0', s[5] - base) + 1])
        refs_ = bytes(x[s[7] - base:s[7] - base + 4])
        x[at - base:at - base + len(nm)] = nm; s[5] = at; at = (at + len(nm) + 3) & ~3
        x[at - base:at - base + 4] = refs_; s[7], s[8] = at, at + 2; at += 4
    name_at = at
    page_refs = name_at + len(NAME)
    end = page_refs + 4
    assert end - base <= min(s[3] for s in secs), 'no room in the header'
    rows = b''.join(struct.pack('<9I20s', *s) for s in secs)
    row = struct.pack('<9I20s', 0x3, va, MEMORY, raw, SIZE, name_at, 0, page_refs, page_refs + 2, bytes(20))
    x[sec_addr - base:sec_addr - base + len(rows) + 56] = rows + row
    x[name_at - base:name_at - base + len(NAME)] = NAME
    x[page_refs - base:page_refs - base + 4] = bytes(4)
    struct.pack_into('<I', x, 0x108, max(hsize, end - base))
    struct.pack_into('<I', x, 0x10C, va + MEMORY - base)
    struct.pack_into('<I', x, 0x11C, nsec + 1)
    x += bytes(raw - len(x))
    return va, raw


def patch(x, e, ld_xl):
    x = bytearray(x)
    if any(s[0] == NAME.rstrip(b'\0').decode() for s in sections(x)): return None
    assert any(s[0] == '.xlitem' for s in sections(x)), 'run items_xbe.py first'
    assert check_4th(x, e) == 0
    rs = refs(x)
    va, raw = add_section(x, VA_EXPECTED)
    d = section_data(x, e, ld_xl, va)   # reads the stock tables (owned, names) before anything is repointed
    x += d
    moved = 0
    for a, o, v, t, s in rs:
        old, sz, n, new = TABLES[t]
        struct.pack_into('<I', x, o, va + new + (v - old)); moved += 1
    for a, (old, new) in EXTRA.items():
        o = fo(x, a); i = bytes(x[o:o + 8]).find(struct.pack('<I', old)); assert i > 0, hex(a)
        struct.pack_into('<I', x, o + i, va + new)
    n = sum(imm_patch(x, a, old, new) for a, (old, new, why) in IMM.items())
    for a, (old, new) in DATA.items():
        o = fo(x, a); assert x[o:o + len(old)] == old, hex(a); x[o:o + len(new)] = new; n += 1
    n += patch_panel(x)
    return bytes(x), va, rs, n


if __name__ == '__main__':
    import arch
    e, ld_xl = xl_elf(), arch.xl()
    dry = '--dry' in sys.argv
    for p in [a for a in sys.argv[1:] if not a.startswith('--')]:
        r = patch(open(p, 'rb').read(), e, ld_xl)
        if r is None:   # patches added since (patch_panel): only the ones it doesn't have yet
            x = bytearray(open(p, 'rb').read())
            n = patch_panel(x)
            print(p, f'already has .xlweap; {n} patches added')
            if n and not dry: open(p, 'wb').write(x)
            continue
        x, va, rs, n = r
        from collections import Counter
        print(f'{p}: .xlweap at {va:08X}, {len(rs)} addresses repointed {dict(Counter(t for *_, t, s in rs))}, '
              f'{n} immediates / data patched, file {len(x):#x}')
        for a, o, v, t, s in rs: print(f'  {a:06X} {t:6} {v:08X}  {s}')
        if not dry: open(p, 'wb').write(x)
