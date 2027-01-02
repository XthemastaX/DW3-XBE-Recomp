// XL sides past the Xbox's slots (XL mode on): a battle side of its own with no Xbox slot of its own. Hu Lao Gate has a
// third side in XL (slot 60, Zhu Rong's Nanman against Dong Zhuo); the Xbox map has two (slots 2, 3). Every table and
// file the game keys by slot (about fifteen; notes\new_slot_inventory.md) has exactly the stock slots, so the side is a
// variant of a stock slot instead: the stage select's free third column for the map names slot 57 (the map table,
// VA 0x238248, 3 per map, 56 = none), and when the game sets slot 57 (0x86996, 0x869C0, 0x869E0) it runs as slot 2
// (the coalition, the same enemy and map: time limit, music, events and voices are the same in XL) with the side's own
// data swapped in for the battle: slot 2's unit files and event motion bank point at the side's (appended to the
// archive; xl\runan\variants.bin from tools\xl\port_musou_battles.py), its forces (VA 0x2385F8) and intro scenes
// (0x21A5AC, and the second scene in src/game/xl_intro.cpp) are the side's, and the Conditions page takes the side's
// rule (src/game/xl_conditions.cpp). Setting any other slot puts slot 2 back. The game's Z: copies of the swapped files
// go on every switch (their cache flags at 0x371330 + file too). An interim save made on the variant reloads as slot 2.
// More variants (He Fei, Yi Ling, He Fei Castle's third sides, later): variants.bin's first block is Hu Lao Gate's (the
// file as it was: u32 count, then {file, sector, count, size}), and an "XLV2" block after it lists the others, each with
// its own slot number, base slot and side, forces, scenes and files (tools\xl\port_musou_battles.py, 'variants' of an
// XL_STAGES entry); its splash is xl\runan\splash_variant<slot>.bin. One variant runs at a time.
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

#include "app/app.h"
#include "common/settings_ui.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace dw3 {
bool PackChanged(uint32_t& seen);   // src/game/lang_german.cpp: a pack switched since seen (seen updated)
}
namespace dw3 {
bool XlXtreme();   // src/game/xl_mode.cpp: XL content on and XTREME (XL's stages)
std::filesystem::path XlRunanFile(const char* name);   // src/game/lang_german.cpp: the German pack's copy, if any
bool GermanXlText();   // src/game/xl_mode.cpp: the German pack's XL files served
}

int XlChallengeType();   // src/game/xl_challenge.cpp

