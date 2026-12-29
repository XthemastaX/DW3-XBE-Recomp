"""XL's versions of the base game's three Musou-only battles, over the Xbox's (XTREME):
  - The Mountain Bandit Campaign (Zhang Jiao, Yellow Turbans vs Bandits): XL stage 43, slot 95 -> Xbox map 20, slot 43
  - Raid on the Rogue Fortress (Dong Zhuo, Dong Zhuo's Forces vs Rogues): XL stage 44, slot 96 -> Xbox map 21, slot 44
  - Wu Navy Skirmish (Zhu Rong, Nanman vs Wu): XL stage 45, slot 97 -> Xbox map 22, slot 45 (in place of Pirate Attack)
Run on a game folder that has had the Ru Nan install (imports\\runnan_test6\\apply_ru_nan_test.py), e.g. xlwork\\xl,
then rebuild the PC overlay (build_overlay.py). The folder's files as they were before the first run are kept as
*.before_musou and every run starts from them, so it is safe to run again.
    py -3 port_musou_battles.py <game folder>
Pieces (see notes\\xl_stage_template.md), by XL source -> Xbox target:
  units          LINKDAT2 2407 + 4 * slot (4 files)              -> 1689 + 4 * slot, in place (same sizes)
  events         2455 + 4 * (stage - 23) (4 files)               -> 1323 + 8 * map (8: each XL file twice), appended
                                                                    when larger (these are not read by sector)
  event motions  2547 + 2 * (slot - 56) (bank + state table)      -> 1507 + 2 * slot, appended as a pair
  messages       2832 / 2833 / 2834 (by content)                  -> 1953 / 1955 / 1957 (English), in place
  voices         event lines and in-battle dialogue               -> voice_us.bns clips (VOICES below)
  splash         2025 entries 39 / 40 / 41 (name, season and year) -> file 6 entries 20 / 21 / 22, in place
  loading name   2038 picture 33 (Wu Navy Skirmish)               -> 1259 picture 22
  select name    2024 picture 9 row 3 (Wu Navy Skirmish)          -> 1270 picture 9 row 22 (cards stay: XL uses
                                                                    the base game's)
  stage name     "Pirate Attack on the High Seas"                 -> "Wu Navy Skirmish" (default.xbe)
  forces         XL slot pairs (5, 18) (13, 19) (6, 3)             -> default.xbe 0x2385F8 + 2 * slot; side labels
                                                                    0x265968 + 3 * map
  introduction   2033 paragraph 143 / 145 / 148, narration 205 + p -> paragraphs 117 / 118 / 119 (scenes 76-78),
                                                                    narration clips 4421 + p. XL tells each in 2-3
                                                                    paragraphs; the Xbox scenes have one each and no
                                                                    room for more, so this is the one about the battle
"""
import json, os, shutil, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import arch
from make_intro import NARR_TAB, xbox_adpcm, wav
from make_select import parts, pal, nibbles, pack
from pss_audio import adpcm

import numpy as np

TAB = 0x2230E0    # default.xbe file offset: linkdataUS file table {start sector, count, size, 0}
VTAB = 0x1F9990   # default.xbe file offset: voice_us clip table {sector, size, 0, 0}
FORCES_VA, SIDES_VA = 0x2385F8, 0x265968
NARR0 = 4421
SPLASH = 503808

# (pic: the first introduction scene's overview picture, XL's. XL's own scene tables: paragraphs per scene at SLUS VA
# 0x28BF60, overview picture per scene at 0x28BFC0, over 2033's paragraphs; scenes 85-90 here, pictures 0 / 20,
# 5 / 21, 15 / 22, all pictures the Xbox's bank (file 1264) has. Scene 76-78 is the first, Xbox scene 76 + slot - 43.)
STAGES = [  # map, Xbox slot, XL stage, XL slot, XL message file, forces, XL intro paragraph, Xbox paragraph, picture
    dict(map=20, slot=43, st=43, xslot=95, msg=2832, forces=(5, 18), para=142, xpara=117, pic=0),
    dict(map=21, slot=44, st=44, xslot=96, msg=2833, forces=(13, 19), para=144, xpara=118, pic=5),
    dict(map=22, slot=45, st=45, xslot=97, msg=2834, forces=(6, 3), para=146, xpara=119, pic=15),
]

# The rest of each XL introduction. Free Mode shows one scene per slot (0x21A5AC) and its second scene is always none
# (0x1FDEE); the Xbox scenes 76-78 have a paragraph each and are Musou Mode's too. XL's further paragraphs become new
# paragraphs 205-208 (the text bank's end; its lookup has no limit) in new scenes 124-126, shown as Free Mode's second
# scene for slots 43-45 from a table of second scenes per slot: SECOND = 0x21A57E, 46 bytes that are 0xFF (none) in
# stock (the Musou scene rows of characters 38-40, unused), of which only 43-45 change. The narration of paragraph p
# is voice clip 4421 + p (English, VA 0x217440 + 16 p) and the clip table ends at p = 204, so paragraphs 205 on take
# empty clips 324-327 (p + 119); the Japanese voices (table VA 0x205090) replay the scene's first paragraph.
EXTRA = [  # new paragraph: (XL paragraph, Japanese narration of)
    (143, 117), (145, 118), (147, 119), (148, 119),
    (21, 5),   # 209: Hu Lao Gate's coalition side, its third paragraph (scene 128, src/game/xl_extend.cpp)
    (22, 5), (23, 5), (24, 5)]   # 210-212: Hu Lao Gate's Nanman side (scenes 129, 130; src/game/xl_variant.cpp)
EXTRA0, EXTRA_CLIP0 = 205, 324
NEW_SCENES = {124: (1, 20), 125: (1, 21), 126: (2, 22)}   # scene: (paragraphs, overview picture)
SECOND, COUNTS_VA, PICS_VA = 0x21A57E, 0x21A178, 0x21A1F8
SECOND_SCENE = {43: 124, 44: 125, 45: 126, 2: 128}

# XL's Hu Lao Gate (XL stage 24, map 1; notes\xl_stage_list.txt, notes\new_slot_inventory.md). XL has three sides: 58
# Dong Zhuo's forces, 59 the coalition (Yuan Shao), 60 the Nanman (Zhu Rong). The first two take the Xbox's slots
# (3 and 2, the same forces); the third is a new slot (later). Units in place; events, motions and messages appended
# (messages: 2079 bytes over the Xbox's one sector; the files after it are not read by sector). Intro: Xbox scene 80
# (slot 3, 4 paragraphs) gets XL's Dong Zhuo paragraphs 15-18, scene 2 (slot 2, 2 paragraphs) the coalition's 19-20,
# and its 21 becomes paragraph 209 in scene 128. Voices: XL's 21 event clips (0xB46 + XE[1]) and 27 dialogue lines
# (0x124E + XD[1]) as clips 4626 on, past the Xbox's table (voice_extra.bin; src/game/xl_extend.cpp), with the map's
# event and dialogue bases pointed there. Sky: XL's (XL sky table index 25 = XL file 1507 = the Xbox's 1305); fog and
# map files as the Xbox's.
# Time of day: XL keeps six map files per map (from LINKDAT2 2308, map 1 at 2314); the textures (2314-2316) are the
# Xbox's 693-695, its lighting (2317) and cb2 / gb2 (2318, 2319) are XL's own over the Xbox's 696, 703, 704, same sizes.
# Fog and sky: XL's tables have a second half for its own versions, at 24 + map (fog SLUS file 0x18CC80, RGB + 1; sky
# SLUS VA 0x288DF0, XL sky file = the Xbox's + 202): Ru Nan 24 (29, 31, 36), Hu Lao Gate 25 (154, 159, 173) and sky 1507
# (the Xbox's 1305, a cloudy day), Wu Navy Skirmish 46 (25, 30, 39). The base Hu Lao Gate is at dusk: fog (6, 0, 42) and
# a purple sky.
HU_LAO = dict(map=1, st=24, sides={2: 59, 3: 58}, msg=2812, splash_entry=2, sky=1305, fog=(154, 159, 173),
              map_files={696: 2317, 703: 2318, 704: 2319},
              paras={123: 15, 124: 16, 125: 17, 126: 18, 5: 19, 6: 20})
EXTRA_CLIPS0 = 4626   # the Xbox clip table's end: clips from here on come from voice_extra.bin
SIDE_COUNTS_VA = 0x23822C   # the stage select's side count per map (read at 0x87AD5)
MAP_SLOTS_VA, VARIANT_SLOT = 0x238248, 57   # (map, side) -> slot, 3 per map, 56 = none; a side past the Xbox's slots
# XL's versions of further maps, one entry per stage: XL slots over the map's Xbox slots (notes\xl_stage_list.txt).
# scenes: XL's intro scenes per XL slot (counts SLUS VA 0x28BF60, pictures 0x28BFC0; XL's Free Mode scene per slot at
# 0x28C360): a story lead-in, then the battle over the map's picture; here they become new scenes from 131 on.
def xl_messages(m):
    """XL's in-battle dialogue file for map m (LINKDAT2 2811-2834, read from their text): one a map, except Chi Bi
    (map 8), which has a second for Zhang Jiao's side (2820), so the maps after it are one file later."""
    return 2811 + m + (1 if m >= 9 else 0)


