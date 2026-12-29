#!/usr/bin/env python3
"""Ru Nan test 6 for Dynasty Warriors 3 (Xbox, USA).
Puts Xtreme Legends' "Battle of Ru Nan" in place of "The Yellow Turban Rebellion".

usage:
  python apply_ru_nan_test.py <game folder>
      Patches an extracted game folder in place (the folder holding default.xbe
      and media/). Only Ru Nan's own bytes in default.xbe are changed, so other
      mods in it (such as the English voice mod) are kept, in either install order.
      The stock archive is kept as media/linkdataUS.bns.orig; the XBE as it was
      before is saved as default.xbe.before_runan. Safe to run again.
  python apply_ru_nan_test.py <linkdataUS.bns> <default.xbe> <output folder> [voice_us.bns]
      Writes patched copies to <output folder>; the input files are not changed.
      Give media/sounds/voice_us.bns as well to add Ru Nan's spoken lines.
Options: --day keeps Yellow Turban's daylight; --night-light-only applies XL's night
textures, lighting and sky but keeps the Xbox's own map geometry files (cb2/gb2).
default.xbe may be the stock one or the one from the English voice mod.
"""
import sys,os,json,struct,hashlib,shutil
HERE=os.path.dirname(os.path.abspath(__file__))
STOCK_LD_MD5='369f4a09f97f9c7e9d0a46a1d140721a'
STOCK_VU_MD5='ccfc5e2b531ae8a61d91fd030e02f3a4'   # media/sounds/voice_us.bns
VTAB=0x1f9990           # voice_us.bns clip table in default.xbe: {sector, size, 0, 0}
STOCK={1139: (96598, 1, 1089), 1689: (128614, 1, 2048), 1690: (128615, 1, 2048), 1691: (128616, 4, 8160), 1692: (128620, 4, 8160), 1693: (128624, 1, 2048), 1694: (128625, 1, 2048), 1695: (128626, 4, 8160), 1696: (128630, 4, 8160), 1323: (113262, 35, 69824), 1324: (113297, 35, 70248), 1325: (113332, 35, 69824), 1326: (113367, 35, 70248), 1327: (113402, 4, 6480), 1328: (113406, 4, 6496), 1329: (113410, 4, 6480), 1330: (113414, 4, 6496), 1913: (129174, 1, 1211), 1507: (116591, 164, 334336), 1508: (116755, 1, 1712), 1509: (116756, 217, 443584), 1510: (116973, 1, 1616)}   # stock linkdataUS table entries {index: (start, count, size)} for the files we replace
DLG_T0=0x1e75ac         # default.xbe file offset of the in-battle dialogue voice table entry for map 0 (VA 0x1f3c0c, s16; id = 0x1025 + T[map] + line)
DLG_SLOT=287            # Ru Nan's 20 dialogue lines go into empty voice_us slots 287-306 (unused character voice slots)
FOG0=0x25bbe0           # default.xbe file offset of map 0's fog colour (VA 0x268240, RGB + 1; XL keeps Ru Nan's in a second table)
FOG_DAY=bytes([198,199,173]); FOG_NIGHT=bytes([29,31,36])
SIDES=0x259308                       # default.xbe file offset of the stage select's side forces (VA 0x265968)
FORCES=0x22BF98                     # default.xbe file offset of the per-slot force pairs (VA 0x2385F8)
SUBS=95; STOCK_SUBS=(15712,3,4499)   # linkdataUS file of the English movie subtitles: start sector, count, size
GRID=690               # map 0's zone grid file (16 x 16 environment record numbers)
STOCK_GB2=(41984,152,310736)  # stock linkdataUS file 686 (map 0's gb2): start sector, sector count, size
TAB=0x2230e0            # linkdataUS.bns file table in default.xbe: {start sector, sector count, size, 0}
SKY_TAB=0x2136e0        # default.xbe file offset of the sky per map: {start sector, sector count} of its sky file
SKY_DAY=(111540,67); SKY_NIGHT=(112813,67)   # map 0's own (file 1287) and the starry purple night sky of map 19 (file 1306), as XL's Ru Nan
# stage introduction (the narrated overview before a battle). A scene is a run of paragraphs of the intro text
# (linkdataUS file 1263 English, 1262 Japanese); its first paragraph is the sum of the earlier scenes' paragraph counts
# (default.xbe VA 0x21a178, a byte per scene). Free Mode picks the scene by unit slot (VA 0x21a5ac): Ru Nan's Yellow
# Turbans side (slot 0) has scene 0 (paragraphs 0-2), its Nanman side (slot 1) scene 79 (paragraphs 120-122). The
# English narration of paragraph p is voice_us clip 4421 + p. The tables have no room for more paragraphs, so XL's take
# the place of the Yellow Turban Rebellion's: scene 0 grows to 4 paragraphs (XL 0-3) by taking paragraph 3 from scene 1
# (the Musou Mode bridge "the struggle against the Yellow Turbans brought peace"; scene 1 keeps its Dong Zhuo
# paragraph), and scene 79 gets XL 4-6.
INTRO_COUNTS=0x20db18   # file offset of VA 0x21a178
INTRO_PICS=0x20db98     # file offset of VA 0x21a1f8, the overview picture per scene (file 1264, 133120 bytes each)
INTRO_TEXT={1263:(103456,24,47865),1262:(103439,17,33118)}   # stock {file: (start, count, size)}
NARR0=4421              # voice_us clip of paragraph 0's English narration
STOCK_NARR={0:(70384,200712),1:(70483,173424),2:(70568,245712),3:(70688,166224),120:(81515,158700),121:(81593,218856),122:(81700,223032)}
GB2_KEEP=(120,122)      # gb2 groups the Xbox engine needs that XL's night gb2 leaves out (the stage crashes without)
def md5(p):
    h=hashlib.md5()
    with open(p,'rb') as f:
        for b in iter(lambda:f.read(1<<20),b''): h.update(b)
    return h.hexdigest()