namespace {

constexpr uint32_t kSlot = 0x4117A4, kSide = 0x4117A6;
constexpr uint32_t kFileTable = 0x22F740, kCacheFlags = 0x371330;
constexpr uint32_t kForces = 0x2385F8, kFreeScene = 0x21A5AC;

struct File {
    uint32_t id, start, count, size;
};

// a side past the Xbox's slots
struct Variant {
    uint8_t slot, base, side;    // its slot number on the stage select; the stock slot it runs as, and that slot's side
    uint8_t forces[2];           // its forces (ally, enemy)
    uint8_t scene, second;       // its Free Mode intro scenes (src/game/xl_extend.cpp; 0xFF none)
    uint8_t music;               // its music track (XL's 0x151240 for the XL slot; the XLV2 header's 8th byte), 0 the base's
    std::string splash_name;     // its loading splash in xl\runan (src/game/xl_ru_nan.cpp)
    std::vector<File> files;     // its files, in place of the base slot's
};

// the first block: Hu Lao Gate's Nanman side (XL slot 60): slot 57 as slot 2 (map 1 side 0), Nanman against Dong
// Zhuo's forces, scenes 129 and 130, XL's 2025 entry 4
Variant HuLao() { return {57, 2, 0, {6, 13}, 129, 130, 0, "splash_variant.bin", {}}; }   // XL 60's track 1 = slot 2's

struct State {
    bool loaded = false;
    std::vector<Variant> variants;
    int active = -1;             // the running variant's index
    std::vector<File> saved;     // the base slot's files, while it runs
    uint8_t forces[2] = {}, scene = 0;
    uint32_t music = 0;          // the base slot's music track, while a variant with its own runs
} g;
constexpr uint32_t kMusicTable = 0x221180;   // music track per slot (u32)

const Variant* Find(uint32_t slot) {
    for (const Variant& v : g.variants)
        if (v.slot == slot) return &v;
    return nullptr;
}

bool ReadFiles(std::ifstream& f, uint32_t n, std::vector<File>& out) {
    if (n > 64) return false;
    out.resize(n);
    f.read(reinterpret_cast<char*>(out.data()), std::streamsize(n) * sizeof(File));
    if (!f) out.clear();
    return bool(f);
}

void Load() {
    static std::mutex lock;
    std::lock_guard<std::mutex> hold(lock);
    if (g.loaded) return;
    g.loaded = true;
    std::ifstream f(app::ExeDir() / "xl" / "runan" / "variants.bin", std::ios::binary);
    uint32_t n = 0;
    if (!f.read(reinterpret_cast<char*>(&n), 4)) return;
    Variant hu = HuLao();
    if (!ReadFiles(f, n, hu.files) || hu.files.empty()) return;
    g.variants.push_back(std::move(hu));
    char tag[4] = {};
    uint32_t count = 0;
    if (!f.read(tag, 4) || std::memcmp(tag, "XLV2", 4) != 0 || !f.read(reinterpret_cast<char*>(&count), 4)) return;
    for (uint32_t i = 0; i < count && i < 16; i++) {
        uint8_t h[8];
        uint32_t nf = 0;
        if (!f.read(reinterpret_cast<char*>(h), 8) || !f.read(reinterpret_cast<char*>(&nf), 4)) break;
        Variant v{h[0], h[1], h[2], {h[3], h[4]}, h[5], h[6], h[7], "splash_variant" + std::to_string(h[0]) + ".bin", {}};
        if (!ReadFiles(f, nf, v.files) || Find(v.slot)) break;
        g.variants.push_back(std::move(v));
    }
}

void DropCopy(uint32_t id) {
    *static_cast<uint8_t*>(::kernel::HostPtr(kCacheFlags + id)) = 0;
    std::filesystem::path z = ::kernel::ResolvePath("Z:\\", 0);
    if (z.empty()) return;
    char nm[16];
    std::snprintf(nm, sizeof(nm), "DATA%04u", id);
    std::error_code ec;
    std::filesystem::remove(z / nm, ec);
}

void Put(const File& f) {
    uint32_t e = kFileTable + 16 * f.id;
    ::kernel::W32(e, f.start);
    ::kernel::W32(e + 4, f.count);
    ::kernel::W32(e + 8, f.size);
    DropCopy(f.id);
}

void End() {
    if (g.active < 0) return;
    const Variant& v = g.variants[size_t(g.active)];
    for (const File& f : g.saved) Put(f);
    for (int k = 0; k < 2; k++) ::kernel::G<uint8_t>(kForces + 2 * v.base + k) = g.forces[k];
    ::kernel::G<uint8_t>(kFreeScene + v.base) = g.scene;
    if (v.music) ::kernel::W32(kMusicTable + 4u * v.base, g.music);
    g.active = -1;
}

void Begin(const Variant& v) {
    int n = int(&v - g.variants.data());
    if (g.active == n) return;
    End();
    g.saved.clear();
    for (const File& f : v.files) {
        uint32_t e = kFileTable + 16 * f.id;
        g.saved.push_back({f.id, ::kernel::R32(e), ::kernel::R32(e + 4), ::kernel::R32(e + 8)});
        Put(f);
    }
    for (int k = 0; k < 2; k++) {
        g.forces[k] = ::kernel::G<uint8_t>(kForces + 2 * v.base + k);
        ::kernel::G<uint8_t>(kForces + 2 * v.base + k) = v.forces[k];
    }
    g.scene = ::kernel::G<uint8_t>(kFreeScene + v.base);
    ::kernel::G<uint8_t>(kFreeScene + v.base) = v.scene;
    if (v.music) {   // XL's own music for the variant (He Fei Castle's 92: 12 where slot 39 has 13; Chang Ban's 70: 3)
        g.music = ::kernel::R32(kMusicTable + 4u * v.base);
        ::kernel::W32(kMusicTable + 4u * v.base, v.music);
    }
    g.active = n;
}

// XL's Xtreme challenges (src/game/xl_challenge.cpp) on the Xbox's challenge slots: Speed Demon (map 13) and Balancing
// Act (map 18) as slot 54, Combo Mania (map 21) as slot 55, each with its own files (xl/runan/challenges.bin, from
// tools/xl/port_musou_battles.py: triggers, units, the map's Challenge cb2 / gb2, Balancing Act's messages) and XL's
// time limit (36000 / 36000 / 10800 frames, SLUS file 0x1541B0), music (16 / 17 / 18, 0x151240) and forces (1, 1)
// in place of the slot's while it runs. Ironman's stages are the same three, picked by the map.
// In VS and Challenge the game reads the map's gb2 by raw sectors from a table of its own (VA 0x2213E0, {sector, count}
// per map, 16 bytes; 0x71DB3), so that entry follows the swapped gb2 (954, 1056, 1112) while the challenge runs.
// Its map object file too: VS and Challenge take it from table 0x2658A8 (0 for He Fei Castle, which the Xbox's VS
// never uses), and XL's Challenge takes the normal one (XL 2394 / 2421 / 2446 = the Xbox's 942 / 1047 / 1102 from table
// 0x2656C8, byte for byte; SLUS 0x1008E4).
// And its walls and second collision file: VS and Challenge read them from tables 0x220AF0 / 0x220DD0 ({sector, count}
// per map, 16 bytes; the VS arena's, which boxes Speed Demon in at the start), so those follow the map's normal files
// (951 / 952, 1057 / 1058, 1113 / 1114), with XL's Challenge versions swapped in.
constexpr uint32_t kTime = 0x238668, kMusic = 0x221180, kVsGb2 = 0x2213E0, kVsObjects = 0x2658A8, kObjects = 0x2656C8;
constexpr uint32_t kVsWalls = 0x220AF0, kVsWalls2 = 0x220DD0;
constexpr uint32_t kDialogue = 0x1F3C0C;   // per map, s16: the map's first dialogue voice clip - 0x1025
// And its cb2, read the same way from table 0x21F1E8 (0x3A510; cb2 records link to the gb2's objects by id, so the two
// must match: the Xbox's cb2 with XL's gb2 mislinked He Fei Castle's bridge piers and moat)
constexpr uint32_t kVsCb2 = 0x21F1E8;
struct ChallengeSet {
    uint8_t map, slot;
    uint32_t time, music, gb2, walls;   // walls: the first of the map's two normal collision files
};
constexpr ChallengeSet kChallenges[3] = {
    {13, 54, 36000, 16, 954, 951}, {18, 54, 36000, 17, 1056, 1057}, {21, 55, 10800, 18, 1112, 1113}};
// the cb2 is the file before the gb2

struct Challenges {
    bool loaded = false;
    std::vector<File> files[3];
    int active = -1;
    std::vector<File> saved;
    uint32_t time = 0, music = 0, gb2[2] = {}, cb2[2] = {}, objects = 0, walls[4] = {};
    int16_t dlg[3] = {-1, -1, -1};   // the map's dialogue voice base while each runs (Balancing Act's XL lines), -1 none
    int16_t dlg_saved = 0;
    uint8_t forces[2] = {};
} c;

void ChallengeLoad() {
    static uint32_t seen = 0;
    if (dw3::PackChanged(seen)) {   // (a pack switched: the Options only, no challenge runs)
        c.loaded = false;
        for (auto& set : c.files) set.clear();
    }
    if (c.loaded) return;
    c.loaded = true;
    // (German: the pack's, its rows at the German XL disc's files: titles, banners, Balancing Act's messages)
    std::ifstream f(dw3::GermanXlText() ? dw3::XlRunanFile("challenges.bin")
                                        : app::ExeDir() / "xl" / "runan" / "challenges.bin", std::ios::binary);
    for (auto& set : c.files) {
        uint32_t n = 0;
        if (!f.read(reinterpret_cast<char*>(&n), 4) || n > 64) break;
        set.resize(n);
        f.read(reinterpret_cast<char*>(set.data()), std::streamsize(n) * sizeof(File));
        if (!f) set.clear();
    }
    char tag[4] = {};
    int16_t dlg[3] = {-1, -1, -1};
    if (f.read(tag, 4) && std::memcmp(tag, "DLGV", 4) == 0 && f.read(reinterpret_cast<char*>(dlg), sizeof(dlg)))
        for (int i = 0; i < 3; i++) c.dlg[i] = dlg[i];
}

void ChallengeEnd() {
    if (c.active < 0) return;
    ::kernel::W32(0x2374A0, 0xFFFFFFFF);   // the loading picture's cache (0x84350): XL's titles out
    const ChallengeSet& k = kChallenges[c.active];
    for (const File& f : c.saved) Put(f);
    ::kernel::W32(kTime + 4u * k.slot, c.time);
    ::kernel::W32(kMusic + 4u * k.slot, c.music);
    for (int i = 0; i < 2; i++) ::kernel::G<uint8_t>(kForces + 2u * k.slot + i) = c.forces[i];
    ::kernel::W32(kVsGb2 + 16u * k.map, c.gb2[0]), ::kernel::W32(kVsGb2 + 16u * k.map + 4, c.gb2[1]);
    ::kernel::W32(kVsObjects + 4u * k.map, c.objects);
    if (c.dlg[c.active] >= 0) ::kernel::G<int16_t>(kDialogue + 2u * k.map) = c.dlg_saved;
    ::kernel::W32(kVsCb2 + 16u * k.map, c.cb2[0]), ::kernel::W32(kVsCb2 + 16u * k.map + 4, c.cb2[1]);
    ::kernel::W32(kVsWalls + 16u * k.map, c.walls[0]), ::kernel::W32(kVsWalls + 16u * k.map + 4, c.walls[1]);
    ::kernel::W32(kVsWalls2 + 16u * k.map, c.walls[2]), ::kernel::W32(kVsWalls2 + 16u * k.map + 4, c.walls[3]);
    c.active = -1;
}

void ChallengeBegin(int n) {
    if (c.active == n) return;
    ChallengeEnd();
    const ChallengeSet& k = kChallenges[n];
    c.saved.clear();
    for (const File& f : c.files[n]) {
        uint32_t e = kFileTable + 16 * f.id;
        c.saved.push_back({f.id, ::kernel::R32(e), ::kernel::R32(e + 4), ::kernel::R32(e + 8)});
        Put(f);
    }
    c.time = ::kernel::R32(kTime + 4u * k.slot), c.music = ::kernel::R32(kMusic + 4u * k.slot);
    ::kernel::W32(kTime + 4u * k.slot, k.time);
    ::kernel::W32(kMusic + 4u * k.slot, k.music);
    for (int i = 0; i < 2; i++) {
        c.forces[i] = ::kernel::G<uint8_t>(kForces + 2u * k.slot + i);
        ::kernel::G<uint8_t>(kForces + 2u * k.slot + i) = 1;
    }
    c.walls[0] = ::kernel::R32(kVsWalls + 16u * k.map), c.walls[1] = ::kernel::R32(kVsWalls + 16u * k.map + 4);
    c.walls[2] = ::kernel::R32(kVsWalls2 + 16u * k.map), c.walls[3] = ::kernel::R32(kVsWalls2 + 16u * k.map + 4);
    for (uint32_t i = 0; i < 2; i++) {   // the files' entries, after the swap above
        uint32_t e = kFileTable + 16 * (k.walls + i), t = (i ? kVsWalls2 : kVsWalls) + 16u * k.map;
        ::kernel::W32(t, ::kernel::R32(e)), ::kernel::W32(t + 4, ::kernel::R32(e + 4));
    }
    c.cb2[0] = ::kernel::R32(kVsCb2 + 16u * k.map), c.cb2[1] = ::kernel::R32(kVsCb2 + 16u * k.map + 4);
    {
        uint32_t e = kFileTable + 16 * (k.gb2 - 1);
        ::kernel::W32(kVsCb2 + 16u * k.map, ::kernel::R32(e)), ::kernel::W32(kVsCb2 + 16u * k.map + 4, ::kernel::R32(e + 4));
    }
    if (c.dlg[n] >= 0) {   // XL's dialogue voices for the map (clip 0x1025 + base + line, 0x175D0)
        c.dlg_saved = ::kernel::G<int16_t>(kDialogue + 2u * k.map);
        ::kernel::G<int16_t>(kDialogue + 2u * k.map) = c.dlg[n];
    }
    c.objects = ::kernel::R32(kVsObjects + 4u * k.map);
    ::kernel::W32(kVsObjects + 4u * k.map, ::kernel::R32(kObjects + 4u * k.map));
    c.gb2[0] = ::kernel::R32(kVsGb2 + 16u * k.map), c.gb2[1] = ::kernel::R32(kVsGb2 + 16u * k.map + 4);
    for (const File& f : c.files[n])
        if (f.id == k.gb2) ::kernel::W32(kVsGb2 + 16u * k.map, f.start), ::kernel::W32(kVsGb2 + 16u * k.map + 4, f.count);
    ::kernel::W32(0x2374A0, 0xFFFFFFFF);   // the loading picture's cache: XL's titles in
    c.active = n;
}

// the challenge slot set (mode 10, stage `map`): an Xtreme challenge's set, or none
void ChallengeSlot(uint8_t map) {
    int n = -1;
    if (dw3::XlXtreme() && XlChallengeType() >= 0)
        for (int i = 0; i < 3; i++)
            if (kChallenges[i].map == map) n = i;
    if (n < 0) {
        ChallengeEnd();
        return;
    }
    ChallengeLoad();
    if (c.files[n].empty()) return;
    ::kernel::G<uint8_t>(kSlot) = kChallenges[n].slot;
    ChallengeBegin(n);
}

void SlotSet() {
    uint8_t slot = ::kernel::G<uint8_t>(kSlot);
    const Variant* v = nullptr;
    if (dw3::XlXtreme() && slot >= 56) {   // the stock slots are 0-55
        Load();
        v = Find(slot);
    }
    if (v) {
        ::kernel::G<uint8_t>(kSlot) = v->base;
        // and the base slot's side (0x4117A6, set at 0x869DA): things picked by (map, side) follow it too, such as
        // the event motion bank (0x63740, table 0x220348: map 1 = 1511, 1513, none), which the side's swaps
        ::kernel::G<uint8_t>(kSide) = v->side;
        Begin(*v);
    } else {
        End();
    }
}

}  // namespace

