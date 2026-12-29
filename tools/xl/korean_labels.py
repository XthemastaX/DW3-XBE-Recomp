"""Hand labels for the Korean disc's combat voices (port_korean.py combat): the Korean PS2 banks are not all in
the Japanese order, so these were checked by ear (the Korean Combat Voice Check picker, 2026-11-15). Numbers only.

PV_SLOTS: per character index, the Korean PS2 line (0-9) of each Xbox slot (fix_slots.SLOTS order); replaces
korean_maps.PV_SLOTS for that character. GV_SRC: per gv.xwb entry, the Korean PS2 (bank, line); replaces
korean_maps.GV_SRC there. STRING_SLOTS: program strings the made map missed ([xbe pointer VA, the Korean base
executable's offset of the pointer naming its Korean one]), added to korean_maps.STRING_SLOTS."""

PV_SLOTS = {
    9: [0, 1, 2, 3, 4, 5, 6, 7, 8, 9],   # Diao Chan
    10: [0, 1, 2, 9, 3, 8, 4, 5, 6, 7],   # Zhuge Liang
    13: [0, 1, 2, 3, 4, 5, 6, 7, 8, 9],   # Sun Shang Xiang
    20: [0, 1, 2, 5, 3, 4, 6, 7, 8, 9],   # Huang Zhong
    22: [1, 2, 3, 4, 5, 0, 6, 7, 8, 9],   # Zhang Liao
    27: [0, 1, 2, 8, 7, 9, 3, 4, 5, 6],   # Zhang Jiao
    30: [0, 1, 2, 3, 5, 4, 6, 7, 8, 9],   # Zhen Ji
    36: [0, 1, 9, 2, 4, 3, 5, 6, 7, 8],   # Zhu Rong
    37: [0, 1, 2, 5, 3, 4, 6, 7, 8, 9],   # Da Qiao
    38: [0, 1, 2, 9, 4, 3, 5, 6, 7, 8],   # Xiao Qiao
    40: [0, 1, 2, 3, 9, 4, 5, 6, 7, 8],   # Nu Wa
}

GV_SRC = {
    2: [1187, 2],   # voice 1 Dmg1
    8: [1187, 7],   # voice 2 Dmg1
    14: [1187, 12],   # voice 3 Dmg1
    24: [1187, 50],   # voice 5 Atk2
    25: [1187, 51],   # voice 5 Atk3
    26: [1187, 52],   # voice 5 Dmg1
    27: [1187, 52],   # voice 5 Dmg2
    28: [1187, 53],   # voice 5 Dmg3
    29: [1187, 54],   # voice 5 Defeat
    30: [1187, 45],   # voice 6 Atk2
    31: [1187, 46],   # voice 6 Atk3
    32: [1187, 47],   # voice 6 Dmg1
    33: [1187, 47],   # voice 6 Dmg2
    34: [1187, 48],   # voice 6 Dmg3
    35: [1187, 49],   # voice 6 Defeat
    36: [1187, 55],   # voice 7 Atk2
    37: [1187, 56],   # voice 7 Atk3
    38: [1187, 57],   # voice 7 Dmg1
    39: [1187, 57],   # voice 7 Dmg2
    40: [1187, 58],   # voice 7 Dmg3
    41: [1187, 59],   # voice 7 Defeat
    42: [1187, 40],   # voice 8 Atk2
    43: [1187, 41],   # voice 8 Atk3
    44: [1187, 42],   # voice 8 Dmg1
    45: [1187, 42],   # voice 8 Dmg2
    46: [1187, 43],   # voice 8 Dmg3
    47: [1187, 44],   # voice 8 Defeat
    48: [1187, 35],   # voice 9 Atk2
    49: [1187, 36],   # voice 9 Atk3
    50: [1187, 37],   # voice 9 Dmg1
    51: [1187, 37],   # voice 9 Dmg2
    52: [1187, 38],   # voice 9 Dmg3
    53: [1187, 39],   # voice 9 Defeat
    54: [1187, 30],   # voice 10 Atk2
    55: [1187, 31],   # voice 10 Atk3
    56: [1187, 32],   # voice 10 Dmg1
    57: [1187, 32],   # voice 10 Dmg2
    58: [1187, 33],   # voice 10 Dmg3
    59: [1187, 34],   # voice 10 Defeat
    60: [1187, 25],   # voice 11 Atk2
    61: [1187, 26],   # voice 11 Atk3
    62: [1187, 27],   # voice 11 Dmg1
    63: [1187, 27],   # voice 11 Dmg2
    64: [1187, 28],   # voice 11 Dmg3
    65: [1187, 29],   # voice 11 Defeat
    66: [1187, 20],   # voice 12 Atk2
    67: [1187, 21],   # voice 12 Atk3
    68: [1187, 22],   # voice 12 Dmg1
    69: [1187, 22],   # voice 12 Dmg2
    70: [1187, 23],   # voice 12 Dmg3
    71: [1187, 24],   # voice 12 Defeat
}

STRING_SLOTS = [
    [0x265AF8, 0x1EF430],   # the battle start notice ("%s army, %s army: battle begins!")
    [0x265B6C, 0x1EF490],   # an officer's "I'm sorry..." (the table's second copy)
    [0x237D6C, 0x1D24C0],   # "Punitive army"
]