# An XL side goes over the Xbox slot of the same side of the map (side 0 or 1): the game picks the event motion bank
# by (map, side) (table VA 0x220348) and XL's event scripts branch on the side, so a side-0 XL slot over a side-1 Xbox
# slot plays the other side's scenes and motions (Mt. Ding Jun over slot 29: its officers acted out Xiahou Yuan's death).
XL_STAGES = [
    dict(map=2, name='Surprise Attack', sides=[(4, 61)], scenes={61: (9, 10)}),
    dict(map=3, name='Wan Castle', sides=[(6, 62)], scenes={62: (11, 12)}),
    dict(map=4, name='Wu Territory', sides=[(8, 63)], scenes={63: (13, 14)}),
    dict(map=13, name='Mt. Ding Jun', sides=[(28, 82)], scenes={82: (59, 60)}),   # side 0, as in XL (see above)
]
# Stages ported after those (2026-11-07 on): the same step, run at the end, so that everything they append (event
# motions, events, voices, narration, intro paragraphs and scenes) comes after what the stages above have and those
# keep their bytes and sectors. Add new stages here, at the end.
# An entry may have 'variants': [(variant slot, base slot, XL slot)] for a side past the Xbox's slots (as Hu Lao Gate's
# Nanman side, src/game/xl_variant.cpp): the map table's free column names the variant slot, which runs as the base
# slot with the side's units and event motions swapped in (variants.bin), its forces, intro scenes and splash. Give the
# variant its own slot number past 57 and a kRules entry (src/game/xl_conditions.cpp). (Not used yet: untested.)
# 'movies': {XL slot: XL MOVIE4 name}: the side's stage movie (Musou Mode), converted into the game folder's
# media\movie (with its U copy), its subtitle lines (XL 2021, by XL's movie table SLUS file 0x1B25E0) appended to file
# 95; the PC port plays it for the Xbox slot (src/game/xl_ru_nan.cpp kMovies: give it the first line printed here).
XL_STAGES_LATER = [
    # Jie Ting (XL slot 88, Yuan Shao's side against Cao Cao's, Zhang He's 5th weapon) over Xbox slot 35 (side 0)
    dict(map=16, name='Jie Ting', sides=[(35, 88)], scenes={88: (71, 72)}),
    # Wu Zhang Plains: XL 93 (Dong Zhuo's against Shu, Dong Zhuo's 5th weapon) over Xbox 41 (side 0), XL 94 (Yuan Shao's
    # against Cao Cao's) over 42 (side 1); XL's Free row for map 19 is [93, 94]
    dict(map=19, name='Wu Zhang Plains', sides=[(41, 93), (42, 94)], scenes={93: (81, 82), 94: (83, 84)},
         movies={93: 'M19_00', 94: 'M19_01'}),
    # the four small ones, each XL's only side of its map, over the map's side-0 Xbox slot (the stage select shows that
    # side only): Assault on Cheng Du (XL 76, Meng Huo's Nanman against Shu), Tong Gate (77, Dong Zhuo's against the
    # coalition), Fan Castle (81, Yuan Shao's against the coalition), You Ting (89, Zhu Rong's Nanman against Wu)
    dict(map=9, name='Cheng Du', sides=[(19, 76)], scenes={76: (45, 46)}),
    dict(map=10, name='Tong Gate', sides=[(21, 77)], scenes={77: (47, 48)}),
    dict(map=12, name='Fan Castle', sides=[(25, 81)], scenes={81: (57, 58)}),
    # XL names its version "The Battle of You Ting" in text (SLUS 0x1C66A0, its list of its versions' names); its
    # pictures (stage select 2024 #9 row 2, Now Loading 2038 #32, results 2037 #7 / 2029 #2 row 2) say "at", as the
    # Xbox's, so only the text changes
    dict(map=17, name='You Ting', sides=[(37, 89)], scenes={89: (73, 74)},
         rename=(b'The Battle at You Ting\0', b'The Battle of You Ting\0')),
    # Diao Chan's Escape (map 6, XL's rename of Guan Yu's Escape): XL 66 (Lu Bu's against Diao Chan's) over 12 (side 0),
    # XL 67 (Diao Chan's against Lu Bu's, her 5th weapon: src/game/xl_weapon_unlocks.cpp's drop hook) over 13 (side 1).
    # The name: the text (room for it: the Xbox's has 3 spare bytes), Now Loading (XL 2038 #31), the stage select row
    # (2024 #9 row 1), the results rows (row 1). Forces 21 / 22 have stand-ins (FORCE_STANDIN)
    dict(map=6, name="Diao Chan's Escape", sides=[(12, 66), (13, 67)], scenes={66: (23, 24), 67: (25, 26)},
         rename=(b"Guan Yu's Escape\0\0\0", b"Diao Chan's Escape\0"),
         names=dict(loading=31, select_row=1, result_row=1)),
    # The Nanman Campaign (map 15, XL's version): XL 86 (Zhang Jiao's Yellow Turbans against the Nanman, his 5th
    # weapon) over 32 (side 0), XL 87 (Meng Huo's Nanman against Shu) over 33 (side 1); 34 is hidden in XTREME. Movies
    # M15_00 / M15_01; XL's own names (2038 #34, 2024 #9 row 4, results row 4). 87 has no lead-in scene (XL 255)
    dict(map=15, name='Nanman Campaign', sides=[(32, 86), (33, 87)], scenes={86: (67, 68), 87: (69,)},
         movies={86: 'M15_00', 87: 'M15_01'}, names=dict(loading=34, select_row=4, result_row=4)),
    # The Battle at Guan Du (map 5): XL 64 (Dong Zhuo's against Cao Cao's, Zhang Liao's 5th weapon) over 10 (side 0),
    # XL 65 (Yuan Shao's against Cao Cao's) over 11 (side 1). Movies M05_00 / M05_01. 64's hidden Dong Zhuo (when
    # someone else is played) is code: src/game/xl_victory.cpp Dw3XlUnitFixes
    dict(map=5, name='Guan Du', sides=[(10, 64), (11, 65)], scenes={64: (19, 20), 65: (21, 22)},
         movies={64: 'M05_00', 65: 'M05_01'}),
    # The Siege of He Fei Castle (map 18): XL 90 (Lu Bu, Dong Zhuo's against Wu) over 39 (side 0), XL 91 (Meng Huo's
    # Nanman against Wei) over 40 (side 1), and XL 92 (Zhu Rong's Nanman against the coalition, her 5th weapon), a third
    # side, as the variant slot 58 running as 39 (src/game/xl_variant.cpp, XLV2). Movies M18_00 / 01 / 02. XL's forces
    # 23 / 24 (more Nanman) have the Nanman's stand-in
    dict(map=18, name='He Fei Castle', sides=[(39, 90), (40, 91)], variants=[(58, 39, 92)],
         scenes={90: (75, 76), 91: (77, 78), 92: (79, 80)}, movies={90: 'M18_00', 91: 'M18_01', 92: 'M18_02'}),
    # The Battle at He Fei (map 11): XL 78 (Dong Zhuo's against Wu) over 23, XL 79 (Yuan Shao's against Wu) over 24,
    # XL 80 (Zhu Rong's Nanman against Wu) as the variant 59 running as 23. Movies M11_00 / 01 / 02
    dict(map=11, name='He Fei', sides=[(23, 78), (24, 79)], variants=[(59, 23, 80)],
         scenes={78: (51, 52), 79: (53, 54), 80: (55, 56)}, movies={78: 'M11_00', 79: 'M11_01', 80: 'M11_02'}),
    # The Battle at Yi Ling (map 14): XL 83 (Lu Bu / Diao Chan, Dong Zhuo's against Shu) over 30, XL 84 (Zhang Jiao's
    # against Shu) over 31, XL 85 (Meng Huo's Nanman against Wu) as the variant 60 running as 30. Movies M14_00-02
    dict(map=14, name='Yi Ling', sides=[(30, 83), (31, 84)], variants=[(60, 30, 85)],
         scenes={83: (61, 62), 84: (63, 64), 85: (65, 66)}, movies={83: 'M14_00', 84: 'M14_01', 85: 'M14_02'}),
    # The Battle of Chang Ban (map 7): XL 68 (Dong Zhuo's against Liu Bei's) over 14, XL 69 (Yuan Shao's against Liu
    # Bei's) over 15, XL 70 (Zhang Jiao's against the Han) as the variant 61 running as 14. XL's fourth side, 71 (Meng
    # Huo's against Shu, movie M07_03) is the variant 62 running as 14, on a fourth stage-select side
    dict(map=7, name='Chang Ban', sides=[(14, 68), (15, 69)], variants=[(61, 14, 70), (62, 14, 71)],
         scenes={68: (27, 28), 69: (29, 30), 70: (31, 32), 71: (33, 34)},
         movies={68: 'M07_00', 69: 'M07_01', 70: 'M07_02', 71: 'M07_03'}),
    # The Battle at Chi Bi (map 8): the Xbox map has three sides (slots 16, 17, 18; side 2 = slot 18), so XL 72 (Lu
    # Bu's against Dong Zhuo's, Lu Bu's 5th weapon) over 16, XL 73 (Dong Zhuo's against Lu Bu's) over 17, XL 74 (Zhang
    # Jiao's against the Han) over 18. XL 75 (Zhu Rong's Nanman against Wei) the variant 63 running as 18, on a fourth
    # stage-select side (src/game/xl_fourth_side.cpp). Scenes from XL's
    # per-slot tables (SLUS file 0x18CB60 / 0x18CBD0). 72 and 73 share movie M08_00. XL's second dialogue file for
    # 74 / 75 (2820): msg_map8_side2.bin, put over 2819 by src/game/xl_chi_bi.cpp (2819 padded to its size here)
    dict(map=8, name='Chi Bi', sides=[(16, 72), (17, 73), (18, 74)], variants=[(63, 18, 75)],
         scenes={72: (35, 36), 73: (39, 40), 74: (41, 42), 75: (43, 44)},
         movies={72: 'M08_00', 73: 'M08_00', 74: 'M08_01', 75: 'M08_02'}),
]
# XL's movie table (SLUS file 0x1B25E0: s16 first subtitle line in 2021, s16 count) is in this order
XL_MOVIES = ['M00_00', 'M00_01', 'M01_00', 'M01_02', 'M05_00', 'M05_01', 'M07_00', 'M07_01', 'M07_02', 'M07_03',
             'M08_00', 'M08_01', 'M08_02', 'M11_00', 'M11_01', 'M11_02', 'M14_00', 'M14_01', 'M14_02', 'M15_00',
             'M15_01', 'M18_00', 'M18_01', 'M18_02', 'M19_00', 'M19_01']
XL_MOVIE_SUBS = 0x1B25E0
SCENES_EXTRA = [(1, 1), (1, 8), (2, 1)]   # scenes 128-130 (Hu Lao Gate's coalition and Nanman sides)
NARR_EXTRA0 = 213   # paragraphs past EXTRA's (205-212): narration from narration_extra.bin (src/game/xl_extend.cpp)
MAP_FILES_VA, FREE_SCENE_VA = 0x265788, 0x21A5AC   # each map's first file (lighting = + 3); Free Mode scene per slot
XL_FORCES, XL_COUNTS, XL_PICS = 0x1540E0, 0x28BF60 - 0xFF800, 0x28BFC0 - 0xFF800   # SLUS file offsets
# XL's forces past the Xbox's 0-20 (XL name table SLUS file 0x153604 - 21 * 4): 21 Diao Chan's, 22 Lu Bu's, 23 / 24
# two more Nanman Forces (named Meng Huo's / Zhu Rong's Forces on XL's stage select). They stay as XL has them (the
# Xbox's slot force function reads 21 as "the player's kingdom" only for slots 43-55, which no XL stage with these
# forces uses): the stage select's side-name picture gets XL's rows (force_names below), the text names and the
# end-of-battle banner come from src/game/xl_forces.cpp. FORCE_STANDIN maps a force to another (none now).
FORCE_STANDIN = {}
# the stage select's side names: 1270 picture 11, a 32-line row per force (the sprite's v = force * 32, 0xCFBC8), rows
# for forces 0-17. XL's (2024 picture 11) has 22 rows: 0-17 the same names in XL's look, then 18 Diao Chan's, 19 Lu
# Bu's, 20 Meng Huo's, 21 Zhu Rong's Forces (for its forces 21-24). The XTREME picture: XL's rows 0-17, three empty
# rows (18-20: Bandits, Rogues, Pirates have none), XL's 18-21 as rows 21-24
FORCE_PIC_XBOX, FORCE_PIC_XL = (1270, 11), (2024, 11)


def force(v): return FORCE_STANDIN.get(v, v)
# time limit per slot, frames at 60 fps (324000 = 90 minutes, 108000 = 30): XL's at SLUS file 0x1541B0, the Xbox's at
# VA 0x238668 (4 bytes each; the first 56 are the same in both)
XL_TIME, TIME_VA = 0x1541B0, 0x238668
XL_FOG, XL_SKY = 0x18CC80, 0x288DF0 - 0xFF800
GRID_RULES = {2: lambda v: 5,    # XL's code rewrite (see XL_GRIDS); maps 3 and 4 are not rewritten
              5: lambda v: 0,    # XL: all 0
              13: lambda v: 5,   # XL: 18 -> 25, the rest 5; 25 crashed the Xbox at load (as yet unchecked), so 5
              16: lambda v: 5}   # XL: 14 -> 24, 18 -> 25, the rest 5; so 5 (below)
# The environment records: the Xbox has 24 (0-23; VA 0x2682A0, 0x60 bytes each; at 0x268BA0, where a 25th would be,
# other data starts: a pointer list), XL 26 (SLUS VA 0x28C550). XL's 24 is record 5 with 1000.0 in place of 3000.0 at
# +0xC, its 25 record 5 with 0.75 at +4 (GUESS: a nearer fog start, and the flag record 18 has there). Zone grids with
# 24 or 25 would read the pointer list as a record, so they get 5, the record they vary.
# The grid file: the Xbox reads two grids per map (0x687C0): the file in table VA 0x220FA0 (into 0x3D6F40) and the one
# in table 0x221000 (into 0x3D7058; map 5 picks among 791-794 by [0x4117A8]); 0x9A510 picks which one is looked up
# (0xE93BF). XL (0x13CCD4) rewrites only the first (its table 0x2508D0, buffer 0x317C50), so the rule goes into the file
# of table 0x220FA0. On most maps both tables name the same file (map 16: 1021), and the second grid gets the rule
# too (GUESS: close enough; XL keeps its second grid as the file has it).
GRID_TAB_VA = 0x220FA0
# XL's map files per map (SLUS VA 0x24AF20, the first of the map's set: three textures, lighting, cb2, gb2, then on some
# maps more: map 13's Challenge objects, 18's bridge, 21's Challenge objects, so the sets are not 6 apart from map 14
# on), XL's own cb2 per map (0x24F080, = set + 4) and the base game's (0x24F020; the Xbox's file = it + 41, its gb2 the
# next file)
XL_SETS_VA, XL_CB2_VA, XL_BASE_CB2_VA = 0x24AF20, 0x24F080, 0x24F020
# Zone grids. Each map has a 16 x 16 grid naming an environment record per zone (weather such as snow, lighting, fog,
# night sky layers; records at VA 0x2682A0, the same in XL). For its own versions XL rewrites the grid in code when the
# stage loads (SLUS 0x13CD5C, at 0x317C50): map 0 record 18 -> 25 and the rest 5; maps 1 and 5 all 0; maps 2 and 22
# all 5; map 13 18 -> 25, the rest 5; map 16 14 -> 24, 18 -> 25, the rest 5. The Xbox has no such code, so the grid
# files get XL's result. Hu Lao Gate: all 0 (no snow, and no orange evening light at Dong Zhuo's end); Wu Navy
# Skirmish: all 5 (the night sky layers). (Ru Nan's grid, from its own install, has 5 for both 0 and 18; XL's 25 for 18
# is still to check.)
XL_GRIDS = {708: lambda v: 0,    # map 1
            1136: lambda v: 5}   # map 22


