r"""Room for XL's items in default.xbe: py -3 items_xbe.py <default.xbe> [more .xbe ...]

The Xbox holds exactly 25 items, and each item table has other data right after it. XL adds 15 (its 25-39); here they
are the Xbox's items 27-41 (XL's + 2): 25 stays "no item" (an empty owned slot and every empty equip slot hold 25 and
are tested for it, and the item picture bank's picture 25 is the "?"), and 26 stays unused (the bank's blank picture).
A new section, .xlitem, takes 42-entry copies of the item tables, and every instruction addressing the old ones
(tools\xl\item_refs.py) is repointed there, the same instruction length (only its 32-bit address changes):

  owned items  0x26430C  2 bytes an item (item, level; 25 = not owned)      -> .xlitem + 0x000
  item info    0x2654C0  8 bytes (effect mask dword, kind, drop weight      -> .xlitem + 0x100; entry 25 is what an
                         running total, levels)                                empty slot reads today (the stock bytes
                                                                               at 0x265588, another table's start)
  "new" flags  0x3F37A0  a byte an item (results screen)                     -> .xlitem + 0x300
  item names   0x237ED0  a string pointer an item (25 null)                  -> .xlitem + 0x380
  item texts   0x237F38  a string pointer an item: a stat item's stat name,  -> .xlitem + 0x480
                         a special item's effect (25 null)
  strings      the names and texts of items 27-41 (from XL's executable)   -> .xlitem + 0x600

The owned items are part of the save, a raw copy of the block 0x2469C0-0x264BF0; the old table stays in it, kept in
step by src/game/xl_items.cpp (items 0-24; 27-41 beside the save). Items 27-41's info, names and texts are
written here from XL's executable, so both modes have them (xl_data).

The section headers move from 0x10354 to the header's free space after 0x10A64 (the first section starts at file
0x1000) so a 15th fits. Section digests are not updated (the PC runtime doesn't check them; a real Xbox install
would). Running it again on a patched file adds only byte patches it doesn't have yet."""
import os, shutil, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import item_refs

NAME = b'.xlitem\0'
SIZE = 0x1000
ITEMS = 42
OWNED, INFO, NEW, NAMES, TEXTS, STRINGS = 0x000, 0x100, 0x300, 0x380, 0x480, 0x600
OLD = {'owned': (0x26430C, 2, 25), 'info': (0x2654C0, 8, 25), 'new': (0x3F37A0, 1, 25), 'names': (0x237ED0, 4, 25),
       'texts': (0x237F38, 4, 25)}
NEW_AT = {'owned': OWNED, 'info': INFO, 'new': NEW, 'names': NAMES, 'texts': TEXTS}
# bytes (VA: stock, new)
BYTES = {
    # a test of an owned item that took any item >= 25 as "not owned": cmp [owned + item * 2], 25; jae -> je (0x7A600,
    # the results' new-or-better check)
    0x7A610: (b'\x73', b'\x74'),
    # the Item page's "no item" tests, cmp reg, 25 then jge: 26 is an empty equipped slot there and 27-41 are items,
    # so the compare becomes 42 (never taken) and src/game/xl_items.cpp's hooks there jump for 25 and 26
    0x267E4: (b'\x19', b'\x2a'),   # cmp esi (the hovered cell's item)
    0x26845: (b'\x19', b'\x2a'),   # cmp esi (an equipped slot's item)
    0x268A3: (b'\x19', b'\x2a'),   # cmp ebx (the picked cell's item)
    0x26B83: (b'\x19', b'\x2a'),   # cmp eax (the slot's item, to unequip)
    0x1DE41: (b'\x19', b'\x2a'),   # the Database's item viewer: cmp eax (the first cell's item)
    0x1DF62: (b'\x19', b'\x2a'),   # cmp eax (the hovered cell's item)
    # the results' All Items view (0x7B0C0, the item viewer's grid): its "no item" compares (cmp eax, 0x19)
    0x7B134: (b'\x19', b'\x2a'),   # first draw
    0x7B219: (b'\x19', b'\x2a'),   # after up
    0x7B2D1: (b'\x19', b'\x2a'),   # after down / right
    0x7A4A9: (b'\x19', b'\x2a'),   # left / right helper 0x7A490
    # the random stat box (0xC7B10, type 0): its weights' total from item 29's running weight (XL's three stat items
    # 27-29 after 0-12; the pick past 12 is src/game/xl_items.cpp's Dw3XlStatBox)
    0xC7B5E: (b'\x65\x21\x5b\x00', b'\xed\x21\x5b\x00'),
    # XL's random stat box levels (XL 0x1D0820 / 0x152760; notes\xl_items.md "Stat box caps"): the tier's chance rows
    # (4 bytes a row, by rank) move to .xlitem + 0xFC0 with XL's two new rows 11-12 and zero rows 13-15 (XL's padding),
    # and the rank clamps go from row 10 to XL's 13. On row 13 the tier loop runs to 4 (XL ships it so: levels up to 5
    # x the item's level count, Peacock Urn +75), as the user chose.
    0xC7AB4: (b'\x88\x55\x26\x00', b'\xc0\x2f\x5b\x00'),   # movzx ecx, byte [ebx + esi*4 + rows]
    0xC7A88: (b'\x0b', b'\x0e'), 0xC7A8C: (b'\x0a', b'\x0d'),   # 0xC7A80: rank < 14, else 13
    0xC7B17: (b'\x0b', b'\x0e'), 0xC7B1C: (b'\x0a', b'\x0d'),   # 0xC7B10: the same
    0x13178: (b'\x19', b'\x2a'),   # the battle's equipped items: cmp al (src/game/xl_items.cpp skips 25, 26)
}

