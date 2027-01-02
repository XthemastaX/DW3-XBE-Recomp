// The Mods screen's list (src/common/settings_ui.cpp, F2): PS2 Xtreme Legends cheats ported to what they do for players.
// Each mod's flag is saved as its key in settings.toml; its hooks (config/game.toml) read the flag every time, so a
// change takes effect at once unless its tooltip says otherwise. All are off by default except Gate Captain's battles.
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <span>

#include "common/settings_ui.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {

namespace {

bool g_musou_pause = false, g_mounted_pickup = false, g_minimap_officers = false, g_no_retreat = false,
     g_ai_walk = false, g_guard_formation = false, g_gates = false, g_six_secret = false, g_guardian = false,
     g_no_turnlock = false, g_no_deadlock = false, g_npc_true_musou = false, g_npc_fifth_hit = false,
     g_empires_timing = false, g_horse_sixth = false, g_joint_finisher = true,
     g_more_units = false, g_crowds = false;
bool g_merit_done = false;   // Six Secret Teachings: this battle's merit tripled already

// play as NPCs: Michael's list of the characters the CPU uses (id, name), as his PS2 cheat's per-character codes
constexpr NpcChar kNpcChars[] = {
    {0x2C, "Cheng Yi"}, {0x2D, "Hou Xuan"}, {0x2E, "Cheng Yin"}, {0x2F, "Yang Qiu"}, {0x30, "Li Kan"},
    {0x31, "Han Sui"}, {0x32, "Cao Ren"}, {0x33, "Cheng Pu"}, {0x35, "Han Dang"}, {0x36, "Zhang Bao"},
    {0x37, "Zhang Liang"}, {0x38, "Zhang Man Cheng"}, {0x39, "Bo Zhang"}, {0x3A, "Cao Hong"}, {0x3B, "Yan Liang"},
    {0x3C, "Wen Chou"}, {0x3E, "Gongsun Zan"}, {0x3F, "Hua Xiong"}, {0x40, "Xu Rong"}, {0x41, "Gao Shun"},
    {0x42, "Li Ru"}, {0x43, "Li Jue"}, {0x44, "Jia Xu"}, {0x45, "Guo Si"}, {0x46, "Hu Zhen"}, {0x48, "Yu Jin"},
    {0x49, "Chun Yuqiong"}, {0x4A, "Yue Jin"}, {0x4B, "Li Dian"}, {0x4C, "Xiahou En"}, {0x4D, "Cheng Yu"},
    {0x4E, "Xun You"}, {0x4F, "Zhou Tai"}, {0x50, "Ling Tong"}, {0x51, "Xu Sheng"}, {0x52, "Ding Feng"},
    {0x53, "Pang De"}, {0x54, "Huang Quan"}, {0x55, "Guan Xing"}, {0x56, "Zhang Bao"}, {0x57, "Shamoke"},
    {0x58, "Deng Ai"}, {0x5B, "Ma Dai"}, {0x5C, "Guan Suo"}, {0x5D, "Yuan Tan"}, {0x5E, "Yuan Xi"},
    {0x5F, "Yuan Shang"}, {0x60, "Ju Shou"}, {0x61, "Gao Lan"}, {0x62, "Zhao Cen"}, {0x63, "Niou Fu"},
    {0x64, "Fan Chou"}, {0x65, "Wang Fang"}, {0x66, "Li Meng"}, {0x67, "He Jin"}, {0x68, "Zhu Jun"}, {0x69, "Lu Zhi"},
    {0x6A, "Huangfu Song"}, {0x6B, "Zhang Chao"}, {0x6C, "Liu Yan"}, {0x6D, "Zou Jing"}, {0x6E, "Cheng Yuanzhi"},
    {0x6F, "Deng Mao"}, {0x70, "Guan Hai"}, {0x71, "Pei Yuan Shao"}, {0x72, "He Yi"}, {0x73, "Yan Zheng"},
    {0x74, "Gao Sheng"}, {0x75, "Liu Yan"}, {0x76, "Song Xian"}, {0x77, "Wei Xu"}, {0x78, "Shi Huan"},
    {0x79, "Lu Wei Kuang"}, {0x7A, "Xun Chen"}, {0x7B, "Han Meng"}, {0x7C, "Han Xun"}, {0x7D, "Zhou Cang"},
    {0x7E, "Guan Ping"}, {0x7F, "Sun Qian"}, {0x80, "Mi Zhu"}, {0x81, "Mi Fang"}, {0x82, "Liu Feng"},
    {0x84, "Liao Hua"}, {0x85, "Liu Qi"}, {0x86, "Cao Pi"}, {0x87, "Cao Zhang"}, {0x88, "Zhu Huan"},
    {0x89, "Zhu Ran"}, {0x8A, "Jiang Qin"}, {0x8B, "Dong Xi"}, {0x8C, "Pan Zhang"}, {0x8D, "Yan Yan"},
    {0x8E, "Wu Lan"}, {0x8F, "Lei Tong"}, {0x90, "Zhang Ji"}, {0x91, "Meng Jie"}, {0x92, "Yong Kai"},
    {0x93, "Gao Ding"}, {0x94, "Zhu Bao"}, {0x95, "Wu Tugu"}, {0x96, "Meng You"}, {0x97, "Dong Tu Ne"},
    {0x98, "Ahui Nan"}, {0x99, "King Duosi"}, {0x9A, "Dailai Dongzhu"}, {0x9B, "King Mulu"}, {0x9C, "Ma Su"},
    {0x9D, "Wang Ping"}, {0x9E, "Zhang Yi"}, {0x9F, "Ma Liang"}, {0xA0, "Li Hui"}, {0xA1, "Zhuge Jin"},
    {0xA2, "Sun Shao"}, {0xA5, "Meng Da"}, {0xA6, "Fa Zheng"}, {0xA7, "Chen Shi"}, {0xA8, "Yang Xiu"},
    {0xA9, "Xiahou Shang"}, {0xAA, "Xiahou De"}, {0xAB, "Han Hao"}, {0xAC, "Du Xi"}, {0xAD, "Wen Pin"},
    {0xAE, "Cai Mao"}, {0xAF, "Xun Yu"}, {0xB0, "Lu Su"}, {0xB1, "Liu Yong"}, {0xB2, "Zhang Ying"},
    {0xB3, "Chen Heng"}, {0xB4, "Yu Mi"}, {0xB5, "Fan Neng"}, {0xB6, "Yan Bai Hu"}, {0xB7, "Yan Yu"},
    {0xB8, "Wang Lang"}, {0xB9, "Zhou Xin"}, {0xBA, "Zhu Zhi"}, {0xBB, "Quan Zong"}, {0xBC, "Jia Kui"},
    {0xBD, "Cao Xiu"}, {0xBE, "Man Chong"}, {0xBF, "Zhang Pu"}, {0xC0, "Hu Zhi"}, {0xC1, "Zhou Fang"},
    {0xC2, "Liu Zhang"}, {0xC3, "Liu Han"}, {0xC4, "Leng Bao"}, {0xC5, "Zhang Ren"}, {0xC6, "Deng Xian"},
    {0xC7, "Li Yan"}, {0xC8, "Liu Xun"}, {0xC9, "Gao Xiang"}, {0xCC, "Cao Zhen"}, {0xCD, "Sun Li"}, {0xCE, "Xin Pi"},
    {0xCF, "Sima Zhao"}, {0xD0, "Ma Yuan Yi"}, {0xD1, "Sun Zhong"}, {0xD2, "Han Zhong"}, {0xD3, "Zhao Hong"},
    {0xD5, "Chen Zhen"}, {0xD6, "Jian Yong"}, {0xD7, "Zhu Ling"}, {0xD8, "Kuai Liang"}, {0xD9, "Lu Gong"},
    {0xDA, "Huang Zu"}, {0xDB, "Zhang Hu"}, {0xDC, "Chen Sheng"}, {0xDD, "Zhang Xiu"}, {0xDE, "Hu Che Er"},
    {0xDF, "Cao Ang"}, {0xE0, "Cao An Min"}, {0xE1, "Liu Biao"}, {0xE2, "Yuan Shu"}, {0xE3, "Cao Rui"},
    {0xE4, "Zhen Ji"}, {0xE5, "Peasant"}, {0xE6, "Carriage"}, {0xE7, "Captain"}, {0xEB, "Lieutenant"},
    {0xEC, "Lt Commander"}, {0xED, "Supply Captain 01"}, {0xEE, "Supply Captain 02"}, {0xEF, "Supply Captain 03"},
    {0xF0, "Supply Captain 04"}, {0xF1, "Supply Captain 05"}, {0xF2, "Supply Captain 06"},
    {0xF3, "Supply Captain 07"}, {0xF4, "Assault Captain 08"}, {0xF5, "Bandit"}, {0xF6, "Rogue"}, {0xF7, "Pirate"},
    {0xF8, "Commander"}, {0xF9, "First Crossbow"}, {0xFA, "Wei Sword Private"}, {0xFB, "Wei Sword Corporal"},
    {0xFC, "Wei Sword Sergeant"}, {0xFD, "Wei Spear Private"}, {0xFE, "Wei Spear Sergeant"},
    {0xFF, "Wei Spear Major"}, {0x100, "Wei Pike Corporal"}, {0x101, "Wei Pike Sergeant"},
    {0x102, "Wei Halberd Major"}, {0x103, "Guard 00"}, {0x104, "Guard Captain 00"}, {0x105, "Guard 01"},
    {0x106, "Guard Captain 01"}, {0x107, "Guard 02"}, {0x108, "Guard Captain 02"}, {0x109, "Bowman"},
    {0x10A, "First Bow"}, {0x10B, "Crossbow"}, {0x10C, "First Crossbow"}, {0x10D, "Gate Guard"},
    {0x10E, "Gate Captain"}, {0x10F, "Private"}, {0x110, "Sergeant 1"}, {0x111, "Wu Sword Major"},
    {0x112, "Private 1"}, {0x113, "Sergeant 2"}, {0x114, "Major 1"}, {0x115, "Private 2"}, {0x116, "Sergeant 3"},
    {0x117, "Major 2"}, {0x118, "Guard 1"}, {0x119, "Guard Captain 1"}, {0x11A, "Guard 2"},
    {0x11B, "Guard Captain 2"}, {0x11C, "Guard 3"}, {0x11D, "Guard Captain 3"}, {0x11E, "Bowman 1"},
    {0x11F, "First Bow 1"}, {0x120, "Crossbow 1"}, {0x121, "First Crossbow 1"}, {0x122, "Gate Guard 1"},
    {0x123, "Gate Captain 1"}, {0x124, "Private 5"}, {0x125, "Sergeant 5"}, {0x126, "Shu Sword Major"},
    {0x127, "Private 6"}, {0x128, "Sergeant 6"}, {0x129, "Major 4"}, {0x12A, "Private 7"}, {0x12B, "Sergeant 7"},
    {0x12C, "Major 5"}, {0x12D, "Guard 9"}, {0x12E, "Guard Captain 9"}, {0x12F, "Guard 10"},
    {0x130, "Guard Captain 10"}, {0x131, "Guard 11"}, {0x132, "Guard Captain 11"}, {0x133, "Bowman 6"},
    {0x134, "First Bow 6"}, {0x135, "Crossbow 6"}, {0x136, "First Crossbow 6"}, {0x137, "Gate Guard 6"},
    {0x138, "Gate Captain 6"}, {0x139, "Private 8"}, {0x13A, "Sergeant 8"}, {0x13B, "Major 6"}, {0x13C, "Private 9"},
    {0x13D, "Sergeant 9"}, {0x13E, "Major 7"}, {0x13F, "Private 10"}, {0x140, "Sergeant 10"}, {0x141, "Major 8"},
    {0x142, "Guard 12"}, {0x143, "Guard Captain 12"}, {0x144, "Guard 13"}, {0x145, "Guard Captain 13"},
    {0x146, "Guard 14"}, {0x147, "Guard Captain 14"}, {0x148, "Bowman 7"}, {0x149, "First Bow 7"},
    {0x14A, "Crossbow 7"}, {0x14B, "Catapult Chief"}, {0x14C, "Gate Guard 7"}, {0x14D, "Gate Captain 7"},
    {0x14E, "Private 11"}, {0x14F, "Sergeant 11"}, {0x150, "Major 9"}, {0x151, "Private 12"},
    {0x152, "Other Spear Sergeant"}, {0x153, "Major 10"}, {0x154, "Private 13"}, {0x155, "Sergeant 12"},
    {0x156, "Major 11"}, {0x157, "Guard 15"}, {0x158, "Guard Captain 15"}, {0x159, "Guard 16"},
    {0x15A, "Guard Captain 16"}, {0x15B, "Guard 17"}, {0x15C, "Guard Captain 17"}, {0x15D, "Bowman 8"},
    {0x15E, "First Bow 8"}, {0x15F, "Crossbow 8"}, {0x160, "First Crossbow 8"}, {0x161, "Gate Guard 8"},
    {0x162, "Gate Captain 8"}, {0x163, "Trooper 1"}, {0x164, "Trooper 2"}, {0x165, "Trooper 3"}, {0x166, "Captain 2"},
    {0x167, "Captain 3"}, {0x168, "Captain 4"}, {0x169, "General 1"}, {0x16A, "General 2"}, {0x16B, "General 3"},
    {0x16C, "Bowman 9"}, {0x16D, "First Bow 9"}, {0x16E, "Bowman 10"}, {0x16F, "First Bow 10"},
    {0x170, "Gate Guard 9"}, {0x171, "Gate Captain 9"}, {0x172, "Lady Guard 1"}, {0x173, "Lady Guard 2"},
    {0x174, "Lady Guard 3"}, {0x175, "Lady Captain"}, {0x176, "Lady Bowman"}, {0x177, "First Lady Bow"},
    {0x178, "Soldier 1"}, {0x179, "Soldier 2"}, {0x17A, "Soldier 3"}, {0x17B, "Warrior 1"}, {0x17C, "Warrior 2"},
    {0x17D, "Warrior 3"}, {0x17E, "Nanman Elite 1"}, {0x17F, "Nanman Elite 2"}, {0x180, "Nanman Elite 3"},
    {0x181, "Guard 18"}, {0x182, "Guard Captain 18"}, {0x183, "Guard 19"}, {0x184, "Guard Captain 19"},
    {0x185, "Guard 20"}, {0x186, "Guard Captain 20"}, {0x189, "Bowman 11"}, {0x18A, "Bow Captain"},
    {0x18B, "Gate Guard 10"}, {0x18C, "Gate Captain 10"}, {0x18D, "Amazoness 1"}, {0x18E, "Amazoness 2"},
    {0x18F, "Amazoness 3"}, {0x190, "Amazoness 4"},
};

bool g_npc_on[4] = {}, g_npc_weapon = false, g_npc_voice = false, g_npc_clone = false;
uint32_t g_clone_table[4] = {};  // this battle's clone command table per player (3 and 4 the Warrior bodyguards), 0 none
bool OwnTable(uint32_t table) { return std::find(std::begin(g_clone_table), std::end(g_clone_table), table) != std::end(g_clone_table); }
uint32_t g_npc_motion = 0, g_npc_char[4] = {0x2C, 0x2C, 0x2C, 0x2C};
uint32_t g_draw_distance = 0;  // 0 the game's, 1 medium, 2 highest

}  // namespace