// the Xtreme challenge whose files are in (0 Speed Demon, 1 Balancing Act, 2 Combo Mania), -1 none
int XlChallengeStage() { return c.active; }

// a side past the Xbox's slots is running (Hu Lao Gate's Nanman side, ...: for the Conditions page, the intro's second
// scene, the splash and the stage movie)
bool XlVariantActive() { return g.active >= 0; }

// the running variant's own slot number (57: Hu Lao Gate's Nanman side), -1 none; the game's slot is its base slot
int XlVariantSlot() { return g.active >= 0 ? g.variants[size_t(g.active)].slot : -1; }

// The battle scenes' side (XL's third side, 2, or fourth, 3, while a variant runs). XL's scene data is the map's, shared by its sides:
// its scripts branch on the side (0x5FAD0, 0x61C9F: "side == n") and each side has its own cast list (0x627DF skips
// side + 1 lists). The game's side byte holds the base slot's (0 or 1) so that the files picked by (map, side) are the
// swapped ones; the scenes read XL's side instead (Yi Ling, Meng Huo's side: Lu Xun's fire attack, not Lu Bu's).
// [[hook]]s at 0x5FAD7 (eax), 0x61CA6 (ecx), 0x627E6 (ecx): right after the side byte's read
// XL's side of the running variant: 3 for the stage select's fourth sides (62 Chang Ban, 63 Chi Bi), else 2
uint32_t VariantXlSide() {
    uint8_t slot = g.variants[size_t(g.active)].slot;
    return slot == 62 || slot == 63 ? 3 : 2;
}
void Dw3XlVariantSceneSideEax(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g.active >= 0) ctx.eax = VariantXlSide();
}
void Dw3XlVariantSceneSideEcx(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g.active >= 0) ctx.ecx = VariantXlSide();
}

