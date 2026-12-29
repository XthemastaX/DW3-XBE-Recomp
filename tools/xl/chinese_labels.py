"""Hand labels for the Taiwanese disc's combat voices (port_chinese_ps2.py combat): checked by ear in the 中文 PS2
Combat Voice Check picker. Numbers only.

PV_SLOTS: per character index, the Taiwanese PS2 line (0-9) of each Xbox slot (fix_slots.SLOTS order); replaces
korean_maps.PV_SLOTS for that character. GV_SRC: per gv.xwb entry, the Taiwanese PS2 (bank, line), or None to keep
the Xbox's Japanese line; replaces korean_maps.GV_SRC there."""

PV_SLOTS = {
    10: [0, 1, 2, 9, 3, 8, 4, 5, 6, 7],   # Zhuge Liang
    23: [0, 1, 2, 3, 5, 4, 6, 7, 8, 9],   # Sima Yi
    24: [0, 1, 2, 3, 4, 5, 6, 7, 8, 9],   # Lu Meng
}

GV_SRC = {
    0: [1187, 38],   # voice 1 Atk2
    1: [1187, 39],   # voice 1 Atk3
    2: [1187, 40],   # voice 1 Dmg1
    3: [1187, 40],   # voice 1 Dmg2
    4: [1187, 41],   # voice 1 Dmg3
    5: [1187, 42],   # voice 1 Defeat
    6: [1187, 43],   # voice 2 Atk2
    7: [1187, 44],   # voice 2 Atk3
    8: [1187, 45],   # voice 2 Dmg1
    9: [1187, 45],   # voice 2 Dmg2
    10: [1187, 46],   # voice 2 Dmg3
    11: [1187, 47],   # voice 2 Defeat
    12: [1187, 0],   # voice 3 Atk2
    13: [1187, 1],   # voice 3 Atk3
    14: [1187, 2],   # voice 3 Dmg1
    15: [1187, 2],   # voice 3 Dmg2
    16: [1187, 3],   # voice 3 Dmg3
    17: [1187, 57],   # voice 3 Defeat
    18: [1187, 4],   # voice 4 Atk2
    19: [1187, 5],   # voice 4 Atk3
    20: [1187, 6],   # voice 4 Dmg1
    21: [1187, 6],   # voice 4 Dmg2
    22: [1187, 7],   # voice 4 Dmg3
    23: [1187, 49],   # voice 4 Defeat
    24: [1187, 8],   # voice 5 Atk2
    25: [1187, 9],   # voice 5 Atk3
    26: [1187, 10],   # voice 5 Dmg1
    27: [1187, 10],   # voice 5 Dmg2
    28: [1187, 50],   # voice 5 Dmg3
    29: [1187, 51],   # voice 5 Defeat
    30: [1187, 11],   # voice 6 Atk2
    31: [1187, 12],   # voice 6 Atk3
    32: [1187, 13],   # voice 6 Dmg1
    33: [1187, 13],   # voice 6 Dmg2
    34: [1187, 14],   # voice 6 Dmg3
    35: [1187, 52],   # voice 6 Defeat
    36: [1187, 15],   # voice 7 Atk2
    37: [1187, 16],   # voice 7 Atk3
    39: [1187, 17],   # voice 7 Dmg2
    40: [1187, 18],   # voice 7 Dmg3
    41: [1187, 53],   # voice 7 Defeat
    42: [1187, 19],   # voice 8 Atk2
    43: [1187, 20],   # voice 8 Atk3
    44: [1187, 21],   # voice 8 Dmg1
    45: [1187, 21],   # voice 8 Dmg2
    46: [1187, 22],   # voice 8 Dmg3
    47: [1187, 54],   # voice 8 Defeat
    48: [1187, 23],   # voice 9 Atk2
    49: [1187, 24],   # voice 9 Atk3
    50: [1187, 33],   # voice 9 Dmg1
    51: [1187, 33],   # voice 9 Dmg2
    52: [1187, 34],   # voice 9 Dmg3
    53: [1187, 55],   # voice 9 Defeat
    54: [1187, 27],   # voice 10 Atk2
    55: [1187, 28],   # voice 10 Atk3
    56: [1187, 29],   # voice 10 Dmg1
    57: [1187, 29],   # voice 10 Dmg2
    58: [1187, 56],   # voice 10 Dmg3
    60: [1187, 30],   # voice 11 Atk2
    61: [1187, 31],   # voice 11 Atk3
    62: [1187, 32],   # voice 11 Dmg1
    63: [1187, 32],   # voice 11 Dmg2
    64: [1187, 33],   # voice 11 Dmg3
    65: [1187, 59],   # voice 11 Defeat
    66: [1187, 35],   # voice 12 Atk2
    67: [1187, 58],   # voice 12 Atk3
    68: [1187, 36],   # voice 12 Dmg1
    69: [1187, 36],   # voice 12 Dmg2
    70: [1187, 37],   # voice 12 Dmg3
    71: [1187, 59],   # voice 12 Defeat
}