MEMORY = 0x8E000            # .xlitem's size in memory (its file data: SIZE, then the pictures at PICS; then
                            # + 0x89000 the Challenge list's row packets, src/game/xl_challenge.cpp)
def _i(v): return struct.pack('<I', v)
def _moved(old, new): return (_i(old), _i(new))
LETTER = 0xD0               # a letter of a draw packet (0x7F3F0 pads the unused ones out to the max)

# Item names and descriptions: every screen's packet had 16 letters for a name and 55 for a description, with the next
# text right after them. XL's English needed 20 and 60 (11-02 / 11-08); the PAL packs' (src/game/lang_german.cpp) need
# 26 and 90 (German "Kaiserliches Pferdegschirr", the European German Art of War text; French "Éventail de Chef de
# Guerre", 83-letter descriptions), so the packets grow to NAME_LETTERS and DESC_LETTERS. item_text(...) gives the
# byte patches for a size; PREVIOUS (20 and 60, the detail boxes in .xlitem) is what files patched before have.
NAME_LETTERS, DESC_LETTERS = 26, 90
# The detail boxes and the Personal page's packets, too big for .xlitem now, live in .xlweap's memory past its data
# (tools\xl\weapons_xbe.py ITEM_TEXT: VA 0x640000 + 0x113000; that tool grows .xlweap to cover them)
DETAIL = 0x753000