// Yi Ling's Stone Sentinel Maze (the player in cells x 7-9, z 2-4 of map 14: the map hidden, ...): the Xbox's check
// 0xC77D8 knows its slots 31 and 52; XL's (0x174430) adds its 83, 84 and 85. With XL's stages 84 runs as 31, but 83 and
// its variant 85 run as 30, which the check missed. [[hook]] at 0xC77DD (al = the slot): slot 30 in XTREME counts as 31
void Dw3XlYiLingMaze(X86Context& ctx, uint8_t* base) {
    (void)base;
    if ((ctx.eax & 0xFF) == 30 && dw3::XlXtreme()) ctx.eax = (ctx.eax & ~0xFFu) | 31;
}

// the running variant's second Free Mode intro scene (src/game/xl_intro.cpp), 0xFF none
uint32_t XlVariantSecondScene() { return g.active >= 0 ? g.variants[size_t(g.active)].second : 0xFFu; }

// the running variant's loading splash file in xl\runan (src/game/xl_ru_nan.cpp), nullptr none
const char* XlVariantSplash() { return g.active >= 0 ? g.variants[size_t(g.active)].splash_name.c_str() : nullptr; }

// the stock slot a variant slot runs as (for the stage list's unlock check, src/game/free_battles.cpp), -1 when the slot
// is no variant (or XL's stages are off)
int XlVariantBase(uint32_t slot) {
    if (!dw3::XlXtreme() || slot < 56) return -1;
    Load();
    const Variant* v = Find(slot);
    return v ? v->base : -1;
}