std::span<const NpcChar> NpcChars() { return kNpcChars; }
bool& NpcOn(int player) { return g_npc_on[player & 3]; }
bool& NpcWeapon() { return g_npc_weapon; }
bool& NpcVoice() { return g_npc_voice; }
bool& NpcClone() { return g_npc_clone; }
uint32_t& NpcMotion() { return g_npc_motion; }
uint32_t& DrawDistance() { return g_draw_distance; }
uint32_t& NpcCharacter(int player) { return g_npc_char[player & 3]; }
bool& XlEscortFix();   // src/game/xl_escort.cpp
bool& Ps2SoundRange();   // src/game/battle_sound.cpp
bool& OffscreenSounds();
bool& DefeatCry();
bool& LoadingGame();   // src/game/loading_game.cpp
bool& Wo2NuWaOn();     // src/game/wo2_nuwa.cpp
bool& Wo2NuWaDw5On();
bool& Dw2LuBuOn();     // src/game/dw2_lubu.cpp
bool& LingQiOn(int host);   // src/game/lingqi.cpp
bool& DongBaiOn();     // src/game/dongbai.cpp
bool& GuinaifenOn();   // src/game/guinaifen.cpp
bool& ZiluanOn();      // src/game/ziluan.cpp
bool& HuTaoOn();       // src/game/hutao.cpp
bool& HuTaoMovesOn();
bool& KafkaOn();       // src/game/kafka.cpp
bool& RaidenOn();      // src/game/raiden.cpp
bool& AnyWarrior();    // src/game/xl_warrior.cpp
bool& FreeRetreat();   // src/game/free_retreat.cpp
bool& TrueMusouCamera();   // src/game/true_musou_camera.cpp
bool& WarriorJoint();
bool& GuardPlayers();   // src/game/guard_players.cpp
bool& ReviveMates();
bool& GuardLevel();     // src/game/guard_level.cpp
bool& KeyboardAlone();
bool& FourViews();      // src/game/four_views.cpp
bool& GuardVersus();    // src/game/guard_versus.cpp