# Time of day. XL gives each of its stages a map file set (SLUS VA 0x24AF20 per stage: textures, lighting, cb2, gb2;
# XL's base map file = the Xbox's - 41), a fog colour (second table after the DW3 one, SLUS file 0x18CC80) and a sky
# (SLUS VA 0x288DF0, after the DW3 skies; XL sky file = the Xbox's + 202). Textures are the base game's for all
# three; the cb2 / gb2 differ in a few hundred bytes (same sizes, in place). Wu Navy Skirmish is at night: XL's darker
# blue lighting, fog (25, 30, 39) and the night sky of the Battle at Wan Castle (Xbox file 1290).
MAP_FILES = {  # Xbox file: XL file
    1092: 2436, 1093: 2437,               # map 20 cb2, gb2
    1111: 2442, 1112: 2443,               # map 21 cb2, gb2
    1125: 2450, 1132: 2451, 1133: 2452}   # map 22 lighting, cb2, gb2
FOG_VA, SKY_TAB = 0x268240, 0x2136E0      # fog: RGB + 1 per map (VA); sky: {sector, count} per map (file offset)
NIGHT = {22: dict(fog=(25, 30, 39), sky=1290)}
# Battle music: a track per unit slot (VA 0x221180, a dword; track t plays media\sounds\bg<t>.wav, code 0x71A94);
# XL's table (SLUS file 0x151240) gives slots 95 / 96 / 97 tracks 18 / 17 / 16 (the Xbox's 43-45: 16 / 18 / 16)
MUSIC_VA = 0x221180


def call(site, target): return b'\xE8' + ((target - site - 5) & 0xFFFFFFFF).to_bytes(4, 'little')
def jmp(site, target): return b'\xE9' + ((target - site - 5) & 0xFFFFFFFF).to_bytes(4, 'little')


def code_patches():
    """the new code, in padding between functions: (va, stock, new) (padding is 15 bytes of nop)"""
    CA, CB, CJ, CJ2, CS = 0xECE11, 0xEBDB1, 0xEB981, 0xE7381, 0xE72C1
    jmap = CB + 10   # the Japanese narration map, after CB's code
    nop15 = b'\x90' * 15
    pad = lambda b: b.ljust(15, b'\x90')
    lst = (0x2183A0).to_bytes(4, 'little')
    return [
        # English narration: eax = paragraph, minus 4302 from 205 on (clip 4421 + p -> 119 + p)
        (0x17ED3, bytes.fromhex('8B048DA0832100'), call(0x17ED3, CA) + b'\x90\x90'),
        (CA, nop15, pad(b'\x8B\x04\x8D' + lst + jmp(CA + 7, CB))),
        (CB, nop15, pad(b'\x3C\xCD\x72\x05\x2D\xCE\x10\x00\x00\xC3' + bytes(j for _, j in EXTRA[:5]))),   # room for 5 (the PC hook does the rest)
        # Japanese narration: from 205 on, the scene's first paragraph's
        (0x17EB7, bytes.fromhex('8B0485A0832100'), call(0x17EB7, CJ) + b'\x90\x90'),
        (CJ, nop15, pad(b'\x8B\x04\x85' + lst + jmp(CJ + 7, CJ2))),
        (CJ2, nop15, pad(b'\x3C\xCD\x72\x07\x0F\xB6\x80' + ((jmap - EXTRA0) & 0xFFFFFFFF).to_bytes(4, 'little') + b'\xC3')),
        # Free Mode's second scene: the slot's from SECOND (eax = slot)
        (0x1FDEE, bytes.fromhex('C705AC912700FF000000'), call(0x1FDEE, CS) + b'\x90' * 5),
        (CS, nop15, pad(b'\x0F\xB6\x88' + SECOND.to_bytes(4, 'little') + b'\x89\x0D' + (0x2791AC).to_bytes(4, 'little') + b'\xC3')),
    ] + battle_patches()


def battle_patches():
    """the leader, the conditions page and the splash year (see dw3\\src\\game\\xl_battles.cpp for what and why)"""
    NOP = b'\x90'
    nop15 = NOP * 15
    pad = lambda b: b.ljust(15, NOP)
    # the leader: the player into side 0's first record only over the placeholder (its id's high byte is 1)
    P1, P2 = 0x113E1, 0x12191
    out = [
        (0x33EAA, bytes.fromhex('668B0D10184100 66890D42473900'), call(0x33EAA, P1) + NOP * 9),
        (0x33ED8, bytes.fromhex('668B1510184100 66891542473900'), call(0x33ED8, P1) + NOP * 9),
        (0x33F3C, bytes.fromhex('66A110184100 66A342473900'), call(0x33F3C, P1) + NOP * 7),
        (P1, nop15, pad(bytes.fromhex('803D4347390001 7505') + jmp(P1 + 9, P2) + b'\xC3')),
        (P2, nop15, pad(bytes.fromhex('66A110184100 66A342473900 C3'))),
    ]
    # conditions page: slot 43 "Commander is defeated"; slots 44 / 45 "<first> and <second> are defeated"
    K1, K1b, K1c, K2, K3 = 0x17261, 0x19651, 0x1A241, 0x1D531, 0x1DD91
    SPRINTF, DONE, FMT2 = 0x14F517, 0x29AE8, 0x1D2A00
    blk = bytes.fromhex('8D46D4 83F801') + b'\x77' + bytes([(DONE - (0x29ABD + 8)) & 0xFF])
    blk += call(0x29ABD + len(blk), K1)
    blk += bytes.fromhex('FF348D68752300 A1E0CF3200 FF348568752300') + b'\x68' + FMT2.to_bytes(4, 'little')
    blk += jmp(0x29ABD + len(blk), K2)
    blk = blk.ljust(0x2B, NOP)
    out += [
        (0x29A9B, bytes.fromhex('68002A1D00'), bytes.fromhex('68C02B1D00')),
        (FMT2, b'\x1bG1%s\x1bG7 and all Lt. Commanders are defeated\n\0\0\0',
         b'\x1bG1%s\x1bG7 and \x1bG1%s\x1bG7 are defeated\n'.ljust(48, b'\0')),
        (0x29ABD, bytes.fromhex('83FE2D75268B0DE078230051C705D8CF3200DE00000068B42A1D008D94249400000052E8325A120083C40C'), blk),
        (K1, nop15, pad(bytes.fromhex('8B0DF8CE3900 0FB7490A') + jmp(K1 + 10, K1b))),
        (K1b, nop15, pad(bytes.fromhex('6BC90F 0FB68978872300') + jmp(K1b + 10, K1c))),
        (K1c, nop15, pad(bytes.fromhex('890DE4CF3200 C3'))),
        (K2, nop15, pad(bytes.fromhex('8D942418010000 52') + jmp(K2 + 8, K3))),
        (K3, nop15, pad(call(K3, SPRINTF) + bytes.fromhex('83C410') + jmp(K3 + 8, DONE))),
    ]
    # the splash's date line for maps 20-22: hidden only in Musou Mode (the store of 0 into its fade, only then)
    Y1, Y2 = 0xE2AC1, 0xE0F31
    for site in (0xD371A, 0xD3830, 0xD38E2):
        out.append((site, bytes.fromhex('892D3C6B5900'), call(site, Y1) + NOP))
    out += [
        (Y1, nop15, pad(bytes.fromhex('803D2819410004 7505') + jmp(Y1 + 9, Y2) + b'\xC3')),
        (Y2, nop15, pad(bytes.fromhex('892D3C6B5900 C3'))),
    ]
    return out

# Voices. An event script's voice record (section 0, opcode 0x11) holds N; the clip is a local index idx = N - 8 * the
# first byte of the script's section 5, plus a per-map base: Xbox 0xA12 + E[map] (s16 table at VA 0x1F39D8, code
# 0x17530), XL 0xB46 + XE[stage] (SLUS VA 0x281A00). In-battle dialogue: Xbox 0x1025 + T[map] + line (VA 0x1F3C0C,
# code 0x175D0), XL 0x124E + XD[stage] + line (SLUS VA 0x281A30). XL's English clip table: SLUS file offset 0x156ED0.
VOICE_TAB = 0x156ED0
# XL's two dialogue text files of a stage (2455 + 4 * stage + 2 / + 3) go to the Xbox's side 0 / side 1 places
# (1323 + 8 * map + 4..5 / 6..7), except on these maps, where XL lists them the other way round: there XL's second file
# has the Xbox's side-0 line order (checked against the stock files' per-character line order; the user, 12 Nov: Dong
# Zhuo's Rogue Fortress scene showed "Idiots, where's the entrance!" under "We'll exterminate these smelly thieves!")
TEXT_SWAPPED = {17, 20, 21, 22}
def event_file(m, k):
    """XL's event file k (0, 1 scripts; 2, 3 dialogue text) of map m's stage, in the Xbox's place order"""
    return 2455 + 4 * m + (k ^ 1 if k >= 2 and m in TEXT_SWAPPED else k)
EVT_VA, DLG_VA = 0x1F39D8, 0x1F3C0C
# event voices {Xbox clip: XL clip}: the Xbox's event block 2870-2885 belongs to maps 20-22 only, 16 slots = 8 + 5 + 3
VOICES = {**{2870 + k: 3117 + k for k in range(8)},    # map 20 (E[20] stays 292)
          **{2878 + k: 3125 + k for k in range(5)},    # map 21
          **{2883 + k: 3130 + k for k in range(3)}}    # map 22
EVT_BASE = {21: 2878 - 0xA12, 22: 2883 - 0xA12}
# dialogue: map -> (first Xbox slot, [XL clips]); the empty slots 307-342 (Ru Nan has 287-306)
DIALOGUE = {20: (307, list(range(5069, 5073))),
            21: (311, list(range(5073, 5080))),
            22: (318, list(range(5080, 5086)))}


def sections(x):
    base, = struct.unpack_from('<I', x, 0x104); n, sv = struct.unpack_from('<II', x, 0x11C)
    out = []
    for i in range(n):
        _, va, vsz, raw, rsz = struct.unpack_from('<IIIII', x, sv - base + i * 56)
        out.append((va, raw, rsz))
    return out


def fo(secs, va):
    for sva, raw, rsz in secs:
        if sva <= va < sva + rsz: return raw + va - sva
    raise ValueError(hex(va))


def pics(d):
    o = []; k = d.find(b'TIM2')
    while k >= 0: o.append(k); k = d.find(b'TIM2', k + 4)
    return o


class Ld:
    """the game folder's linkdataUS.bns and its file table in default.xbe"""
    def __init__(self, path, xbe):
        self.f = open(path, 'r+b'); self.x = xbe; self.f.seek(0, 2); self.end = self.f.tell()

    def entry(self, i): return struct.unpack_from('<3I', self.x, TAB + 16 * i)

    def get(self, i):
        s, c, z = self.entry(i); self.f.seek(s * 2048); return self.f.read(z)

    def put(self, i, data, at=0):
        """bytes written into file i (at an offset), in place"""
        s, c, z = self.entry(i)
        assert at + len(data) <= c * 2048, (i, at, len(data))
        self.f.seek(s * 2048 + at); self.f.write(data)

    def replace(self, i, data):
        """file i's whole content: in place if it fits, else appended"""
        s, c, z = self.entry(i); need = (len(data) + 2047) // 2048
        if need <= c:
            self.f.seek(s * 2048); self.f.write(data + bytes(c * 2048 - len(data)))
            struct.pack_into('<I', self.x, TAB + 16 * i + 8, len(data)); return 'in place'
        at = self.append(data)
        struct.pack_into('<III', self.x, TAB + 16 * i, at, need, len(data)); return 'appended'

    def append(self, data):
        at = self.end // 2048; pad = -len(data) % 2048
        self.f.seek(self.end); self.f.write(data + bytes(pad)); self.end += len(data) + pad
        return at


