r"""Slot fixes for the game's own voices and the voice mod's Type C, on files made by build_voices.py (run from there, or by hand):
    py -3 fix_slots.py <stock game folder> <voices folder>
Each player bank in pv.bns (an XACT "WBND" v1 bank: 20-byte entries at 0x50 of format, offset, length, loop start,
loop length; data after the table) has 10 slots: Atk1 Atk2 Atk3 Special Musou TMusou Dmg1 Dmg2 Dmg3 Defeat.
fv.xwb holds the CPU copies, 5 per character (slots Atk2 Atk3 Dmg2 Dmg3 Defeat; fv1.xwb is characters 0-19, fv2.xwb
20-40, fv.xwb both). A fix points a slot's entry at another slot's clip. A CPU copy whose clip is not in its bank yet is
written into clip space nothing points at any more, so fv files keep their size.
A clip the mod doesn't have at all (ADDS, made with xbox_adpcm.py into clips/) is appended to a copy of the character's
bank at the end of pv.bns, and table.bin's Type C sector and size for that character point at the copy.
Reported by the user on the combat voices page (2026-11-03):
  Cao Cao, Zhang Liao: DW4's bank for them is in a different order, so from Musou on every slot had the next slot's clip
      (their Musou line is the bank's line 11, which the mod left out: added from DW4 Empires, see ADDS)
  Zhang Fei: Atk1 / Atk2 and Musou / True Musou swapped; Zhao Yun, Sima Yi: Special / Musou swapped
  Xiahou Dun: Special was DW4's "Ha! Finally"; the user asked for his DW4 parry line instead (ADDS)
  Lu Bu: Special <- "Worthless scum" (was True Musou), Musou <- "Why even try" (was Special), True Musou <- "Die" (was Musou)
Original (the game's own Japanese voices): the same swaps for Zhao Yun, Zhang Fei (Musou / True Musou) and Lu Bu, at the
user's request. They touch no CPU copy, so only pv.bns changes: voices\original\pv.bns, made from the stock file, which
src/game/voices.cpp opens in place of the stock one when Original is chosen."""
import hashlib, os, struct, sys

# pv.bns as the game ships it (O) and as the mod makes it (C): fixes go on those files only
MOD_PV_MD5 = {'O': 'cc4ddf0b8ba0960cd2cf564e285b5eee', 'C': 'a3aff11b3e98c9a0fe89623ddfab31e6'}

SLOTS = ['Atk1', 'Atk2', 'Atk3', 'Special', 'Musou', 'TMusou', 'Dmg1', 'Dmg2', 'Dmg3', 'Defeat']
AI = [1, 2, 7, 8, 9]
DATA_DELTA = 0xC660            # default.xbe .data: VA = file offset + 0xC660
PV_TABLE = 0x205D60            # 41 x 16 bytes: sector and size of each character's bank in pv.bns
# type -> character -> {slot: slot whose clip it gets}
FIXES = {'O': {
    0:  {'Special': 'Musou', 'Musou': 'Special'},                                       # Zhao Yun
    2:  {'Musou': 'TMusou', 'TMusou': 'Musou'},                                         # Zhang Fei
    12: {'Special': 'TMusou', 'Musou': 'Special', 'TMusou': 'Musou'},                   # Lu Bu
}, 'C': {
    0:  {'Special': 'Musou', 'Musou': 'Special'},                                       # Zhao Yun
    2:  {'Atk1': 'Atk2', 'Atk2': 'Atk1', 'Musou': 'TMusou', 'TMusou': 'Musou'},         # Zhang Fei
    11: {'Special': 'Defeat', 'TMusou': 'Musou', 'Dmg1': 'TMusou', 'Dmg2': 'Dmg1',      # Cao Cao
         'Dmg3': 'Dmg2', 'Defeat': 'Dmg3'},
    12: {'Special': 'TMusou', 'Musou': 'Special', 'TMusou': 'Musou'},                   # Lu Bu
    22: {'Special': 'Defeat', 'TMusou': 'Musou', 'Dmg1': 'TMusou', 'Dmg2': 'Dmg1',      # Zhang Liao
         'Dmg3': 'Dmg2', 'Defeat': 'Dmg3'},
    23: {'Special': 'Musou', 'Musou': 'Special'},                                       # Sima Yi
}}
# type -> character -> {slot: clip file in clips/}
ADDS = {'C': {3: {'Special': 'AV003_Special.xadpcm'},   # Xiahou Dun: his DW4 parry line (bank25 line 11), user's pick
              11: {'Musou': 'AV011_Musou.xadpcm'}, 22: {'Musou': 'AV022_Musou.xadpcm'}}}

def entries(b, o):
    n, = struct.unpack_from('<I', b, o + 12)
    return [list(struct.unpack_from('<5I', b, o + 0x50 + 20 * i)) for i in range(n)], o + 0x50 + 20 * n

def put(b, o, i, e): struct.pack_into('<5I', b, o + 0x50 + 20 * i, *e)

def pv_table(stock, out, t):
    x = bytearray(open(os.path.join(stock, 'default.xbe'), 'rb').read())
    tb = open(os.path.join(out, 'table.bin'), 'rb').read(); n, = struct.unpack_from('<I', tb, 4)
    for i in range(n if t in 'BC' else 0):
        va, *v = struct.unpack_from('<4I', tb, 8 + 16 * i)
        struct.pack_into('<I', x, va - DATA_DELTA, v[1 + 'BC'.index(t)])
    return [struct.unpack_from('<2I', x, PV_TABLE - DATA_DELTA + 16 * c) for c in range(41)]