std::span<const Mod> Mods() {
    static const Mod kMods[] = {
        {"free_battles", "Modes", "More Free Mode battles", "Gate Captain",
         "Mountain Bandit Campaign, Rogue Fortress and Pirate Attack, the Musou Mode-only battles,\n"
         "in Free Mode's stage list. Takes effect the next time Free Mode starts.",
         &FreeBattles()},
        {"mod_any_warrior", "Modes", "Any officer as Warrior bodyguard", "the PC port",
         "Free Mode, WARRIOR BODYGUARD: pick any officer you have unlocked, in every battle. Without it the\n"
         "list leaves out the officers already on your side and your own, and in the bigger ORIGINAL battles\n"
         "allows only officers who are in that battle. An officer already there then appears twice. Your own\n"
         "officer as bodyguard wears the other colour. Takes effect the next time you pick a bodyguard.",
         &AnyWarrior()},
        {"mod_free_retreat", "Modes", "Free Mode: officers retreat instead of dying", "the PC port",
         "Free Mode always shows a beaten officer's death scene. With this they retreat instead, with their\n"
         "own retreat lines. They are out of the battle all the same. A few battles have scenes of their own\n"
         "for certain officers, which stay as they are, and so does Musou Mode. Takes effect at once.",
         &FreeRetreat()},
        {"mod_guard_players", kMultiplayer, "Extra controllers play the bodyguards", "the PC port",
         "Controllers that play no character steer your bodyguards, up to four people in all. One player: they\n"
         "take your bodyguards in order. Two players: controller 3 has player 1's, controller 4 player 2's.\n"
         "The camera stays the players', so stay near them. Left alone for 5 seconds, a bodyguard fights by\n"
         "itself again. They ride horses, break pots and boxes and pick up items; weapons and items for after\n"
         "the battle go to their player. If they are beaten and no other bodyguard is left, they come back\n"
         "after 30 seconds at the nearest gate. An officer they defeat gets their officer-defeated line.\n"
         "With three or four people, so do players 1 and 2: the battle is lost when everyone is down at once.\n"
         "Unlike other bodyguards, they can defeat the enemy commander. Their Musou attacks stop the battle for\n"
         "a moment, as players 1 and 2's do (\"No pause before a Musou attack\" switches it off for all).\n"
         "Free Mode and Musou Mode: once player 2 has joined at the character select, Start on another\n"
         "controller joins as player 3, then 4. After players 1 and 2 the select comes once more: 1P there is\n"
         "player 3, 2P player 4. After loading a campaign they join with player 2, at the Preparation. The\n"
         "bodyguards saved with your officers stay as they are.\n"
         "Without joining: for two players with a Warrior bodyguard each, set Bodyguards to Xbox.",
         &GuardPlayers()},
        {"mod_revive", kMultiplayer, "... stand next to a fallen teammate to revive them", "the PC port",
         "Two player battles with extra controllers: stay beside a beaten teammate for 2 seconds and they get up\n"
         "there with half their life, safe from hits for a moment. Getting hit starts it over, walking away\n"
         "ends it. Any person can revive any other; bodyguards that play by themselves don't. Someone revived\n"
         "can't be again for a minute (the grey time over them). Coming back at a gate after 30 seconds\n"
         "stays as it is, with full life. Off: only the gate.",
         &ReviveMates()},
        {"mod_guard_level", kMultiplayer, "... players 3 and 4 as strong as players 1 and 2, growth items for all", "the PC port",
         "For officers nobody has built up yet: a Warrior bodyguard with a controller fights the battle with\n"
         "life, Musou, attack and defense at least as high as the better of players 1 and 2 has them, and with\n"
         "a weapon as good (their own, or a borrowed one up to the 3rd). Whoever is stronger stays stronger;\n"
         "players 1 and 2 and the enemies don't change. Not saved.\n"
         "Life, Musou, attack and defense items anyone picks up count for everyone, and are kept with each\n"
         "one's officer after the battle. Takes effect from the next battle.",
         &GuardLevel()},
        {"mod_keyboard_alone", kMultiplayer, "... keyboard plays alone, controllers come after it", "the PC port",
         "With the option above: the keyboard is controller 1 by itself, and the first gamepad is controller 2\n"
         "instead of sharing controller 1 with it. For playing with one gamepad fewer.",
         &KeyboardAlone()},
        {"mod_four_views", kMultiplayer, "... with a screen for each: three or four people in a two player battle", "the PC port",
         "With extra controllers playing the bodyguards: players 1 and 2 have the upper quarters of the screen,\n"
         "their bodyguards the lower ones, each with its own camera (right stick), free to go anywhere. With\n"
         "three people the map has the last quarter. 1P to 4P over the others' heads show who is where.",
         &FourViews()},
        {"mod_guard_versus", kMultiplayer, "... Versus Mode for three or four", "the PC port",
         "With the first option above and three or four controllers: the main menu asks after Versus Mode.\n"
         "Team Battle: players 1 and 3 fight players 2 and 4. A team has lost when both are down (or its\n"
         "commander, on stages with one); nobody comes back.\n"
         "Free-for-All: all four fight each other, the last one standing wins. With Troops, the troops and\n"
         "officers of both sides go for all four players; No Troops takes them off. On Wu Territory Lu Bu\n"
         "fights for whoever took the Imperial Seal last, against everyone else.\n"
         "After players 1 and 2 the character select comes once more: 1P there is player 3, 2P player 4. With\n"
         "three people the AI plays the fourth, player 2 picks who. Off: Versus Mode is for two.",
         &GuardVersus()},
        {"mod_no_player_deadlock", kMultiplayer, "No deadlocks between players", "the PC port",
         "When two players' weapons lock in Versus Mode there is no button mashing: both are pushed\n"
         "back and stagger as after a lost deadlock, and keep their Musou gauge. Deadlocks with CPU\n"
         "officers stay as they are.",
         &g_no_deadlock},
        {"mod_warrior_joint", "Gameplay", "Joint Musou with your Warrior bodyguard", "the PC port",
         "Your gauge pulses green when a joint Musou with your Warrior bodyguard is ready: use your Musou next\n"
         "to them. Normally that takes 100 K.O.s with one player. With this it is also ready, as in the\n"
         "Remaster, when the Warrior fills their own Musou gauge fighting (they start the battle with it empty,\n"
         "like you), once after you pick up an item that fills your Musou gauge, and for as long as an Imperial\n"
         "Seal lasts; both fill the Warrior's gauge too. With two players each has it with their own Warrior\n"
         "(set Bodyguards to Xbox), beside the one you do together: the nearer partner joins.\n"
         "A Warrior played by a person has to press Musou too, and can start it.\n"
         "If they are too far away, down or in the air, you do your normal Musou. Best switched on before the\n"
         "battle.",
         &WarriorJoint()},
        {"mod_musou_pause", "Gameplay", "No pause before a Musou attack", "Michael",
         "The game no longer freezes for a moment when you start a Musou attack on foot, as for the CPU\n"
         "officers. Your rumble and flash stay; the Musou attack's camera move goes with the pause.\n"
         "A joint Musou keeps its pause.",
         &g_musou_pause},
        {"mod_mounted_pickup", "Gameplay", "Pick up items while mounted", "Michael",
         "On a horse you pick up the items you ride over, as in DW4 and DW5 (the rider sits too high\n"
         "for the game's pickup reach). On foot the reach stays as it was.",
         &g_mounted_pickup},
        {"mod_minimap_officers", "Gameplay", "Show all officers on the map", "Michael",
         "On the full-screen map, sub-officers get officer dots instead of troop dots,\n"
         "so officers and sub-officers stand out from the troops. The corner minimap already shows them.",
         &g_minimap_officers},
        {"mod_no_turnlock", "Gameplay", "No turn lock", "Michael",
         "You can turn while your attacks hit enemies, instead of being locked facing the nearest one.\n"
         "Affects everyone, CPU officers included, as the PS2 cheat.",
         &g_no_turnlock},
        {"mod_npc_true_musou", "Gameplay", "True Musou finisher for generic officers", "Michael",
         "Generic officers and troops end their True Musou (at 50 life or less) with its own\n"
         "finisher, the one they use in a joint Musou, instead of the plain one, and the whole True\n"
         "Musou burns, as the playable officers'. The game has the finisher in all eight generic\n"
         "movesets but never links to it. Also for a player playing as an NPC.",
         &g_npc_true_musou},
        {"mod_npc_fifth_hit", "Gameplay", "Top weapons give generic movesets their 5th attack and C5", "the PC port",
         "Generic officer movesets (sword, ruler sword, spear, halberd) have a 5th attack and C5 that only\n"
         "the CPU officers' own weapons unlock, so playing as an NPC with a top weapon gives 3-4 hits. With\n"
         "this a top weapon unlocks them too. They have no 6th attack or C6. CPU officers are unchanged.",
         &g_npc_fifth_hit},
        {"mod_empires_true_musou_timing", "Gameplay", "Empires True Musou finisher timing", "Michael",
         "Generic officers' True Musou and joint Musou finishers (sword, ruler sword, spear, halberd) play\n"
         "each part longer before the next, as the True Musou in DW4 Empires (Michael's Empires tables):\n"
         "a steadier, normal-speed finish. The quick Musou swings before them stay.",
         &g_empires_timing},
        {"mod_loading_game", "Gameplay", "Loading screen minigame (cut content)", "the PC port",
         "The Now Loading screen's unused slot machine pictures as a game: the confirm button stops the three\n"
         "reels one by one. Three matching pictures: COOL!!, two: GOOD!, none: Booo... Press again for another\n"
         "round. The battle waits while you play and starts by itself 3 seconds after loading if you don't;\n"
         "Start or cancel goes to it at once. The pictures are Koei's, the rules are the port's.",
         &LoadingGame()},
        {"mod_horse_sixth", "Gameplay", "Mounted 6th attack and C6 for generic officers", "Michael",
         "With a top weapon, generic officer movesets on a horse get their unused 6th attack and C6 after\n"
         "the 5th, as in DW4 Empires. The animations are DW3's own. CPU officers never carry those\n"
         "weapons, so it only matters when you play as an NPC.",
         &g_horse_sixth},
        {"mod_joint_musou_finisher", "Fixes", "Joint Musou for generic movesets", "the PC port",
         "Fixes the generic movesets' joint Musou. In the troops' sword, ruler sword, spear and halberd the\n"
         "finisher was set to follow itself, so it never started and the spin went on with the gauge empty;\n"
         "now it follows the spin, as the playable officers'. And all eight generic movesets' joint Musou\n"
         "gets the lightning element the playable officers' has. On by default.",
         &g_joint_finisher},
        {"mod_ps2_sound_range", "Fixes", "Distant battle sounds cut off as on the PS2", "the PC port",
         "The Xbox version plays every fight's sounds however far away it is; past a point they no longer\n"
         "get quieter. The PS2 version doesn't play what is further than 4000 from the camera, and with\n"
         "this neither does this one. Your own sounds stay as they are. On by default.",
         &Ps2SoundRange()},
        {"mod_offscreen_sounds", "Fixes", "Quieter battle sounds off screen", "the PC port",
         "Fights out of the picture play quieter, and the further ones not at all. Your own sounds and\n"
         "those of anyone close to you stay as they are, so you still hear an attack from behind.",
         &OffscreenSounds()},
        {"mod_defeat_cry", "Fixes", "Your defeat cry plays to its end", "the PC port",
         "The Xbox version stops every sound as the end of battle music starts, your officer's cry with\n"
         "them. The PS2 version doesn't. With this your officer's voice plays on. On by default.",
         &DefeatCry()},
        {"mod_xl_nanman_escort", "Fixes", "Nanman Campaign escort fix (XL change)", "the PC port",
         "XTREME, The Nanman Campaign as the Yellow Turbans: the Peasants sent to their escape point go\n"
         "there as they do on their final run (the game's own way, through other units' places), instead of\n"
         "waiting at the bridge and wandering back and forth in the middle of the map (as in XL and the\n"
         "Remaster). This changes XL's behaviour. Takes effect at once.",
         &XlEscortFix()},
        {"mod_more_units", "Graphics", "More units drawn at once (22 -> 28)", "Michael",
         "The game draws at most 22 units (soldiers and officers) at a time, 11 per player in split\n"
         "screen; the rest nearby aren't shown. This raises it to 28, 14 per player, as the game already\n"
         "does in one of its own modes. Takes effect from the next battle.",
         &g_more_units},
        {"mod_crowds", "Graphics", "Crowds: up to 48 units drawn at once", "the PC port",
         "As the one above, up to 48 units, 24 per player in split screen. It shows soldiers who are in the\n"
         "battle already; it doesn't add any. Needs a faster processor, and more of them may fight you at\n"
         "once. Takes effect from the next battle.",
         &g_crowds},
        {"mod_no_retreat", "Difficulty", "Officers keep fighting when their commander falls", "Michael",
         "Normally, when a force's commander is defeated, the officers under him retreat. With this they\n"
         "keep fighting. Both armies, as the PS2 cheat. Scripted retreats from the story still happen.",
         &g_no_retreat},
        {"mod_ai_walk", "CPU features", "AI walk on LB", "Michael",
         "Hold the Name/Life button (LB, the Xbox's White) while moving to walk the CPU officers' guarded\n"
         "walk. Name/Life moves to the right stick click. Follows your controller setup and is not\n"
         "written into the save, so turning it off brings the old buttons back.",
         &g_ai_walk},
        {"mod_guard_formation", "CPU features", "Bodyguard formation", "Michael",
         "Your bodyguards move into formation around you, as the CPU officers' guards do, instead of\n"
         "just following behind you.",
         &g_guard_formation},
        {"mod_gates", "CPU features", "Walk through gates", "Michael",
         "On foot you pass the gate entry points as CPU officers can (the walls only players bump into).\n"
         "As the PS2 cheat, it also lifts the game's other player-only bounds, so you can reach places\n"
         "you normally can't. On a horse you are still blocked.",
         &g_gates},
        {"mod_true_musou_camera", "Remaster", "True Musou close-up", "DW3 Remaster",
         "When you start a True Musou (gauge full, life in the red) the camera goes in close on your\n"
         "character while the battle is stopped, then back to where it was, as in the remaster, instead of\n"
         "circling around you. Soldiers in the way aren't shown meanwhile. A joint Musou keeps its own\n"
         "camera, and \"No pause before a Musou attack\" switches this off too. Takes effect at once.",
         &TrueMusouCamera()},
        {"mod_six_secret_teachings", "Remaster", "Six Secret Teachings", "DW3 Remaster",
         "Triples the merit you earn from a battle, as the remaster's Six Secret Teachings. The points\n"
         "screen shows the tripled scores, and your rank and Xbox bodyguards grow from them.",
         &g_six_secret},
        {"mod_guardian_secrets", "Remaster", "Guardian Secrets", "DW3 Remaster",
         "Your bodyguards grow 50% faster, as the remaster's Guardian Secrets. XL's bodyguards (XTREME)\n"
         "gain 50% more experience; the Xbox's own count your merit 1.5 times for their abilities only\n"
         "(your rank is unchanged), so turning it on can give them points at once.",
         &g_guardian},
        {"mod_wo2_nuwa", "Character models", "Nu Wa's Warriors Orochi 2 costume", "the PC port",
         "A third costume for Nu Wa on the character select (press left / right on her once; again for her\n"
         "second colour), with her Warriors Orochi 2 model, colours, portraits, Game Over picture and voices.\n"
         "Needs the Nu Wa add-on pack (mods\\wo2_nuwa beside the exe). Takes effect from the next character select / battle.",
         &Wo2NuWaOn()},
        {"mod_wo2_nuwa_dw5", "Character models", "Nu Wa's WO2 costume: DW5 XL Rapier moveset", "the PC port",
         "With her Warriors Orochi 2 costume, Nu Wa attacks with the Rapier moveset of Dynasty Warriors 5\n"
         "Xtreme Legends (normal and charge attacks, jump attacks, Musou); off, she keeps DW3's moves. Her\n"
         "walking, running and reactions stay DW3's. In the Nu Wa add-on pack. Takes effect from the next\n"
         "battle.",
         &Wo2NuWaDw5On()},
        {"mod_dw2_lubu", "Character models", "Lu Bu's Dynasty Warriors 2 costume", "the PC port",
         "Another costume for Lu Bu on the character select (press left / right on him: after his Tactics\n"
         "outfit when that is unlocked), with his Dynasty Warriors 2 model, colours, face, Game Over picture\n"
         "and his DW2 moveset (his basic moves and attacks). Needs the Lu Bu add-on pack (mods\\dw2_lubu\n"
         "beside the exe). Takes effect from the next character select / battle.",
         &Dw2LuBuOn()},
        {"mod_lingqi", "Character models", "Lu Bu: Lu Ling Qi's costume (Dynasty Tactics 2)", "the PC port",
         "A costume for Lu Bu on the character select (press left / right on him: after his Tactics and\n"
         "Dynasty Warriors 2 outfits, those you have): his daughter Lu Ling Qi, with her Dynasty Tactics 2\n"
         "model, face, key art, Game Over picture and name, and her voice in battle (English, Japanese or\n"
         "Chinese, by the Vocals setting). She fights with his halberd and his moves. Needs the Lu Ling Qi\n"
         "add-on pack (mods\\lingqi beside the exe). Takes effect from the next character select / battle.",
         &LingQiOn(0)},
        {"mod_lingqi_lu_xun", "Character models", "Lu Xun: Lu Ling Qi's costume (Dynasty Tactics 2)", "the PC port",
         "The same Lu Ling Qi as a costume for Lu Xun (press left / right on him on the character select), who\n"
         "fights with twin swords, as she does in Dynasty Tactics 2: his swords and his moves, with her model,\n"
         "face, key art, Game Over picture and name, and her voice in battle. In the same Lu Ling Qi add-on pack\n"
         "(mods\\lingqi beside the exe). Takes effect from the next character select / battle.",
         &LingQiOn(1)},
        {"mod_dongbai", "Character models", "Dong Zhuo: Dong Bai's costumes (Dynasty Warriors 9)", "the PC port",
         "Two costumes for Dong Zhuo on the character select (press left / right on him once, and again for\n"
         "the second): his granddaughter Dong Bai in her purple dress and in her plaid one, with her Dynasty\n"
         "Warriors 9 model, face, key art, Game Over picture and name, and her voice in battle and in his\n"
         "retreat, death and meeting quotes (English, Japanese or Chinese, by the Vocals setting). She fights\n"
         "with his sword and his moves. Needs the Dong Bai add-on pack (mods\\dongbai beside the exe). Takes effect from the next character select / battle.",
         &DongBaiOn()},
        {"mod_guinaifen", "Character models", "Ma Chao: Guinaifen's costume (Honkai: Star Rail)", "the PC port",
         "A costume for Ma Chao on the character select (press left / right on him once): Guinaifen with her\n"
         "Honkai: Star Rail model, face, key art, Game Over picture and name, her staff for all five of his\n"
         "weapons, moves of her own and a firework bomb at the end of the True Musou, and her voice in battle\n"
         "and in his quotes. Needs the Guinaifen add-on pack (mods\\guinaifen beside the exe). Takes effect from\n"
         "the next character select / battle.",
         &GuinaifenOn()},
        {"mod_ziluan", "Character models", "Cao Cao: Ziluan's costume (DW3 Remastered)", "the PC port",
         "A costume for Cao Cao on the character select (press left / right on him once): Ziluan's DW3-style\n"
         "outfit from Dynasty Warriors 3 Complete Edition Remastered, with his face, key art and (when the\n"
         "pack has them) his combat voices. Needs the Ziluan add-on pack (mods\\ziluan beside the exe), made\n"
         "from your own export of the Remaster. Takes effect from the next character select / battle.",
         &ZiluanOn()},
        {"mod_hutao", "Character models", "Zhao Yun: Hu Tao's costume (Genshin Impact)", "the PC port",
         "A costume for Zhao Yun on the character select (press left / right on him once): Hu Tao of Genshin\n"
         "Impact, with her face, key art, Game Over picture and name, and the Staff of Homa in place of the\n"
         "Dragon Spear, Fierce Dragon and War Dragon. Needs the Hu Tao add-on pack (mods\\hutao beside the\n"
         "exe). Takes effect from the next character select / battle.",
         &HuTaoOn()},
        {"mod_hutao_moves", "Character models", "Hu Tao's costume: her own moves", "the PC port",
         "In Hu Tao's costume, moves from Dynasty Warriors 5: Zhao Yun's run and his C1 / C4 as her C2 / C4,\n"
         "Lu Bu's C1 and C3, Jiang Wei's C5 and the end of Ma Chao's True Musou, and Zhao Yun's C6 and\n"
         "Yue Ying's Musou from Dynasty Warriors 4. After her Elemental Skill in Genshin Impact, Guide to\n"
         "Afterlife, her C1's shockwave takes a tenth of her life and gives 10 seconds of Attack x2, fire on\n"
         "her normal and charge attacks and a faster C2. Guard cuts her C2 short; with any Attack x2 on her it\n"
         "can't be blocked. After her Elemental Burst, Spirit Soother, the whirlwind that ends her True Musou\n"
         "gives back 5% of her full life per enemy hit (5 at most), and Boo Tao joins it. In Versus Mode her\n"
         "C1's Attack x2 is only a timer and her fire burns at half the rate. Off, she keeps Zhao Yun's DW3\n"
         "moves. In the Hu Tao add-on pack. Takes effect from the next battle.",
         &HuTaoMovesOn()},
        {"mod_kafka", "Character models", "Zhen Ji: Kafka's costume (Zenless Zone Zero x Honkai: Star Rail)", "the PC port",
         "A costume for Zhen Ji on the character select (press left / right on her once): Kafka, with her\n"
         "face, key art, Game Over picture and name, and her katana in place of the flute: longer reach and\n"
         "a sword's hit sounds. Needs the Kafka add-on pack (mods\\kafka beside the exe). Takes effect\n"
         "from the next character select / battle.",
         &KafkaOn()},
        {"mod_raiden", "Character models", "Guan Yu: Raiden Shogun's costume (Genshin Impact)", "the PC port",
         "A costume for Guan Yu on the character select (press left / right on him once): the Raiden Shogun\n"
         "of Genshin Impact, with her face, key art, Game Over picture and name, and Engulfing Lightning in\n"
         "place of his 3rd, 4th and 5th weapons. Her C1, with the Musou Isshin, is Steel and gives Attack x2\n"
         "for 10 seconds; her C2 gives Defense x2 for 30; either makes all her attacks lightning. C4 and C6\n"
         "are Zhang Liao's, the end of her True Musou is Zhou Tai's from DW5; her stance, run and\n"
         "hit reactions are Ina's from Samurai Warriors 2. Needs the Raiden Shogun add-on pack (mods\\raiden beside\n"
         "the exe). Takes effect from the next character select / battle.",
         &RaidenOn()},
    };
    return kMods;
}

}  // namespace dw3

