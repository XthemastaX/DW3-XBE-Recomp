"""The user's picks in the 中文 RE Combat Voice Check (3 Dec): per officer (fix_slots order: 0 Zhao Yun .. 40 Nu Wa)
and per generic voice (gv.xwb's 12: zh_re_voices.GV), the Remaster take of each combat slot that is not the default
(take 1 of the slot's own line; Special / Musou / True Musou without their own line: the Musou line). A number is a
take of the slot's own line; 'NNtK' is take K of line NN (another line of the bank). All 53 voices checked."""

OFFICERS = {
    6: {'Atk2': 4, 'Atk3': 3, 'Dmg1': 4, 'Dmg2': 4, 'Dmg3': 3},                   # Zhou Yu
    7: {'Atk3': 2, 'Dmg1': 2, 'Dmg2': 4},                                         # Lu Xun
    9: {'Atk1': 4, 'Atk2': 3, 'Atk3': 3, 'Dmg2': 3, 'Dmg3': 4},                   # Diao Chan
    10: {'Atk1': 4, 'Atk2': 3, 'Atk3': 2, 'Dmg1': 2, 'Dmg2': 4, 'Dmg3': 4},       # Zhuge Liang
    11: {'Atk2': 3, 'Atk3': 2, 'Dmg1': 4, 'Dmg2': 2, 'Dmg3': 2},                  # Cao Cao
    12: {'Atk1': 2, 'Atk2': 3, 'Atk3': 2, 'Dmg1': 4, 'Dmg2': 4, 'Dmg3': 2},       # Lu Bu
    13: {'Dmg1': 3, 'Dmg2': 3, 'Dmg3': 3},                                        # Sun Shang Xiang
    14: {'Atk1': 2, 'Atk2': 3, 'Dmg1': 3, 'Dmg2': 4},                             # Liu Bei
    15: {'Atk1': 4, 'Atk3': 4, 'Dmg1': 3, 'Dmg2': 4, 'Dmg3': 4},                  # Sun Jian
    16: {'Dmg2': 2},                                                              # Sun Quan
    17: {'Dmg1': 2, 'Dmg2': 4, 'Dmg3': 3},                                        # Dong Zhuo
    18: {'Atk1': 4, 'Atk2': 4, 'Atk3': 4, 'Dmg1': 3, 'Dmg2': 4, 'Dmg3': 4},       # Yuan Shao
    19: {'Atk3': 4, 'Dmg1': 3, 'Dmg2': 4, 'Dmg3': 4},                             # Ma Chao
    20: {'Atk2': 2, 'Atk3': 3, 'Dmg1': 3, 'Dmg2': 4},                             # Huang Zhong
    21: {'Atk1': 4, 'Atk2': 3, 'Atk3': 2, 'Dmg1': 2, 'Dmg2': 2, 'Dmg3': 3},       # Xiahou Yuan
    22: {'Atk2': 2, 'Atk3': 4, 'Dmg1': 4, 'Dmg3': 3},                             # Zhang Liao
    23: {'Dmg1': 3, 'Dmg2': 4, 'Dmg3': 2},                                        # Sima Yi
    24: {'Atk1': 2, 'Atk3': 4, 'Dmg1': 2, 'Dmg2': 3, 'Dmg3': 4},                  # Lu Meng
    25: {'Atk1': 2, 'Atk2': 2, 'Atk3': 4, 'Dmg2': 4},                             # Gan Ning
    26: {'Atk1': 4, 'Atk3': 4, 'Dmg2': 4},                                        # Jiang Wei
    27: {'Atk2': 2, 'Atk3': 4, 'Dmg1': 4, 'Dmg2': 3, 'Dmg3': 2},                  # Zhang Jiao
    28: {'Atk3': 3, 'Dmg2': 3, 'Dmg3': 3},                                        # Xu Huang
    29: {'Atk2': 4, 'Dmg1': 3, 'Dmg3': 4},                                        # Zhang He
    30: {'Atk1': 4, 'Atk2': 2, 'Atk3': 4, 'Dmg2': 3, 'Dmg3': 4},                  # Zhen Ji
    31: {'Atk1': 4, 'Atk2': 2, 'Dmg1': 3, 'Dmg2': 4},                             # Huang Gai
    32: {'Atk1': 4, 'Atk3': 3, 'Dmg2': 4, 'Dmg3': 4},                             # Sun Ce
    33: {'Dmg1': 4, 'Dmg2': 2},                                                   # Wei Yan
    34: {'Atk1': 3, 'Atk3': 4, 'Dmg1': 4, 'Dmg2': 4, 'Dmg3': 2},                  # Pang Tong
    35: {'Atk3': 4, 'Dmg3': 4},                                                   # Meng Huo
    36: {'Atk2': 4, 'Atk3': 4, 'Dmg1': 2, 'Dmg2': '07t4'},                        # Zhu Rong
    37: {'Atk1': 2, 'Atk2': 4, 'Atk3': 4, 'Dmg1': 4, 'Dmg2': 3, 'Dmg3': 2},       # Da Qiao
    38: {'Atk2': 3, 'Dmg1': 4, 'Dmg2': 4, 'Dmg3': 4},                             # Xiao Qiao
    39: {'Atk2': 3, 'Atk3': 4, 'Dmg1': 3, 'Dmg2': 2, 'Dmg3': 4},                  # Fu Xi
    40: {'Atk1': 3, 'Atk3': 3, 'Dmg2': 3, 'Dmg3': 4},                             # Nu Wa
}

GENERIC = {
    0: {'Atk1': 4, 'Atk3': 3, 'Dmg1': 4, 'Dmg2': 3},                                              # Private
    1: {'Atk1': 2, 'Atk2': 3, 'Atk3': 4, 'Dmg1': 2, 'Dmg2': 4, 'Dmg3': 3},                        # Major
    2: {'Musou': '03t2', 'TMusou': '03t3', 'Dmg2': 2, 'Dmg3': 3},                                 # Lady Guard
    3: {'Atk2': 3, 'Atk3': 4, 'Musou': '03t2', 'TMusou': '03t1', 'Dmg1': 2},                      # Sergeant
    4: {'Atk1': 3, 'Atk2': 2, 'Atk3': 4, 'Dmg1': 4, 'Dmg3': 3, 'Defeat': 4},                      # Warrior
    5: {'Atk1': 4, 'Atk2': 2, 'Atk3': 2, 'Dmg1': 3, 'Dmg2': 3, 'Dmg3': 4, 'Defeat': 4},           # Hero
    6: {'Atk1': 4, 'Atk2': 2, 'Atk3': 3, 'Dmg2': 4, 'Dmg3': 4},                                   # Strategist
    7: {'Atk1': 4, 'Atk2': 4, 'Atk3': 3, 'Special': '03t1', 'TMusou': '03t4', 'Dmg2': 3, 'Dmg3': 4,
        'Defeat': 3},                                                                             # Nanman Troop
    8: {'Atk1': 4, 'Atk2': 2, 'Atk3': 4, 'Special': '03t1', 'TMusou': '03t2', 'Dmg3': 4, 'Defeat': 4},  # Nanman Elite
    9: {'Atk3': 4, 'Special': '03t1', 'TMusou': '03t2', 'Defeat': 4},                             # Nanman Amazoness
    10: {'Atk2': 4, 'Dmg3': 2},                                                                   # Nanman Armor Troop
    11: {'Atk1': 4, 'Atk3': 4, 'Dmg1': 4, 'Dmg2': 2},                                             # Nanman officers
}
