r"""XL's 5th-weapon unlocks on the base game's stages (user, 2026-11-07; research side-session-notes
xl_5th_weapons_unlocks.md, xl_5th_weapons_dump.txt).

XL wins its 5th weapons with the base game's 4th-weapon machinery: a stage event (the slot's condition / action files,
16-byte records) whose conditions include "a player is character C" (type 14) and "difficulty == 3" (type 17, Very
Hard), and whose action 21 opens a hidden crate group; the crate (an empty breakable crate of the map's cb2, given a
group byte +9 and an item byte +0xA = drop code + 1 = 0xB5 + C) then drops the weapon box 0xB4 + C.

XL's base-slot event files (LINKDAT2 1751 + 4 * slot, + 1) are the Xbox's (linkdataUS 1689 + 4 * slot, + 1) plus
these events, plus a few other edits (side-session-notes xl_5th_weapons_nonfifth_event_diffs.txt) which are NOT
ported (user, 2026-11-07). Here, per base slot, only XL's new events that are a 5th-weapon event or a new event one of
them refers to (event p8 of condition type 12, or of type 0 with p8 != 0) are taken, in XL's order, and written over
the Xbox file's trailing padding (the event runner 0xC6E60 walks the records in event order, events 1, 2, ...; XL's
new events are numbered after every Xbox event of the slot, so appending keeps the order). Existing events they refer
to are the Xbox's own (where XL edited one, the difference is reported below and the Xbox's kept).

Crates: XL's base cb2 = the Xbox's (file = XL + 41) with the 5th crates' bytes; the Xbox crate is found by position
(map 5: XL rec 1470 = Xbox rec 1471). Map 0: XL also moved records 1133 / 1134 (Nu Wa's crate and the one beside it)
50 units along x; ported with the crate (user, 2026-11-07).

Writes <game folder>\xl\runan\fifth_unlocks.bin, served by src/game/xl_weapon_unlocks.cpp (past the archive's end;
file table entries, and for a cb2 also the map's raw-sector entry 0x21F078 + 16 * map, pointed at it):
    "XL5U", u32 version 1, u32 count, u32 0; count x 32-byte entries
        {u32 file, u32 size, u32 offset (from the start of this file, 2048-aligned), u32 flags (1: may be served with
         XL content on: none of the slot's files is touched by the XL overlay (xl\runan\files.txt); 2: a cb2,
         4: a gb2), u32 map (cb2 / gb2) or 0xFFFFFFFF, u32 slot (events) or 0xFFFFFFFF, u32 0, u32 0}
    then the files.
With XL content on, ORIGINAL serves every file; XTREME only those with flag 1. Slots XL's stages replace or hide in
XTREME (0 / 1 Ru Nan, 4, 7, 8, 28, 29, 35, 36, and with Cheng Du, Tong Gate, Fan Castle, You Ting 19, 22, 25, 27, 38) get flag 0: they are won with ORIGINAL. Run it again
after every overlay rebuild (it reads xl\runan\files.txt): a map an XL stage takes over must drop out of XTREME, or its
base cb2 would be served over the overlay's XL one.

    py -3 make_5th_unlocks.py            (writes the file and prints a report)
    py -3 make_5th_unlocks.py --check    (report only)
"""
import os, struct, sys
from collections import defaultdict

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import arch

OUT = os.path.join(arch.RUNAN, 'fifth_unlocks.bin')
FILES_TXT = os.path.join(arch.RUNAN, 'files.txt')

# the 32 base-slot 5th weapons' slots (side-session-notes xl_5th_weapons_unlocks.md section 2)
BASE_SLOTS = [0, 1, 4, 7, 8, 10, 16, 19, 22, 23, 24, 25, 27, 28, 29, 30, 31, 32, 35, 36, 38, 39, 40]
# XL's base cb2 per map (SLUS 0x24F020); the Xbox's is + 41
XL_CB2 = [644, 662, 687, 705, 724, 747, 766, 785, 808, 829, 848, 869, 888, 912, 935, 957, 977, 996, 1014, 1036, 1051,
          1070, 1091]
MOVE_MAP0 = {1133: 50.0, 1134: 50.0}   # XL's +50 x on map 0 (Nu Wa's crate is 1134)
CHAR = ['Zhao Yun', 'Guan Yu', 'Zhang Fei', 'Xiahou Dun', 'Dian Wei', 'Xu Zhu', 'Zhou Yu', 'Lu Xun', 'Taishi Ci',
        'Diao Chan', 'Zhuge Liang', 'Cao Cao', 'Lu Bu', 'Sun Shang Xiang', 'Liu Bei', 'Sun Jian', 'Sun Quan',
        'Dong Zhuo', 'Yuan Shao', 'Ma Chao', 'Huang Zhong', 'Xiahou Yuan', 'Zhang Liao', 'Sima Yi', 'Lu Meng',
        'Gan Ning', 'Jiang Wei', 'Zhang Jiao', 'Xu Huang', 'Zhang He', 'Zhen Ji', 'Huang Gai', 'Sun Ce', 'Wei Yan',
        'Pang Tong', 'Meng Huo', 'Zhu Rong', 'Da Qiao', 'Xiao Qiao', 'Fu Xi', 'Nu Wa']