// [[hook]] at 0x12729, an officer's check whether its commander is defeated (esi = its record; PS2 XL 0x1BB500): with
// the mod it never takes the retreat state 4 for that (on_true 0x12774, the function's end)
bool Dw3NoRetreat(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    return dw3::g_no_retreat;
}

// [[hook]] at 0xDE013, a squad's guard move (eax = the squad, esi = the guard; dl = [[squad + 0x24] + 0x12], 0 for the
// player's squads; PS2 XL 0x184D10): the players' guards take the CPU squads' way, to their formation slots
void Dw3GuardFormation(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::g_guard_formation || (ctx.edx & 0xFF) != 0) return;
    uint32_t leader = ::kernel::R32(ctx.eax);
    if (!leader) return;
    for (uint32_t p = 0; p < 2; p++)
        if (leader == ::kernel::R32(0x5428B8 + p * 0x60 + 0x24)) {
            ctx.edx |= 1;
            return;
        }
}

// [[hook]] at 0x75781, an officer's collision mask (ecx = 2 for a player, 1 for a CPU officer, before | 0x80; PS2 XL
// 0x14CBE0): players on foot get the CPU's, which the gate walls (0x3DF55) and the player-only bounds (0x759E3) let by
void Dw3WalkThroughGates(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::g_gates) ctx.ecx = 1;
}

// [[hook]] at 0x7A1F1, a player's pickup scan for one ground item (edi = the player's record, esi = the item's holder
// word, its position at esi - 0x14; PS2 XL 0x151978): on a horse ([unit + 0x38]) the reach is the PS2 cheat's 190 in
// place of 110 (on_true 0x7A214, the pickup); otherwise the stock test runs
bool Dw3MountedPickup(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::g_mounted_pickup) return false;
    uint32_t u = ::kernel::R32(ctx.edi + 0x24);
    if (!u || !::kernel::R32(u + 0x38)) return false;
    uint32_t p = ctx.esi - 0x14;
    float dx = ::kernel::G<float>(u + 0x160) - ::kernel::G<float>(p);
    float dy = ::kernel::G<float>(u + 0x164) - ::kernel::G<float>(p + 4);
    float dz = ::kernel::G<float>(u + 0x168) - ::kernel::G<float>(p + 8);
    return dx * dx + dy * dy + dz * dz < 190.0f * 190.0f;
}

// [[hook]] at 0x8EC78, the full map's dot for a squad (al = its type [[rec] + 0x12]: 0 officer, 1-5 sub-officers, above
// troops; [esp + 0x1C] = rec; PS2 XL 0x161AC0): types 3-5 get the officer dot too (on_true 0x8EC88 with eax = rec and
// cl = the type, as the officer path has them), not only 0-2
bool Dw3MinimapOfficers(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t type = ctx.eax & 0xFF;
    if (!dw3::g_minimap_officers || type > 5) return false;
    ctx.eax = ::kernel::R32(ctx.esp + 0x1C);
    ctx.ecx = (ctx.ecx & ~0xFFu) | type;
    return true;
}