def pv_banks(stock, out, t): return [s * 2048 for s, _ in pv_table(stock, out, t)]

def add_clips(pv, table, out, t, adds):
    """Copies each character's bank to the end of pv with the added clips; returns table.bin with the new places."""
    tb = bytearray(open(os.path.join(out, 'table.bin'), 'rb').read()); n, = struct.unpack_from('<I', tb, 4)
    row = {struct.unpack_from('<I', tb, 8 + 16 * i)[0]: 8 + 16 * i for i in range(n)}
    for ch, clips in adds.items():
        sector, size = table[ch]; o = sector * 2048
        bank = bytearray(pv[o:o + size]); E, base = entries(bank, 0)
        end = max(e[1] + e[2] for e in E); assert base + end == size, 'bank %d has data past its clips' % ch
        for slot, f in clips.items():
            data = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'clips', f), 'rb').read()
            assert len(data) % 36 == 0
            k = SLOTS.index(slot); put(bank, 0, k, [E[k][0], end, len(data), 0, 0]); bank += data; end += len(data)
        pv += bytes(-len(pv) % 2048); new = len(pv) // 2048; pv += bank
        for field, v in ((0, new), (4, len(bank))):
            struct.pack_into('<I', tb, row[PV_TABLE + 16 * ch + field] + 4 + 4 * (1 + 'BC'.index(t)), v)
    pv += bytes(-len(pv) % 2048)
    return tb

def fix_fv(path, first, count, want):
    """want: character -> list of 5 clips (format, bytes) the CPU copies should have, for the fixed characters."""
    b = bytearray(open(path, 'rb').read()); E, base = entries(b, 0)
    assert len(E) == count * 5, path
    new = {}
    for ch, clips in want.items():
        if not first <= ch < first + count: continue
        for k, (fm, data) in enumerate(clips): new[(ch - first) * 5 + k] = (fm, data)
    if not new: return False
    # keep every entry whose clip is still wanted in place; free the rest
    keep = {}
    for i in range(len(E)):
        if i not in new: keep[i] = E[i]
    by_data = {}
    for i, e in enumerate(E):
        by_data.setdefault(bytes(b[base + e[1]:base + e[1] + e[2]]), e)
    plan = {}
    for i, (fm, data) in new.items():
        e = by_data.get(data)
        if e: plan[i] = [fm, e[1], e[2], e[3], e[4]]; keep[i] = plan[i]
    used = sorted((e[1], e[1] + e[2]) for e in keep.values())
    free, at = [], 0
    for s, end in used:
        if s > at: free.append([at, s])
        at = max(at, end)
    for i, (fm, data) in new.items():
        if i in plan: continue
        need = (len(data) + 35) // 36 * 36
        slot = next((f for f in free if f[1] - f[0] >= need), None)
        if slot is None: sys.exit('no room in %s for entry %d' % (path, i))
        b[base + slot[0]:base + slot[0] + len(data)] = data
        plan[i] = [fm, slot[0], len(data), 0, 0]; slot[0] += need
    for i, e in plan.items(): put(b, 0, i, e)
    open(path, 'wb').write(b)
    return True

def main(stock, out):
    for t, chars in FIXES.items():
        d = os.path.join(out, 'original' if t == 'O' else 'type' + t)
        src = os.path.join(stock, 'media', 'sounds') if t == 'O' else d
        os.makedirs(d, exist_ok=True)
        pv = bytearray(open(os.path.join(src, 'pv.bns'), 'rb').read())
        if hashlib.md5(pv).hexdigest() != MOD_PV_MD5[t]:
            print('type', t, "pv.bns is not the expected file (already fixed?): left as it is"); continue
        table = pv_table(stock, out, t); offs = [s * 2048 for s, _ in table]; want = {}
        if t == 'O':   # pv.bns only: no CPU copy, no added clip, no table change
            assert not ADDS.get(t) and all(SLOTS.index(s) not in AI and SLOTS.index(f) not in AI
                                           for fix in chars.values() for s, f in fix.items())
            for ch, fix in chars.items():
                old = [list(e) for e in entries(pv, offs[ch])[0]]
                for slot, s in fix.items(): put(pv, offs[ch], SLOTS.index(slot), old[SLOTS.index(s)])
            open(os.path.join(d, 'pv.bns'), 'wb').write(pv)
            print('original slot fixes:', ', '.join(str(c) for c in chars)); continue
        for ch, fix in chars.items():
            E, base = entries(pv, offs[ch]); assert len(E) == 10
            old = [list(e) for e in E]
            for slot, src in fix.items(): put(pv, offs[ch], SLOTS.index(slot), old[SLOTS.index(src)])
            E, base = entries(pv, offs[ch])
            want[ch] = [(E[k][0], bytes(pv[base + E[k][1]:base + E[k][1] + E[k][2]])) for k in AI]
        tb = add_clips(pv, table, out, t, ADDS.get(t, {}))
        open(os.path.join(d, 'pv.bns'), 'wb').write(pv)
        open(os.path.join(out, 'table.bin'), 'wb').write(tb)
        fix_fv(os.path.join(d, 'fv.xwb'), 0, 41, want)
        fix_fv(os.path.join(d, 'fv1.xwb'), 0, 20, want)
        fix_fv(os.path.join(d, 'fv2.xwb'), 20, 21, want)
        print('type', t, 'slot fixes:', ', '.join(str(c) for c in chars), '| clips added:', ', '.join(str(c) for c in ADDS.get(t, {})))

if __name__ == '__main__':
    main(*sys.argv[1:])