def item_text(name_n, desc_n, detail, personal):
    grow = (name_n - 16) * LETTER + (desc_n - 55) * LETTER   # after the description: everything moves down this much
    b = {}
    # the results' GET ITEM box (0x7D350; the Database's item viewer and the results' All Items view draw it too):
    # one draw packet, the name at + 0x150 (16 letters), the description at + 0xE50 (55; The Art of War's uses all 55),
    # the level digits after them
    desc = 0x150 + name_n * LETTER
    b.update({
        0x7DE9C: _moved(0x3CE0, 0x3CE0 + grow),          # its allocation
        0x7D387: _moved(0x3CD, 0x3CD + grow // 16),      # its length in 16 bytes, after the 16 header
        0x7D9DD: _moved(0x3CE, 0x3CE + grow // 16),      # the length drawn
        0x7D4AC: (b'\x10', bytes([name_n])),             # the name's letters
        0x7D4C5: _moved(0x10, name_n),                   # the name's letters faded in
        0x7D53E: _moved(0xE50, desc),                    # the description (a stat item's)
        0x7D594: _moved(0xE50, desc),                    # the description (a special item's)
        0x7D53B: (b'7', bytes([desc_n])), 0x7D591: (b'7', bytes([desc_n])),   # its letters
        0x7D5BF: _moved(0x3B00, 0x3B00 + grow),          # the level digits
        0x7D5D0: _moved(0x3B73, 0x3B73 + grow),          # the level digits faded in
    })
    # The Item page's detail box (0x2E170, set up at 0x2E5D0): one draw packet a player, 0x4050 bytes, in an array at
    # 0x365CB8 with other data right after it. Its name has 16 letters (0x420) and the description (0x1120, 55)
    # follows. The array moves to `detail` with each packet `grow` longer, everything after the description moved down.
    size = 0x4050 + grow
    desc = 0x420 + name_n * LETTER
    b.update({
        0x2E19C: _moved(0x4050, size),                   # imul esi, player, size
        0x2E1B4: _moved(0x365CB8, detail),               # add esi, array
        0x2E2D3: (b'\x10', bytes([name_n])),             # the name's letters
        0x2E352: _moved(0x1120, desc),                   # the description (a stat item's)
        0x2E38E: _moved(0x1120, desc),                   # the description (a special item's)
        0x2E3FD: _moved(0x3DD0, 0x3DD0 + grow),          # the level digits
        0x2E44F: _moved(0x4030, 0x4030 + grow), 0x2E45B: _moved(0x4040, 0x4040 + grow),
        0x2E46F: _moved(0x4032, 0x4032 + grow), 0x2E475: _moved(0x4034, 0x4034 + grow),
        0x2E47C: _moved(0x4042, 0x4042 + grow), 0x2E482: _moved(0x4044, 0x4044 + grow),
        0x2E4BC: _moved(0x4023, 0x4023 + grow), 0x2E4C4: _moved(0x4023, 0x4023 + grow),   # the cursor box
        0x2E4D4: _moved(0x405, 0x405 + grow // 16),      # the length drawn, 16 bytes
        0x2E61F: _moved(0x366038, detail + 0x380),       # the setup's walk (from + 0x380)
        0x2E62A: _moved(0x404, 0x404 + grow // 16),      # the packet's length after its header
        0x2E6BE: (b'\x10', bytes([name_n])),             # the name's letters, set up
        0x2E6F7: _moved(0xDA0, desc - 0x380),            # the description, set up
        0x2E34F: (b'7', bytes([desc_n])), 0x2E38B: (b'7', bytes([desc_n])), 0x2E6F4: (b'7', bytes([desc_n])),
        0x2E720: _moved(0x3A50, 0x3A50 + grow),          # the level digits, set up
        0x2E759: _moved(0x3C30, 0x3C30 + grow),          # the cursor box, set up
        0x2E765: _moved(0x4050, size),                   # the walk's step
        0x2E76E: _moved(0x36E0D8, detail + 0x380 + 2 * size),   # its end
    })
    # The Personal page (0x2BAE0, set up at 0x2CB40): one draw packet a player, 0xA070 bytes, an array at 0x345B18
    # with the equipped items' 5 names (16 letters each) in the middle (0x33E0, 0xD00 apart) and many fields after
    # them. The array moves to `personal` with each packet 5 x (name_n + 1) letters longer: the names go there (the
    # last letter always a blank), and the old names' letters stay in the packet as copies of that blank
    # (src/game/xl_items.cpp, Dw3XlPersonalNames: the packet is drawn whole, letter by letter).
    old, slot = 0xA070, (name_n + 1) * LETTER
    psize = old + 5 * slot
    b.update({
        0x2BAFB: _moved(old, psize),                     # imul ecx, player, size
        0x2BB01: _moved(0x345B18, personal),             # add ecx, array
        0x2C382: _moved(0xD00, slot),                    # a name's place: imul, slot
        0x2C38C: _moved(0x33E0, old),                    # ... from the packet's old end
        0x2C3C8: _moved(0xD00, slot),                    # (an empty slot's)
        0x2C3D2: _moved(0x33E0, old),
        0x2C37A: (b'\x10', bytes([name_n + 1])),         # its letters
        0x2C3C0: (b'\x10', bytes([name_n + 1])),
        0x2C9A9: _moved(old // 16, psize // 16),         # the length drawn, 16 bytes
        0x2CB48: _moved(0x345B18, personal),             # the setup's walk
        0x2CB51: _moved(old // 16 - 1, psize // 16 - 1), # the packet's length after its header
        0x2D177: _moved(old, psize),                     # the walk's step
        0x2D183: _moved(0x345B18 + 2 * old, personal + 2 * psize),   # its end
    })
    return b, detail + 0x380 + 2 * size, personal + 2 * psize


_t, _detail_end, _ = item_text(NAME_LETTERS, DESC_LETTERS, DETAIL, 0)
PERSONAL = (_detail_end + 0xFFF) & ~0xFFF
_t, _, PERSONAL_END = item_text(NAME_LETTERS, DESC_LETTERS, DETAIL, PERSONAL)
BYTES.update(_t)
PREVIOUS = {a: v[1] for a, v in item_text(20, 60, 0x5B3000, 0x5BC000)[0].items()}
KEEP = {0xC7AB0,     # [ebx + esi*4 + 0x265588]: a table of its own right after the item info
        0x354C5, 0xBB071}  # cmp reg, 0x264320: the end of a loop over the character records, inside the owned range


def u32(x, o): return struct.unpack_from('<I', x, o)[0]


def patch(x):
    x = bytearray(x)
    base, hsize, isize = u32(x, 0x104), u32(x, 0x108), u32(x, 0x10C)
    nsec, sec_addr = u32(x, 0x11C), u32(x, 0x120)
    secs = [struct.unpack_from('<9I20s', x, sec_addr - base + 56 * i) for i in range(nsec)]
    for s in secs:
        o = s[5] - base
        if x[o:o + len(NAME)] == NAME: return None   # already patched
    fo = lambda va: next(s[3] + va - s[1] for s in secs if s[1] <= va < s[1] + s[4])
    va = (max(s[1] + s[2] for s in secs) + 0xFFF) & ~0xFFF
    raw = (len(x) + 0xFFF) & ~0xFFF

    # the section's contents
    d = bytearray(SIZE)
    o0, sz, n = OLD['owned']; d[OWNED:OWNED + sz * n] = x[fo(o0):fo(o0) + sz * n]
    for i in range(n, ITEMS): struct.pack_into('<BB', d, OWNED + 2 * i, 25, 0)
    o0, sz, n = OLD['info']; d[INFO:INFO + sz * (n + 1)] = x[fo(o0):fo(o0) + sz * (n + 1)]   # + entry 25 as today
    for t in ('names', 'texts'):   # 25-41 null, as the stock 25
        o0, sz, n = OLD[t]; d[NEW_AT[t]:NEW_AT[t] + sz * n] = x[fo(o0):fo(o0) + sz * n]

    # repoint the code
    moved = 0
    for a, off, v, t, s in item_refs.refs(bytes(x)):
        if a in KEEP or t not in OLD: continue
        o0, sz, n = OLD[t]
        if not (o0 <= v < o0 + sz * n): continue   # a neighbour of the table, not the table
        struct.pack_into('<I', x, off, va + NEW_AT[t] + (v - o0))
        moved += 1


    # section headers: copied to the header's free space with the new one after them
    new_hdrs = (base + hsize + 3) & ~3
    name_at = new_hdrs + 56 * (nsec + 1)
    page_refs = name_at + len(NAME)            # two 16-bit shared page reference counts
    end = page_refs + 4
    assert end - base <= min(s[3] for s in secs), 'no room in the header'
    hdr = b''.join(struct.pack('<9I20s', *s) for s in secs)
    new = struct.pack('<9I20s', 0x3, va, SIZE, raw, SIZE, name_at, 0, page_refs, page_refs + 2, bytes(20))
    hb = new_hdrs - base
    x[hb:hb + len(hdr) + 56] = hdr + new
    x[name_at - base:name_at - base + len(NAME)] = NAME
    x[page_refs - base:page_refs - base + 4] = bytes(4)
    struct.pack_into('<I', x, 0x108, end - base)             # header size
    struct.pack_into('<I', x, 0x10C, va + SIZE - base)       # image size
    struct.pack_into('<I', x, 0x11C, nsec + 1)
    struct.pack_into('<I', x, 0x120, new_hdrs)
    x += bytes(raw - len(x)) + d
    return bytes(x), va, moved


def grow_memory(x):
    """.xlitem's size in memory to MEMORY (on files patched before it had one): whether it changed"""
    base, nsec, sec_addr = u32(x, 0x104), u32(x, 0x11C), u32(x, 0x120)
    for i in range(nsec):
        h = sec_addr - base + 56 * i
        va, vsize, name_at = u32(x, h + 4), u32(x, h + 8), u32(x, h + 20)
        if x[name_at - base:name_at - base + len(NAME)] != NAME: continue
        assert va == 0x5B2000, hex(va)   # DETAIL is in it
        if vsize >= MEMORY: return False
        struct.pack_into('<I', x, h + 8, MEMORY)
        struct.pack_into('<I', x, 0x10C, max(u32(x, 0x10C), va + MEMORY - base))   # image size
        return True
    raise ValueError('no .xlitem')


# XL's items 25-39 as 27-41 in both modes (XL on PS2 is one game: its items work in the original modes too): their
# info (effect bits from XL_MASKS: their effects are done in src/game/xl_items.cpp), names and texts, from XL's
# executable
XL_ITEM_INFO, XL_NAMES = 0x28A230 - 0xFF800, 0x1536E0   # SLUS_206.17 file offsets: 16 bytes an item; name pointers
XL_NEW_ITEMS = range(25, 40)
XL_MASKS = {29: 0x40000000}   # effect bits (XL item -> bit; the Xbox's 0x10000000 and 0x20000000 are taken)


def xl_data(x, xl_elf):
    """items 27-41's info, names and texts written into .xlitem: whether anything changed"""
    base, nsec, sec_addr = u32(x, 0x104), u32(x, 0x11C), u32(x, 0x120)
    at = None
    for i in range(nsec):
        h = sec_addr - base + 56 * i
        if x[u32(x, h + 20) - base:u32(x, h + 20) - base + len(NAME)] == NAME:
            va, at = u32(x, h + 4), u32(x, h + 12)
    def xl_str(i):
        p, = struct.unpack_from('<I', xl_elf, XL_NAMES + 4 * i); o = p - 0xFF800
        return xl_elf[o:xl_elf.find(b'\0', o)]
    before = bytes(x[at:at + SIZE])
    s_at = STRINGS
    for j in XL_NEW_ITEMS:
        k = j + 2
        kind, weight, levels = xl_elf[XL_ITEM_INFO + 16 * j + 8:XL_ITEM_INFO + 16 * j + 11]
        struct.pack_into('<IBBBB', x, at + INFO + 8 * k, XL_MASKS.get(j, 0), kind, weight, levels, 0)
        for table, text in ((NAMES, xl_str(j)), (TEXTS, xl_str(40 + j))):
            assert s_at + len(text) + 1 <= MSG   # the message rows after them
            x[at + s_at:at + s_at + len(text) + 1] = text + b'\0'
            struct.pack_into('<I', x, at + table + 4 * k, va + s_at)
            s_at += (len(text) + 4) & ~3
    return bytes(x[at:at + SIZE]) != before


# The item pictures (0x89AE0, at the prep screen and each battle's load): one texture each from the picture bank,
# linkdataUS 1265 (27: items 0-24, the "?", a blank), into two 27-entry arrays (0x4237B0 the picture, 0x4234C8 its
# palette) with other data on both sides. XL's bank (LINKDAT2 1476, 42) could not just replace it: the builder loads
# the whole file into a passing buffer, and the bigger one did not fit at a battle's load (every battle crashed). So
# the stock file stays, XL's 15 pictures (items 27-41) are in .xlitem's file data at PICS (written here), the arrays
# move to .xlitem with 42 entries, and the builder makes 42 (src/game/xl_items.cpp gives 27-41 their data).
PICS, PIC_SIZE, PIC_COUNT = 0x30000, 0x5E40, 15     # a 160 x 144 TIM2 each
PIC_PALETTES, PIC_TEXTURES = 0x5DB000, 0x5DB100     # .xlitem + 0x29000: 42 dwords each
# .xlitem + 0x29200 to + 0x30000: the combo display's sprite packets (src/game/xl_combo.cpp)
_pal = lambda a: (a, _moved(0x4234C8, PIC_PALETTES))
_tex = lambda a: (a, _moved(0x4237B0, PIC_TEXTURES))
BYTES.update(dict([
    _pal(0x898F5), _tex(0x89909), _pal(0x8992F), _tex(0x89943), _pal(0x89969), _tex(0x8997D),   # the battle's
    _pal(0x899A3), _tex(0x899B7), _pal(0x899E3), _tex(0x899F7),                                 # equipped items
    _pal(0x89A9F), _tex(0x89ABE),                                                               # a picture drawn
    _tex(0x89AE8), _tex(0x89B01), _pal(0x89B07), _pal(0x89B20), _tex(0x89B4A), _pal(0x89B7E),   # the builder
    _tex(0x89C72), _tex(0x89C81), _tex(0x89C90), _pal(0x89C96), _pal(0x89CA5), _pal(0x89CB4),   # their release
    (0x89BAA, (b'\x1b', b'\x2a')),   # the builder makes 42 (its two other loops, cmp esi, 0x6C: hooks)
]))


# The pickup messages over a unit (0x7E010 queues code, unit; 0x7E430 draws): a row of 4 picture pieces a code (table
# 0x222A78, 16 bytes a row, codes 0-24; the pieces' places in the HUD texture at 0x2229D4). XL adds code 25 for the
# Scroll of Accuracy, "Attack x2 10 Secs" (SLUS 0x28B260, 6 pieces a row: axe, Attack x2, 10, Secs), whose pieces the
# Xbox's texture has too (its 2, 11, 22, 26; 22 is the 10, at 820, 144). The table moves to .xlitem + MSG with
# that row.
MSG = 0xE00
MSG_ROW_SCROLL = (2, 11, 22, 26)
BYTES.update({
    0x7E569: _moved(0x222A78, 0x5B2000 + MSG), 0x7E57E: _moved(0x222A7C, 0x5B2000 + MSG + 4),
    0x7E597: _moved(0x222A80, 0x5B2000 + MSG + 8), 0x7E59D: _moved(0x222A84, 0x5B2000 + MSG + 12),
    0x7E78F: _moved(0x222A78, 0x5B2000 + MSG),
})


def msg_table(x):
    """the message rows into .xlitem + MSG (the Xbox's 25, then the scroll's) and the stat box chance rows into
    .xlitem + STAT_ROWS_AT: whether anything changed"""
    base, nsec, sec_addr = u32(x, 0x104), u32(x, 0x11C), u32(x, 0x120)
    for i in range(nsec):
        h = sec_addr - base + 56 * i
        if x[u32(x, h + 20) - base:u32(x, h + 20) - base + len(NAME)] == NAME: break
    raw = u32(x, h + 12)
    stock = x[0x222A78 - 0xC660:0x222A78 - 0xC660 + 16 * 25]   # .data
    rows = bytes(stock) + struct.pack('<4I', *MSG_ROW_SCROLL)
    at = raw + MSG
    changed = False
    if x[at:at + len(rows)] != rows:
        x[at:at + len(rows)] = rows
        changed = True
    at = raw + STAT_ROWS_AT   # and the stat box chance rows (see BYTES 0xC7AB4)
    if x[at:at + len(STAT_ROWS)] != STAT_ROWS:
        x[at:at + len(STAT_ROWS)] = STAT_ROWS
        changed = True
    return changed


# The after-battle score screen (0xB5170) as XL lays it out with its COMBO row (XL dbase.bin 0x5BA850): WORTHY
# OPPONENTS, CLEAR TIME and BONUS 32 lines higher (their labels, lines and numbers), CLEAR TIME's time 24 further
# right (hook at 0xB55CD), so COMBO (drawn by src/game/xl_combo.cpp) takes BONUS's old place and POINTS stays. The
# officers' names go in 4 columns of 5 (hook at 0xB546A), 24 tall. Positions in 1/16 pixel (labels, lines) or pixels
# (numbers).
def _w(v, n): return v.to_bytes(n, 'little')
for _a, _n, _old in ((0xB53CB, 4, 0x1200), (0xB53F6, 2, 0x1240), (0xB540C, 2, 0x1080),     # WORTHY OPPONENTS
                     (0xB5526, 4, 0x1400), (0xB5557, 2, 0x1440), (0xB5566, 2, 0x1280),     # CLEAR TIME
                     (0xB5659, 4, 0x1600), (0xB5698, 2, 0x1640), (0xB56B4, 2, 0x1480)):    # BONUS
    BYTES[_a] = (_w(_old, _n), _w(_old - 0x200, _n))
for _a, _old in ((0xB54BE, 0x108), (0xB55C6, 0x128), (0xB55FF, 0x128), (0xB56D2, 0x148)):  # their numbers' y
    BYTES[_a] = (_w(_old, 4), _w(_old - 0x20, 4))
BYTES[0xB5442] = (bytes([0x14]), bytes([0x18]))                                            # names 24 tall
# (CLEAR TIME's time 24 further right: a hook, the displacement being a signed byte)


def xl_pictures(x, ld_xl):
    """XL's 15 item pictures into .xlitem's file data at PICS: whether anything changed"""
    base, nsec, sec_addr = u32(x, 0x104), u32(x, 0x11C), u32(x, 0x120)
    for i in range(nsec):
        h = sec_addr - base + 56 * i
        if x[u32(x, h + 20) - base:u32(x, h + 20) - base + len(NAME)] == NAME: break
    raw, rsize = u32(x, h + 12), u32(x, h + 16)
    d = ld_xl.get(1476)
    n, = struct.unpack_from('<I', d, 0); sizes = struct.unpack_from('<%dI' % n, d, 4)
    o = (4 + 4 * n + 15) & ~15; pics = []
    for s_ in sizes: pics.append(d[o:o + 16 * s_]); o += 16 * s_
    assert n == 42 and all(len(p_) == PIC_SIZE for p_ in pics[25:40])
    data = b''.join(pics[25:40])
    end = PICS + len(data)
    assert end <= MEMORY and raw + rsize == len(x), 'the section is not at the file end'
    if rsize == end and x[raw + PICS:raw + end] == data: return False
    if len(x) < raw + end: x += bytes(raw + end - len(x))
    x[raw + PICS:raw + end] = data
    struct.pack_into('<I', x, h + 16, end)
    return True


# the stat box chance rows (DW3's 0-10 from 0x265588, XL's 11-12 from SLUS 0x28A550, zeros as XL's padding)
STAT_ROWS = bytes([100, 0, 0, 0] * 3 + [95, 100, 0, 0, 90, 100, 0, 0, 75, 95, 100, 0, 60, 90, 100, 0, 35, 75, 95, 100,
                   20, 50, 85, 100, 10, 25, 65, 100, 5, 15, 50, 100, 5, 15, 40, 100, 5, 15, 30, 100] + [0] * 12)
STAT_ROWS_AT = 0xFC0


# values from before the descriptions grew to 60 letters (11-08), which files patched then have
EARLIER = {a: struct.pack('<I', v) for a, v in {
    0x7DE9C: 0x4020, 0x7D387: 0x401, 0x7D9DD: 0x402, 0x7D5BF: 0x3E40, 0x7D5D0: 0x3EB3,
    0x2E19C: 0x4390, 0x2E3FD: 0x4110, 0x2E44F: 0x4370, 0x2E45B: 0x4380, 0x2E46F: 0x4372, 0x2E475: 0x4374,
    0x2E47C: 0x4382, 0x2E482: 0x4384, 0x2E4BC: 0x4363, 0x2E4C4: 0x4363, 0x2E4D4: 0x439, 0x2E62A: 0x438,
    0x2E720: 0x3D90, 0x2E759: 0x3F70, 0x2E765: 0x4390, 0x2E76E: 0x5B3000 + 0x380 + 2 * 0x4390}.items()}


def patch_bytes(x):
    """BYTES, on a file with or without .xlitem (ones patched before a change was added get it): the count changed"""
    x = bytearray(x)
    n = int(grow_memory(x))
    for a, (old, new) in BYTES.items():
        o = a - 0x10000   # .text
        if x[o:o + len(new)] == new: continue
        assert x[o:o + len(old)] == old or x[o:o + len(new)] in (EARLIER.get(a), PREVIOUS.get(a)), hex(a)
        x[o:o + len(new)] = new
        n += 1
    return bytes(x), n


if __name__ == '__main__':
    import arch
    xl_elf = open(os.path.join(arch.XD, 'SLUS_206.17'), 'rb').read()
    ld_xl = arch.xl()
    for p in sys.argv[1:]:
        x = open(p, 'rb').read()
        r = patch(x)
        if r is not None:
            b = p + '.before_items'
            if not os.path.isfile(b): shutil.copyfile(p, b)
            x, va, moved = r
            print(f'{p}: .xlitem at {va:08X}, {moved} addresses repointed')
        x, n = patch_bytes(x)
        xb = bytearray(x)
        if xl_data(xb, xl_elf):
            x = bytes(xb); n += 1
        xb = bytearray(x)
        if xl_pictures(xb, ld_xl):
            x = bytes(xb); n += 1
        xb = bytearray(x)
        if msg_table(xb):
            x = bytes(xb); n += 1
        if r is not None or n:
            open(p, 'wb').write(x)
        if r is None:
            print(p, f'already has .xlitem; {n} byte patches added')