namespace dw3 {
bool JointWaits(uint32_t unit);   // xl_warrior.cpp
bool MusouStops(uint32_t unit, uint32_t player);   // guard_musou.cpp
bool& MusouPause() { return g_musou_pause; }
}
// [[hook]] at 0x8B5EF and 0x8B641, a player's Musou attack reaching its start frame (motion 0xAD, or 0xA9 / 0xCC after
// its rumble; edi = the player; PS2 XL 0x15CEBC): no freeze flag 1 << (p + 11 / 13) for the scheduler (0x91020), nor
// 0xAD's camera (0xE1EA0), as for a CPU officer (on_true 0x8B803, the join after it). The skipped part also starts the
// joint Musou (0x8B646), whose cut-in needs the freeze: the pause stays when one is ready (JointWaits; ebx = the unit).
// Nobody the AI plays has the pause, a player on autopilot neither (MusouStops; X, 27 Dec 2026)
bool Dw3NoMusouPause(X86Context& ctx, uint8_t* base) {
    (void)base;
    const bool stops = dw3::MusouStops(ctx.ebx, ctx.edi);
    return (dw3::g_musou_pause || !stops) && !dw3::JointWaits(ctx.ebx);
}

// AI walk (PS2 XL 0x29C9D2 / 0x29C9E9 / 0x29CA29, the button tables): a port's buttons give its unit's action word from
// 16 u32 at 0x246A08 + port * 0x40 in the PS2 pad's order (slot 2 R3; held: entry, pressed: entry >> 10). The PS2 cheat
// binds L2 (Name/Life 0x80000) to guard + the unbound walk bit 0x14000, as the CPU's AI sets them (Xbox 0xDD1E3), and
// Name/Life to R3. Here the table is changed only while 0x6EBD0 reads it, so the save's copy keeps the player's own.
namespace dw3 {
namespace {
constexpr uint32_t kButtonTables = 0x246A08, kNameLife = 0x80000, kAiWalkAction = 0x14000, kSlotR3 = 2;
int g_walk_slot = -1;
uint32_t g_walk_table, g_walk_old, g_walk_old_r3;
}  // namespace
}  // namespace dw3

// [[hook]] at 0x6EBE0, a port's buttons into its action word (ebx = the port): the Name/Life button walks, R3 Name/Life
void Dw3AiWalkBegin(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace dw3;
    g_walk_slot = -1;
    if (!g_ai_walk || ctx.ebx > 3) return;
    uint32_t t = kButtonTables + ctx.ebx * 0x40;
    for (uint32_t s = 0; s < 16; s++)
        if (s != kSlotR3 && ::kernel::R32(t + s * 4) == kNameLife) {
            g_walk_slot = int(s);
            break;
        }
    if (g_walk_slot < 0) return;
    g_walk_table = t;
    g_walk_old = ::kernel::R32(t + uint32_t(g_walk_slot) * 4);
    g_walk_old_r3 = ::kernel::R32(t + kSlotR3 * 4);
    ::kernel::W32(t + uint32_t(g_walk_slot) * 4, kAiWalkAction);
    ::kernel::W32(t + kSlotR3 * 4, g_walk_old_r3 | kNameLife);
}

// [[hook]] at 0x6EC65, the action word made (edi): the port's table back as it was
void Dw3AiWalkEnd(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    using namespace dw3;
    if (g_walk_slot < 0) return;
    ::kernel::W32(g_walk_table + uint32_t(g_walk_slot) * 4, g_walk_old);
    ::kernel::W32(g_walk_table + kSlotR3 * 4, g_walk_old_r3);
    g_walk_slot = -1;
}

namespace dw3 {
uint32_t GuardNpc(uint32_t p);   // guard_npc.cpp: the NPC player p's Warrior bodyguard is, 0 none
uint32_t GuardRow(uint32_t unit);
namespace {
bool GuardIsNpc(uint32_t unit) {
    const uint32_t row = GuardRow(unit);
    return row != ~0u && row >= 0x29;   // (below: the playable officers)
}
// a player unit (players at 0x5428B8 + p * 0x60, unit at + 0x24)
// which player a unit is, or -1
int PlayerOf(uint32_t unit) {
    for (uint32_t p = 0; p < 2; p++)
        if (unit && unit == ::kernel::R32(0x5428B8 + p * 0x60 + 0x24)) return int(p);
    return -1;
}
}  // namespace
}  // namespace dw3

// [[hook]] at 0x69B59, a unit's moveset variation mask made ([esp + 0xC]; esi = the unit; PS2 XL 0x143498 / 0x14349C):
// with an NPC moveset a player gets 0x400000, the player variation; the CPU officers' 0x200000 or the troops'
// 0x100000 in its place
void Dw3NpcMotion(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace dw3;
    if (g_npc_motion != 1 && g_npc_motion != 2) return;
    uint32_t slot = ctx.esp + 0xC;
    int p = PlayerOf(ctx.esi);
    if (::kernel::R32(slot) != 0x400000 || !(p < 0 ? GuardIsNpc(ctx.esi) : g_npc_on[p])) return;
    ::kernel::W32(slot, g_npc_motion == 1 ? 0x200000u : 0x100000u);
}

// [[hook]] at 0x130F5, a player squad leader's weapon model (ecx; ebx = the squad record, [[ebx] + 0xA] its character;
// PS2 XL 0x1BDD70): for an NPC (its character row's weapon, 0x238778 + id * 15 + 0xD, is 0xFF) the CPU's weapon for
// its moveset (0xFF to 0x11AB0) in place of the one picked in preparation
void Dw3NpcWeapon(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace dw3;
    if (!(g_npc_on[0] || g_npc_on[1]) || !g_npc_weapon) return;
    uint32_t id = ::kernel::G<uint16_t>(::kernel::R32(ctx.ebx) + 0xA);
    if (::kernel::G<uint8_t>(0x238785 + id * 15) == 0xFF) ctx.ecx = 0xFF;
}

namespace dw3 {
namespace {
// a player's NPC, or 0: off, or an empty officer row
uint32_t NpcId(uint32_t player) {
    if (player > 1) return 0;
    uint32_t id = g_npc_char[player];
    if (!g_npc_on[player] || id < 0x29 || id > 0x194 || !::kernel::G<uint8_t>(0x238778 + id * 15)) return 0;
    return id;
}
}  // namespace
}  // namespace dw3

// A battle load gives each player its officer record (0x41710, ebp = the player, edx = ebp * 0x78, player info at
// 0x4117B8 + edx, its character at +0x58): it looks for the character's own record in the stage's roster
// (0x394738 + stage * 0x1FE0, 0xFF of 0x20 bytes, officer at +0xA) and the player takes it over, else a player slot.
// With an NPC (PS2 XL 0x10FFB0 / 0x110008 / 0x1100E0) player 1 takes over the NPC's record, his role on the stage, and
// the unit is built from his officer row (0x238778 + id * 15). Player 2 likewise; when both pick the same NPC, player 1
// takes his record and player 2 a player slot.

// [[hook]] at 0x4173D, the roster search's key (esi): the player's NPC
void Dw3NpcCharFind(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t id = dw3::NpcId(ctx.ebp);
    if (!id || (ctx.ebp == 1 && id == dw3::NpcId(0))) return;
    ctx.esi = id;
}

// [[hook]] at 0x41770, no record found: the player slot from the troop table (0x238200 + esi) by the player's own
// character, as the table has rows only for the playable ones
void Dw3NpcCharSlot(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::NpcId(ctx.ebp)) ctx.esi = ::kernel::R32(0x411810 + ctx.edx);
}

// [[hook]] at 0x4181B, cx = the character about to go to the record's +0xA: the NPC (for a player slot; a taken-over
// record has it already)
void Dw3NpcCharRecord(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (uint32_t id = dw3::NpcId(ctx.ebp)) ctx.ecx = (ctx.ecx & 0xFFFF0000u) | id;
}

// [[hook]] at 0x13226, a player squad leader's colour (eax = the player; [esp + 0x18] too): the player's costume (0 or 1,
// 0x41182E + p * 0x78) in +0x253; player 1 as an NPC keeps his officer row's own (byte 3, set at 0x12E55) (on_true
// 0x13662, after it)
bool Dw3NpcColour(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t id = dw3::NpcId(ctx.eax);
    return id && ::kernel::G<uint16_t>(::kernel::R32(ctx.ebx) + 0xA) == id;
}

// [[hook]] at 0x695A7, a unit's shout (esi = the unit, al = its class, 0 a player; PS2 XL 0x1444EC / 0x144860): a player
// as an NPC takes the CPU's way, the voice of its model type (0x21B138)
void Dw3NpcCpuVoice(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace dw3;
    if (!g_npc_voice || (ctx.eax & 0xFF) != 0) return;
    int p = PlayerOf(ctx.esi);
    if (p >= 0 && NpcId(uint32_t(p))) ctx.eax = (ctx.eax & ~0xFFu) | 1;
}

// ---- the DW3 remaster's Six Secret Teachings and Guardian Secrets ----
namespace dw3 {
bool ModGuardianSecrets() { return g_guardian; }
}

// [[hook]] at 0x71960, a battle starting: its merit not tripled yet
void Dw3ModBattleStart(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    dw3::g_merit_done = false;
}

// [[hook]] at 0xB3B40 (the points screen, Musou and Free) and 0xB4880 (the results, every mode), entries: Six Secret
// Teachings triples each player's four merit scores of the battle (player info 0x4117B8 + p * 0x78, + 0x34..+ 0x40,
// which 0x869F0 sums into the battle's merit), once a battle
void Dw3ModMeritTriple(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    if (!dw3::g_six_secret || dw3::g_merit_done) return;
    dw3::g_merit_done = true;
    for (uint32_t p = 0; p < 2; p++)
        for (uint32_t f = 0x34; f <= 0x40; f += 4) {
            uint32_t a = 0x4117B8 + p * 0x78 + f;
            int32_t v = int32_t(::kernel::R32(a));
            if (v > 0) ::kernel::W32(a, uint32_t(std::min<int64_t>(int64_t(v) * 3, 99999)));
        }
    LOGI("mods: Six Secret Teachings: the battle's merit tripled");
}

namespace dw3::xlbg {
bool On();
}

// [[hook]] at 0x863E7, the Xbox's bodyguard growth (0x86190) about to turn the total merit (ebp) into ability points
// (merit / 3000): Guardian Secrets counts it 1.5 times (the rank above it already used the real merit)
void Dw3ModGuardianMerit(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::g_guardian || dw3::xlbg::On()) return;
    ctx.ebp = uint32_t(int64_t(int32_t(ctx.ebp)) * 3 / 2);
}