PAD = 0x30


def recs(d):
    return [list(struct.unpack_from('<Ihhhhhh', d, i * 16)) for i in range(len(d) // 16)]


def pack(rs):
    return b''.join(struct.pack('<Ihhhhhh', *r) for r in rs)


def parse_cb2(d):
    cnt, = struct.unpack_from('<I', d, 0xC)
    p, out = 0x10, []
    for i in range(cnt):
        n, = struct.unpack_from('<H', d, p)
        q = p + 0x24
        for _ in range(n):
            k, = struct.unpack_from('<I', d, q)
            q += 4 + 12 * k
        out.append(dict(i=i, at=p, b=d[p + 6:p + 12], pos=struct.unpack_from('<3f', d, p + 12)))
        p = q
    return out


def slot_maps(elf):
    """XL slot -> map (base stage select table SLUS 0x253490, 3 per map)"""
    t = elf[0x253490 - 0xFF800:0x253490 - 0xFF800 + 69]
    return {s: i // 3 for i, s in enumerate(t) if s != 101}


def main(write):
    X, L = arch.xbox(), arch.xl()
    elf = open(os.path.join(arch.XD, 'SLUS_206.17'), 'rb').read()
    smap = slot_maps(elf)
    touched = set(int(v) for v in open(FILES_TXT).read().split())
    out_files = []      # (file, data, flags, map, slot)
    cb2_edits = defaultdict(list)   # map -> [(xbox rec, group, item, char, slot, event)]
    problems = []
    report = []
    for s in BASE_SLOTS:
        m = smap[s]
        fc, fa = 1689 + 4 * s, 1690 + 4 * s
        XC, XA = recs(X.get(fc)), recs(X.get(fa))
        LC, LA = recs(L.get(1751 + 4 * s)), recs(L.get(1752 + 4 * s))
        xb_events = {r[0] for r in XC + XA if r[0] != PAD}
        cond, act = defaultdict(list), defaultdict(list)
        for r in LC:
            if r[0] != PAD: cond[r[0]].append(r)
        for r in LA:
            if r[0] != PAD: act[r[0]].append(r)
        xcond = defaultdict(list)
        for r in XC:
            if r[0] != PAD: xcond[r[0]].append(r)
        new = sorted(e for e in set(cond) | set(act) if e not in xb_events)
        fifth = [e for e in new if any(c[2] == 17 and c[3] == 3 for c in cond[e])
                 and any(c[2] == 14 and c[4] != 0 for c in cond[e]) and any(a[1] == 21 for a in act[e])]
        take, seen_old = set(fifth), set()

        def walk(e):
            for c in cond[e]:
                if c[2] == 12 or (c[2] == 0 and c[3] != 0):
                    r = c[3]
                    if r in new and r not in take:
                        take.add(r); walk(r)
                    elif r not in new and r not in seen_old:
                        seen_old.add(r); walk_old(r)

        def walk_old(e):   # an Xbox event a 5th event relies on: XL's must match the Xbox's
            if e not in xcond:
                problems.append(f'slot {s}: event {e} referred to but missing on the Xbox')
                return
            if [tuple(r) for r in cond[e]] != [tuple(r) for r in xcond[e]]:
                report.append(f'  slot {s}: referred event {e} differs in XL (Xbox kept): Xbox {[tuple(r[1:]) for r in xcond[e]]} '
                              f'XL {[tuple(r[1:]) for r in cond[e]]}')
            for c in xcond[e]:
                if c[2] == 12 or (c[2] == 0 and c[3] != 0):
                    if c[3] not in seen_old:
                        seen_old.add(c[3]); walk_old(c[3])

        for e in fifth: walk(e)
        skipped = [e for e in new if e not in take]
        # the new records in XL's file order, over the Xbox's trailing padding
        def place(xr, lr, what):
            last = max(i for i, r in enumerate(xr) if r[0] != PAD)
            add = [r for r in lr if r[0] in take]
            if any(r[0] != PAD for r in xr[last + 1:]): problems.append(f'slot {s} {what}: trailing region not padding')
            if len(add) > len(xr) - 1 - last:
                problems.append(f'slot {s} {what}: {len(add)} records, room {len(xr) - 1 - last}')
                return None
            evs = [r[0] for r in add]
            if evs != sorted(evs) or (add and add[0][0] <= max(r[0] for r in xr if r[0] != PAD)):
                problems.append(f'slot {s} {what}: events out of order')
            out = [list(r) for r in xr]
            for k, r in enumerate(add): out[last + 1 + k] = list(r)
            return out, len(add), len(xr) - 1 - last
        pc, pa = place(XC, LC, 'conditions'), place(XA, LA, 'actions')
        if pc is None or pa is None: continue
        NC, NA = pc[0], pa[0]
        for e in fifth:
            ch = [c[3] for c in cond[e] if c[2] == 14 and c[4] != 0][0]
            opens = [a for a in act[e] if a[1] == 21]
            for a in opens:
                if a[2] != 1 or a[4] != 0: problems.append(f'slot {s} ev {e}: action 21 not "open" {a}')
                cb2_edits[m].append(dict(group=a[3], char=ch, slot=s, event=e))
            msgs = [a[2] for a in act[e] if a[1] == 1]
            report.append(f'slot {s:2} map {m:2} event {e:2}: {CHAR[ch]} (group {opens[0][3]}, message {msgs})')
        if skipped:
            report.append(f'  slot {s}: XL-only events left out (not 5th): {skipped}')
        report.append(f'  slot {s}: conditions {pc[1]} records (room {pc[2]}), actions {pa[1]} (room {pa[2]}), '
                      f'events {sorted(take)}')
        out_files.append([fc, pack(NC), 0, 0xFFFFFFFF, s])
        out_files.append([fa, pack(NA), 0, 0xFFFFFFFF, s])
        # Xbox existing openers of the same groups in this slot
        for r in XA:
            if r[0] != PAD and r[1] == 21 and any(r[3] == a[3] for e in fifth for a in act[e] if a[1] == 21):
                problems.append(f'slot {s}: Xbox event {r[0]} also opens group {r[3]}')

    # cb2 edits per map
    map_slots = defaultdict(list)
    for s in BASE_SLOTS: map_slots[smap[s]].append(s)
    for m, edits in sorted(cb2_edits.items()):
        xf, lf = XL_CB2[m] + 41, XL_CB2[m]
        xd, ld = bytearray(X.get(xf)), L.get(lf)
        XR, LR = parse_cb2(bytes(xd)), parse_cb2(ld)
        used = defaultdict(list)
        for r in XR:
            if r['b'][3]: used[r['b'][3]].append(r['i'])
        for ed in edits:
            lr = [r for r in LR if r['b'][1] == 2 and r['b'][3] == ed['group'] and 0xB5 <= r['b'][4] <= 0xDD]
            if len(lr) != 1:
                problems.append(f'map {m}: XL crate for group {ed["group"]}: {len(lr)} found'); continue
            lr = lr[0]
            item = lr['b'][4]
            if item - 0xB5 != ed['char']:
                problems.append(f'map {m}: crate item {item:#x} is not character {ed["char"]}')
            want = list(lr['pos'])
            if m == 0 and lr['i'] in MOVE_MAP0: want[0] -= MOVE_MAP0[lr['i']]
            xr = [r for r in XR if r['b'][1] == 2 and all(abs(a - b) < 0.01 for a, b in zip(r['pos'], want))]
            if len(xr) != 1:
                problems.append(f'map {m}: Xbox crate at {want}: {len(xr)} found'); continue
            xr = xr[0]
            if xr['b'][3] or xr['b'][4]:
                problems.append(f'map {m}: Xbox crate rec {xr["i"]} already has group/item {xr["b"].hex()}')
            if used.get(ed['group']):
                problems.append(f'map {m}: group {ed["group"]} already used by Xbox records {used[ed["group"]]}')
            if xr['b'][:2] != lr['b'][:2] or xr['b'][2] != lr['b'][2] or xr['b'][5] != lr['b'][5]:
                problems.append(f'map {m}: crate bytes differ: Xbox {xr["b"].hex()} XL {lr["b"].hex()}')
            xd[xr['at'] + 9] = ed['group']
            xd[xr['at'] + 10] = item
            ed.update(xrec=xr['i'], lrec=lr['i'], item=item, xfile=xf)
            report.append(f'map {m:2} cb2 {xf} rec {xr["i"]:4} (XL {lf} rec {lr["i"]}): group {ed["group"]:2} item '
                          f'{item:#x} = {CHAR[item - 0xB5]} (slot {ed["slot"]} event {ed["event"]})')
        if m == 0:
            for i, dx in MOVE_MAP0.items():
                at = XR[i]['at'] + 12
                x, = struct.unpack_from('<f', xd, at)
                assert abs((x + dx) - LR[i]['pos'][0]) < 0.01, (i, x, LR[i]['pos'])
                struct.pack_into('<f', xd, at, x + dx)
            report.append(f'map 0 cb2 {xf}: records {sorted(MOVE_MAP0)} moved +50 x as XL')
        # every other XL record as the Xbox's? (only the 5th crates and map 0's move differ)
        out_files.append([xf, bytes(xd), 2, m, 0xFFFFFFFF])

        # the map's gb2 (the file after the cb2): each crate's object record (0xA0 bytes, id u16 at +0x8E, kind +0x94,
        # break type +0x95, group +0x96). The crate's state block takes its group from the gb2 object's +0x96
        # (0x39449: 0x93160(instance +0x96) -> block +8), and the per-frame state machine (0x93A60, state 0 at 0x93A87)
        # shows a hidden crate when THAT group's bit is in the mask [0x452CD0]. XL sets +0x96 to the crate's group (and
        # on some +0x92 1 -> 0); the Xbox's are 0, so an opened group never showed the crate (first test, 2026-11-07:
        # Xu Zhu's at He Fei Castle stayed hidden beside the arrows crate). XL's bytes are copied (the id kept), map 0's
        # two moved records with their moved geometry.
        gx, gl = bytearray(X.get(xf + 1)), L.get(lf + 1)
        assert gx[:4] == b'gb2\0' and gl[:4] == b'gb2\0'

        def gfind(d, oid):
            out, pat, i = [], struct.pack('<H', oid), d.find(struct.pack('<H', oid))
            while i >= 0:
                if i >= 0x8E and d[i + 6] == 2: out.append(i - 0x8E)
                i = d.find(pat, i + 1)
            return out
        pairs = [(ed['xrec'], ed['lrec']) for ed in edits if 'xrec' in ed]
        if m == 0: pairs += [(i, i) for i in MOVE_MAP0 if all(i != a for a, _ in pairs)]
        LRi = {r['i']: r for r in LR}
        for xi, li in pairs:
            xid, = struct.unpack_from('<H', xd, XR[xi]['at'] + 2)
            lid, = struct.unpack_from('<H', ld, LRi[li]['at'] + 2)
            ga, gb = gfind(gx, xid), gfind(gl, lid)
            if len(ga) != 1 or len(gb) != 1:
                problems.append(f'map {m}: gb2 object for cb2 rec {xi} (id {xid}) / XL rec {li} (id {lid}): {ga} {gb}')
                continue
            a, b = ga[0], gb[0]
            changed = [k for k in range(0xA0) if k not in (0x8E, 0x8F) and gx[a + k] != gl[b + k]]
            for k in changed: gx[a + k] = gl[b + k]
            grp = gx[a + 0x96]
            want = next((ed['group'] for ed in edits if ed.get('xrec') == xi), 0)
            if grp != want: problems.append(f'map {m}: gb2 object {xid} group {grp}, the cb2 says {want}')
            report.append(f'map {m:2} gb2 {xf + 1} object {xid} (cb2 rec {xi}): XL bytes {[hex(k) for k in changed]}, '
                          f'group {grp}')
        out_files.append([xf + 1, bytes(gx), 4, m, 0xFFFFFFFF])

    # XL-content flag: the slot's event files and its map's cb2 untouched by the overlay
    cb2_of = {m: XL_CB2[m] + 41 for m in cb2_edits}
    map_ok = {m: cb2_of[m] not in touched and cb2_of[m] + 1 not in touched for m in cb2_of}
    for f in out_files:
        if f[2] & 6:
            f[2] = (f[2] & 6) | (1 if map_ok[f[3]] else 0)
        else:
            s = f[4]
            ok = (1689 + 4 * s) not in touched and (1690 + 4 * s) not in touched and map_ok[smap[s]]
            f[2] = 1 if ok else 0

    print('\n'.join(report))
    xl_on = sorted({f[4] for f in out_files if not f[2] & 6 and f[2] & 1})
    off = sorted({f[4] for f in out_files if not f[2] & 6 and not f[2] & 1})
    print(f'served in XTREME and ORIGINAL: slots {xl_on}')
    print(f'ORIGINAL only (XTREME replaces or hides the stage): slots {off}')
    if problems:
        print('PROBLEMS:\n  ' + '\n  '.join(problems))
        sys.exit(1)
    if not write: return
    head = struct.pack('<4sIII', b'XL5U', 1, len(out_files), 0)
    at = (16 + 32 * len(out_files) + 2047) // 2048 * 2048
    ents, blobs = b'', b''
    for f, d, fl, m, s in out_files:
        ents += struct.pack('<8I', f, len(d), at + len(blobs), fl, m, s, 0, 0)
        blobs += d + bytes(-len(d) % 2048)
    data = head + ents
    data += bytes(at - len(data)) + blobs
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    open(OUT, 'wb').write(data)
    print(f'wrote {os.path.normpath(OUT)}: {len(out_files)} files, {len(data)} bytes')


if __name__ == '__main__':
    main('--check' not in sys.argv)
