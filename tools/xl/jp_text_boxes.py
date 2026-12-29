r"""The Japanese program's text boxes for the Japanese pack (lang\japanese\boxes.bin, src/game/lang_german.cpp
Dw3JpTextBox).

Both programs set a text box up before drawing in it, with seven arguments: glyph size, line height, width, height,
x, y, and a drawing word. Where the US program sizes a box for its small Latin letters (0x80030: width and height in
pixels), the Japanese one mostly calls 0x7F890 at the same place: the same globals, its width and height in characters
and lines of the glyph size (24 x 24 kanji, 2 to the line ...). Each US call of 0x80030 is matched with the Japanese
program's call at the same place: the place found by the nearest 16 bytes of code found once in each program, the call
the nearest box call there (the furigana boxes the Japanese program adds over officers' names, 12-pixel kanji, left
out), a call whose fixed x, y or drawing word are the US call's preferred. Where the Japanese program sets the US box
unchanged it has two branches (the disc plays in English too): its Japanese one's box, the next kanji box, is taken.
The US call's arguments are given the Japanese box as 0x80030 takes it: size and line height, width = size x
characters, height = line height x lines, and the Japanese x, y and word where it has them as numbers (where it passes
a register, or the US one works its place out, the US call's own).

boxes.bin: "JTBX", u32 n, n x {u32 return address of the US call, 7 x i32 (KEEP: the US call's own)}"""
import collections
import struct

from jp_program_strings import Image

US_BOX, US_CELLS = 0x80030, 0x7F890   # (the Japanese program's 0x7F890 is at the place matched to the US one)
KEEP = -0x80000000
K = 16          # bytes of code that anchor a place
REACH = 1500    # how far from a call its anchor may be
NEAR = 160      # how far from the anchored place the Japanese call may be
FAR = 64        # ... unless a fixed argument is the US call's
BRANCH = 0x200  # how far after the English branch's box the Japanese branch's may be
FURIGANA = 12   # the size of the furigana boxes
# US boxes the Japanese program has no place for, sized as another US box it has: the battle prep header's other path
# (its stage title and force names, 0x2AB24 / 0x2ABB3, as 0x2ADE2 / 0x2AE3A), at their own places
SAME_AS = {0x2AB29: 0x2ADE7, 0x2ABB8: 0x2AE3F}
# US boxes set here: the equipment panel's bodyguards line, "兵士　8人" in one line (src/game/lang_german.cpp
# Dw3GermanSprintf): the Japanese program's 19 x 19 kanji, the US line's width
FIXED = {0x2C4F3: [19, 19, 480, 19, KEEP, KEEP, KEEP],
         # the battle preparation's officer title: 24 x 24 in 0x60, right-aligned at its draw (the Japanese program's
         # box is 4 kanji wide: 72 wrapped 4-kanji titles)
         0x2BD2E: [24, 24, 96, 24, KEEP, KEEP, KEEP]}


def _pushes(md, I, o, v, r):
    """the immediate (or register name) of each push before the call at file offset o, nearest first"""
    ins = []
    for back in range(96, 16, -1):
        ins = list(md.disasm(I.x[o - back:o], o - back - r + v))
        if ins and ins[-1].address + ins[-1].size == o - r + v:
            break
    out = []
    for i in reversed(ins):
        if i.mnemonic in ('call', 'ret', 'jmp'):
            break
        if i.mnemonic == 'push':
            try:
                out.append(int(i.op_str, 16))
            except ValueError:
                out.append(i.op_str)
    return out


def _chunks(I, r, n):
    cnt, pos = collections.Counter(), {}
    for o in range(r, r + n - K):
        c = I.x[o:o + K]
        cnt[c] += 1
        pos[c] = o
    return cnt, pos


def boxes(us_xbe, jp_xbe):
    """{return address: 7 arguments (KEEP: the US call's)}"""
    from capstone import Cs, CS_ARCH_X86, CS_MODE_32
    md = Cs(CS_ARCH_X86, CS_MODE_32)
    U, J = Image(us_xbe), Image(jp_xbe)
    uv, ur, un = U.sec('.text')
    jv, jr, jn = J.sec('.text')
    ucnt, _ = _chunks(U, ur, un)
    jcnt, jpos = _chunks(J, jr, jn)

    def jmap(o):
        for k in range(REACH):
            for kk in ((k, -k) if k else (0,)):
                c = U.x[o + kk:o + kk + K]
                if ucnt.get(c) == 1 and jcnt.get(c) == 1:
                    return jpos[c] - kk
        return None

    def target(I, o, r, v):
        return o + 5 + struct.unpack_from('<i', I.x, o + 1)[0] - r + v
    j_cells = jmap(U.off(US_CELLS)) - jr + jv
    j_box = jmap(U.off(US_BOX)) - jr + jv
    jcalls = {}
    for q in range(jr, jr + jn - 5):
        if J.x[q] == 0xE8 and target(J, q, jr, jv) in (j_cells, j_box):
            p = _pushes(md, J, q, jv, jr)[:7]
            if p[:1] != [FURIGANA]:
                jcalls[q] = (target(J, q, jr, jv), p)
    out = {}
    for o in range(ur, ur + un - 5):
        if U.x[o] != 0xE8 or target(U, o, ur, uv) != US_BOX:
            continue
        jo = jmap(o)
        a = _pushes(md, U, o, uv, ur)[:7]
        if jo is None or len(a) < 7:
            continue

        def same(b):   # fixed x, y, word the US call's
            return sum(1 for x, y in zip(a[4:7], b[4:7]) if isinstance(x, int) and x == y)
        cands = [(abs(q - jo) - 60 * same(p), q) for q, (t, p) in jcalls.items()
                 if abs(q - jo) <= NEAR and (abs(q - jo) <= FAR or same(p))]
        if not cands:
            continue
        q = min(cands)[1]
        t, b = jcalls[q]
        if t == j_box and b == a:   # the English branch's: the Japanese branch's box follows
            nxt = sorted(p for p, (tt, _) in jcalls.items() if q < p <= q + BRANCH and tt == j_cells)
            if not nxt:
                continue
            t, b = jcalls[nxt[0]]
        if len(b) < 7 or not all(isinstance(x, int) for x in b[:4]):
            continue
        size, line, w, h = b[:4]
        if t == j_cells:
            w, h = size * w, line * h
        # (x, y, word: the Japanese number where the US call has a number too; a place the US code works out, its own)
        new = [size, line, w, h] + [y if isinstance(x, int) and isinstance(y, int) else KEEP
                                    for x, y in zip(a[4:7], b[4:7])]
        if [x if isinstance(x, int) else KEEP for x in a] == new:
            continue
        out[o + 5 - ur + uv] = new
    out.update(FIXED)
    for ret, like in SAME_AS.items():
        if like in out and ret not in out:
            out[ret] = out[like][:4] + [KEEP] * 3
    return out


def write(path, d):
    with open(path, 'wb') as f:
        f.write(b'JTBX' + struct.pack('<I', len(d)))
        for ret in sorted(d):
            f.write(struct.pack('<I7i', ret, *d[ret]))