// [[hook]] at 0x159F2, a hit: the attacker (ebx) records the nearest enemy hit within 45 degrees in front of it
// (+0x1D4 the distance, +0x1D8 the direction), which 0x6CCC0 turns it to and holds it facing (PS2 XL 0x103518): no
// record, so attackers turn freely (on_true 0x15A22, the "not in front" path; the x87 stack holds only the angle there)
bool Dw3NoTurnlock(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    return dw3::g_no_turnlock;
}

// [[hook]] at 0x15E4A, two attacks (of the units edi and esi) met and lock their weapons: 0x6D for both, which ends after some
// button mashing in 0x6E for who won, 0x6F for the other, or for both. Between two players both take 0x6F at once, set as the
// game sets it for the weaker attack at 0x15D0A; no button shortens it. Their Musou
// gauges stay (a lost or drawn deadlock empties one, +0x232 at 0x6BB8E). on_true 0x15FCE, which returns [esp + 0x18]: 1, they met
namespace {
bool PlayersFighter(uint32_t unit) {
    for (uint32_t p = 0; p < 2; p++)
        if (unit == ::kernel::R32(0x411808 + 0x78 * p)) return true;
    // Versus Mode has bodyguards only as players 3 and 4
    return ::kernel::G<uint16_t>(0x411928) == 9 && ::kernel::G<uint8_t>(unit + 0x242) == 1 &&
           uint8_t(::kernel::G<uint8_t>(unit + 0x248) - 0x48) < 2;
}
}  // namespace
bool Dw3NoPlayerDeadlock(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t units[] = {ctx.edi, ctx.esi};
    if (!dw3::g_no_deadlock || !PlayersFighter(units[0]) || !PlayersFighter(units[1])) return false;
    const X86Context saved = ctx;
    for (uint32_t u : units) {
        ::kernel::CallGuest(ctx, 0x6BDB0, {u});
        ::kernel::CallGuest(ctx, 0x69920, {0, 0x6F, u});
    }
    ctx = saved;
    ::kernel::W32(ctx.esp + 0x18, 1);
    LOGI("mods: two players' weapons met: both stagger, no deadlock");
    return true;
}

// [[hook]] at 0x69BD9, a unit's command loop (esi = the unit, ebp = its moveset's command table, 32-byte entries:
// +0 the input, -4 Musou released; +4 flags, 0x02000000 fire; +8 the motion it follows): the generic movesets (0x10-0x17,
// 0x23C6B8) have the True Musou finisher (entries 0x1A-0x1E, 0xB0..) unreached and the plain one (0x1F) following the
// True Musou loop (0xAE / 0xAF). Relinked as the player's: 0x1A on release after it, 0x1F never, and fire on all of
// the True Musou (0x17 start 0xAD, 0x18 / 0x19 loop, 0x1A-0x1F finisher; the plain Musou, 0x13-0x16, stays). The tables
// are loaded per battle and shared per moveset; put back when the mod is off. (Michael's DW4XL patch, same offsets.)
namespace dw3 {
namespace {
// Generic officer movesets (0x11 sword, 0x12 ruler sword, 0x15 spear, 0x17 halberd): their 4th / 5th attack and C5
// entries carry flag 0x4000, allowed when the unit's weapon bits ([unit + 0x280], from the weapon record 0x266E10 + id *
// 0x38) have 0x2000000, the CPU officers' weapons; 0x8000 allows them for 0x4000000, the playable top weapons (0x69CBF).
// The entries with 0x4000 alone get 0x8000 too (entry 4 has both already except in 0x11); taken back when off.
void FifthHit(uint32_t table, uint8_t id) {
    if (OwnTable(table)) return;  // a playable clone's, not generic
    if (id != 0x11 && id != 0x12 && id != 0x15 && id != 0x17) return;
    constexpr uint32_t kEntries[] = {4, 5, 0xC, 0xD, 0x51, 0x52, 0x57, 0x58};
    uint32_t probe = ::kernel::R32(table + 5 * 0x20 + 4);
    if ((probe & 0x4000) == 0) return;  // not this table's shape
    bool on = (probe & 0x8000) != 0;
    if (on == g_npc_fifth_hit) return;
    for (uint32_t e : kEntries) {
        if (e == 4 && id != 0x11) continue;
        uint32_t f = table + e * 0x20 + 4, v = ::kernel::R32(f);
        if ((v & 0x4000) == 0) continue;
        ::kernel::W32(f, g_npc_fifth_hit ? v | 0x8000u : v & ~0x8000u);
    }
}
}  // namespace
}  // namespace dw3

namespace dw3 {
namespace {
// From Michael's DW4 Empires tables of the four generic officer movesets (notes\mods_work\empires_atk.md; DW4E's
// entries are DW3's with +0xF dropped and the flags renumbered, +0..+0xE the same). Each change is applied when the
// bytes are DW3's and undone when they are Empires', so the tables are only touched in the shape both know.
struct Timing {
    uint16_t at;
    uint8_t hit, end, hit_e, end_e;  // +0xC the hit window's start, +0xD the frame the part ends (flag 0x01000000)
};
struct Link {
    uint16_t at;
    uint32_t input, flags;
    uint8_t from;
    uint32_t input_e, flags_e;  // the L3 gate 0x8000 added: a top weapon
    uint8_t from_e;             // after C3 (0xC3) on horseback
};
struct Empires {
    uint8_t id;
    Timing timing[5];  // the True Musou finisher chain, entries 0x1A-0x1E (0xB0-0xB4)
    Link horse[2];     // entry 0x2E (0xC4) the mounted 6th attack, 0x35 (0xCB) the mounted C6
};
constexpr Empires kEmpires[] = {
    {0x11, {{0x34C, 0x0C, 0x11, 0x08, 0x1A}, {0x36C, 0x0E, 0x18, 0x03, 0x1C}, {0x38C, 0x0D, 0x0F, 0x03, 0x20}, {0x3AC, 0x22, 0x2C, 0x17, 0x32}, {0x3CC, 0x0E, 0x18, 0x08, 0x1A}},
     {{0x5C0, 0, 0x00709C00, 0x00, 1, 0x00709C00, 0xC3}, {0x6A0, 0, 0x00709C01, 0x00, 2, 0x00709C01, 0xC3}}},
    {0x12, {{0x34C, 0x0B, 0x17, 0x03, 0x1A}, {0x36C, 0x0A, 0x13, 0x03, 0x16}, {0x38C, 0x0E, 0x14, 0x08, 0x18}, {0x3AC, 0x14, 0x1A, 0x05, 0x24}, {0x3CC, 0x0B, 0x17, 0x0A, 0x1A}},
     {{0x5C0, 1, 0x00701C00, 0x00, 1, 0x00709C00, 0xC3}, {0x6A0, 2, 0x00701C01, 0x00, 2, 0x00709C01, 0xC3}}},
    {0x15, {{0x34C, 0x0D, 0x13, 0x03, 0x18}, {0x36C, 0x0C, 0x12, 0x03, 0x18}, {0x38C, 0x07, 0x16, 0x03, 0x1A}, {0x3AC, 0x12, 0x16, 0x03, 0x1E}, {0x3CC, 0x0C, 0x12, 0x0A, 0x1A}},
     {{0x5C0, 1, 0x00700C00, 0x00, 1, 0x00708C00, 0xC3}, {0x6A0, 2, 0x00700C01, 0x00, 2, 0x00708C01, 0xC3}}},
    {0x17, {{0x34C, 0x0B, 0x13, 0x03, 0x19}, {0x36C, 0x13, 0x1E, 0x0E, 0x26}, {0x38C, 0x14, 0x1F, 0x10, 0x26}, {0x3AC, 0x12, 0x16, 0x0C, 0x24}, {0x3CC, 0x13, 0x1E, 0x0C, 0x28}},
     {{0x5C0, 1, 0x00700C00, 0x00, 1, 0x00708C00, 0xC3}, {0x6A0, 2, 0x00700C01, 0x00, 2, 0x00708C01, 0xC3}}},
};

void EmpiresPatch(uint32_t table, uint8_t id) {
    if (OwnTable(table)) return;
    const Empires* m = nullptr;
    for (const Empires& e : kEmpires)
        if (e.id == id) m = &e;
    if (!m) return;
    // the True Musou finisher (0x1A-0x1E), and the joint Musou's (0x22-0x26, +0x100) which plays the same animations
    // with the same timing; Empires retimed only the former, applied to both
    for (uint32_t joint = 0; joint <= 0x100; joint += 0x100)
    for (const Timing& t : m->timing) {
        uint8_t &hit = ::kernel::G<uint8_t>(table + t.at + joint), &end = ::kernel::G<uint8_t>(table + t.at + joint + 1);
        if (g_empires_timing && hit == t.hit && end == t.end) {
            hit = t.hit_e;
            end = t.end_e;
        } else if (!g_empires_timing && hit == t.hit_e && end == t.end_e) {
            hit = t.hit;
            end = t.end;
        }
    }
    for (const Link& l : m->horse) {
        uint32_t in = ::kernel::R32(table + l.at), fl = ::kernel::R32(table + l.at + 4);
        uint8_t& from = ::kernel::G<uint8_t>(table + l.at + 8);
        if (g_horse_sixth && in == l.input && fl == l.flags && from == l.from) {
            ::kernel::W32(table + l.at, l.input_e);
            ::kernel::W32(table + l.at + 4, l.flags_e);
            from = l.from_e;
        } else if (!g_horse_sixth && in == l.input_e && fl == l.flags_e && from == l.from_e) {
            ::kernel::W32(table + l.at, l.input);
            ::kernel::W32(table + l.at + 4, l.flags);
            from = l.from;
        }
    }
}
}  // namespace
}  // namespace dw3

namespace dw3 {
namespace {
// The joint Musou: start 0xB6 (entry 0x20), spin 0xB7 (0x21; its state, file +8, chains to 0xB6 or to itself), and the
// finisher 0xB8 (entry 0x22: on release / the gauge empty, after the spin). In the troops' sword (0x10), the ruler sword
// (0x12), the spear (0x15) and the halberd (0x17) entry 0x22 follows 0xB8, itself, so it never starts and the spin
// never ends; the playables' and the other generic movesets' follow the spin. Set to 0xB7, put back when off.
// The playables' joint Musou entries (0x20-0x27) all carry 0x04000000, its lightning (as 0x02000000 is the True
// Musou's fire); no generic moveset's do. Added to all eight generic movesets (0x10-0x17), cleared when off.
void JointFinisher(uint32_t table, uint8_t id) {
    if (OwnTable(table)) return;
    uint32_t e = table + 0x22 * 0x20;
    if (::kernel::R32(e) != 0xFFFFFFFCu) return;  // not the joint finisher's shape
    if (id == 0x10 || id == 0x12 || id == 0x15 || id == 0x17) {
        uint8_t& from = ::kernel::G<uint8_t>(e + 8);
        if (g_joint_finisher && from == 0xB8) from = 0xB7;
        else if (!g_joint_finisher && from == 0xB7) from = 0xB8;
    }
    constexpr uint32_t kLightning = 0x04000000;
    bool lit = (::kernel::R32(table + 0x20 * 0x20 + 4) & kLightning) != 0;
    if (lit == g_joint_finisher) return;
    for (uint32_t i = 0x20; i <= 0x27; i++) {
        uint32_t f = table + i * 0x20 + 4;
        ::kernel::W32(f, g_joint_finisher ? ::kernel::R32(f) | kLightning : ::kernel::R32(f) & ~kLightning);
    }
}
}  // namespace
}  // namespace dw3