def fix_digests(x):
    base,=struct.unpack_from('<I',x,0x104);n,sh=struct.unpack_from('<II',x,0x11c)
    for k in range(n):
        o=sh-base+k*0x38;ra,rs=struct.unpack_from('<II',x,o+12)
        x[o+0x24:o+0x38]=hashlib.sha1(struct.pack('<I',rs)+bytes(x[ra:ra+rs])).digest()
def night_gb2(xl_gb2,stock_gb2):
    """XL's night gb2 (160 byte records after a 16 byte header) with the stock file's records of groups 120 and 122
    put back in their place (records are in group order; the group is the low half of the word at +140)."""
    def recs(d):
        n=struct.unpack_from('<I',d,12)[0]; return [d[16+160*k:16+160*(k+1)] for k in range(n)]
    grp=lambda r: struct.unpack_from('<H',r,140)[0]
    keep=[r for r in recs(stock_gb2) if grp(r) in GB2_KEEP]
    out=[]; done=False
    for r in recs(xl_gb2):
        if not done and grp(r)>GB2_KEEP[0]-1: out+=keep; done=True
        out.append(r)
    if not done: out+=keep
    hdr=bytearray(xl_gb2[:16]); struct.pack_into('<II',hdr,8,160*len(out),len(out))
    return bytes(hdr)+b''.join(out)
def patch_voices(vu,xbe,out_vu):
    print('Checking voice_us.bns ...')
    if md5(vu)!=STOCK_VU_MD5: sys.exit('voice_us.bns is not the stock USA file (md5 mismatch).')
    items=json.load(open(os.path.join(HERE,'rn_vo.json'))); blob=open(os.path.join(HERE,'rn_vo.dat'),'rb').read()
    print('Copying voice_us.bns ...'); shutil.copyfile(vu,out_vu)
    f=open(out_vu,'r+b'); f.seek(0,2); end=f.tell()
    for it in items:
        data=blob[it['off']:it['off']+it['size']]; sec=end//0x800
        f.seek(end); f.write(data+bytes(-len(data)%0x800)); end+=len(data)+(-len(data)%0x800)
        struct.pack_into('<II',xbe,VTAB+16*it['xbox_id'],sec,len(data))
        print(f"  voice clip {it['xbox_id']}: Ru Nan {it.get('kind','event')} line (XL clip {it['xl_id']})")
    # Ru Nan's stage introduction narration (XL's), paragraphs 205-211
    intro=json.load(open(os.path.join(HERE,'rn_intro.json'))); ib=open(os.path.join(HERE,'rn_intro.bin'),'rb').read()
    for it in intro['items']:
        data=ib[it['off']:it['off']+it['size']]; sec=end//0x800
        f.seek(end); f.write(data+bytes(-len(data)%0x800)); end+=len(data)+(-len(data)%0x800)
        struct.pack_into('<II',xbe,VTAB+16*(NARR0+it['xbox_paragraph']),sec,len(data))
    print(f"  voice: Ru Nan stage introduction narration ({len(intro['items'])} clips, XL's)")
    f.close()
    # map 0's in-battle dialogue now reads its voices from the new slots (Yellow Turban only had 5)
    struct.pack_into('<h',xbe,DLG_T0,DLG_SLOT-0x1025)
