"""Ru Nan's stage introduction (the narrated overview before a Free Mode battle), from XL:
  - text: XL LINKDAT2 2033 paragraphs 0-3 (Yellow Turbans side) and 4-6 (Nanman side), XL's own text bank for its stages
  - narration: XL VOICEU.BNS, the narration table at SLUS_206.17 0x17EB00 (16 bytes per paragraph: sector, size), whose
    entries 205 on follow 2033's paragraphs (entries 0-204 are the 205 DW3 paragraphs, as the Xbox's file 1263)
XL's PS-ADPCM narration (22050 Hz mono, as the Xbox's) becomes Xbox ADPCM WAV clips, like the Xbox's own narration.
Writes:  py -3 make_intro.py <out .bin> <out .json>"""
import json, os, struct, sys
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'xmv'))
import arch
from pss_audio import adpcm
from xmvlib import STEPS, IDX

NARR_TAB = 0x17EB00   # SLUS_206.17 file offset
FIRST_XL = 205        # narration entry of 2033's paragraph 0
PARAS = 7             # 0-3 Yellow Turbans, 4-6 Nanman
XBOX_PARA = [0, 1, 2, 3, 120, 121, 122]   # the Xbox paragraphs they replace (Yellow Turban Rebellion's scenes 0 and 79)

def xbox_adpcm(pcm):
    """mono int16 -> Xbox ADPCM blocks (36 bytes, 64 samples each). The header holds the block's first sample; the 64
    nibbles code the next 64, so a block decodes to 64 samples whether a player outputs the header sample or not."""
    n = len(pcm); nb = (n + 63) // 64
    x = np.zeros(nb * 64 + 1, np.int32); x[:n] = pcm
    out = bytearray(); i = 0
    for b in range(nb):
        s = int(x[b * 64]); out += struct.pack('<hBB', s, i, 0); nib = []
        for v in x[b * 64 + 1:b * 64 + 65]:
            step = STEPS[i]; d = int(v) - s; code = 0
            if d < 0: code = 8; d = -d
            diff = step >> 3
            if d >= step: code |= 4; d -= step; diff += step
            if d >= step >> 1: code |= 2; d -= step >> 1; diff += step >> 1
            if d >= step >> 2: code |= 1; diff += step >> 2
            s = s - diff if code & 8 else s + diff
            s = max(-32768, min(32767, s)); i = max(0, min(88, i + IDX[code & 7])); nib.append(code)
        out += bytes(nib[k] | (nib[k + 1] << 4) for k in range(0, 64, 2))
    return bytes(out)

def wav(data):
    """the Xbox's own clip header: Xbox ADPCM, mono, 22050 Hz"""
    fmt = struct.pack('<HHIIHHHH', 0x69, 1, 22050, 22050 * 36 // 64, 36, 4, 2, 64)
    return b'RIFF' + struct.pack('<I', 4 + 8 + len(fmt) + 8 + len(data)) + b'WAVE' + b'fmt ' + \
        struct.pack('<I', len(fmt)) + fmt + b'data' + struct.pack('<I', len(data)) + data

def main(out_bin, out_json):
    t = arch.xl().get(2033); n, = struct.unpack_from('<I', t, 0); offs = struct.unpack_from('<%dI' % n, t, 4)
    texts = [t[o:t.index(b'\0', o)] for o in offs[:PARAS]]
    e = open(os.path.join(arch.XD, 'SLUS_206.17'), 'rb').read()
    vf = open(os.path.join(arch.XD, 'VOICEU.BNS'), 'rb')
    blob = bytearray(); items = []
    for k in range(PARAS):
        s, z = struct.unpack_from('<2I', e, NARR_TAB + 16 * (FIRST_XL + k))
        vf.seek(s * 2048); pcm = adpcm(vf.read(z))
        clip = wav(xbox_adpcm(pcm))
        items.append({'paragraph': k, 'xbox_paragraph': XBOX_PARA[k], 'xl_narration': FIRST_XL + k, 'text_off': len(blob), 'text_size': len(texts[k])})
        blob += texts[k]
        items[-1].update(off=len(blob), size=len(clip), seconds=round(len(pcm) / 22050, 1))
        blob += clip
    open(out_bin, 'wb').write(blob)
    json.dump({'source': 'XL LINKDAT2 2033 paragraphs 0-6, VOICEU narration 205-211',
               'items': items}, open(out_json, 'w'), indent=1)
    for it in items: print(it['paragraph'], it['seconds'], 's')

if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