void Dw3NpcTrueMusou(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint8_t id = ::kernel::G<uint8_t>(ctx.esi + 0x254);
    if (id < 0x10 || id > 0x17 || !ctx.ebp) return;
    dw3::FifthHit(ctx.ebp, id);
    dw3::EmpiresPatch(ctx.ebp, id);
    dw3::JointFinisher(ctx.ebp, id);
    uint32_t a = ctx.ebp + 0x1A * 0x20, b = ctx.ebp + 0x1F * 0x20;
    if (::kernel::R32(b) != 0xFFFFFFFCu || (::kernel::R32(a + 4) & 0x01000908u) != 0x01000908u) return;  // not generic
    uint8_t fa = ::kernel::G<uint8_t>(a + 8), fb = ::kernel::G<uint8_t>(b + 8);
    constexpr uint32_t kFire = 0x02000000;
    if (dw3::g_npc_true_musou) {
        if (::kernel::R32(a) != 0 || fa != 0 || (fb != 0xAE && fb != 0xAF)) return;  // done already
        ::kernel::W32(a, 0xFFFFFFFCu);
        ::kernel::G<uint8_t>(a + 8) = fb;
        ::kernel::G<uint8_t>(b + 8) = 0xFF;
        for (uint32_t e = 0x17; e <= 0x1F; e++) {  // the True Musou: start, loop, finisher
            uint32_t f = ctx.ebp + e * 0x20 + 4;
            ::kernel::W32(f, ::kernel::R32(f) | kFire);
        }
    } else if (::kernel::R32(a) == 0xFFFFFFFCu && (fa == 0xAE || fa == 0xAF) && fb == 0xFF) {
        ::kernel::W32(a, 0);
        ::kernel::G<uint8_t>(b + 8) = fa;
        ::kernel::G<uint8_t>(a + 8) = 0;
        for (uint32_t e = 0x17; e <= 0x1F; e++) {  // the True Musou: start, loop, finisher
            uint32_t f = ctx.ebp + e * 0x20 + 4;
            ::kernel::W32(f, ::kernel::R32(f) & ~kFire);
        }
    }
}

// ---- Play as NPCs: a top weapon gives the closest playable moveset ----
// Playable "clones" run on the generic movesets with their own tables on top (model types < 0x29, 0x21B138 + type *
// 0x120: their own state / command files and animation banks: 6 attacks, C6, their Musou). The battle load builds a
// slot for each model type in its list 0x3946F0 (bytes, 0x39 ends it, at most 0x1A; slot 0x3AF770 + k * 0x90, +0x14 the
// state table, +0x18 the command table), and 0x45690 gives a unit with a type < 0x29 that slot's tables.
namespace dw3 {
namespace {
constexpr uint32_t kModelList = 0x3946F0, kModelListEnd = 0x39, kModelListMax = 0x1A;

// the closest clone for an NPC's moveset (its officer row's byte 4) and the motion variation, or 0xFF: none
uint8_t CloneFor(uint32_t npc) {
    uint8_t moveset = ::kernel::G<uint8_t>(0x238778 + npc * 15 + 4);
    bool player = g_npc_motion == 0, troop = g_npc_motion == 2;
    switch (moveset) {
        case 0x15: return player ? 0x1A : 0x13;  // spear: Jiang Wei / Ma Chao
        case 0x17: return player ? 0x18 : 0x16;  // halberd: Lu Meng / Zhang Liao
        case 0x11: return player ? 0x19 : 0x14;  // sword: Gan Ning / Huang Zhong
        case 0x12: return player ? 0x0F : troop ? 0x12 : 0x0E;  // ruler sword: Sun Jian / Yuan Shao / Liu Bei
        default: return 0xFF;  // the troops' movesets (0x10, 0x13, 0x14, 0x16) keep their own
    }
}

int ModelIndex(uint8_t type) {
    for (uint32_t k = 0; k < kModelListMax; k++) {
        uint8_t t = ::kernel::G<uint8_t>(kModelList + k);
        if (t == kModelListEnd) return -1;
        if (t == type) return int(k);
    }
    return -1;
}
}  // namespace
}  // namespace dw3

// With a costume's moves in the officer's files (Ma Chao's) the NPC keeps the officer's own (X, 1 Jan 2027): his
// stock action table and attack records, read beside the costume's. The clips stay the costume's bank's, which has the stock
// ones first and its own after them. (In a mirror match the type's first slot is the stock one anyway.) A costume with moves
// for another officer of CloneFor's needs its own line in StockFile.
namespace dw3 {
bool GuinaifenStockFile(uint32_t file, uint32_t entry[3]);   // src/game/guinaifen.cpp
uint32_t GuardBankOf(uint32_t slot);                         // src/game/guard_body.cpp
namespace {
constexpr uint32_t kModelRow = 0x21B140, kModelRowSize = 0x120, kFileEntries = 0x22F740, kStockSize = 0x2000, kStockAttacks = 0x1000;
struct StockMoves {
    uint8_t type = 0xFF;          // 0xFF: none
    uint32_t at = 0, rows = 0;    // our memory: the action table, the attack records kStockAttacks on; rows still without clips
} g_stock_moves[4];

bool StockFile(uint32_t file, uint32_t entry[3]) { return GuinaifenStockFile(file, entry); }

bool ReadStock(X86Context& ctx, const uint32_t entry[3], uint32_t to, uint32_t most) {
    // straight from the archive, past the game's copies on Z:, which it keeps by file (the costume's now)
    return entry[2] && entry[1] * 2048 >= entry[2] && entry[1] * 2048 <= most && ::kernel::CallGuest(ctx, 0x32050, {to, entry[1], entry[0]}) != 0;
}
// a battle about to load: the stock tables of model type `type`, if a costume's are in their place
void StockMovesLoad(X86Context& ctx, uint8_t type) {
    const uint32_t row = kModelRow + type * kModelRowSize, act = ::kernel::G<uint16_t>(row + 0xC), atk = ::kernel::G<uint16_t>(row + 0xE);
    uint32_t a[3], k[3];
    const bool acts = StockFile(act, a), attacks = StockFile(atk, k);
    if (!acts && !attacks) return;
    for (const StockMoves& s : g_stock_moves)
        if (s.type == type) return;
    for (StockMoves& s : g_stock_moves) {
        if (s.type != 0xFF) continue;
        if (!s.at) {
            uint32_t at = 0, size = kStockSize;
            if (mem::AllocateVirtual(at, size, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */) != 0 || !at) break;
            s.at = at;
        }
        for (int i = 0; i < 3; i++) {   // one of the two still his own
            if (!acts) a[i] = ::kernel::R32(kFileEntries + 16 * act + 4 * i);
            if (!attacks) k[i] = ::kernel::R32(kFileEntries + 16 * atk + 4 * i);
        }
        if (!ReadStock(ctx, a, s.at, kStockAttacks) || !ReadStock(ctx, k, s.at + kStockAttacks, kStockSize - kStockAttacks)) break;
        s.type = type, s.rows = a[2] / 16;
        LOGI("mods: model type 0x%X has a costume's moves in this battle: the NPCs with his moveset get his own (files %u, %u)", type, act, atk);
        return;
    }
    LOGW("mods: model type 0x%X's own moves not loaded, his NPCs have the costume's", type);
}
// ... for a unit, the model slot k: the action table's rows get their clips once, as the slot's own did (0x449FB)
const StockMoves* StockMovesFor(X86Context& ctx, uint8_t type, uint32_t slot) {
    for (StockMoves& s : g_stock_moves) {
        if (s.type != type) continue;
        if (s.rows) {
            const uint32_t set = ::kernel::CallGuest(ctx, 0x45210, {::kernel::G<uint8_t>(0x23877C + type * 15u)});
            const uint32_t bank = ::kernel::R32(0x3B0610 + set * 16 + 4), b = ::kernel::R32(slot + 0x10);
            if (!bank) return nullptr;
            ::kernel::CallGuest(ctx, 0x44330, {bank, s.at, s.rows, ::kernel::R32(slot + 0xC), b ? b : GuardBankOf(slot)});
            s.rows = 0;
        }
        return &s;
    }
    return nullptr;
}
}  // namespace
}  // namespace dw3

// [[hook]] at 0x45F7F, a battle load about to load its models (0x44670 / 0x44960 with the list 0x3946F0): each NPC
// player's clone added to the list, so its tables get built (skipped when the list is full)
void Dw3NpcCloneLoad(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace dw3;
    std::fill(std::begin(g_clone_table), std::end(g_clone_table), 0u);
    for (StockMoves& s : g_stock_moves) s.type = 0xFF, s.rows = 0;
    if (!g_npc_clone) return;
    const X86Context saved = ctx;
    for (uint32_t p = 0; p < 4; p++) {
        const uint32_t npc = p < 2 ? NpcId(p) : GuardNpc(p - 2);
        if (const uint8_t type = npc ? CloneFor(npc) : 0xFF; type != 0xFF) StockMovesLoad(ctx, type);
    }
    ctx = saved;
    for (uint32_t p = 0; p < 4; p++) {
        uint32_t npc = p < 2 ? NpcId(p) : GuardNpc(p - 2);
        uint8_t type = npc ? CloneFor(npc) : 0xFF;
        if (type == 0xFF || ModelIndex(type) >= 0) continue;
        uint32_t n = 0;
        while (n < kModelListMax && ::kernel::G<uint8_t>(kModelList + n) != kModelListEnd) n++;
        if (n + 1 >= kModelListMax) {
            LOGI("mods: no room in the battle's model list for player %u's playable moveset", p + 1);
            continue;
        }
        ::kernel::G<uint8_t>(kModelList + n) = type;
        ::kernel::G<uint8_t>(kModelList + n + 1) = kModelListEnd;
    }
}