def folder_mode(game):
    xbe_p=os.path.join(game,'default.xbe'); ld=os.path.join(game,'media','linkdataUS.bns')
    if not os.path.isfile(xbe_p): sys.exit('Not found: '+xbe_p)
    if not os.path.isfile(ld) and not os.path.isfile(ld+'.orig'): sys.exit('Not found: '+ld)
    if not os.path.isfile(ld+'.orig'): print('Backing up',ld); os.replace(ld,ld+'.orig')
    # the XBE is patched as it is now, so other mods in it (e.g. the voice mod's pv table) are kept
    shutil.copyfile(xbe_p,xbe_p+'.before_runan')
    if not os.path.isfile(xbe_p+'.orig'): shutil.copyfile(xbe_p,xbe_p+'.orig')
    vu=os.path.join(game,'media','sounds','voice_us.bns')
    if not os.path.isfile(vu) and not os.path.isfile(vu+'.orig'): sys.exit('Not found: '+vu)
    if not os.path.isfile(vu+'.orig'): print('Backing up',vu); os.replace(vu,vu+'.orig')
    tmp=os.path.join(game,'_runan_tmp')
    patch(ld+'.orig',xbe_p,tmp,vu+'.orig')
    os.replace(os.path.join(tmp,'voice_us.bns'),vu)
    os.replace(os.path.join(tmp,'linkdataUS.bns'),ld)
    os.replace(os.path.join(tmp,'default.xbe'),xbe_p)
    # the stage movie: S00 (and S00U, the copy the English game plays) <- XL's Zhang Jiao movie
    mv=os.path.join(game,'media','movie')
    for nm in ('s00.xmv','s00u.xmv'):
        p=os.path.join(mv,nm)
        if os.path.isfile(p) and not os.path.isfile(p+'.orig'): os.replace(p,p+'.orig')
        shutil.copyfile(os.path.join(tmp,'s00.xmv'),p)
    print('  movie: media/movie/s00.xmv and s00u.xmv (XL Zhang Jiao, English)')
    os.remove(os.path.join(tmp,'s00.xmv'))
    os.rmdir(tmp)
    print('Done. The game folder is patched. Your previous default.xbe is saved as default.xbe.before_runan;')
    print('the stock archives are kept as media/linkdataUS.bns.orig and media/sounds/voice_us.bns.orig.')
NIGHT=True; NIGHT_GEO=True
def main():
    global NIGHT,NIGHT_GEO
    if '--day' in sys.argv: NIGHT=False; sys.argv.remove('--day')
    if '--night-light-only' in sys.argv: NIGHT_GEO=False; sys.argv.remove('--night-light-only')
    if len(sys.argv)==2 and os.path.isdir(sys.argv[1]): return folder_mode(sys.argv[1])
    if len(sys.argv) not in (4,5): sys.exit(__doc__)
    patch(*sys.argv[1:])
    print('Done. Copy the files from',sys.argv[3],'over the ones in your game folder (default.xbe, media/linkdataUS.bns, media/sounds/voice_us.bns if made, and s00.xmv as both media/movie/s00.xmv and s00u.xmv).')