def main(game):
    xbe_p = os.path.join(game, 'default.xbe'); ld_p = os.path.join(game, 'media', 'linkdataUS.bns')
    vu_p = os.path.join(game, 'media', 'sounds', 'voice_us.bns')
    for p in (xbe_p, ld_p, vu_p):
        b = p + '.before_musou'
        if not os.path.isfile(b): shutil.copyfile(p, b)
        else: shutil.copyfile(b, p)
    x = bytearray(open(xbe_p, 'rb').read()); secs = sections(x)
    L = arch.xl(); ld = Ld(ld_p, x)
    vu = open(vu_p, 'r+b'); vu.seek(0, 2); vend = vu.tell()

    def add_clip(clip_id, data):
        nonlocal vend
        sec = vend // 2048; pad = -len(data) % 2048
        vu.seek(vend); vu.write(data + bytes(pad)); vend += len(data) + pad
        struct.pack_into('<II', x, VTAB + 16 * clip_id, sec, len(data))

    xl_elf = open(os.path.join(arch.XD, 'SLUS_206.17'), 'rb').read()
    voiceu = open(os.path.join(arch.XD, 'VOICEU.BNS'), 'rb')

    def xl_clip(table_off, idx):
        s, z = struct.unpack_from('<2I', xl_elf, table_off + 16 * idx)
        voiceu.seek(s * 2048); pcm = adpcm(voiceu.read(z))
        return wav(xbox_adpcm(pcm))

    for S in STAGES:
        m, sl, st, xs = S['map'], S['slot'], S['st'], S['xslot']
        for k in range(4):
            d = bytearray(L.get(2407 + 4 * xs + k))
            # Rogue Fortress: XL's code makes side 1's two "Commander"s (officer 0xF8) Dian Wei (4) and Xu Zhu (5) at
            # run time (SLUS 0x2205A0, slot 96); the Xbox has no such code, so the file gets them. Without it both
            # stay generic, the game watches only one of them (0x8C0B3 skips a repeated officer) and the battle never
            # ends. Unit records: 32 bytes, officer id at +0xA.
            if xs == 96 and k == 3:
                assert struct.unpack_from('<HH', d, 0x0A)[0] == 0xF8 and struct.unpack_from('<H', d, 0x2A)[0] == 0xF8
                struct.pack_into('<H', d, 0x0A, 4); struct.pack_into('<H', d, 0x2A, 5)
            ld.replace(1689 + 4 * sl + k, bytes(d))
        for k in range(4):
            d = L.get(event_file(st - 23, k))
            for j in range(2): ld.replace(1323 + 8 * m + 2 * k + j, d)
        # motion bank + state table, one read: appended together
        bank, tab = L.get(2547 + 2 * (xs - 56)), L.get(2548 + 2 * (xs - 56))
        nb = (len(bank) + 2047) // 2048; nt = (len(tab) + 2047) // 2048
        at = ld.append(bank + bytes(nb * 2048 - len(bank)) + tab)
        struct.pack_into('<III', x, TAB + 16 * (1507 + 2 * sl), at, nb, len(bank))
        struct.pack_into('<III', x, TAB + 16 * (1508 + 2 * sl), at + nb, nt, len(tab))
        ld.replace(1913 + 2 * m, L.get(S['msg']))
        # splash
        ld.put(6, L.get(2025)[(39 + m - 20) * SPLASH:(40 + m - 20) * SPLASH], at=m * SPLASH)
        # forces
        x[fo(secs, FORCES_VA + 2 * sl):fo(secs, FORCES_VA + 2 * sl) + 2] = bytes(S['forces'])
        x[fo(secs, SIDES_VA + 3 * m)] = S['forces'][0]
        # introduction narration
        add_clip(NARR0 + S['xpara'], xl_clip(NARR_TAB, 205 + S['para']))
        print(f"map {m}: XL stage {st} (slot {xs}) units, events, motions, messages, splash, forces, narration")

    # Hu Lao Gate (HU_LAO)
    H = HU_LAO; m = H['map']
    for sl, xs in H['sides'].items():
        for k in range(4): ld.replace(1689 + 4 * sl + k, L.get(2407 + 4 * xs + k))
        bank, tab = L.get(2547 + 2 * (xs - 56)), L.get(2548 + 2 * (xs - 56))
        nb = (len(bank) + 2047) // 2048; nt = (len(tab) + 2047) // 2048
        at = ld.append(bank + bytes(nb * 2048 - len(bank)) + tab)
        struct.pack_into('<III', x, TAB + 16 * (1507 + 2 * sl), at, nb, len(bank))
        struct.pack_into('<III', x, TAB + 16 * (1508 + 2 * sl), at + nb, nt, len(tab))
    for k in range(4):
        d = L.get(2455 + 4 * (H['st'] - 23) + k)
        for j in range(2): ld.replace(1323 + 8 * m + 2 * k + j, d)
    ld.replace(1913 + 2 * m, L.get(H['msg']))
    ld.put(6, L.get(2025)[H['splash_entry'] * SPLASH:(H['splash_entry'] + 1) * SPLASH], at=m * SPLASH)
    s, c, z = ld.entry(H['sky']); struct.pack_into('<2I', x, SKY_TAB + 8 * m, s, c)
    x[fo(secs, FOG_VA + 4 * m):fo(secs, FOG_VA + 4 * m) + 3] = bytes(H['fog'])
    for xi, li in H['map_files'].items():
        d = L.get(li); s, c, z = ld.entry(xi); assert len(d) == z, (xi, li)
        ld.put(xi, d)
    xe = struct.unpack_from('<24h', xl_elf, 0x281A00 - 0x100000 + 0x800)
    xd = struct.unpack_from('<24h', xl_elf, 0x281A30 - 0x100000 + 0x800)
    extra = []   # voice clips from EXTRA_CLIPS0 on: (sector, size)

    def add_extra(data):
        nonlocal vend
        sec = vend // 2048; pad = -len(data) % 2048
        vu.seek(vend); vu.write(data + bytes(pad)); vend += len(data) + pad
        extra.append((sec, len(data))); return EXTRA_CLIPS0 + len(extra) - 1
    ev = [add_extra(xl_clip(VOICE_TAB, 0xB46 + xe[m] + i)) for i in range(xe[m + 1] - xe[m])]
    dl = [add_extra(xl_clip(VOICE_TAB, 0x124E + xd[m] + i)) for i in range(xd[m + 1] - xd[m])]
    struct.pack_into('<h', x, fo(secs, EVT_VA + 2 * m), ev[0] - 0xA12)
    struct.pack_into('<h', x, fo(secs, DLG_VA + 2 * m), dl[0] - 0x1025)
    for xp, p in H['paras'].items(): add_clip(NARR0 + xp, xl_clip(NARR_TAB, 205 + p))
    print(f"map {m}: XL Hu Lao Gate (slots 59, 58 over 2, 3): units, motions, events, messages, splash, sky, fog, lighting, "
          f"{len(ev)} event and {len(dl)} dialogue voices (clips {ev[0]}-{dl[-1]}), narration")

    # Hu Lao Gate's third side (XL slot 60, the Nanman): the map table's free column names slot 57, which the game runs
    # as slot 2 with these files in place of slot 2's (src/game/xl_variant.cpp): units and event motions, appended
    x[fo(secs, MAP_SLOTS_VA + 3 * m + 2)] = VARIANT_SLOT
    x[fo(secs, SIDES_VA + 3 * m + 2)] = 6   # Nanman Forces
    x[fo(secs, SIDE_COUNTS_VA + m)] = 3   # sides on the stage select (a byte per map; Chi Bi's is 3 too)
    xs = 60; variants = []
    for k in range(4):
        d = L.get(2407 + 4 * xs + k); n = (len(d) + 2047) // 2048
        variants.append((1689 + 4 * 2 + k, ld.append(d), n, len(d)))
    bank, tab = L.get(2547 + 2 * (xs - 56)), L.get(2548 + 2 * (xs - 56))
    nb = (len(bank) + 2047) // 2048; nt = (len(tab) + 2047) // 2048
    at = ld.append(bank + bytes(nb * 2048 - len(bank)) + tab)
    variants += [(1507 + 2 * 2, at, nb, len(bank)), (1508 + 2 * 2, at + nb, nt, len(tab))]
    # its loading splash (Winter 230 A.D.; the other sides' is 191): XL's 2025 entry 4, shown by src/game/xl_ru_nan.cpp
    out = arch.RUNAN; os.makedirs(out, exist_ok=True)
    open(os.path.join(out, 'splash_variant.bin'), 'wb').write(L.get(2025)[(xs - 56) * SPLASH:(xs - 55) * SPLASH])
    print(f"map {m}: XL Hu Lao Gate's Nanman side (XL slot 60) as slot {VARIANT_SLOT}: units, motions (variants.bin)")
    # variants.bin (src/game/xl_variant.cpp): Hu Lao Gate's as the first block (u32 count, {file, sector, count, size}
    # each; the reader takes its slot, base and the rest as Hu Lao Gate's), then, only when there are more variants,
    # "XLV2", u32 count, and per variant {u8 slot, base slot, base side, forces[2], scene, second scene, music (0 the base's); u32 file
    # count} and its files; written at the end (variant_ext from the XL_STAGES entries' 'variants')
    variant_ext = []
    fourth_sides = []   # (map, slot, force) of the stage select's fourth sides

    # XL's versions of further maps (XL_STAGES): one step per stage, from XL's own tables
    xl_maps = struct.unpack_from('<24I', x, fo(secs, MAP_FILES_VA))
    xl_sets = struct.unpack_from('<23I', xl_elf, XL_SETS_VA - 0xFF800)
    xl_cb2 = struct.unpack_from('<23I', xl_elf, XL_CB2_VA - 0xFF800)
    xl_base_cb2 = struct.unpack_from('<23I', xl_elf, XL_BASE_CB2_VA - 0xFF800)
    narration = []   # (sector, size) of the narration of paragraphs NARR_EXTRA0 on
    scenes = list(SCENES_EXTRA)   # scenes from 128 on: (paragraphs, picture)
    new_paras = []   # XL paragraphs appended after EXTRA's (paragraph NARR_EXTRA0 on)
    variant_scenes = {}   # variant slot -> its (scene, second scene)

    def intro(xs):
        """XL's intro scenes for XL slot xs (a story lead-in, then the battle) as new scenes: their ids"""
        ids = []
        for xsc in S_of[xs]['scenes'][xs]:
            n = xl_elf[XL_COUNTS + xsc]; first = sum(xl_elf[XL_COUNTS:XL_COUNTS + xsc])
            scenes.append((n, xl_elf[XL_PICS + xsc])); ids.append(127 + len(scenes))
            new_paras.extend(range(first, first + n))
        return ids
    S_of = {xs: S for S in XL_STAGES + XL_STAGES_LATER for _, _, xs in
            [(0, 0, v) for _, v in S['sides']] + list(S.get('variants', []))}

    def stage_tables(S):
        """an XL_STAGES entry's default.xbe tables and its intro scenes (no archive writes)"""
        m = S['map']
        for sl, xs in S['sides']:
            x[fo(secs, TIME_VA + 4 * sl):fo(secs, TIME_VA + 4 * sl) + 4] = xl_elf[XL_TIME + 4 * xs:XL_TIME + 4 * xs + 4]
            x[fo(secs, FORCES_VA + 2 * sl):fo(secs, FORCES_VA + 2 * sl) + 2] = bytes(force(v) for v in xl_elf[XL_FORCES + 2 * xs:XL_FORCES + 2 * xs + 2])
            track, = struct.unpack_from('<I', xl_elf, 0x151240 + 4 * xs)
            struct.pack_into('<I', x, fo(secs, MUSIC_VA + 4 * sl), track)
            ids = intro(xs)
            x[fo(secs, FREE_SCENE_VA + sl)] = ids[0]
            x[fo(secs, SECOND + sl)] = ids[1] if len(ids) > 1 else 0xFF
        for vs, base, xs in S.get('variants', []):
            ids = intro(xs)
            variant_scenes[vs] = (ids[0], ids[1] if len(ids) > 1 else 0xFF)
        # the map's sides on the stage select: XL's only (the base sides stay, with XL mode off); variants in the
        # free columns
        sides = [(sl, xs) for sl, xs in S['sides']] + [(vs, xs) for vs, _, xs in S.get('variants', [])]
        assert len(sides) <= 4, (m, sides)
        if len(sides) == 4:   # a fourth side: past the 3-a-map tables, in fourth_sides.bin (src/game/xl_fourth_side.cpp)
            sl4, xs4 = sides.pop()
            fourth_sides.append((m, sl4, force(xl_elf[XL_FORCES + 2 * xs4])))
        row = [sl for sl, _ in sides] + [56] * (3 - len(sides))
        for i, v in enumerate(row): x[fo(secs, MAP_SLOTS_VA + 3 * m + i)] = v
        for i, (sl, xs) in enumerate(sides): x[fo(secs, SIDES_VA + 3 * m + i)] = force(xl_elf[XL_FORCES + 2 * xs])
        x[fo(secs, SIDE_COUNTS_VA + m)] = len(sides)
        # fog and sky (XL's tables' second half)
        x[fo(secs, FOG_VA + 4 * m):fo(secs, FOG_VA + 4 * m) + 3] = xl_elf[XL_FOG + 4 * (24 + m):XL_FOG + 4 * (24 + m) + 3]
        xsky, = struct.unpack_from('<I', xl_elf, XL_SKY + 4 * (24 + m))
        if xsky:
            s0, c0, z0 = ld.entry(xsky - 202); struct.pack_into('<2I', x, SKY_TAB + 8 * m, s0, c0)
        if S.get('rename'):   # XL's name for its version (same length, in place)
            old, new = S['rename']; assert len(old) == len(new)
            k = x.find(old); assert k >= 0 and x.find(old, k + 1) < 0, S['rename']
            x[k:k + len(old)] = new

    def motions(sl, xs):
        """XL slot xs's event motion bank and state table, appended together (one read): (bank entry, table entry)"""
        bank, tab = L.get(2547 + 2 * (xs - 56)), L.get(2548 + 2 * (xs - 56))
        nb = (len(bank) + 2047) // 2048; nt = (len(tab) + 2047) // 2048
        at = ld.append(bank + bytes(nb * 2048 - len(bank)) + tab)
        return (1507 + 2 * sl, at, nb, len(bank)), (1508 + 2 * sl, at + nb, nt, len(tab))

    def stage_files(S):
        """an XL_STAGES entry's archive files: units, event motions, events, messages, splash, map files, zone grid"""
        m = S['map']
        for sl, xs in S['sides']:
            for k in range(4): ld.replace(1689 + 4 * sl + k, L.get(2407 + 4 * xs + k))
            for e in motions(sl, xs): struct.pack_into('<III', x, TAB + 16 * e[0], *e[1:])
        for vs, base, xs in S.get('variants', []):   # appended, swapped in while the variant runs
            files = []
            for k in range(4):
                d = L.get(2407 + 4 * xs + k)
                files.append((1689 + 4 * base + k, ld.append(d), (len(d) + 2047) // 2048, len(d)))
            files += list(motions(base, xs))
            side = [v for v, _ in S['sides']].index(base)   # GUESS: the base slot's side index on the map
            f0, f1 = force(xl_elf[XL_FORCES + 2 * xs]), force(xl_elf[XL_FORCES + 2 * xs + 1])
            # its own music (XL's per-slot track) when the base slot's differs: src/game/xl_variant.cpp writes it into
            # the base slot's entry while the variant runs (0 = the base's)
            track, = struct.unpack_from('<I', xl_elf, 0x151240 + 4 * xs)
            base_track, = struct.unpack_from('<I', x, fo(secs, MUSIC_VA + 4 * base))
            variant_ext.append((vs, base, side, f0, f1) + variant_scenes[vs] + (track if track != base_track else 0, files))
            open(os.path.join(out, f'splash_variant{vs}.bin'), 'wb').write(
                L.get(2025)[(xs - 56) * SPLASH:(xs - 55) * SPLASH])
        for k in range(4):
            d = L.get(event_file(m, k))
            for j in range(2): ld.replace(1323 + 8 * m + 2 * k + j, d)
        msgs = L.get(xl_messages(m))
        if m == 8:   # Chi Bi: XL's second dialogue file (2820) for sides 2 / 3, swapped in at load; room for it
            second = L.get(2820)
            open(os.path.join(out, 'msg_map8_side2.bin'), 'wb').write(second)
            msgs += bytes(max(0, len(second) - len(msgs)))
        ld.replace(1913 + 2 * m, msgs)
        # the loading splash (name and year): the first side's in the map's, the other sides' of their own where theirs
        # differs (xl\runan\splash_slot<slot>.bin, src/game/xl_ru_nan.cpp)
        sp = lambda xs: L.get(2025)[(xs - 56) * SPLASH:(xs - 55) * SPLASH]
        xs0 = S['sides'][0][1]
        ld.put(6, sp(xs0), at=m * SPLASH)
        for sl, xs in S['sides'][1:]:
            if sp(xs) != sp(xs0): open(os.path.join(out, f'splash_slot{sl}.bin'), 'wb').write(sp(xs))
        # XL's map files (its set from XL_SETS_VA): the Xbox block's first four (three textures, lighting), then cb2 and
        # gb2 (the base cb2's file + 41, + 42); written in place (they fit their sectors), with their sizes
        b0, b1 = xl_maps[m], xl_maps[m + 1]
        cb2 = xl_base_cb2[m] + 41
        assert xl_cb2[m] == xl_sets[m] + 4 and b0 + 3 < cb2 and cb2 + 1 < b1, (m, xl_sets[m], xl_cb2[m], cb2, b0, b1)
        changed = []
        for k, xi in enumerate((b0, b0 + 1, b0 + 2, b0 + 3, cb2, cb2 + 1)):
            d = L.get(xl_sets[m] + k)
            if ld.get(xi) == d: continue
            s0, c0, z0 = ld.entry(xi); assert len(d) <= c0 * 2048, (m, xi, len(d), z0)
            ld.put(xi, d + bytes(c0 * 2048 - len(d))); struct.pack_into('<I', x, TAB + 16 * xi + 8, len(d))
            changed.append(xi)
        # the zone grid XL rewrites (GRID_RULES)
        grid, = struct.unpack_from('<I', x, fo(secs, GRID_TAB_VA + 4 * m))
        if m in GRID_RULES:
            assert ld.entry(grid)[2] == 256, (m, grid)
            g = ld.get(grid); ld.put(grid, bytes(GRID_RULES[m](v) for v in g))
        return changed, grid

    def stage_voices(S, xe=xe, xd=xd):   # (bound now: main reuses the name xd for a file further down)
        """the map's event and dialogue lines, past the Xbox's table"""
        m = S['map']
        ev = [add_extra(xl_clip(VOICE_TAB, 0xB46 + xe[m] + i)) for i in range(xe[m + 1] - xe[m])]
        dl = [add_extra(xl_clip(VOICE_TAB, 0x124E + xd[m] + i)) for i in range(xd[m + 1] - xd[m])]
        if ev: struct.pack_into('<h', x, fo(secs, EVT_VA + 2 * m), ev[0] - 0xA12)
        if dl: struct.pack_into('<h', x, fo(secs, DLG_VA + 2 * m), dl[0] - 0x1025)
        return ev, dl

    def stage_step(S):
        stage_tables(S)
        changed, grid = stage_files(S)
        ev, dl = stage_voices(S)
        print(f"map {S['map']}: XL {S['name']} (XL slots {[v for _, v in S['sides']]} over {[v for v, _ in S['sides']]}"
              f"{', variants ' + str(S['variants']) if S.get('variants') else ''}): map files {changed}, grid "
              f"{grid if S['map'] in GRID_RULES else '-'}, {len(ev)} event and {len(dl)} dialogue voices")

    for S in XL_STAGES: stage_step(S)
    # Balancing Act's dialogue voices (map 18, He Fei Castle): XL's challenge uses the map's own dialogue base, whose
    # lines (XL 2830's 33, with its "true warrior" lines 30-32) run past the Xbox's 18; all 33 here, the map's base
    # given to it only while the challenge runs (src/game/xl_variant.cpp; CHALLENGE_DLG -> challenges.bin)
    ba = [add_extra(xl_clip(VOICE_TAB, 0x124E + xd[18] + i)) for i in range(xd[19] - xd[18])]
    CHALLENGE_DLG[1] = ba[0] - 0x1025
    # the later stages' tables and scenes now (their paragraphs go into the text banks below, after the earlier
    # stages'); their archive files, voices and narration at the end
    first_paras = len(new_paras)
    later_paras = []   # per later stage: its paragraphs (narrated with its files, so a stage's sectors never move)
    for S in XL_STAGES_LATER:
        n0 = len(new_paras); stage_tables(S); later_paras.append(new_paras[n0:])
    with open(os.path.join(out, 'scenes_extra.bin'), 'wb') as f:
        f.write(struct.pack('<II', 128, len(scenes)) + bytes(b for sc in scenes for b in sc))

    # time of day
    for xi, li in MAP_FILES.items():
        d = L.get(li); s, c, z = ld.entry(xi); assert len(d) == z, (xi, li)
        ld.put(xi, d)
    for m, n in NIGHT.items():
        x[fo(secs, FOG_VA + 4 * m):fo(secs, FOG_VA + 4 * m) + 3] = bytes(n['fog'])
        s, c, z = ld.entry(n['sky']); struct.pack_into('<2I', x, SKY_TAB + 8 * m, s, c)
    for gi, rule in XL_GRIDS.items():
        g = ld.get(gi); assert len(g) == 256
        ld.put(gi, bytes(rule(v) for v in g))
    print('time of day: XL map files (cb2, gb2; Wu Navy lighting), Wu Navy night fog and sky, zone grids of maps 1, 22')
    for S in STAGES:
        track, = struct.unpack_from('<I', xl_elf, 0x151240 + 4 * S['xslot'])
        struct.pack_into('<I', x, fo(secs, MUSIC_VA + 4 * S['slot']), track)
        print(f"music: slot {S['slot']} plays bg{track:02d}.wav (XL's)")

    # introduction text, both banks (Japanese gets the English, as Ru Nan), rebuilt in place
    t = L.get(2033); n, = struct.unpack_from('<I', t, 0); offs = struct.unpack_from('<%dI' % n, t, 4)
    xlp = [t[o:t.index(b'\0', o)] for o in offs]
    banks = {}   # bank file -> its paragraphs up to EXTRA's

    def bank(i, k):
        """bank i with the first k of new_paras"""
        # the further stages' paragraphs; the Japanese bank (17 sectors, full) gets them empty (XL has no Japanese)
        paras = banks[i] + [xlp[p] if i == 1263 else b'' for p in new_paras[:k]]
        # paragraphs with the same text share one copy (the game reads them only through the offsets), which makes
        # room for the new ones in the banks' own sectors
        body = bytearray(); offs = []; at = {}
        for p in paras:
            if p not in at: at[p] = 4 + 4 * len(paras) + len(body); body += p + b'\0'
            offs.append(at[p])
        return struct.pack('<I', len(paras)) + struct.pack('<%dI' % len(paras), *offs) + bytes(body)
    # the stage boundaries in new_paras (the earlier stages', then each later stage's)
    bounds = [first_paras]
    for ps in later_paras: bounds.append(bounds[-1] + len(ps))
    for i in (1263, 1262):
        d = ld.get(i); n, = struct.unpack_from('<I', d, 0); offs = struct.unpack_from('<%dI' % n, d, 4)
        paras = [d[o:d.index(b'\0', o)] for o in offs]
        for S in STAGES: paras[S['xpara']] = xlp[S['para']]
        for xp, p in HU_LAO['paras'].items(): paras[xp] = xlp[p]
        assert len(paras) == EXTRA0
        paras += [xlp[p] for p, _ in EXTRA]
        assert len(paras) == NARR_EXTRA0
        banks[i] = paras
        # in place, with as many stages as fit there (a later stage that doesn't fit appends the bank, later_bank)
        s, c, z = ld.entry(i)
        k = max(b for b in bounds if len(bank(i, b)) <= c * 2048 or b == first_paras)
        nd = bank(i, k)
        assert len(nd) <= c * 2048, 'intro text does not fit in file %d' % i
        ld.put(i, nd + bytes(c * 2048 - len(nd))); struct.pack_into('<I', x, TAB + 16 * i + 8, len(nd))
    bank_room = {i: ld.entry(i)[1] * 2048 for i in banks}

    def later_bank(k):
        """after a later stage's files: a bank whose stages so far (first k of new_paras) no longer fit its own sectors
        is appended whole (a copy per such stage, so earlier appended copies keep their bytes; the game reads the bank
        through the file table, GUESS: not by raw sector, as the overview pictures are)"""
        for i in banks:
            nd = bank(i, k)
            if len(nd) <= bank_room[i]: continue
            at = ld.append(nd); struct.pack_into('<III', x, TAB + 16 * i, at, (len(nd) + 2047) // 2048, len(nd))
            print(f'introduction text: file {i} ({len(nd)} bytes) appended')
    for k, (p, _) in enumerate(EXTRA): add_clip(EXTRA_CLIP0 + k, xl_clip(NARR_TAB, 205 + p))
    def narrate(paras):   # their narration, past the Xbox's table (src/game/xl_extend.cpp)
        nonlocal vend
        for p in paras:
            d = xl_clip(NARR_TAB, 205 + p); sec = vend // 2048; pad = -len(d) % 2048
            vu.seek(vend); vu.write(d + bytes(pad)); vend += len(d) + pad; narration.append((sec, len(d)))
    narrate(new_paras[:first_paras])   # the later stages' at the end
    for sc, (n, pic) in NEW_SCENES.items():
        x[fo(secs, COUNTS_VA + sc)] = n; x[fo(secs, PICS_VA + sc)] = pic
    for S in STAGES: x[fo(secs, PICS_VA + 76 + S['slot'] - 43)] = S['pic']
    for sl, sc in SECOND_SCENE.items(): x[fo(secs, SECOND + sl)] = sc
    for va, stock, new in code_patches():
        o = fo(secs, va); assert bytes(x[o:o + len(stock)]) == stock, hex(va); assert len(new) == len(stock)
        x[o:o + len(new)] = new
    print('introduction text: paragraphs 117-119, and 205-208 in scenes 124-126 (Free Mode second scenes)')

    # Wu Navy Skirmish: loading name, stage select name, stage name
    a = ld.get(1259); b = L.get(2038); ao, bo = pics(a), pics(b)
    tot_a, = struct.unpack_from('<I', a, ao[22] + 16); tot_b, = struct.unpack_from('<I', b, bo[33] + 16)
    assert tot_a == tot_b
    ld.put(1259, b[bo[33]:bo[33] + 16 + tot_b], at=ao[22])
    xd = ld.get(1270); lsel = L.get(2024); xo, lo = pics(xd), pics(lsel)
    pa_, pb_ = parts(xd, xo[9]), parts(lsel, lo[9])
    remap = np.array([int(np.argmin(((pal(xd, pa_) - c) ** 2).sum(1))) for c in pal(lsel, pb_)])
    rows = remap[nibbles(lsel, pb_, 3 * 48, 48)]
    ld.put(1270, pack(rows), at=pa_['io'] + 22 * 48 * pa_['w'] // 2)
    old = b'Pirate Attack on the High Seas\0'; k = x.find(old)
    if k >= 0: x[k:k + len(old)] = b'Wu Navy Skirmish'.ljust(len(old), b'\0')
    print('Wu Navy Skirmish: loading name, stage select name, stage name')

    # voices
    for xbox_id, xl_id in VOICES.items(): add_clip(xbox_id, xl_clip(VOICE_TAB, xl_id))
    for m, v in EVT_BASE.items(): struct.pack_into('<h', x, fo(secs, EVT_VA + 2 * m), v)
    for m, (first, clips) in DIALOGUE.items():
        for j, c in enumerate(clips): add_clip(first + j, xl_clip(VOICE_TAB, c))
        struct.pack_into('<h', x, fo(secs, DLG_VA + 2 * m), first - 0x1025)
    print(len(VOICES), 'event voices,', sum(len(c) for _, c in DIALOGUE.values()), 'dialogue lines')

    ru_nan_nanman(game, ld, x, secs)
    challenges(game, ld, L)
    hu_lao_movies(game, ld, x)
    s00_subtitles(ld, x)
    results_names(ld, L)
    title_and_opening(game, ld, L)
    xl_items(ld, x, secs, L, open(os.path.join(arch.XD, 'SLUS_206.17'), 'rb').read())

    # the later stages (XL_STAGES_LATER): their archive files, voices, narration and movies, after everything above,
    # one stage after the other (a stage's appends all come before the next stage's)
    for j, (S, paras) in enumerate(zip(XL_STAGES_LATER, later_paras)):
        changed, grid = stage_files(S)
        ev, dl = stage_voices(S)
        narrate(paras)
        mv = stage_movies(game, ld, x, S)
        nm = stage_names(ld, L, S)
        if nm: mv = (mv + ', ' if mv else '') + nm
        later_bank(bounds[j + 1])
        print(f"map {S['map']}: XL {S['name']} (XL slots {[v for _, v in S['sides']]} over {[v for v, _ in S['sides']]}"
              f"{', variants ' + str(S['variants']) if S.get('variants') else ''}): map files {changed}, grid "
              f"{grid if S['map'] in GRID_RULES else '-'}, {len(ev)} event and {len(dl)} dialogue voices, "
              f"{len(paras)} intro paragraphs narrated{', movies ' + mv if mv else ''}")
    force_names(ld, L)
    with open(os.path.join(game, 'narration_extra.bin'), 'wb') as f:
        f.write(struct.pack('<II', NARR_EXTRA0, len(narration)) + b''.join(struct.pack('<II', *e) for e in narration))
    # XL's officer lines past the Xbox's (XL mode). An officer's own line (action 0, N >= 0x26) is text line N - 0x26 of
    # the officer class's file (Xbox table VA 0x265B90, 2 a class: Japanese, English; XL SLUS VA 0x289010, one, English)
    # and voice 0xB46 + [VA 0x1F3A08 + 2 * officer] + line (0x17560; XL 0xC3D + [SLUS VA 0x2817C0 + 2 * officer]).
    # XL filled lines the Xbox leaves as "Dummy!!!" (19-24 for most officers: XL's Warrior bodyguard lines) and gave
    # some officers more voices (Diao Chan, Lu Bu, Zhu Rong: 25 against 19). The Xbox's own lines, text and voices,
    # stay (voice packs keep working); XL's fill the "Dummy!!!" slots and the voices past the Xbox's count:
    # officer_voices.bin {u8 officer, u8 line, u16 0, u32 clip} (src/game/xl_chi_bi.cpp)
    def strings(d):
        c, = struct.unpack_from('<I', d, 0); offs = struct.unpack_from('<%dI' % c, d, 4)
        return [d[o:d.index(b'\0', o)] for o in offs]
    def pack_strings(ss):
        head = 4 + 4 * len(ss); body = b''; offs = []
        for t in ss: offs.append(head + len(body)); body += t + b'\0'
        return struct.pack('<I', len(ss)) + b''.join(struct.pack('<I', o) for o in offs) + body
    xt_text = struct.unpack_from('<45I', x, fo(secs, 0x265B90))
    xl_text = struct.unpack_from('<45I', xl_elf, 0x289010 - 0xFF800)
    filled = 0
    for c in range(45):
        ours, theirs = strings(ld.get(xt_text[c] + 1)), strings(L.get(xl_text[c]))
        new = [t if t != b'Dummy!!!' or i >= len(theirs) or theirs[i] == b'Dummy!!!' else theirs[i]
               for i, t in enumerate(ours)]
        if new != ours:
            filled += sum(a != b for a, b in zip(new, ours)); ld.replace(xt_text[c] + 1, pack_strings(new))
    xb_voice = struct.unpack_from('<67h', x, fo(secs, 0x1F3A08)); xl_voice = struct.unpack_from('<68h', xl_elf, 0x2817C0 - 0xFF800)
    officer_clips = []
    for o in range(66):
        nx, nl_ = xb_voice[o + 1] - xb_voice[o], xl_voice[o + 1] - xl_voice[o]
        for line in range(nx, min(nl_, 27)):
            officer_clips.append((o, line, add_extra(xl_clip(VOICE_TAB, 0xC3D + xl_voice[o] + line))))
    with open(os.path.join(out, 'officer_voices.bin'), 'wb') as f:
        f.write(struct.pack('<I', len(officer_clips)) + b''.join(struct.pack('<BBHI', o, l, 0, c) for o, l, c in officer_clips))
    print(f"officer lines: {filled} Dummy text lines filled from XL, {len(officer_clips)} XL voices past the Xbox's")
    with open(os.path.join(game, 'voice_extra.bin'), 'wb') as f:
        f.write(struct.pack('<II', EXTRA_CLIPS0, len(extra)) + b''.join(struct.pack('<II', *e) for e in extra))
    with open(os.path.join(out, 'fourth_sides.bin'), 'wb') as f:   # u32 count, then {u8 map, slot, force, 0}
        f.write(struct.pack('<I', len(fourth_sides)) + b''.join(bytes([m, sl, fc, 0]) for m, sl, fc in fourth_sides))
    with open(os.path.join(game, 'variants.bin'), 'wb') as f:
        f.write(struct.pack('<I', len(variants)) + b''.join(struct.pack('<4I', *v) for v in variants))
        if variant_ext:
            f.write(b'XLV2' + struct.pack('<I', len(variant_ext)))
            for vs, base, side, f0, f1, sc, sc2, music, files in variant_ext:
                f.write(struct.pack('<8BI', vs, base, side, f0, f1, sc, sc2, music, len(files)))
                f.write(b''.join(struct.pack('<4I', *v) for v in files))

    ld.f.close(); vu.close()
    # section digests
    base, = struct.unpack_from('<I', x, 0x104); n, sh = struct.unpack_from('<II', x, 0x11C)
    import hashlib
    for k in range(n):
        o = sh - base + k * 0x38; ra, rs = struct.unpack_from('<II', x, o + 12)
        x[o + 0x24:o + 0x38] = hashlib.sha1(struct.pack('<I', rs) + bytes(x[ra:ra + rs])).digest()
    open(xbe_p, 'wb').write(x)
    import port_music   # XL's music (bg23, bg24, bg38) and the music player's titles; edits the xbe just written
    port_music.main(game)
    print('done')


# Ru Nan's Nanman side (slot 1; XL slot 57), what the Yellow Turban side's install (imports\runnan_test6) left out:
# - The introduction as XL shows it: paragraphs 4-5 over He Fei (picture 18), then 6 over Ru Nan's night palace
#   (XL scenes 1 and 2; 2034 picture 24, which the Xbox's bank of 24 lacks). Scene 79 keeps its three paragraphs;
#   the second scene of slot 1 is the empty scene 127 with picture 24, and the PC port (src/game/xl_ru_nan.cpp) starts
#   it at the third page and supplies the picture (xl\runan\overview_24.tm2). A real Xbox needs room for the picture
#   (later).
# - Meng Huo's stage movie (XL MOVIE4\M00_01, English) in place of Zhang Jiao's: media\movie\M00_01.XMV and M00_01U.XMV
#   (the overlay serves them; the PC port opens them for slot 1), its subtitles (XL 2021 lines 77-80) appended to
#   file 95 as lines 73-76.
SCENE_PALACE, PIC_PALACE, SUBS = 127, 24, 95
MH_SUBS_FIRST, MH_SUBS = 73, (77, 4)



# XL's Xtreme challenges (src/game/xl_challenge.cpp): each runs on an Xbox challenge slot (Speed Demon and Balancing Act
# on 54, Combo Mania on 55) with its own files swapped in while it runs, so Original's Endurance and Time Attack keep
# the stock files. Per challenge: XL's trigger conditions, trigger actions and both sides' units (XL 2799 + 4 * k, slots
# 98-100; the same sizes as the Xbox's), the map's cb2 / gb2 that XL loads in Challenge, and Balancing Act's map-18
# messages (its lines 45 / 46). Written to challenges.bin: per challenge a count, then {file, sector, count, size}.
# Also the walls and the second collision file XL loads in Challenge (SLUS 0x13DD80 / 0x13CFC0 with the XL flag: tables
# 0x2506F0 / 0x250810): XL's own for each map (910; 2425 and 1017, He Fei Castle's bridge; 1072), over the map's normal
# ones (951; 1057, 1058; 1113), which the port's Challenge then reads in place of the VS arena's.
# And XL's end banners and loading titles: banks of 9 / 11 sector pictures, the same layout as the Xbox's (1271: XL 2036,
# ids to 0x5A, with 0x56-0x59 SPEED DEMON / BALANCING ACT / COMBO MANIA / IRONMAN COMPLETED; 1259: XL 2038, ids to 0x22,
# with 0x19-0x1C the four challenges' names; the rest are the Xbox's own, byte for byte or shifted by 4).
SHOWN = {1271: 2036, 1259: 2038}
CHALLENGES = [
    dict(name='Speed Demon', slot=54, xl=2799, files={953: 2392, 954: 2393, 951: 910, **SHOWN}),
    dict(name='Balancing Act', slot=54, xl=2803, files={1055: 2423, 1056: 2424, 1949: 2830, 1057: 2425, 1058: 1017,
                                                       **SHOWN}),
    dict(name='Combo Mania', slot=55, xl=2807, files={1111: 2444, 1112: 2445, 1113: 1072, **SHOWN}),
]


CHALLENGE_DLG = [-1, -1, -1]   # per challenge: the map's dialogue voice base while it runs (-1: the map's own)


def challenges(game, ld, L):
    out = b''
    for c in CHALLENGES:
        pairs = [(1905 + 4 * (c['slot'] - 54) + k, c['xl'] + k) for k in range(4)] + list(c['files'].items())
        rows = []
        for xb, xl in pairs:
            d = L.get(xl)
            rows.append((xb, ld.append(d), (len(d) + 2047) // 2048, len(d)))
        out += struct.pack('<I', len(rows)) + b''.join(struct.pack('<4I', *r) for r in rows)
        print(f"challenge {c['name']}: {len(rows)} files over slot {c['slot']}'s")
    out += b'DLGV' + struct.pack('<3h', *CHALLENGE_DLG)
    open(os.path.join(game, 'challenges.bin'), 'wb').write(out)


def ru_nan_nanman(game, ld, x, secs):
    L = arch.xl()
    x[fo(secs, COUNTS_VA + SCENE_PALACE)] = 0
    x[fo(secs, PICS_VA + SCENE_PALACE)] = PIC_PALACE
    x[fo(secs, SECOND + 1)] = SCENE_PALACE
    out = arch.RUNAN
    os.makedirs(out, exist_ok=True)
    open(os.path.join(out, 'overview_24.tm2'), 'wb').write(L.get(2034)[24 * 133120:25 * 133120])
    # the loading splash with the Nanman side's year (Spring 237 A.D.; the Yellow Turbans' is 184): XL's 2025 entry 1.
    # The Xbox has one splash per map; the PC port shows this one for slot 1 (src/game/xl_ru_nan.cpp)
    open(os.path.join(out, 'splash_slot1.bin'), 'wb').write(L.get(2025)[503808:2 * 503808])
    # subtitles: appended to file 95, in place
    sys.path.insert(0, os.path.join(HERE, '..', 'xmv'))
    import subtitles
    lines = subtitles.lines_of(ld.get(SUBS))
    assert len(lines) == MH_SUBS_FIRST
    a, n = MH_SUBS
    for l in subtitles.lines_of(L.get(2021))[a:a + n]:
        st, en, text = l.split(b'\t', 2)
        lines.append(b'\t'.join([st, en, b'0', b'0', text.replace(b'\n', b' ').replace(b'\r', b'')]))
    d = subtitles.pack(lines)
    s, c, z = ld.entry(SUBS); assert len(d) <= c * 2048
    ld.put(SUBS, d + bytes(c * 2048 - len(d))); struct.pack_into('<I', x, TAB + 16 * SUBS + 8, len(d))
    # the movie (converted once; the PSS to XMV conversion takes minutes)
    mv = os.path.join(game, 'media', 'movie')
    if not os.path.isfile(os.path.join(mv, 'M00_01.XMV')):
        import subprocess
        subprocess.check_call([sys.executable, os.path.join(HERE, '..', 'xmv', 'pss2xmv.py'),
                               os.path.join(arch.XD, 'MOVIE4', 'M00_01.PSS'), os.path.join(mv, 'M00_01.XMV')])
    shutil.copyfile(os.path.join(mv, 'M00_01.XMV'), os.path.join(mv, 'M00_01U.XMV'))
    print('Ru Nan, Nanman side: introduction pictures, Meng Huo\'s movie and subtitles')


# Hu Lao Gate's stage movies (XL MOVIE4, English; Musou Mode only): Dong Zhuo's M01_00 for both Xbox sides (the
# coalition's story plays the same movie in XL) and Zhu Rong's M01_02 for the Nanman side. Their subtitles (XL 2021
# lines 81-85 and 86-92, per XL's movie table SLUS file 0x1B25E0) are appended to file 95 after Meng Huo's, as lines
# 77-81 and 82-88; the PC port plays them for slots 2, 3 and the variant (src/game/xl_ru_nan.cpp kMovies).
HU_LAO_MOVIES = [('M01_00', 77, (81, 5)), ('M01_02', 82, (86, 7))]


def stage_movies(game, ld, x, S):
    """an XL_STAGES_LATER entry's stage movies ('movies'): converted once into the game folder's media\\movie (and the
    U copy the game opens in its other language), XL's subtitle lines appended to file 95 (in place while it fits,
    else the file is appended: the game reads it through the file table, 0x99C5C -> 0x32F50). Returns a summary with
    the first line of each, for src/game/xl_ru_nan.cpp kMovies."""
    if not S.get('movies'): return ''
    L = arch.xl()
    sys.path.insert(0, os.path.join(HERE, '..', 'xmv'))
    import subprocess, subtitles
    elf = open(os.path.join(arch.XD, 'SLUS_206.17'), 'rb').read()
    lines = subtitles.lines_of(ld.get(SUBS))
    xl_lines = subtitles.lines_of(L.get(2021))
    mv = os.path.join(game, 'media', 'movie')
    done = []
    for sl, xs in list(S['sides']) + [(vs, xs) for vs, _, xs in S.get('variants', [])]:
        name = S['movies'].get(xs)
        if not name: continue
        a, n = struct.unpack_from('<hh', elf, XL_MOVIE_SUBS + 4 * XL_MOVIES.index(name))
        first = len(lines)
        for l in xl_lines[a:a + n]:
            parts_ = l.split(b'\t', 2)
            if len(parts_) == 2:   # XL's own slip: a space for the second tab (2021 line 108, M07_02)
                parts_ = [parts_[0]] + parts_[1].split(b' ', 1)
            st, en, text = parts_
            lines.append(b'\t'.join([st, en, b'0', b'0', text.replace(b'\n', b' ').replace(b'\r', b'')]))
        if not os.path.isfile(os.path.join(mv, name + '.XMV')):   # converted once
            subprocess.check_call([sys.executable, os.path.join(HERE, '..', 'xmv', 'pss2xmv.py'),
                                   os.path.join(arch.XD, 'MOVIE4', name + '.PSS'), os.path.join(mv, name + '.XMV')])
        shutil.copyfile(os.path.join(mv, name + '.XMV'), os.path.join(mv, name + 'U.XMV'))
        done.append(f'slot {sl} {name} lines {first}-{first + n - 1}')
    where = ld.replace(SUBS, subtitles.pack(lines))
    return ', '.join(done) + f' (file {SUBS} {where})'


def hu_lao_movies(game, ld, x):
    L = arch.xl()
    sys.path.insert(0, os.path.join(HERE, '..', 'xmv'))
    import subprocess, subtitles
    lines = subtitles.lines_of(ld.get(SUBS))
    xl_lines = subtitles.lines_of(L.get(2021))
    mv = os.path.join(game, 'media', 'movie')
    for name, first, (a, n) in HU_LAO_MOVIES:
        assert len(lines) == first, (name, len(lines))
        for l in xl_lines[a:a + n]:
            st, en, text = l.split(b'\t', 2)
            lines.append(b'\t'.join([st, en, b'0', b'0', text.replace(b'\n', b' ').replace(b'\r', b'')]))
        if not os.path.isfile(os.path.join(mv, name + '.XMV')):   # converted once (minutes each)
            subprocess.check_call([sys.executable, os.path.join(HERE, '..', 'xmv', 'pss2xmv.py'),
                                   os.path.join(arch.XD, 'MOVIE4', name + '.PSS'), os.path.join(mv, name + '.XMV')])
        shutil.copyfile(os.path.join(mv, name + '.XMV'), os.path.join(mv, name + 'U.XMV'))
    d = subtitles.pack(lines)
    s, c, z = ld.entry(SUBS); assert len(d) <= c * 2048, (len(d), c * 2048)
    ld.put(SUBS, d + bytes(c * 2048 - len(d))); struct.pack_into('<I', x, TAB + 16 * SUBS + 8, len(d))
    print("Hu Lao Gate's movies: M01_00 (Dong Zhuo, both sides), M01_02 (Zhu Rong), subtitles")


# The Yellow Turban movie S00 (movie 0): the Ru Nan install put Zhang Jiao's lines (XL 2021 lines 73-76, his M00_00)
# over group 0 of file 95, the Xbox's S00 lines, so the Movie Gallery's Original S00 showed XL's lines (user,
# 2026-11-05). Group 0 gets the Xbox's lines back and XL's go after Hu Lao Gate's, as lines 89-92; the PC port shows
# them with XL's S00 (Musou Mode, XL mode) and the gallery's Xtreme M00_00 (src/game/xl_ru_nan.cpp).
S00_SUBS_FIRST, S00_SUBS = 89, (73, 4)


def s00_subtitles(ld, x):
    sys.path.insert(0, os.path.join(HERE, '..', 'xmv'))
    import subtitles
    lines = subtitles.lines_of(ld.get(SUBS))
    stock = subtitles.lines_of(arch.xbox().get(SUBS))
    a, b = subtitles.groups(stock)[0]
    lines[a:b] = stock[a:b]
    assert len(lines) == S00_SUBS_FIRST, len(lines)
    f, n = S00_SUBS
    for l in subtitles.lines_of(arch.xl().get(2021))[f:f + n]:
        st, en, text = l.split(b'\t', 2)
        lines.append(b'\t'.join([st, en, b'0', b'0', text.replace(b'\n', b' ').replace(b'\r', b'')]))
    d = subtitles.pack(lines)
    s, c, z = ld.entry(SUBS); assert len(d) <= c * 2048, (len(d), c * 2048)
    ld.put(SUBS, d + bytes(c * 2048 - len(d))); struct.pack_into('<I', x, TAB + 16 * SUBS + 8, len(d))
    print("S00: the Xbox's lines back in group 0, Zhang Jiao's (M00_00) as lines 89-92")


# XL's items (XL mode). tools\xl\items_xbe.py gives the Xbox 42-item tables in its .xlitem section (VA 0x5B2000); XL's
# items 25-39 are the Xbox's 27-41 (XL's + 2: 25 stays "no item" and the "?" picture, 26 the blank picture). Here they
# get XL's data: the info (XL SLUS VA 0x28A230, 16 bytes an item: a 64-bit effect mask, kind, drop weight running total,
# levels; the Xbox's is 8 bytes with a 32-bit mask, whose 7 free bits can't hold 15 more, so their mask stays 0 and
# their effects are done in C, src/game/xl_items.cpp), their names and texts (XL's name list, SLUS file 0x1536E0:
# 40 item names, then a text per item: a stat item's stat name, a special item's effect) as strings in the section,
# and the item picture bank (linkdataUS 1265: a count, each picture's size in 16 bytes, the 160 x 144 pictures; XL's
# is LINKDAT2 1476 with 42: its 40 items, then the Xbox's 25 "?" and 26 blank) as the Xbox's 27 and XL's 15 after.
XLITEM_VA = 0x5B2000
XLITEM = dict(owned=0x000, info=0x100, names=0x380, texts=0x480, strings=0x600, end=0x1000)
XL_ITEM_INFO, XL_NAMES = 0x28A230 - 0xFF800, 0x1536E0
ITEM_BANK, XL_ITEM_BANK = 1265, 1476
XL_NEW_ITEMS = range(25, 40)
ITEM_BANK_ON = False   # off: the 42-picture bank left battles without room for their textures (every battle crashed at
                       # load); the new pictures need their own textures (src/game/xl_items.cpp shows the "?" for now)


def xl_items(ld, x, secs, L, xl_elf):
    # the Challenge menu's pictures: XL's 2027 (the Xbox's 0x4F9, 9 pictures, plus the Xtreme list's; the PC port's
    # src/game/xl_challenge.cpp picks them)
    print('challenge pictures:', ld.replace(0x4F9, L.get(2027)))
    # info, names and texts: in both modes' executable (tools\xl\items_xbe.py, xl_data)
    # XL's combo grade pictures (2039: digits, "points", the letters of GOOD! GREAT! PERFECT!, fire), drawn by the PC
    # port's src/game/xl_combo.cpp in both modes
    out = arch.RUNAN
    os.makedirs(out, exist_ok=True)
    # XL draws it with five palettes of its HUD picture (file 0, palettes 70-74: CLUT ids 0x116-0x11A: gold digits and
    # "points", the letters, the fire burst, the streak, the fire balls), not its own: one copy a palette
    combo, hud = bytearray(L.get(0x7F7)), L.get(0)
    clut = 16 + 48 + 256 * 128 // 2
    for cid in range(0x116, 0x11B):
        at = 16 + 48 + 1024 * 256 // 2 + 64 * (cid - 0xD0)   # after its 4-bit picture
        combo[clut:clut + 64] = hud[at:at + 64]
        open(os.path.join(out, 'combo_%x.tm2' % cid), 'wb').write(combo)
    # XL's after-battle score labels (2037 picture 3: K.O.'S ... POINTS, and COMBO beside POINTS), for the score
    # screen's COMBO row (src/game/xl_combo.cpp)
    d = L.get(2037)
    n, = struct.unpack_from('<I', d, 0); sizes = struct.unpack_from('<%dI' % n, d, 4)
    at = (4 + 4 * n + 15) & ~15
    for s_ in sizes[:3]: at += 16 * s_
    open(os.path.join(out, 'score_labels.tm2'), 'wb').write(d[at:at + 16 * sizes[3]])
    # and its picture 9 (SPEED DEMON / BALANCING ACT / COMBO MANIA / IRONMAN, 144 x 48 rows): the ranking page's title
    at = (4 + 4 * n + 15) & ~15
    for s_ in sizes[:9]: at += 16 * s_
    open(os.path.join(out, 'challenge_titles.tm2'), 'wb').write(d[at:at + 16 * sizes[9]])
    # XL's Beast Harness marker (its minimap icon, XL 0x1630E0: HUD sheet 0 at (992, 216)-(1015, 239), palette 0x45; the
    # Xbox's sheet has none there): a 32 x 32 4-bit TIM2 of its own, the icon at its top left (src/game/xl_items.cpp)
    sheet = L.get(0)
    _, _, simg, shs, scc, _, _, _, _, sw, sh = struct.unpack_from('<IIIHHBBBBHH', sheet, 16)
    sbase = 16 + shs
    icon = bytearray(32 * 32 // 2)
    for y in range(24):
        for x in range(24):
            sx, sy = 992 + x, 216 + y
            b = sheet[sbase + (sy * sw + sx) // 2]
            v = (b >> 4) if sx & 1 else (b & 15)
            o = (y * 32 + x) // 2
            icon[o] |= (v << 4) if x & 1 else v
    pal = sheet[sbase + simg + 64 * 0x45: sbase + simg + 64 * 0x46]
    tmpl = L.get(0x7F7)   # a 4-bit TIM2 the converter takes (combo_116.tm2's source)
    hdr = bytearray(tmpl[16:16 + 48])
    struct.pack_into('<IIIHH', hdr, 0, 48 + len(icon) + 64, 64, len(icon), 48, 16)
    struct.pack_into('<HH', hdr, 0x14, 32, 32)
    tex0, = struct.unpack_from('<Q', hdr, 0x18)
    tex0 = (tex0 & ~((0x3F << 14) | (0xF << 26) | (0xF << 30))) | (1 << 14) | (5 << 26) | (5 << 30)
    struct.pack_into('<Q', hdr, 0x18, tex0)
    open(os.path.join(out, 'beast_icon.tm2'), 'wb').write(tmpl[:16] + bytes(hdr) + bytes(icon) + bytes(pal))
    # the picture bank: the Xbox's 27, then XL's 25-39
    def bank(d):
        n, = struct.unpack_from('<I', d, 0); sizes = struct.unpack_from('<%dI' % n, d, 4)
        o = (4 + 4 * n + 15) & ~15; out = []
        for s in sizes: out.append(d[o:o + 16 * s]); o += 16 * s
        return out
    xb, lb = bank(ld.get(ITEM_BANK)), bank(L.get(XL_ITEM_BANK))
    assert len(xb) == 27 and len(lb) == 42 and lb[:25] == xb[:25]
    pics_ = xb + lb[25:40]
    head = struct.pack('<I', len(pics_)) + b''.join(struct.pack('<I', len(p) // 16) for p in pics_)
    head += bytes(-len(head) % 16)
    where = ld.replace(ITEM_BANK, head + b''.join(pics_)) if ITEM_BANK_ON else 'not written (ITEM_BANK_ON)'
    print(f'items: picture bank {ITEM_BANK} with {len(pics_)} ({where})')


# The results screens' stage names (the points screen and the Options rankings: file 1268's 208x736 picture, a 32 line
# row per map; the replay: file 1272's 256x920 picture, a 40 line row per map). The Musou save list (1269 picture 6)
# keeps the Xbox's: XL names a slot's stage by the slot's mode (src/game/xl_save_list.cpp, tools/xl/make_save_list.py). The game picks the row by map
# (0xB4680 keeps it at 0x5476FC). XL draws its own versions' names from extra pictures (2029's 256x200 for the replay,
# SLUS 0x219400; 2037's 208x160 for the short names) when the battle is XL's version (gp-0x79C4), by map: 0 Ru Nan
# (both sides), 6 Diao Chan's Escape, 17 You Ting, 22 Wu Navy Skirmish, 15 the Nanman Campaign. In XL mode a map is
# always XL's version, so the XL rows go over the map's own rows. Add a map here when its XL version is ported.
RESULT_ROWS = {0: 0, 22: 3}   # map -> row of XL's extra pictures (1: map 6, 2: map 17, 4: map 15: not ported yet)
SWZ = np.array([(j & ~0x18) | ((j & 8) << 1) | ((j & 16) >> 1) for j in range(256)])


def stage_names(ld, L, S):
    """an XL_STAGES_LATER entry's renamed stage ('names': loading = XL 2038 picture, select_row = XL 2024 picture 9
    row, result_row = XL's results row), in place over the map's own; the text name is 'rename'"""
    n = S.get('names')
    if not n: return ''
    m = S['map']
    if 'loading' in n:   # Now Loading name: 1259 picture <map> (the Xbox's are by map)
        a = ld.get(1259); b = L.get(2038); ao, bo = pics(a), pics(b)
        tot_a, = struct.unpack_from('<I', a, ao[m] + 16); tot_b, = struct.unpack_from('<I', b, bo[n['loading']] + 16)
        assert tot_a == tot_b, (m, tot_a, tot_b)
        ld.put(1259, b[bo[n['loading']]:bo[n['loading']] + 16 + tot_b], at=ao[m])
    if 'select_row' in n:   # stage select name: 1270 picture 9, a 48-line row per map
        xd = ld.get(1270); lsel = L.get(2024); xo, lo = pics(xd), pics(lsel)
        pa_, pb_ = parts(xd, xo[9]), parts(lsel, lo[9])
        remap = np.array([int(np.argmin(((pal(xd, pa_) - c) ** 2).sum(1))) for c in pal(lsel, pb_)])
        rows = remap[nibbles(lsel, pb_, n['select_row'] * 48, 48)]
        ld.put(1270, pack(rows), at=pa_['io'] + m * 48 * pa_['w'] // 2)
    if 'result_row' in n: results_names(ld, L, {m: n['result_row']})
    return f"names ({', '.join(sorted(n))})"


FORCE_NAMES = True   # (off only for the regression check against an install made before it)


def force_names(ld, L):
    """the stage select's force-name picture with XL's rows for forces 21-24 (FORCE_PIC_XBOX / _XL above), appended
    (it grows past the file's sectors); and XL's end-of-battle banners for forces 21 / 22 (XL 2036 blocks 0x13 / 0x12
    Diao Chan's / Lu Bu's Forces Triumphant, 0x27 / 0x26 Defeated) as xl\\runan\\force_banners.bin for src/game/xl_forces.cpp"""
    if not FORCE_NAMES: return
    xf, xp = FORCE_PIC_XBOX; lf, lp = FORCE_PIC_XL
    xd = bytearray(ld.get(xf)); ldat = L.get(lf)
    n, = struct.unpack_from('<I', xd, 0); sizes = list(struct.unpack_from('<%dI' % n, xd, 4))
    head = (4 + 4 * n + 15) & ~15
    offs = [head]
    for s in sizes: offs.append(offs[-1] + 16 * s)
    lo = pics(ldat)[lp]; p = parts(ldat, lo)
    assert (p['w'], p['h'], p['it']) == (184, 704, 4), p
    bpr = p['w'] // 2
    img = ldat[p['io']:p['io'] + p['h'] * bpr]
    rows = 25 * 32
    new_img = img[:18 * 32 * bpr] + bytes(3 * 32 * bpr) + img[18 * 32 * bpr:22 * 32 * bpr]
    assert len(new_img) == rows * bpr
    hdr = bytearray(ldat[lo:p['io']])   # the TIM2 file header and the picture header
    clut = ldat[p['co']:p['co'] + p['clut']]
    ph = 16   # the picture header after the 16-byte file header: total, clut, image size, header size, ... w, h
    struct.pack_into('<I', hdr, ph + 0, len(hdr) - ph + len(new_img) + len(clut))
    struct.pack_into('<I', hdr, ph + 8, len(new_img))
    struct.pack_into('<H', hdr, ph + 0x16, rows)
    pic = bytes(hdr) + new_img + clut
    pic += bytes(-len(pic) % 16)
    out = xd[:offs[xp]] + pic + xd[offs[xp + 1]:]
    sizes[xp] = len(pic) // 16
    struct.pack_into('<%dI' % n, out, 4, *sizes)
    where = ld.replace(xf, bytes(out))
    banners = L.get(2036)
    blk = lambda i: banners[i * 18432:(i + 1) * 18432]
    # Triumphant 21 / 22 (the win: list entry 0), then Defeated 21 / 22 (the loss: entry 1)
    open(os.path.join(arch.RUNAN, 'force_banners.bin'), 'wb').write(
        blk(0x13) + blk(0x12) + blk(0x27) + blk(0x26))
    print(f'force names: {xf} picture {xp} with XL\'s rows for forces 21-24 ({where}); force_banners.bin')


def results_names(ld, L, rows=None):
    rows = RESULT_ROWS if rows is None else rows

    def tim(d, k):
        p = parts(d, k); n = 16 if p['it'] == 4 else 256
        c = np.frombuffer(d[p['co']:p['co'] + 4 * n], np.uint8).reshape(-1, 4).astype(int)
        return p, (c[SWZ] if n == 256 else c)

    def pixels(d, p, row0, rows):
        if p['it'] == 4: return nibbles(d, p, row0, rows)
        return np.frombuffer(d[p['io'] + row0 * p['w']:p['io'] + (row0 + rows) * p['w']], np.uint8).astype(int)

    for xbox_file, xbox_pic, xl_file, xl_pic, h in ((1268, 5, 2037, 7, 32), (1272, 1, 2029, 2, 40)):
        xd, ld_ = ld.get(xbox_file), L.get(xl_file)
        pa_, ca = tim(xd, pics(xd)[xbox_pic]); pb_, cb = tim(ld_, pics(ld_)[xl_pic])
        assert pa_['w'] == pb_['w'] and pa_['h'] == 23 * h, (xbox_file, pa_['w'], pa_['h'])
        remap = np.array([int(np.argmin(((ca - c) ** 2).sum(1))) for c in cb])
        for m, r in rows.items():
            ind = remap[pixels(ld_, pb_, r * h, h).reshape(h, -1)]
            if pa_['it'] == 4: data, at = pack(ind), pa_['io'] + m * h * pa_['w'] // 2
            else: data, at = bytes(ind.astype(np.uint8).reshape(-1)), pa_['io'] + m * h * pa_['w']
            ld.put(xbox_file, data, at=at)
    print('results names: maps', sorted(rows), '(points, rankings, replay)')


# XL's title screen and opening movie (XL mode):
# - the title: the Xbox draws it from file 1258 pictures 1-20, strips of 32x448 (8 bit, a palette each), and 21-22,
#   PRESS START (256x64, two colours, blinking). XL's is one 640x448 picture, 2022 picture 1 (its own copyright line
#   in it), and its PRESS START is 2022 pictures 2-3. The strips are cut from XL's picture (XL's palette in each), the
#   PRESS START pictures copied whole. A texture replacement of the stock title (textures\replacement) matches only
#   the stock strips, so it stays off the XL title.
# - the opening movie played at boot after the logos: XL's MOVIE2\OPENING.PSS over media\movie\opening.xmv
#   (converted once; the overlay serves it in XL mode, which is set before the game starts).
def title_and_opening(game, ld, L):
    xd, ld_ = ld.get(1258), L.get(2022)
    xo, lo = pics(xd), pics(ld_)
    src = parts(ld_, lo[1]); assert (src['w'], src['h'], src['it']) == (640, 448, 5)
    img = np.frombuffer(ld_[src['io']:src['io'] + 640 * 448], np.uint8).reshape(448, 640)
    palb = ld_[src['co']:src['co'] + 1024]
    for j in range(20):
        p = parts(xd, xo[1 + j]); assert (p['w'], p['h'], p['it']) == (32, 448, 5)
        ld.put(1258, img[:, 32 * j:32 * j + 32].tobytes(), at=p['io'])
        ld.put(1258, palb, at=p['co'])
    for a, b in ((21, 2), (22, 3)):
        ta, = struct.unpack_from('<I', xd, xo[a] + 16); tb, = struct.unpack_from('<I', ld_, lo[b] + 16)
        assert ta == tb
        ld.put(1258, ld_[lo[b]:lo[b] + 16 + tb], at=xo[a])
    mv = os.path.join(game, 'media', 'movie', 'opening.xmv'); mark = mv + '.xl'
    if not os.path.isfile(mark):
        import subprocess
        subprocess.check_call([sys.executable, os.path.join(HERE, '..', 'xmv', 'pss2xmv.py'),
                               os.path.join(arch.XD, 'MOVIE2', 'OPENING.PSS'), mv])
        open(mark, 'w').write('XL MOVIE2\\OPENING.PSS\n')
    print('title screen (1258 pictures 1-22) and opening movie: XL\'s')


if __name__ == '__main__':
    main(sys.argv[1])