namespace dw3 {
namespace {
void TakeClone(X86Context& ctx, uint32_t p, uint32_t u, uint32_t npc) {
    if (!npc || !u || !(::kernel::R32(u + 0x280) & 0x4000000)) return;
    if (::kernel::G<uint8_t>(u + 0x254) != ::kernel::G<uint8_t>(0x238778 + npc * 15 + 4)) return;  // not the NPC
    uint8_t type = CloneFor(npc);
    int k = type == 0xFF ? -1 : ModelIndex(type);
    if (k < 0) return;
    uint32_t slot = 0x3AF770 + uint32_t(k) * 0x90, state = ::kernel::R32(slot + 0x14), cmd = ::kernel::R32(slot + 0x18);
    if (!state || !cmd) return;
    const X86Context saved = ctx;
    const StockMoves* const own = StockMovesFor(ctx, type, slot);
    ctx = saved;
    if (own) state = own->at, cmd = own->at + kStockAttacks;
    ::kernel::W32(u + 0x20, state);
    ::kernel::W32(u + 0x28, cmd);
    ::kernel::W32(u + 0x24, state + uint32_t(int32_t(::kernel::G<int16_t>(u + 0x3C)) * 16));
    g_clone_table[p] = cmd;
    LOGI("mods: player %u plays as NPC 0x%X with model type 0x%X's moveset%s", p + 1, npc, type, own ? ", his own, not the costume's" : "");
}
}  // namespace
// the model type whose moveset an NPC gets with a top weapon, 0xFF none (guard_body.cpp)
uint32_t NpcCloneType(uint32_t npc) { return g_npc_clone ? CloneFor(npc) : 0xFF; }
// the officer whose victory pose and camera an NPC has as player 3 or 4 (four_views.cpp): the one whose moves it may have, with
// any weapon; the troops' like the officers' with their kind of weapon
uint32_t NpcPoseType(uint32_t npc) {
    if (const uint8_t type = CloneFor(npc); type != 0xFF) return type;
    switch (::kernel::G<uint8_t>(0x238778 + npc * 15 + 4)) {
        case 0x14: return 0x13;              // spear: Ma Chao
        case 0x16: return 0x16;              // halberd: Zhang Liao
        case 0x0E: case 0x0F: return 0x14;   // bow, crossbow: Huang Zhong
        default: return 0x19;                // sword: Gan Ning
    }
}
// player p's Warrior bodyguard likewise (guard_npc.cpp)
void NpcGuardMoves(X86Context& ctx, uint32_t p, uint32_t unit, uint32_t npc) {
    if (g_npc_clone) TakeClone(ctx, p + 2, unit, npc);
}
}  // namespace dw3

// [[hook]] at 0x13158, a player squad leader set up (esi = the unit, edi = player * 0x78), its weapon's bits just put in
// [unit + 0x280] (0xE77F0): with a top weapon (0x4000000, 6 attacks) an NPC player gets the clone's tables, as 0x45690
// gives a playable officer his
void Dw3NpcCloneUnit(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace dw3;
    if (!g_npc_clone || ctx.edi % 0x78 != 0 || ctx.edi / 0x78 > 1) return;
    TakeClone(ctx, ctx.edi / 0x78, ctx.esi, NpcId(ctx.edi / 0x78));
}

// Draw distance (Michael's PS2 cheats; notes\mods_work\draw_distance.md). Each view (P1 / P2's split-screen view, stride
// 0x1C) has a fog start 0x5A0BB8 and end 0x5A0BBC, the draw distance, which the battle's frame (0xE9D5F-0xE9EC7) moves
// 5 a frame toward the map's (0x2682AC / 0x2682B0 + row * 0x60; 2500 / 3000 in split screen). [[hook]] at 0xE9EC9,
// after both stores, esi + 0x10 = the view: Medium 10000 / 11000, Highest 19000 / 20000, every map and both views (the
// PS2 cheat's Highest kept 11000 on maps 12, 20, 21 and in split screen; the user wanted it everywhere).
void Dw3DrawDistance(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::g_draw_distance != 1 && dw3::g_draw_distance != 2) return;
    uint32_t v = ::kernel::G<uint8_t>(ctx.esi + 0x10);
    if (v > 1) return;
    uint32_t at = 0x5A0BB8 + v * 0x1C;
    bool high = dw3::g_draw_distance == 2;
    ::kernel::W32(at, high ? 0x46947000u : 0x461C4000u);      // 19000 / 10000
    ::kernel::W32(at + 4, high ? 0x469C4000u : 0x462BE000u);  // 20000 / 11000
}

// The terrain's cell list (0xCD590) lives in a 16 KB buffer 0x590E08-0x594E08: two row spans of (width + 2) * 16 bytes,
// then a 32-byte record per cell in view (0xCD150), unchecked; the visible-object count 0x594E08 follows. The view's
// cell rectangle (0x58C0B8 x min, 0x58C0BC x max, 0x58C0C0 z min, 0x58C0C4 z max; 0xCE43E) is clamped below the grid's
// size but not at 0: with the draw distance mod's 20000 a cutscene camera's view gave x min far below 0 (537 cells wide),
// the spans ran past the buffer and the count became a pointer (crash in 0xCDE20). Both checks are no-ops at the game's
// own distances.
// [[hook]] at 0xCE4F7, after the upper clamps; edx = x min, read next
void Dw3CellRectClamp(X86Context& ctx, uint8_t* base) {
    (void)base;
    int32_t x0 = int32_t(::kernel::R32(0x58C0B8)), x1 = int32_t(::kernel::R32(0x58C0BC));
    int32_t z0 = int32_t(::kernel::R32(0x58C0C0)), z1 = int32_t(::kernel::R32(0x58C0C4));
    if (x0 < 0) x0 = 0;
    if (z0 < 0) z0 = 0;
    if (x1 < x0) x1 = x0;
    if (z1 < z0) z1 = z0;
    ::kernel::W32(0x58C0B8, uint32_t(x0));
    ::kernel::W32(0x58C0BC, uint32_t(x1));
    ::kernel::W32(0x58C0C0, uint32_t(z0));
    ::kernel::W32(0x58C0C4, uint32_t(z1));
    ctx.edx = uint32_t(x0);
}
// A record is a run of neighbouring cells with one texture, and the buffer holds about 390-470 of them after the spans.
// Draw distance Highest needs up to 680 in battle (maps 12, 20 and 21) and 987 in an event, so part of the ground was
// left out, at the camera's feet when it looked toward low z. On Highest the records go to a list of our own instead:
// 2048 of them, more than the 1599 of the widest view tried. The spans stay where they are, and the records' readers
// follow links (+0xC) from 0x590BE4 / 0x590BFC, so nothing else depends on where the records are.
constexpr uint32_t kGroundNext = 0x590E00, kGroundEnd = 0x594E08, kGroundRecord = 0x20;
constexpr uint32_t kBigGroundSize = 2048 * kGroundRecord;
static uint32_t g_big_ground = 0;   // Highest's list in guest memory, made the first time it is needed

// [[hook]] at 0xCD5C8, just after 0xCD590 set where this frame's first record goes ([0x590E00])
void Dw3GroundList(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    if (dw3::g_draw_distance != 2) return;
    static bool tried = false;
    if (!tried) {
        tried = true;
        uint32_t at = 0, size = kBigGroundSize;
        if (mem::AllocateVirtual(at, size, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */) == 0 && at) {
            g_big_ground = at;
            LOGI("mods: draw distance Highest has its own ground list at 0x%X", at);
        } else {
            LOGW("mods: no memory for Highest's ground list, far ground can be missing");
        }
    }
    if (g_big_ground) ::kernel::W32(kGroundNext, g_big_ground);
}
// [[hook]] at 0xCD150 (a record at [0x590E00], then += 0x20), on_true "ret": the list in use is full, skip the record
bool Dw3CellRecordFull(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    const uint32_t next = ::kernel::R32(kGroundNext);
    if (!g_big_ground || next < g_big_ground || next > g_big_ground + kBigGroundSize)
        return next + kGroundRecord > kGroundEnd;   // the game's buffer
    const uint32_t used = next - g_big_ground;
    static bool past_old = false, full = false;
    if (!past_old && used >= 0x4000) {
        past_old = true;
        LOGI("mods: this view's ground is more than the game's own list holds");
    }
    if (used + kGroundRecord <= kBigGroundSize) return false;
    if (!full) LOGW("mods: Highest's ground list is full, some ground is missing");
    return full = true;
}

// More units drawn (Michael's PS2 cheat, base 0x115160 / XL 0x1164D8: the per-map limit, 22 on every map, made 28).
// The Xbox's 0x45160 (at battle setup) sets the limit 0x21FD0C to 22 (20 with 0x3E4BC4 bit 0x10), halved in split
// screen (0x400); its 0x451C0 sets 28 for one of the game's own modes, so the per-player lists ([0x3B0770 + p * 4])
// hold 28. [[hook]] at 0x451B4, that function's ret: 28, or 14 each in split screen.
void Dw3MoreUnits(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    // the slots there are for people, as the game's own search over them has it (0x46367: cmp eax, 28), 48 in a
    // default.xbe with tools\xl\more_units_xbe.py's numbers
    const uint32_t room = ::kernel::G<uint8_t>(0x46369);
    uint32_t limit = ::kernel::R32(0x21FD0C);
    if (dw3::g_more_units) limit = 28;
    if (dw3::g_crowds) limit = room;
    if ((dw3::g_more_units || dw3::g_crowds) && (::kernel::R32(0x3E4BC4) & 0x400)) limit /= 2;
    ::kernel::W32(0x21FD0C, std::min(limit, room));
    LOGI("units drawn at once: up to %u (room for %u)", ::kernel::R32(0x21FD0C), room);
}

// [[hook]] at 0x16AD8 (one swing against the other people, edi = the place of the one it may hit; eax, edx = its bit in
// the swing's 64-bit record of who was hit, actor +0xA8). The game shifts 32 bits: from place 31 on the bit was another's
void Dw3HitBit(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint64_t bit = uint64_t(1) << (ctx.edi & 63);
    ctx.eax = uint32_t(bit), ctx.edx = uint32_t(bit >> 32);
}

// [[hook]] at 0x47269 (esi = a player's list of the units in view, +0x200 their number, those already shown among them; the
// nearest get a slot next): in the log every ten seconds, how many were in view and how many of them could be shown
void Dw3UnitsInView(X86Context& ctx, uint8_t* base) {
    (void)base;
    static uint32_t frames = 0, most = 0, over28 = 0, over22 = 0;
    const uint32_t n = ::kernel::R32(ctx.esi + 0x200);
    if (!dw3::g_crowds || n > 64) return;
    most = std::max(most, n), over22 += n > 22, over28 += n > 28;
    if (++frames < 600) return;
    if (most) LOGI("units in view: most %u, limit %u; %u%% of the time over 22, %u%% over 28", most,
                   ::kernel::R32(0x21FD0C), over22 * 100 / frames, over28 * 100 / frames);
    frames = most = over22 = over28 = 0;
}
