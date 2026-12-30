// XL's bodyguard data, shared by the battle code (src/game/xl_bg_battle.cpp) and the Bodyguards page
// (src/game/xl_bg_page.cpp). With XL content on, XL's bodyguard system replaces the Xbox's (user, 2026-11-04; research
// in side-session-notes xl_bodyguards*.md). XL keeps 4 named units shared by both players (XL 0x2B1528, 0xB0 bytes
// each, XL's layout), BG items (0x2B13A8) and BG weapons (0x2B13C0) owned, and per player a working copy of the
// chosen unit in its player struct (0x334920 + p * 0x90). Here the units and pools are host data saved in
// xl_items.bin, and Player(p) is a host copy of XL's player struct with XL's offsets (only its bodyguard fields are
// used: +0x44 experience, +0x63..+0x79), so XL's code ports offset for offset.
#pragma once
#include <cstdint>
#include <istream>
#include <ostream>

namespace dw3::xlbg {

constexpr int kUnits = 4, kUnitSize = 0xB0, kItems = 10, kWeapons = 15, kWeaponSize = 24;
constexpr uint8_t kNoItem = 0x28;      // an owned BG item slot's kind when not owned
constexpr uint8_t kNoWeapon = 0xAB;    // a BG weapon record's +0x0B when not owned
constexpr uint8_t kItemEmpty = 10;     // a unit's +0xA8 with no BG item equipped

// unit fields (XL offsets)
enum : uint32_t {
    kName = 0x00,        // 17 bytes, then 8 member names of 17 at 0x11 + i * 0x11
    kWeaponType = 0x99,  // 0 Sword, 1 Spear, 2 Pike, 3 Bow, 4 Crossbow
    kColour = 0x9A,      // 0-8 Normal, Blue, Red, Green, Purple, Yellow, White, Black, Peach
    kBody = 0x9B,        // 0 Male, 1 Female, 2 Nanman Male, 3 Nanman Female
    kGrowth = 0x9C,      // 0 Balanced, 1 Life/Musou, 2 Attack, 3 Defense, 4 Custom
    kLife = 0x9D, kAttack = 0x9E, kDefense = 0x9F,   // levels 0-11
    kSize = 0xA0,        // 0-3: 3 / 5 / 7 / 9 members with the leader
    kRank = 0xA1,        // 0-3 Private, Sergeant, Major, Guard
    kClass = 0xA2,       // 0-3 Infantry, Fighter, Warrior, Elite
    kBgWeapon = 0xA3,    // + weapon type: the BG weapon id equipped for that type
    kBgItem = 0xA8,      // 0-9, 10 none
    kOrder = 0xA9,       // 0 Attack, 1 Defense, 2 Support, 3 Shield
    kExp = 0xAC,         // u32, 99999 at most
};

struct Data {
    uint8_t units[kUnits][kUnitSize];
    uint8_t items[kItems][2];               // (kind, level), kind kNoItem when not owned
    uint8_t weapons[kWeapons][kWeaponSize]; // XL's officer weapon format; +0x0A model, +0x0B id (kNoWeapon: not owned)
    uint8_t unit_of[2];                     // the unit each player has chosen (XL 0x29CAEC + p * 4)
};
Data& D();
uint8_t* Unit(int u);
uint8_t* Player(int p);   // XL's player struct p (0x90 bytes, XL offsets)

constexpr uint8_t kMaxMembers[4] = {3, 5, 7, 9};   // XL 0x255370: by size grade, the leader included

bool System();             // XL's bodyguard system in use (xl_bodyguards: follow XL content, always XL, always Xbox)
bool On();                 // XL's bodyguards in use: the system, and no Warrior bodyguard picked
// XL's Warrior bodyguard (Free Mode's NORMAL / WARRIOR BODYGUARD bar, src/game/xl_mode.cpp; the officer picked on the
// character select, src/game/xl_warrior.cpp): one officer as player 1's only bodyguard, in place of XL's unit
void SetWarriorMode(bool on);
bool WarriorMode();
void Load(int p);          // XL 0x15A0D0: the chosen unit into the player's fields
void Store(int p);         // XL 0x15A030: the player's fields back into the unit
void SetCount(int p, int n);   // XL 0x15A5A0: n bodyguards deployed

// the Custom growth type's points after a battle (src/game/xl_bg_battle.cpp; XL 0x15B6A0 leaves them unspent for the
// results' Custom screen, dbase 0x5B8160): the points left (0 unless growth type Custom), and their spending (XL
// 0x5B7DE0): add[0..3] = rank, life, attack, defense levels (capped 3 / 11 / 11 / 11 and by the points), then the
// deployed count back to the most and the unit stored
int CustomPoints(int p);
void SpendCustom(int p, const int add[4]);

// the results' growth page with XL's unit (XL dbase 0x5B81B0 / 0x5B8470 / 0x5B8B90): the experience counts up with the
// merit, 4 a frame, and the level-up runs at each step (src/game/xl_bg_battle.cpp); src/game/xl_bg_page.cpp draws it
struct Results {
    bool shown = false;     // XL's unit fought this battle: its growth is on the results' second page
    bool tex = false;       // the page's labels texture made for these results (src/game/xl_bg_page.cpp)
    int exp_start = 0, exp_target = 0, exp = 0;   // the experience shown: from start to target
    int points = 0;         // GROWTH POINTS: gained so far this battle; Custom: the points to give
};
Results& ResultsOf(int p);

bool Fighting(int p);      // XL's unit takes player p's battle (src/game/xl_bg_battle.cpp)

// The game counts a player's squad at the character confirm (0x41813), before the Preparation pages. SyncSquad gives it
// the count of the system in use now: XL's as XL's page has it, or the Xbox's own again after a switch in F1. Between
// the confirm and the battle's start only (SquadsAtStart, the last one): in a battle it does nothing
void SyncSquad(int p);
void SquadsAtStart();

// an interim save's battle state (src/game/xl_bg_battle.cpp): a Continue does not pass the battle setup (0x41813) that
// counts the deployed bodyguards and arms the experience, so the interim save records them (InterimSave, from the
// interim save's hook 0xBB994; xl_items.bin's "XLBS" block) and the Continue (hook 0x6E6AE) puts them back
void InterimSave();
void InterimContinue();
void InterimWrite(std::ostream& f);
void InterimRead(std::istream& f);   // none when missing (files from before it): InterimContinue rebuilds from P+0x72

// BG drops (src/game/xl_bg_drops.cpp): a BG item put in the battle's picked-up items, granted by GET ITEM as XL's
// results do (XL challvs 0x5AA10C: Ironman's BG Healing Scroll); false when the list is full or it is there already
bool AddPickedItem(uint8_t kind, uint8_t level);
// the battle's picked-up BG items, kept with the interim save (InterimSave / InterimContinue)
constexpr int kDropState = 14;
void DropsSave(uint8_t* out);
void DropsRestore(const uint8_t* in);

void Defaults();           // a new game's data (XL's ELF values; BG weapons 0, 3, 6, 9, 12 owned)
void Write(std::ostream& f);
void Read(std::istream& f);   // defaults when missing (files from before them)

}  // namespace dw3::xlbg