// [[hook]] at 0x8699C, 0x869C6, 0x869E6: the slot just set (0x4117A4)
void Dw3XlVariantSlot(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (::kernel::G<uint16_t>(0x411928) == 10) ChallengeSlot(uint8_t(ctx.eax));
    else ChallengeEnd();
    SlotSet();
}

// [[hook]] at 0x325F3, a raw sector read (sector ebx; 0x325E0, used for the loading pictures in file 1271 and more): the
// game finds the sector's file by scanning the file table for the first start past it, so it takes the table as sorted
// by start. XL mode's archive and the swaps (the variant, a challenge) point entries at files appended to its end,
// which breaks that order (the Speed Demon loading picture was read from file 952), so the file is the one whose range
// holds the sector (edi; on_true 0x32637, where the game uses it)
bool Dw3XlSectorFile(X86Context& ctx, uint8_t* base) {
    (void)base;
    // always: XL's archive also moves files to its end for good (1273, the Challenge menu's pictures, among ~500), which
    // made every raw read in 1274-1322 land in 1272 (a crash loading Free Mode battles); with the table in order the
    // range gives the game's own answer
    constexpr uint32_t kFiles = (0x2374B0 - kFileTable) / 16;
    for (uint32_t i = 0; i < kFiles; i++) {
        uint32_t e = kFileTable + 16 * i, start = ::kernel::R32(e), count = ::kernel::R32(e + 4);
        if (count && ctx.ebx >= start && ctx.ebx < start + count) {
            ctx.edi = i;
            return true;
        }
    }
    return false;
}