def patch(ld,xbe_p,out,vu=None):
    print('Checking linkdataUS.bns ...')
    if md5(ld)!=STOCK_LD_MD5: sys.exit('linkdataUS.bns is not the stock USA file (md5 mismatch).')
    xbe=bytearray(open(xbe_p,'rb').read())
    s0,c0,z0,_=struct.unpack_from('<4I',xbe,TAB+16*2005)
    if s0+c0!=129306: sys.exit('default.xbe does not look like the USA DW3 executable.')
    plan=json.load(open(os.path.join(HERE,'plan.json')))
    pay=open(os.path.join(HERE,'payload.bin'),'rb').read()
    os.makedirs(out,exist_ok=True)
    out_ld=os.path.join(out,'linkdataUS.bns')
    print('Copying linkdataUS.bns ...'); shutil.copyfile(ld,out_ld)
    f=open(out_ld,'r+b'); f.seek(0,2); end=f.tell()
    appended={}
    # event motion banks: the game reads a bank and its state table (the next file) in one read, so the two are
    # appended together, the table right after the bank
    PAIRS={1507:1508,1509:1510}
    byx={p['xbox']:p for p in plan}
    for p in plan:
        i=p['xbox']; data=pay[p['off']:p['off']+p['size']]
        if i in PAIRS.values(): continue
        if i in PAIRS:
            t=byx[PAIRS[i]]; tab=pay[t['off']:t['off']+t['size']]
            nb=(len(data)+0x7ff)//0x800; nt=(len(tab)+0x7ff)//0x800; at=end//0x800
            f.seek(end); f.write(data+bytes(nb*0x800-len(data))+tab+bytes(nt*0x800-len(tab))); end+=(nb+nt)*0x800
            struct.pack_into('<III',xbe,TAB+16*i,at,nb,len(data))
            struct.pack_into('<III',xbe,TAB+16*PAIRS[i],at+nb,nt,len(tab))
            print(f"  files {i}+{PAIRS[i]}: XL event motions {p['xl']}+{t['xl']} ({len(data)}+{len(tab)} bytes) appended")
            continue
        s,c,z=STOCK[i]   # layout of the stock archive, so re-running on an already patched XBE is safe
        need=(len(data)+0x7ff)//0x800
        if need<=c:                                   # fits in place
            f.seek(s*0x800); f.write(data+bytes(c*0x800-len(data)))
            struct.pack_into('<I',xbe,TAB+16*i+8,len(data))
        else:                                         # append at the end of the archive
            key=p['xl']
            if key not in appended:
                appended[key]=end//0x800
                f.seek(end); f.write(data+bytes(need*0x800-len(data))); end+=need*0x800
            struct.pack_into('<III',xbe,TAB+16*i,appended[key],need,len(data))
        print(f"  file {i}: XL file {p['xl']} ({len(data)} bytes){' appended' if need>c else ''}")
    f.close()
    # night time: XL's night versions of map 0's textures, lighting and cb2/gb2 files (all fit in place)
    for i,z in ((676,1123668),(677,96),(685,750076),(686,310736)):   # start from the stock sizes (safe re-runs)
        struct.pack_into('<I',xbe,TAB+16*i+8,z)
    if NIGHT:
        items=json.load(open(os.path.join(HERE,'rn_night.json'))); nb=open(os.path.join(HERE,'rn_night.dat'),'rb').read()
        with open(ld,'rb') as g:   # the stock gb2, for the groups XL's night one lacks
            s686,c686,z686=STOCK_GB2; g.seek(s686*0x800); stock_gb2=g.read(z686)
        f=open(out_ld,'r+b')
        for it in items:
            if it['what'] in ('night cb2','night gb2') and not NIGHT_GEO: continue
            data=nb[it['off']:it['off']+it['size']]; i=it['xbox']
            if it['what']=='night gb2': data=night_gb2(data,stock_gb2)
            s,c,z=struct.unpack_from('<3I',xbe,TAB+16*i)
            if s+c>129306 or (len(data)+0x7ff)//0x800>c: sys.exit('unexpected layout for file %d'%i)
            f.seek(s*0x800); f.write(data+bytes(c*0x800-len(data)))
            struct.pack_into('<I',xbe,TAB+16*i+8,len(data))
            print(f"  file {i}: {it['what']} (XL file {it['xl']})")
        f.close()
    # night sky layers (stars): each map has a 16 x 16 zone grid (map 0's is file 690) naming an environment record per
    # zone in default.xbe (VA 0x2682A0, 96 bytes each). Map 0 uses records 0 and 18 (day); DW3's night stages use record
    # 5, which adds the night sky layers and nearer fog and keeps the stage's own lighting. Ru Nan at night gets record 5.
    if NIGHT:
        s,c,z=struct.unpack_from('<3I',xbe,TAB+16*GRID)
        if z!=256: sys.exit('unexpected layout for file %d'%GRID)
        with open(ld,'rb') as g: g.seek(s*0x800); grid=g.read(256)
        f=open(out_ld,'r+b'); f.seek(s*0x800); f.write(bytes(5 if v in (0,18) else v for v in grid)); f.close()
        print(f'  file {GRID}: zone grid at night (night sky layers)')
    # movie subtitles: linkdataUS file 95 (English) has one group of lines per stage movie, in movie order (frames
    # rise within a group); group 0 is S00's. XL's lines for its Zhang Jiao movie take its place (x, y 0 0: the default
    # place; line breaks become spaces, the game wraps), kept at 5 lines with a blank one at the end.
    s,c,z=STOCK_SUBS
    with open(ld,'rb') as g: g.seek(s*0x800); sd=g.read(z)
    n,=struct.unpack_from('<I',sd,0); offs=struct.unpack_from('<%dI'%n,sd,4)
    lines=[sd[o:sd.index(b'\0',o)] for o in offs]
    fr=[int(l.split(b'\t')[0]) for l in lines]; g1=next(i for i in range(1,n) if fr[i]<fr[i-1])
    new=[]
    for l in json.load(open(os.path.join(HERE,'rn_subs.json')))['lines']:
        st,en,text=l.split('\t',2); new.append(('%s\t%s\t0\t0\t%s'%(st,en,text.replace('\n',' '))).encode('latin-1'))
    last=int(new[-1].split(b'\t')[1])
    while len(new)<g1: new.append(b'%d\t%d\t0\t0\t '%(last+1,last+2))
    lines=new+lines[g1:]
    body=bytearray(); offs=[]
    for l in lines: offs.append(4+4*len(lines)+len(body)); body+=l+b'\0'
    sd=struct.pack('<I',len(lines))+struct.pack('<%dI'%len(lines),*offs)+bytes(body)
    if len(sd)>c*0x800: sys.exit('movie subtitles do not fit')
    f=open(out_ld,'r+b'); f.seek(s*0x800); f.write(sd+bytes(c*0x800-len(sd))); f.close()
    struct.pack_into('<I',xbe,TAB+16*SUBS+8,len(sd))
    shutil.copyfile(os.path.join(HERE,'movie_m00_00.xmv'),os.path.join(out,'s00.xmv'))
    print(f'  file {SUBS}: movie subtitles (XL Zhang Jiao lines for S00)')
    # Ru Nan's pictures: the blue loading splash (linkdataUS file 6 holds one 503808 byte entry per stage, a 640x448
    # picture and its overlays; Yellow Turban's is entry 0) and the stage name on the Now Loading screen (file 1259, a
    # 320x128 picture per stage). Same sizes, written in place. (The archive is a fresh stock copy, so the overview
    # picture an earlier version put in file 1264 is stock again.)
    pics=json.load(open(os.path.join(HERE,'rn_pictures.json'))); pb=open(os.path.join(HERE,'rn_pictures.bin'),'rb').read()
    f=open(out_ld,'r+b'); at=0
    for key in pics:
        p=pics[key]; s,c,z=struct.unpack_from('<3I',xbe,TAB+16*p['xbox_file'])
        f.seek(s*0x800+p['offset']); f.write(pb[at:at+p['size']]); at+=p['size']
        print(f"  file {p['xbox_file']}: Ru Nan {key} ({p['xl']})")
    f.close()
    # the forces each side fights for (preparation screen, side names): a byte pair per unit slot (ally, enemy force)
    # at VA 0x2385F8; map 0's slots 0 and 1 hold Yellow Turban's (Han vs Yellow Turbans, and the reverse). Ru Nan's
    # come from XL's slots 56 and 57: Yellow Turbans vs Han Forces, Nanman Forces vs Allied Forces.
    if bytes(xbe[FORCES:FORCES+4]) not in (bytes([0,5,5,0]),bytes([5,0,6,1])): sys.exit('unexpected force table in default.xbe')
    xbe[FORCES:FORCES+4]=bytes([5,0,6,1])
    # the stage select's side labels: a force number per side, 3 per stage, at VA 0x265968 (Han, Yellow Turbans)
    if bytes(xbe[SIDES:SIDES+3]) not in (bytes([0,5,0]),bytes([5,6,0])): sys.exit('unexpected side table in default.xbe')
    xbe[SIDES:SIDES+3]=bytes([5,6,0])
    print('  forces: Yellow Turbans vs Han, Nanman vs Allied')
    # the stage select's pictures (file 1270): Ru Nan's card and name, Yellow Turban's matchup line cleared
    sel=json.load(open(os.path.join(HERE,'rn_select.json'))); sb=open(os.path.join(HERE,'rn_select.bin'),'rb').read()
    s,c,z=struct.unpack_from('<3I',xbe,TAB+16*sel['file'])
    f=open(out_ld,'r+b'); at=0
    for off,n in sel['runs']: f.seek(s*0x800+off); f.write(sb[at:at+n]); at+=n
    f.close()
    print(f"  file {sel['file']}: stage select card and name")
    # stage introduction: XL's Ru Nan paragraphs in place of the Yellow Turban Rebellion's in both text banks (the
    # Japanese one gets the English text, XL has none), rebuilt in place. They must stay in place: the game finds the
    # file holding a sector by scanning the file table for the first start past it (0x325E0), so a file moved to the
    # archive's end makes reads of the files after it land in the one before (the overview picture, file 1264, and
    # battle data read 1261's cached copy instead)
    intro=json.load(open(os.path.join(HERE,'rn_intro.json'))); ib=open(os.path.join(HERE,'rn_intro.bin'),'rb').read()
    f=open(out_ld,'r+b')
    for i,(s,c,z) in INTRO_TEXT.items():
        with open(ld,'rb') as g: g.seek(s*0x800); td=g.read(z)
        n,=struct.unpack_from('<I',td,0); offs=struct.unpack_from('<%dI'%n,td,4)
        paras=[td[o:td.index(b'\0',o)] for o in offs]
        for it in intro['items']: paras[it['xbox_paragraph']]=ib[it['text_off']:it['text_off']+it['text_size']]
        body=bytearray(); offs=[]
        for p in paras: offs.append(4+4*len(paras)+len(body)); body+=p+b'\0'
        td=struct.pack('<I',len(paras))+struct.pack('<%dI'%len(paras),*offs)+bytes(body)
        if len(td)>c*0x800: sys.exit('stage introductions do not fit in file %d'%i)
        f.seek(s*0x800); f.write(td+bytes(c*0x800-len(td))); struct.pack_into('<III',xbe,TAB+16*i,s,c,len(td))
        print(f'  file {i}: stage introductions with Ru Nan\'s')
    f.close()
    if bytes(xbe[INTRO_COUNTS:INTRO_COUNTS+2]) not in (bytes([3,2]),bytes([4,1])): sys.exit('unexpected intro table in default.xbe')
    xbe[INTRO_COUNTS:INTRO_COUNTS+2]=bytes([4,1])
    xbe[INTRO_PICS]=0; xbe[INTRO_PICS+79]=18   # overview pictures as XL's: the banners (stock), He Fei for the Nanman side
    for p,sz in STOCK_NARR.items(): struct.pack_into('<II',xbe,VTAB+16*(NARR0+p),*sz)   # stock; set below with voices
    print('  stage introduction: Yellow Turbans side (4 paragraphs), Nanman side (3), XL text')
    # fog colour: XL picks Ru Nan's dark blue fog from its own table; the Xbox has only the DW3 one
    if xbe[FOG0:FOG0+3] not in (FOG_DAY,FOG_NIGHT): sys.exit('unexpected fog colour in default.xbe')
    xbe[FOG0:FOG0+3]=FOG_NIGHT if NIGHT else FOG_DAY
    print('  fog colour:','night' if NIGHT else 'day')
    # sky: the Xbox picks each map's sky from its own table; Ru Nan at night gets the moonlit night sky
    if struct.unpack_from('<2I',xbe,SKY_TAB) not in (SKY_DAY,SKY_NIGHT,(111741,67)): sys.exit('unexpected sky table in default.xbe')
    struct.pack_into('<2I',xbe,SKY_TAB,*(SKY_NIGHT if NIGHT else SKY_DAY))
    print('  sky:','night (starry purple)' if NIGHT else 'day')
    # rename the stage: "The Yellow Turban Rebellion" -> "Battle of Ru Nan"
    old=b'The Yellow Turban Rebellion\0'; k=xbe.find(old)
    if k>=0: xbe[k:k+len(old)]=b'Battle of Ru Nan'.ljust(len(old),b'\0')
    struct.pack_into('<h',xbe,DLG_T0,0)   # stock value; set again below when voices are added
    for i in range(DLG_SLOT,DLG_SLOT+20): struct.pack_into('<II',xbe,VTAB+16*i,5110,0)   # stock: empty slot
    if vu: patch_voices(vu,xbe,os.path.join(out,'voice_us.bns'))
    fix_digests(xbe)
    open(os.path.join(out,'default.xbe'),'wb').write(xbe)
main()
