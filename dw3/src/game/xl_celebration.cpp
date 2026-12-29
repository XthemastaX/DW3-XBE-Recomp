// XL's -CIRCUIT- celebrations for its seven Xtreme characters (XL content on): the staff roll after a Musou ending
// (and Options > Gallery > Endings) plays each character's own scenes, as XL does, instead of the opening's.
// - The script: the ending engine 0xF45A0({scene, variant, cast flags}) copies scene * 3 + variant's script (0x1C4
//   bytes, table VA 0x1D82AC) to 0x5A457C, the scene capped at 0x20 first: 0x20 is the opening / staff roll's
//   script, and the seven's scenes (0x20-0x26, ending table 0x23AE28) all land on it. XL keeps one script per
//   character; tools\xl\make_celebrations.py takes them from XL's oped.bin overlay into xl\runan\celebrations.bin in
//   the Xbox's numbering. Diao Chan's scene is the opening's own number, so the script is XL's only when the ending
//   came from a character (the Musou ending 0x91D80(0x62, ...) or the gallery 0x91EA0), not the opening (rows 0x60 /
//   0x61). The kingdom [0x5A4570] (cast pools, credits) follows XL: Lu Bu, Zhang Jiao 0, Dong Zhuo, Yuan Shao 1,
//   Meng Huo 2, Diao Chan, Zhu Rong 3.
// - The variant (1-3 by who survived, ending table +4..+C -> cast rows 0x23B0B8): the Xbox points the seven at the
//   opening's rows and never counts them as present; XL gives each three rows of its own (kCasts) and checks every
//   officer below 0x27. 0x91CB0 (pick the variant) and 0xA1630 (the gallery's variant flags) run XL's way for them.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <mutex>
#include <random>
#include <vector>

#include "app/app.h"
#include "game/xl_celebration.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool& XlMode();   // src/game/xl_mode.cpp: XL content on
}

namespace {

using ::kernel::R32;

constexpr uint32_t kEntry = 0x1C4, kScript = 0x5A457C, kKingdom = 0x5A4570;
constexpr uint32_t kEndingTable = 0x23AE28, kOfficer = 0x263D5C, kPresent = 0xA, kClock = 0xBA950;
constexpr uint32_t kEnd = 0x195, kTimed = 0x194, kTimeLimit = 0xD2F0;

// XL's cast rows for the seven (SLUS_206.17 ending table 0x28F4A0 +4..+C, rows 0x60-0x74 of 0x28F4A0 + 0x29 * 16)
struct Cast {
    uint8_t ch;
    uint16_t v[3][6];
};
constexpr Cast kCasts[7] = {
    {0x0C, {{0x0C, kEnd}, {0x0C, 0x09, 0x01, kEnd}, {0x0C, 0x09, 0x01, 0x16, kTimed, kEnd}}},   // Lu Bu
    {0x09, {{0x09, kEnd}, {0x09, 0x0C, 0x11, kEnd}, {0x09, 0x0C, 0x11, 0x1E, kTimed, kEnd}}},   // Diao Chan
    {0x11, {{0x11, kEnd}, {0x11, 0x0C, 0x13, kEnd}, {0x11, 0x0C, 0x13, 0x0F, kTimed, kEnd}}},   // Dong Zhuo
    {0x1B, {{0x1B, kEnd}, {0x1B, 0x12, 0x17, kEnd}, {0x1B, 0x12, 0x17, 0x06, kTimed, kEnd}}},   // Zhang Jiao
    {0x12, {{0x12, kEnd}, {0x12, 0x1B, 0x1D, kEnd}, {0x12, 0x1B, 0x1D, 0x0B, kTimed, kEnd}}},   // Yuan Shao
    {0x23, {{0x23, kEnd}, {0x23, 0x24, 0x0A, kEnd}, {0x23, 0x24, 0x0A, 0x07, kTimed, kEnd}}},   // Meng Huo
    {0x24, {{0x24, kEnd}, {0x24, 0x23, 0x0D, kEnd}, {0x24, 0x23, 0x0D, 0x1E, kTimed, kEnd}}},   // Zhu Rong
};

const Cast* CastOf(uint32_t ch) {
    for (const Cast& c : kCasts)
        if (c.ch == ch) return &c;
    return nullptr;
}

constexpr uint32_t kRecord = kEntry + 11 * 4;   // script + the XL-only shot of each cut (0: none)

struct Item {
    uint32_t xl, sector, sectors;   // XL item number, its converted copy's Xbox sector (oped.ovl) and size
};
struct Scripts {
    uint32_t first = 0, count = 0;
    std::vector<uint8_t> data;   // count * 3 records
    std::vector<Item> items;     // XL's models the Xbox lacks, converted (tools/xl/models/tmd2_convert.py)
};

const Scripts& Load() {
    static Scripts s = [] {
        Scripts r;
        std::ifstream f(app::ExeDir() / "xl" / "runan" / "celebrations.bin", std::ios::binary);
        char magic[4] = {};
        uint32_t version = 0;
        if (f.read(magic, 4) && std::memcmp(magic, "XLCE", 4) == 0 && f.read(reinterpret_cast<char*>(&version), 4) &&
            version == 3 && f.read(reinterpret_cast<char*>(&r.first), 4) &&
            f.read(reinterpret_cast<char*>(&r.count), 4) && r.count <= 16) {
            r.data.resize(size_t(r.count) * 3 * kRecord);
            if (!f.read(reinterpret_cast<char*>(r.data.data()), std::streamsize(r.data.size()))) r.data.clear();
            uint32_t n = 0;
            if (f.read(reinterpret_cast<char*>(&n), 4) && n < 64) {
                r.items.resize(n);
                if (!f.read(reinterpret_cast<char*>(r.items.data()), std::streamsize(n * sizeof(Item)))) r.items.clear();
            }
        }
        if (r.data.empty()) LOGW("xl celebration: xl\\runan\\celebrations.bin missing (tools\\xl\\make_celebrations.py)");
        return r;
    }();
    return s;
}

bool Present(uint32_t officer) { return R32(kOfficer + officer * 0x24) == kPresent; }

// the character whose ending is about to play (-1: the opening / staff roll)
int g_char = -1;
// the celebration playing: XL's own shot per cut (0: the script's Xbox shot)
uint32_t g_xl_shots[11] = {};
bool g_xl_script = false;   // the celebration playing is one of XL's scripts

bool On() { return dw3::XlMode(); }

}  // namespace

// [[hook]] at 0x91D80, the ending set up (the Musou ending, the opening): no character until 0x91CB0 names one
void Dw3XlCelebrationSetup(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_char = -1;
}

// [[hook]] at 0x91CB0 (eax character, arg the clock), on_true ret: the Musou ending's variant for the seven, XL's way
// (the highest whose cast is all present and, with 0x194, within the time); returns a row whose remainder by 3 is it
bool Dw3XlEndingVariant(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t ch = ctx.eax % 0x29;
    if (!On()) return false;
    g_char = int(ch);
    const Cast* c = CastOf(ch);
    if (!c) return false;
    uint32_t clock = R32(ctx.esp + 4);
    int pick = 0;
    for (int v = 2; v > 0 && !pick; v--) {
        bool ok = true;
        for (int i = 0; i < 6 && ok; i++) {
            uint32_t e = c->v[v][i];
            if (e >= kEnd) break;
            if (e == kTimed) ok = clock <= kTimeLimit;
            else ok = e < 0x27 && Present(e);
        }
        if (ok) pick = v;
    }
    LOGI("xl celebration: character %u, variant %d", ch, pick + 1);
    ctx.eax = 0x60 + uint32_t(pick);
    return true;
}

// [[hook]] at 0xA1630 (character, variant 0-2), on_true ret: the gallery's "variant reached" check for the seven
bool Dw3XlEndingSeen(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!On()) return false;
    uint32_t ch = R32(ctx.esp + 4), k = R32(ctx.esp + 8);
    const Cast* c = CastOf(ch);
    if (!c || k > 2) return false;
    uint32_t r = 1;
    if (!Present(ch)) r = 0;
    else if (k > 0)
        for (int i = 0; i < 6; i++) {
            uint32_t e = c->v[k][i];
            if (e >= kEnd) break;
            if (e == kTimed) {
                if (::kernel::CallGuest(ctx, kClock, {}) > kTimeLimit) { r = 0; break; }
            } else if (e >= 0x27 || !Present(e)) {
                r = 0;
                break;
            }
        }
    ctx.eax = r;
    return true;
}

// [[hook]] at 0x91EA0 (character, variant - 1): the gallery's ending for a character
void Dw3XlCelebrationGallery(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_char = int(R32(ctx.esp + 4));
}

// [[hook]] at 0xF46C7 (edx = {scene, variant}), on_true 0xF46F2: XL's script and kingdom for the seven's scenes
bool Dw3XlCelebrationScript(X86Context& ctx, uint8_t* base) {
    int ch = g_char;
    g_char = -1;
    std::memset(g_xl_shots, 0, sizeof g_xl_shots);
    g_xl_script = false;
    if (!On() || ch < 0 || !CastOf(uint32_t(ch))) return false;
    const Scripts& s = Load();
    uint32_t scene = R32(ctx.edx), variant = R32(ctx.edx + 4);
    if (s.data.empty() || scene != R32(kEndingTable + uint32_t(ch) * 16) || scene < s.first ||
        scene >= s.first + s.count || variant < 1 || variant > 3)
        return false;
    const uint8_t* rec = s.data.data() + ((scene - s.first) * 3 + variant - 1) * kRecord;
    std::memcpy(base + kScript, rec, kEntry);
    std::memcpy(g_xl_shots, rec + kEntry, sizeof g_xl_shots);
    g_xl_script = true;
    for (int c = 0; c < 11; c++)
        if (g_xl_shots[c]) LOGI("xl celebration: cut %d plays XL's shot %u", c, g_xl_shots[c]);
    uint32_t kingdom = 3;
    switch (scene) {
        case 0x21: case 0x24: kingdom = 0; break;
        case 0x22: case 0x23: kingdom = 1; break;
        case 0x25: kingdom = 2; break;
    }
    ::kernel::G<uint32_t>(kKingdom) = kingdom;
    ctx.ecx = 0;
    ctx.edi = kScript + kEntry;
    LOGI("xl celebration: scene 0x%X variant %u, XL's script (kingdom %u)", scene, variant, kingdom);
    return true;
}

// [[hook]] at 0xF4875 (the engine's random cast pick: group 1 with key 2 == 0x1E or group 4 with key 5 == 0x1E,
// slot ebx, pick esi; ecx = group), on_true 0xF4893: XL 0x5D8EF0 skips this "no pool-4 character" rejection
// (0xF7E50 = XL 0x5E0C20) for scene 0x22. Dong Zhuo's variant 2 has key 5 = 0x1E (XL 37) and group 4 = three
// random 0x81 picks from pool 4, which the rejection refuses forever: the engine hung before oped started.
bool Dw3XlCelebrationPickAny(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    return g_xl_script && R32(0x5A4574) == 0x22;
}

// [[hook]] at 0xF7C90 (this, item), on_true 0xF7CE3 (ret 4): the ending's item loader takes "none" (160) as an item
// when a cut module reads a slot XL's script leaves empty (its item table 0x1E3EC0 has 160 entries): skip it
bool Dw3XlCelebrationItemNone(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t item = R32(ctx.esp + 4);
    if (item < 160) return false;
    LOGW("xl celebration: item %u (none) to load, from 0x%X: skipped", item, R32(ctx.esp));
    return true;
}

// [[hook]] at 0xF7CF0 / 0xF7D00 / 0xF7D10 (this, item), on_true their ret 4: an item's loaded parts, 0 for "none"
bool Dw3XlCelebrationItemGet(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t item = R32(ctx.esp + 4);
    if (item < 160) return false;
    LOGW("xl celebration: item %u (none) looked up, from 0x%X: 0", item, R32(ctx.esp));
    ctx.eax = 0;
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
// XL's own shots (notes/xl_celeb_cut*.md). For a cut playing an XL-only shot the script holds a neutral Xbox key (one
// the cut's code only takes default branches for) and g_xl_shots[cut] XL's number. Their camera / motion
// chunks are XL's OPED.BNS sectors, served at Xbox sector kXlSector + XL sector (oped.ovl, past oped.bns's end).
namespace {

constexpr uint32_t kXlSector = 0x10000;
constexpr uint32_t kChunkLoader = 0x5A5328;   // 0x108660() (oped's file / chunk object)
constexpr uint32_t kLoadChunk = 0x108770, kChunkStart = 0x108980, kChunkGet = 0x108930, kConvert = 0x10CCA0;
constexpr uint32_t kAddItem = 0xF7C90, kItemModel = 0xF7CF0, kInstance = 0x10B8A0;
constexpr uint32_t kLipTrack = 0xF4C00, kLipStart = 0x10BA30, kFaceStart = 0x10BB00;


// thiscall from a hook: ecx = this, the callee pops its arguments
uint32_t This(X86Context& ctx, uint32_t fn, uint32_t self, std::initializer_list<uint32_t> args) {
    uint32_t ecx = ctx.ecx;
    ctx.ecx = self;
    uint32_t r = ::kernel::CallGuest(ctx, fn, args);
    ctx.ecx = ecx;
    return r;
}

void LoadChunk(X86Context& ctx, uint32_t xl_sector, uint32_t count) {
    This(ctx, kLoadChunk, kChunkLoader, {kXlSector + xl_sector, count, 1});
}


// --- cut 4, XL shot 31 (Zhang Jiao, variants 2 / 3): two camera parts (300 + 180 frames), Zhang Jiao and four
// elephants (group), two more of item 0x7E (XL 0x80) as plain models; XL 0x5F80E0 / 0x5F74C0
uint32_t g_c4_cam2 = 0, g_c4_mot2[7] = {};
constexpr uint32_t kC4Chunks[16][2] = {
    {0x188A, 10}, {0x1868, 20}, {0x1894, 10}, {0x189E, 6}, {0x18A4, 14}, {0x18B2, 9}, {0x187C, 6}, {0x1882, 8},
    {0x18CC, 6},  {0x18BB, 8},  {0x18D2, 6},  {0x18D8, 3}, {0x18DB, 6},  {0x18E1, 7}, {0x18C3, 4}, {0x18C7, 5}};
bool Shot31() { return g_xl_shots[4] == 31; }

// --- cut 4, XL shots 28 (Lu Bu), 29 (Dong Zhuo), 30 (Zhu Rong): one camera part of 480 frames each, the Xbox's own
// chunk distribution (chunk 0 camera, chunk i slot i-1); XL 0x5F8544 / 0x5F8564 / 0x5F85C8, loads 0x5F8F3C /
// 0x5F8F74 / 0x5F900C (notes/xl_celeb_cut3_4b.md part B). No lip-sync change (the user checked XL).
uint32_t g_c4_a3 = 0xA0;   // shot 29: the item number XL 163 (0xA3) borrowed, slot 4
bool Shot28to30() { return g_xl_shots[4] >= 28 && g_xl_shots[4] <= 30; }

}  // namespace

// [[hook]] at 0x113F3C (play loop's start switch, eax = key - 0x13), on_true 0x113F49: as Xbox shot 0x17 (4)
bool Dw3XlC4PlayStart(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    return Shot31();
}

// [[hook]] at 0x114020 (per-slot pose, loop top; esi = this, edi = esi+0x40+4k: [edi] instance, [edi+0x28] motion,
// [edi-0x28] item; [esp+0x18] frame), on_true 0x114061: XL 0x5F7664 grounds the characters with 0x10BCF0 (XL
// 0x5E1490): shot 28 mode 2, shot 29 mode 1 except its prop (XL 0xA3), as the Xbox's own 0x114045 path
bool Dw3XlC4Pose(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t s = g_xl_shots[4], mode = 0;
    if (s == 28) mode = 2;
    else if (s == 29 && R32(ctx.edi - 0x28) != g_c4_a3) mode = 1;
    if (!mode) return false;
    uint32_t e = ctx.edi;
    ::kernel::CallGuest(ctx, 0x10BCF0, {R32(e), R32(e + 0x28), R32(e - 0x28), R32(ctx.esp + 0x18), mode, 0});
    return true;
}

// [[hook]] at 0x113FC2 (eax = key), on_true 0x113FC7: the light's x / z negated, as Xbox shot 0x16
bool Dw3XlC4Light(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    return Shot31();
}

// [[hook]] at 0x114371 (the next camera part: part [esp+0x34]++, frame [esp+0x18] = 0), on_true 0x114382: part 2
// of shot 31 plays the second camera and motions, the face's lip track restarted on its length
bool Dw3XlC4NextPart(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Shot31()) return false;
    uint32_t part = R32(ctx.esp + 0x34) + 1;
    ::kernel::G<uint32_t>(ctx.esp + 0x34) = part;
    ::kernel::G<uint32_t>(ctx.esp + 0x18) = 0;
    if (part == 1 && g_c4_cam2) {
        uint32_t self = ctx.esi;
        ::kernel::G<uint32_t>(self + 0x90) = g_c4_cam2;
        for (uint32_t k = 0; k < 7; k++)
            if (g_c4_mot2[k]) ::kernel::G<uint32_t>(self + 0x68 + 4 * k) = g_c4_mot2[k];
        uint32_t frames = ::kernel::G<uint16_t>(g_c4_cam2 + 0xE);
        for (uint32_t k = 0; k < R32(self + 0x14) && k < 10; k++) {
            if (!R32(self + 0xBC + 4 * k)) continue;   // a face (characters only)
            uint32_t lip = self + 0x3B4 + 0x2C * k;
            ::kernel::CallGuest(ctx, kLipStart, {lip, ::kernel::CallGuest(ctx, kLipTrack, {0})});
            ::kernel::CallGuest(ctx, kFaceStart, {self + 0xE4 + 0x48 * k, lip, frames});
        }
        LOGI("xl celebration: cut 4 shot 31, part 2 (%u frames)", frames);
    }
    return true;
}

// [[hook]] at 0x114971 (eax = part, after the play loop's frame), on_true 0x113FE3: shot 31 plays two parts
bool Dw3XlC4Loop(X86Context& ctx, uint8_t* base) {
    (void)base;
    return Shot31() && ctx.eax < 2;
}

// [[hook]] at 0x114AB3 (setup's shot switch), on_true 0x114C5E: shot 31's slots, group 3's first five; shots 28-30's
// (28: group 3's first; 29: its first four and XL's prop 163 in slot 4, flag 0; 30: its first six)
bool Dw3XlC4Setup(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (Shot28to30()) {
        uint32_t self = ctx.esi, s = g_xl_shots[4];
        uint32_t n = s == 28 ? 1 : s == 29 ? 4 : 6;
        for (uint32_t k = 0; k < n; k++) {
            ::kernel::G<uint32_t>(self + 0x18 + 4 * k) = R32(0x5A4620 + 4 * k);
            ::kernel::G<uint32_t>(self + 0x56C + 4 * k) = 1;
        }
        g_c4_a3 = 0xA0;
        if (s == 29) {
            g_c4_a3 = dw3::xlc::BorrowItem(R32(self + 4) + 0x46C, 163,
                                           {R32(0x5A4620), R32(0x5A4624), R32(0x5A4628), R32(0x5A462C)});
            ::kernel::G<uint32_t>(self + 0x28) = g_c4_a3;
            n = 5;
        }
        ::kernel::G<uint32_t>(self + 0x14) = n;
        LOGI("xl celebration: cut 4 shot %u, %u slots", s, n);
        return true;
    }
    if (!Shot31()) return false;
    uint32_t self = ctx.esi;
    for (uint32_t k = 0; k < 5; k++) {
        ::kernel::G<uint32_t>(self + 0x18 + 4 * k) = R32(0x5A4620 + 4 * k);
        ::kernel::G<uint32_t>(self + 0x56C + 4 * k) = 1;
    }
    ::kernel::G<uint32_t>(self + 0x14) = 5;
    g_c4_cam2 = 0;
    std::memset(g_c4_mot2, 0, sizeof g_c4_mot2);
    return true;
}

// [[hook]] at 0x114CAC (setup, items added, before loading them): shot 31 also loads item 0x7E
void Dw3XlC4AddProp(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (Shot31()) This(ctx, kAddItem, R32(ctx.esi + 4) + 0x46C, {0x7E});
}

// [[hook]] at 0x114D14 (setup, slots instanced; ctx [esp+0x10]): shot 31's slots 5 / 6, two of item 0x7E; shot 29's
// prop (slot 4) one unit up (XL 0x5F8860: instance translation += (0, 1, 0))
void Dw3XlC4Props(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_xl_shots[4] == 29) {
        uint32_t inst = R32(ctx.esi + 0x50);
        if (inst) ::kernel::G<float>(inst + 0x34) += 1.0f;
        return;
    }
    if (!Shot31()) return;
    uint32_t self = ctx.esi, scene = R32(ctx.esp + 0x10);
    uint32_t model = This(ctx, kItemModel, R32(self + 4) + 0x46C, {0x7E});
    for (uint32_t k = 5; k < 7; k++) ::kernel::G<uint32_t>(self + 0x40 + 4 * k) = ::kernel::CallGuest(ctx, kInstance, {scene, model});
    ::kernel::G<uint32_t>(self + 0x14) = 7;
}

// [[hook]] at 0x114E59 (setup's chunk loads), on_true 0x1153AA: shot 31's 16 chunks (XL-only data); shots 28-30's
// camera and slot motions (the Xbox loop at 0x1153AA hands them out: counts 2 / 6 / 7 <= slots + 1)
bool Dw3XlC4Load(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (Shot28to30()) {
        static constexpr uint32_t k28[2][2] = {{0x151A, 0x10}, {0x14FA, 0x20}};
        static constexpr uint32_t k29[6][2] = {{0x1591, 0x10}, {0x15AE, 0x1A}, {0x15C8, 0x1E},
                                               {0x15E6, 0x1E}, {0x1604, 0x1D}, {0x15A1, 0xD}};
        static constexpr uint32_t k30[7][2] = {{0x164A, 0x10}, {0x1621, 0x29}, {0x165A, 0x25}, {0x167F, 0x25},
                                               {0x16A4, 0x25}, {0x16C9, 0x24}, {0x16ED, 0x24}};
        switch (g_xl_shots[4]) {
            case 28: for (auto& c : k28) LoadChunk(ctx, c[0], c[1]); break;
            case 29: for (auto& c : k29) LoadChunk(ctx, c[0], c[1]); break;
            default: for (auto& c : k30) LoadChunk(ctx, c[0], c[1]); break;
        }
        return true;
    }
    if (!Shot31()) return false;
    for (auto& c : kC4Chunks) LoadChunk(ctx, c[0], c[1]);
    return true;
}

// [[hook]] at 0x115440 (setup, chunks 0..7 taken; ctx [esp+0x10]): shot 31's chunks 8-15, the second part
void Dw3XlC4Part2(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Shot31()) return;
    uint32_t scene = R32(ctx.esp + 0x10);
    for (uint32_t i = 8; i < 16; i++) {
        uint32_t p = 0;
        do {   // not ready yet: ask again, as the game does
            This(ctx, kChunkStart, kChunkLoader, {});
            p = This(ctx, kChunkGet, kChunkLoader, {i});
        } while (!p);
        uint32_t v = ::kernel::CallGuest(ctx, kConvert, {scene, p});
        if (i == 8) g_c4_cam2 = v;
        else g_c4_mot2[i - 9] = v;
    }
    LOGI("xl celebration: cut 4 shot 31 loaded (part 2 camera %08X)", g_c4_cam2);
}


// ---------------------------------------------------------------------------------------------------------------
// XL's models the Xbox lacks. A cut's item loader (module [+4] + 0x46C; reset per cut by 0xF7C10) keeps its items
// in arrays of 160 indexed by item number, so an XL model borrows a number the cut does not load: the loader's
// table read (0xF7CB6, {sector, sectors} from 0x1E3EC0) gives the converted copy for it.
namespace {

struct Borrow {
    uint32_t loader, item, sector, sectors;
    int resets = 0;   // a cut borrows in its setup, just before it resets its loader: kept until the next reset
};
std::vector<Borrow> g_borrowed;
std::mutex g_borrow_lock;

// a free item number for XL item `xl` in this cut (not in `taken`), its data from celebrations.bin; 0xA0 if none
uint32_t BorrowItem(uint32_t loader, uint32_t xl, std::initializer_list<uint32_t> taken) {
    const Scripts& s = Load();
    const Item* it = nullptr;
    for (const Item& i : s.items)
        if (i.xl == xl) it = &i;
    if (!it) {
        LOGW("xl celebration: XL item %u not converted (celebrations.bin)", xl);
        return 0xA0;
    }
    std::lock_guard<std::mutex> lock(g_borrow_lock);
    for (uint32_t u = 159; u > 0x29; u--) {
        bool busy = false;
        for (uint32_t t : taken) busy |= t == u;
        for (const Borrow& b : g_borrowed) busy |= b.loader == loader && b.item == u;
        if (busy) continue;
        g_borrowed.push_back({loader, u, it->sector, it->sectors});
        LOGI("xl celebration: XL item %u as item %u", xl, u);
        return u;
    }
    return 0xA0;
}

}  // namespace

// [[hook]] at 0xF7C10 (the item loader's reset, ecx = loader): the numbers its last cut borrowed are free again
// (the borrowing cut's own reset comes right after its setup borrowed them)
void Dw3XlItemsReset(X86Context& ctx, uint8_t* base) {
    (void)base;
    std::lock_guard<std::mutex> lock(g_borrow_lock);
    for (Borrow& b : g_borrowed)
        if (b.loader == ctx.ecx) b.resets++;
    std::erase_if(g_borrowed, [&](const Borrow& b) { return b.loader == ctx.ecx && b.resets >= 2; });
}

// [[hook]] at 0xF7CB6 (loading item edi into loader esi), on_true 0xF7CC4 (ecx = sector, eax = sectors): a
// borrowed number reads XL's converted model
bool Dw3XlItemsSector(X86Context& ctx, uint8_t* base) {
    (void)base;
    std::lock_guard<std::mutex> lock(g_borrow_lock);
    for (const Borrow& b : g_borrowed)
        if (b.loader == ctx.esi && b.item == ctx.edi) {
            LOGI("xl celebration: item %u from sector 0x%X (%u)", b.item, b.sector, b.sectors);
            ctx.ecx = b.sector;
            ctx.eax = b.sectors;
            return true;
        }
    return false;
}

// --- cut 7, XL shot 55 (Zhang Jiao, all variants): Zhang Jiao and his brothers Zhang Liang and Zhang Bao (XL items 164 / 165), one
// camera, 360 frames; XL 0x5FD1E8 / 0x5FDC30 (notes/xl_celeb_cut7.md). Key 7 holds a neutral 0x21.
// [[hook]] at 0x12BFB1 (setup's item switch; esi = this), on_true 0x12C3AA
bool Dw3XlC7Setup(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_xl_shots[7] == 54) {   // Lu Bu: his group-6 officer twice, item 0x21 (extra loader) as slot 1's model
        uint32_t self = ctx.esi, owner = R32(self + 4), lead = R32(0x5A4698), extra = owner + 0x2504;
        ::kernel::G<uint32_t>(self + 0x1C) = lead;
        ::kernel::G<uint32_t>(self + 0x20) = lead;
        This(ctx, R32(R32(extra)), extra, {R32(ctx.esp + 0x10), R32(ctx.esp + 0x14), owner + 0x444});
        This(ctx, 0xF7EE0, extra, {0x21});
        if (This(ctx, 0xF7F40, extra, {}))
            ::kernel::G<uint32_t>(self + 0x54) =
                ::kernel::CallGuest(ctx, kInstance, {R32(ctx.esp + 0x10), This(ctx, kItemModel, extra, {0x21})});
        ::kernel::G<uint32_t>(self + 0x14) = 2;
        ::kernel::G<uint32_t>(self + 0x18) = 2;
        ::kernel::G<uint32_t>(self + 0xD58) = 1;
        ::kernel::G<uint32_t>(self + 0xD5C) = 1;
        return true;
    }
    if (g_xl_shots[7] != 55) return false;
    uint32_t self = ctx.esi, loader = R32(self + 4) + 0x46C, lead = R32(0x5A4698);
    uint32_t a = BorrowItem(loader, 164, {lead});
    uint32_t b = BorrowItem(loader, 165, {lead, a});
    ::kernel::G<uint32_t>(self + 0x1C) = lead;
    ::kernel::G<uint32_t>(self + 0x20) = a;
    ::kernel::G<uint32_t>(self + 0x24) = b;
    ::kernel::G<uint32_t>(self + 0x14) = 3;
    ::kernel::G<uint32_t>(self + 0x18) = 1;
    for (uint32_t k = 0; k < 3; k++) ::kernel::G<uint32_t>(self + 0xD58 + 4 * k) = 1;
    return true;
}

// [[hook]] at 0x12C7E2 (setup's chunk loads), on_true 0x12CE16
bool Dw3XlC7Load(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_xl_shots[7] == 54) {   // Lu Bu: camera A, his motion A, camera B, motion B
        static constexpr uint32_t kChunks54[4][2] = {{0x14C9, 10}, {0x14D3, 31}, {0x14F2, 3}, {0x14F5, 5}};
        for (auto& c : kChunks54) LoadChunk(ctx, c[0], c[1]);
        return true;
    }
    if (g_xl_shots[7] != 55) return false;
    static constexpr uint32_t kChunks[4][2] = {{0x185C, 0xC}, {0x1834, 0x12}, {0x1820, 0x14}, {0x1846, 0x16}};
    for (auto& c : kChunks) LoadChunk(ctx, c[0], c[1]);
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
// XL's changes to shots both games have (notes/xl_celeb_shared.md), for XL's scripts only
constexpr uint32_t kKingdomAddr = 0x5A4570;

// [[hook]] at 0x11274B (cut 1's frame, after the camera 0x10D410; esi = this): under kingdom 3 XL lifts eye and
// target 20 units along the view's up axis (XL 0x635B10(scene, 0, 20)) and rebuilds the view (0x10DF80)
void Dw3XlC1CameraLift(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_xl_script || R32(kKingdomAddr) != 3) return;
    uint32_t sc = R32(ctx.esi + 4);
    auto F = [](uint32_t a) -> float& { return ::kernel::G<float>(a); };
    float up[3] = {F(sc + 0x44), F(sc + 0x54), F(sc + 0x64)};
    for (int i = 0; i < 3; i++) {
        F(sc + 4 * i) += 20.0f * up[i];
        F(sc + 0x10 + 4 * i) += 20.0f * up[i];
    }
    ::kernel::CallGuest(ctx, 0x10DF80, {sc, 0x26B0EC});
}

// [[hook]] at 0x11119A (cut 5 setup end; esi = this, [esi+0x18] = shot), on_true 0x1111B0: XL plays no kingdom-3
// torches in shot 0x1B (its fireworks shot)
bool Dw3XlC5NoFireSetup(X86Context& ctx, uint8_t* base) {
    (void)base;
    return g_xl_script && R32(ctx.esi + 0x18) == 0x1B;
}

// [[hook]] at 0x1106D1 (cut 5 frame's kingdom-3 block), on_true 0x11076A: the same, every frame
bool Dw3XlC5NoFire(X86Context& ctx, uint8_t* base) {
    (void)base;
    return g_xl_script && R32(ctx.esi + 0x18) == 0x1B;
}

// ---------------------------------------------------------------------------------------------------------------
// cut 8, XL shot 72 (Zhang Jiao, variant 3): Zhang Jiao, his brothers Zhang Liang and Zhang Bao (XL 164 / 165) and six soldiers (Xbox
// item 0x80) holding torches: six SMCd flame emitters (the Xbox's own class and callback 0x11FAC0, as its shot 49),
// one on each soldier, texture pack Xbox 0x3BB7 (XL 0x4215). XL 0x5FFAE8 / 0x601290 (notes/xl_celeb_cut8.md).
// Key 8 holds a neutral 0x21.
namespace {

uint32_t g_c8_smcd[6] = {};
uint32_t g_c8_tables = 0;   // guest: 6 tables (0x40) + 7 descriptors (0x60)

// XL 0x66C780 0x66C660 0x66C720 0x66C6C0 0x66C7E0 0x66C840 (torch i) and 0x66C8A0 (shared): 23 words, then the
// callback (XL 0x5D5BA0 = Xbox 0x11FAC0)
constexpr uint32_t kC8Desc[7][23] = {
    {0x42AFC9E2, 0xC23E34A2, 0xC06AAF79, 0, 0x41B475F7, 0x422E5581, 0xC1C3DC29, 0, 0x41C121FF, 0x4216EA30, 0x42B2D0B1, 0,
     0xC0231A22, 0xC2C68DED, 0x41ECCED9, 0x3F800000, 0x41700000, 0, 0x4479C000, 0x43480000, 0x3E000000, 0x40000000, 0},
    {0x42D0E979, 0x41D79C78, 0xB501C16A, 0, 0xC16FB439, 0x4268413B, 0xC1DF9100, 0, 0xC13125AF, 0x422BA48F, 0x42BE2F42, 0,
     0x4233D965, 0xC2D39AA0, 0x41E3B368, 0x3F800000, 0x41A00000, 0, 0x4479C000, 0x43480000, 0x3E800000, 0x40000000, 0},
    {0x42C80000, 0, 0, 0, 0, 0x42B3B717, 0xC27C16F0, 0, 0, 0x41FA87C8, 0x42329A86, 0,
     0x40E95B57, 0x4287B176, 0x42959604, 0x3F800000, 0x41700000, 0, 0x4479C000, 0x43480000, 0x3E000000, 0x40000000, 0},
    {0x42ABBBA6, 0xC1858241, 0x413D8CE7, 0, 0x4187C2F8, 0x42683B99, 0xC224DB57, 0, 0x352371B5, 0x428C6F5C, 0x42C5D488, 0,
     0x4128872B, 0xC28D5D7E, 0x422B2DE0, 0x3F800000, 0x41700000, 0, 0x4479C000, 0x43480000, 0x3E000000, 0x40000000, 0},
    {0x42D02F1B, 0x41E775F7, 0xC197E979, 0, 0xC21D6F1B, 0x42C5F0A4, 0xC281E979, 0, 0xB5877699, 0x42630083, 0x42ACEF76, 0,
     0x4153809D, 0x41AF1931, 0x41CAB5DD, 0x3F800000, 0x41A00000, 0, 0x4479C000, 0x43480000, 0x3E000000, 0x40000000, 0},
    {0x4249D35B, 0x41F31F21, 0xC01935FC, 0, 0xC293A20C, 0x42F74396, 0x415A79A7, 0, 0x41109D93, 0xC0D0670E, 0x42D7A76D, 0,
     0xC2124831, 0xC2396993, 0x412FB50B, 0x3F800000, 0x41A00000, 0, 0x4479C000, 0x43480000, 0x3E000000, 0x40000000, 0},
    {0x430F67F0, 0, 0, 0, 0, 0x4324C6A8, 0x42439048, 0, 0, 0xC206D9E8, 0x42E33E77, 0,
     0x4119AF8E, 0xC0AB3E6C, 0x419048E9, 0x3F800000, 0x41200000, 0, 0x4479C000, 0x43480000, 0x3E000000, 0x40000000, 0},
};
// torch i's start, seconds as float bits: 2.216 1.75 2.0 1.883 2.33 2.8
constexpr uint32_t kC8Time[6] = {0x400DD2F2, 0x3FE00000, 0x40000000, 0x3FF10625, 0x40151EB8, 0x40333333};

uint32_t C8Tables() {
    if (g_c8_tables) return g_c8_tables;
    uint32_t t = mem::AllocSystem(6 * 0x40 + 7 * 0x60, 16);
    uint32_t d = t + 6 * 0x40;
    for (uint32_t k = 0; k < 7; k++) {
        for (uint32_t w = 0; w < 23; w++) ::kernel::G<uint32_t>(d + 0x60 * k + 4 * w) = kC8Desc[k][w];
        ::kernel::G<uint32_t>(d + 0x60 * k + 0x5C) = 0x11FAC0;
    }
    for (uint32_t i = 0; i < 6; i++) {
        uint32_t r = t + 0x40 * i;
        uint32_t rec[16] = {0, 0, 0, 0, 0, kC8Time[i], 4, d + 0x60 * i, 0, kC8Time[i], 4, d + 0x60 * 6, 1, 0, 3, 0};
        for (uint32_t w = 0; w < 16; w++) ::kernel::G<uint32_t>(r + 4 * w) = rec[w];
    }
    g_c8_tables = t;
    return t;
}

bool Shot72() { return g_xl_shots[8] == 72; }

// cut 8, XL shots 68 / 69 (Yuan Shao's mahjong, variants 3 / 2): group 7's four, XL's props 166-169 (68) / 170-174
// (69), XL stage type 0x19 = type 0x18 with its model chunk replaced (XL 0x2CCD x 0x1F, a TMD2, converted by
// tools/xl/models/tmd2_convert.py into xlwork/oped_items/stage19.bin, served at kStage19Sector from oped.ovl).
// XL 0x5FF990 / 0x5FFA00 (items), 0x600590 / 0x600690 (loads), 0x5FE4E8 (68's drift).
constexpr uint32_t kStage19Sector = 0x34000, kStage19Sectors = 0x15;
bool Shot68or69() { return g_xl_shots[8] == 68 || g_xl_shots[8] == 69; }
uint32_t g_c8_drift[4] = {0xA0, 0xA0, 0xA0, 0xA0};   // shot 68: the item numbers XL 166-169 borrowed
bool g_c8_stage19 = false;                            // the next type-0x18 stage is XL's type 0x19
bool C8Effects() {
    for (uint32_t o : g_c8_smcd)
        if (o) return true;
    return false;
}

// cut 8, XL shots 70 / 71 (Zhang Jiao, variants 1 / 2): Zhang Jiao and his brothers (XL 164 / 165), XL 0x5FFA78 /
// 0x5FFAB0 (items), 0x600DA0 / 0x600FE0 (effects). XL-only effect code (overlay 0x6014A0-0x601690, main ELF
// 0x247F70-0x248A44, overlay 0x5D5650) redone here on the Xbox's sprite manager (notes/xl_sprites.md):
// - 70, class A (XL vtbl 0x2CF950, table 0x66BFB0 = enable + one continuous descriptor 0x66BF50, callback 0x2483B0):
//   from 2.3 s to 3.0 s, 250 per second (ramped by 1 - e^(-15 (t - 2.3)), tapering linearly to 0 at 3.0) flame
//   sprites on a 180 x 100 ellipse (radius scaled by the same ramp) at (0, 0, 50); each rises and grows (0x2486B0:
//   height 50 -> 600 at rate 6/s, y -= 0.4 * the growth, alpha 64 fading at 6/s), lives 0.5 s, animates through the
//   kingdom-3 pack's flame atlas (texture 2, 8 x 2 cells at 30 fps), drawn SRC_ALPHA / ONE (sprite +0x9C = 2).
// - 71, class B (XL vtbl 0x2CF910, table 0x66C100): three one-shot sprites at 1.5 / 1.55 / 1.9 s, the crystals of
//   XL pack 0x4E00 (textures 0-2) at (-100.6 / 0 / 100.6, -100, 130), 160 x 240, alpha fading in to 64 in 0.05 s,
//   kept to the end (0x2481E0 / 0x2482C0); with each, an SMCd (the Xbox's class, colour 0x80 grey, pack 0x3BB7) burst
//   of 20 flames from that crystal's 70 x 100 x 70 ellipsoid, flying out level at 100-300 / s (XL 0x5D5650, here
//   C8Burst), and the 0x6200 emitter (the Xbox's class, its callback 0x127160) flashing 8 sparkles (pack 0x4E00
//   texture 3) over them.
// XL's sprite sizes are half sizes (0x63DA40 draws centre +- size); the Xbox's are full sizes (0x11D340: +- size/2).
// XL's world is the PS2's: the Xbox's has y and z negated (its own effect code rotates XL-style data by pi about x).
constexpr uint32_t kPack71Sector = 0x36000, kPack71Sectors = 53;   // tools/xl/make_celebrations.py C8_PACK_SECTOR
constexpr uint32_t kKeepAlive = 0x140F70;                           // int cb(rec, dt) { return 1; }
constexpr uint32_t kSmcdParams = 0x1E65F4;                          // {drag 15, y accel 98, ...} (XL 0x659F80)
constexpr float kDt = 1.0f / 60.0f;

bool Shot70() { return g_xl_shots[8] == 70; }
bool Shot71() { return g_xl_shots[8] == 71; }
bool ShotZhangJiao() { return g_xl_shots[8] >= 70 && g_xl_shots[8] <= 72; }

struct C8Slot {   // XL's 0x20-byte ring slot of classes A / B (pos, then life / height or index, alpha, alive)
    float x = 0, y = 0, z = 0;   // PS2 world
    float life = 0, h = 0, alpha = 0;
    int index = 0;               // B: which crystal
    bool alive = false;
};
struct C8Fx {
    bool a = false, b = false;   // class A (70) / class B (71) running
    uint32_t mgr = 0;            // our sprite manager (additive), host-walked
    uint32_t tex = 0;            // A: the flame atlas; B: pack 0x4E00's first texture
    uint32_t smcd = 0, emitter = 0;   // 71: the Xbox's SMCd and 0x6200 emitter
    float t = 0;                 // the emitters' clock (XL base update: records due when time <= t + dt / 2)
    int fired = 0;               // 71: one-shot records done (B and the SMCd share the times)
    int ring = 0;                // A: XL's ring index (mod 0x80)
    C8Slot slot[0x84];           // A 0..0x7F, B 0x80..0x82
};
C8Fx g_c8fx;
std::mt19937 g_c8_rng{0xC8};
float C8Rand() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(g_c8_rng); }
float& C8F(uint32_t a) { return ::kernel::G<float>(a); }

// shot 71's guest tables: the SMCd's (enable, end: its three bursts are C8Burst) and the 0x6200 emitter's (XL
// 0x66C5C0: enable, 8 one-shots of descriptors 0x66C2C0 + 0x60k, end), descriptors as XL's with callback 0x127160
uint32_t g_c8_tables71 = 0;
constexpr uint32_t kC8SparkXY[8][2] = {{0xC2FB9B23, 0xC33E07AE}, {0xC2303D22, 0xC3167FBE}, {0xC29C7639, 0xC2C474D7},
                                       {0xC237E48F, 0xC334B78D}, {0x423D706F, 0xC32F7062}, {0x42041B8C, 0xC2DEEC8B},
                                       {0x427F4C7E, 0xC335DB23}, {0x42F6D47B, 0xC354651F}};
constexpr uint32_t kC8SparkTime[8] = {0x3FC00000, 0x3FC00000, 0x3FC66666, 0x3FC66666,
                                      0x3FC66666, 0x3FF33333, 0x3FF33333, 0x3FF33333};   // 1.5 1.5 1.55 x3 1.9 x3
uint32_t C8Tables71() {
    if (g_c8_tables71) return g_c8_tables71;
    uint32_t t = mem::AllocSystem(0x20 + 0xA0 + 8 * 0x60, 16);
    auto W = [](uint32_t a, std::initializer_list<uint32_t> v) {
        for (uint32_t x : v) ::kernel::G<uint32_t>(a) = x, a += 4;
    };
    W(t, {0, 0, 0, 0, 1, 0, 3, 0});   // SMCd: enable; phase 1: end
    uint32_t e = t + 0x20, d = e + 0xA0;
    W(e, {0, 0, 0, 0});
    for (uint32_t k = 0; k < 8; k++) {
        W(e + 0x10 + 0x10 * k, {0, kC8SparkTime[k], 4, d + 0x60 * k});
        W(d + 0x60 * k, {0x41F00000, 0, 0, 0, 0, 0x41F00000, 0, 0, 0, 0, 0, 0, kC8SparkXY[k][0], kC8SparkXY[k][1],
                         0x4316A76D, 0x3F800000, 0x3F800000, 0, 0, 0x3F800000, 0x3E800000, 0x3E4CCCCD, 1, 0x127160});
    }
    W(e + 0x90, {1, 0, 3, 0});
    g_c8_tables71 = t;
    return t;
}

// a sprite of slot i on our manager (0x11D200 with the keep-alive callback), its first fields as XL's set-up writes
// them (A 0x2488C0, B 0x2482C0)
void C8Spawn(X86Context& ctx, uint32_t i) {
    static uint32_t pos = mem::AllocSystem(16, 16);
    const C8Slot& p = g_c8fx.slot[i];
    C8F(pos) = p.x, C8F(pos + 4) = -p.y, C8F(pos + 8) = -p.z, C8F(pos + 12) = 1.0f;
    uint32_t rec = ::kernel::CallGuest(ctx, 0x11D200, {g_c8fx.mgr, kKeepAlive, i, pos});
    if (!rec) return;
    ::kernel::G<uint8_t>(rec + 0x65) = 0;
    ::kernel::G<uint8_t>(rec + 0x67) = 0;
    ::kernel::G<uint32_t>(rec + 0x1C) = 0;
    if (i < 0x80) {
        ::kernel::G<uint8_t>(rec + 0x64) = uint8_t(g_c8fx.tex);
        C8F(rec + 0x14) = 600.0f;   // XL 300 (half)
    } else {
        ::kernel::G<uint8_t>(rec + 0x64) = uint8_t(g_c8fx.tex + uint32_t(p.index));
        C8F(rec + 0x04) = 0.0f, C8F(rec + 0x08) = 0.0f, C8F(rec + 0x0C) = 1.0f, C8F(rec + 0x10) = 1.0f;
        C8F(rec + 0x14) = 320.0f, C8F(rec + 0x18) = 480.0f;   // XL 160 x 240 (half; descriptor scale 1)
        ::kernel::G<uint32_t>(rec) = 0x00808080;
    }
}

// XL's sprite callbacks per frame on our manager's records (A 0x2486B0, B 0x2481E0); the dead are unlinked as
// 0x11D150 does
void C8Sprites() {
    uint32_t mgr = g_c8fx.mgr, prev = 0, s = R32(mgr + 8);
    while (s) {
        uint32_t next = R32(s + 0x58), i = R32(s + 0x60);
        C8Slot& p = g_c8fx.slot[i < 0x84 ? i : 0];
        if (i >= 0x84 || !p.alive) {
            if (prev) ::kernel::G<uint32_t>(prev + 0x58) = next;
            else ::kernel::G<uint32_t>(mgr + 8) = next;
            ::kernel::G<uint32_t>(s + 0x58) = R32(mgr + 0xC);
            ::kernel::G<uint32_t>(mgr + 0xC) = s;
            ::kernel::G<uint8_t>(s + 0x66) = 0;
            ::kernel::G<uint32_t>(mgr + 0x14) -= 1;
            s = next;
            continue;
        }
        int a = 0;
        if (i < 0x80) {   // A: rise, grow toward 600, fade, 8 x 2 atlas at 30 fps by age
            float dh = 3.0f * (600.0f - p.h) * kDt / 0.5f;
            p.y -= 0.4f * dh;
            C8F(s + 0x38) = p.x, C8F(s + 0x3C) = -p.y, C8F(s + 0x40) = -p.z, C8F(s + 0x44) = 1.0f;
            p.h += dh;
            p.alpha -= 3.0f * p.alpha * kDt / 0.5f;
            C8F(s + 0x18) = 2.0f * p.h;
            int cell = std::clamp(int(30.0f * (0.5f - p.life)) % 16, 0, 15);
            int col = cell % 8, row = cell / 8;
            const float iu = 0.5f / 512.0f, iv = 0.5f / 256.0f;   // half a texel in (512 x 256): no cell bleeding
            C8F(s + 0x04) = col / 8.0f + iu, C8F(s + 0x08) = row / 2.0f + iv;
            C8F(s + 0x0C) = (col + 1) / 8.0f - iu, C8F(s + 0x10) = (row + 1) / 2.0f - iv;
            p.life -= kDt;
            a = int(p.alpha);
            if (p.life < 0.0f) p.alive = false;   // XL: killed by the next frame's call
        } else {          // B: fade in to 64 in 0.05 s, then stay
            if (p.alpha < 64.0f) p.alpha += 64.0f * kDt / 0.05f;
            else p.alpha = 64.0f;
            a = int(p.alpha);
        }
        // PS2 alpha 0x80 = 1.0, the Xbox's 0xFF; RGB 0x80 = the texture as is (MODULATE2X), as XL's 0x80
        ::kernel::G<uint32_t>(s) = uint32_t(std::clamp(2 * a, 0, 255)) << 24 | 0x808080;
        ::kernel::G<uint8_t>(s + 0x67) = 0;
        prev = s;
        s = next;
    }
}

// class A's continuous descriptor (XL 0x2483B0 with 0x66BF50: rate 250, 2.3 s .. 3.0 s, ellipse 180 x 100 at
// (0, 0, 50), height 50, alpha 64, life 0.5)
void C8UpdateA(X86Context& ctx) {
    float t = g_c8fx.t;
    if (!(2.3f <= t && t < 3.0f)) return;
    float ramp = 1.0f - std::exp(-3.0f * (t - 2.3f) / 0.2f);
    float n = 250.0f * ramp * kDt * (3.0f - t) / (3.0f - 2.3f);
    int k = int(std::floor(n));
    if (C8Rand() < n - float(k)) k++;
    for (int j = 0; j < k; j++) {
        float r = ramp * std::sqrt(C8Rand());
        float ang = 6.2831855f * C8Rand() - 3.1415927f;
        uint32_t i = uint32_t(g_c8fx.ring);
        g_c8fx.ring = (g_c8fx.ring + 1) % 0x80;
        C8Slot& p = g_c8fx.slot[i];
        p.x = 180.0f * r * std::cos(ang);
        p.y = 0.1f * 50.0f;   // y 0, raised by a tenth of the height
        p.z = 100.0f * r * std::sin(ang) + 50.0f;
        p.life = 0.5f, p.h = 50.0f, p.alpha = 64.0f, p.alive = true;
        C8Spawn(ctx, i);
    }
}

// XL 0x5D5650 (shot 71's SMCd descriptors 0x66C150 / 0x66C1B0 / 0x66C210): 20 flames on the ellipsoid 70 x 100 x 70
// round (cx, cy, cz), each flying out level from the centre at 100-300 / s, size 100, alpha 0.1 * 100, life 2; into the
// Xbox SMCd's ring (vtbl +0xC slot, +0x10 spawn = 0x11D200 with its 0x11D9E0 and set-up 0x11E180)
void C8Burst(X86Context& ctx, uint32_t smcd, float cx, float cy, float cz) {
    for (int j = 0; j < 20; j++) {
        float h = 2.0f * C8Rand() - 1.0f;
        float ang = 6.2831855f * C8Rand() - 3.1415927f;
        float rr = std::sqrt(std::max(0.0f, 1.0f - h * h));
        float px = 70.0f * std::cos(ang) * rr, py = 100.0f * std::sin(ang) * rr, pz = 70.0f * h;
        float len = std::sqrt(px * px + pz * pz), speed = 100.0f + C8Rand() * 200.0f;
        float dx = len > 0 ? px / len * speed : 0.0f, dz = len > 0 ? pz / len * speed : 0.0f;
        uint32_t slot = This(ctx, R32(R32(smcd) + 0xC), smcd, {});
        if (!slot) continue;
        C8F(slot) = cx + px, C8F(slot + 4) = -(cy + py), C8F(slot + 8) = -(cz + pz), C8F(slot + 0xC) = 1.0f;
        C8F(slot + 0x10) = dx, C8F(slot + 0x14) = 0.0f, C8F(slot + 0x18) = -dz, C8F(slot + 0x1C) = 0.0f;
        C8F(slot + 0x20) = 2.0f;
        C8F(slot + 0x24) = 100.0f;
        C8F(slot + 0x28) = 0.1f * 100.0f;
        ::kernel::G<uint32_t>(slot + 0x2C) = kSmcdParams;
        This(ctx, R32(R32(smcd) + 0x10), smcd, {slot});
    }
}

// class B's and the SMCd's one-shots (XL 0x66C100 / 0x66C270: 1.5, 1.55, 1.9 s; crystals 0, 1, 2)
void C8UpdateB(X86Context& ctx) {
    static constexpr float kTime[3] = {1.5f, 1.55f, 1.9f};
    static constexpr float kX[3] = {-100.629f, 0.0f, 100.629f};
    while (g_c8fx.fired < 3 && kTime[g_c8fx.fired] <= g_c8fx.t + 0.5f * kDt) {
        int k = g_c8fx.fired++;
        C8Slot& p = g_c8fx.slot[0x80 + k];
        p.x = kX[k], p.y = -100.0f, p.z = 130.0f;
        p.alpha = 0.0f, p.index = k, p.alive = true;
        C8Spawn(ctx, 0x80 + uint32_t(k));
        if (g_c8fx.smcd) C8Burst(ctx, g_c8fx.smcd, kX[k], -100.0f, 130.0f);
    }
}

// loads chunk i of the loader's finished batch into {ptr, size} at slot
void C8Chunk(X86Context& ctx, uint32_t i, uint32_t slot) {
    do {
        This(ctx, kChunkStart, kChunkLoader, {});
    } while (!This(ctx, 0x1088D0, kChunkLoader, {i, slot}));
}

}  // namespace

namespace dw3 {
void XlPackInPlace(bool on);   // src/game/xl_fireworks.cpp: the next 0xF7AD0 registers its pack where it lies
}

namespace {

// shot 70's set-up tail (XL 0x600DA0): class A, its texture the kingdom-3 pack's third (0xF92E0 has just registered
// the pack at [0x5A5294], the count before it, as XL's s2 = [arg+0x56C] read before 0x634250)
void C8Setup70(X86Context& ctx) {
    if (R32(kKingdom) != 3) {
        LOGW("xl celebration: cut 8 shot 70 without the kingdom-3 pack (kingdom %u): no fire ring", R32(kKingdom));
        return;
    }
    g_c8fx.tex = (R32(0x5A5294) & 0xFFFF) + 2;
    g_c8fx.a = g_c8fx.tex < 256;
    LOGI("xl celebration: cut 8 shot 70, fire ring (texture %u)", g_c8fx.tex);
}

// shot 71's set-up tail (XL 0x600FE0): packs XL 0x4E00 (converted, ours) then Xbox 0x3BB7 (XL 0x4215); class B,
// the SMCd (texture s1 + 4, colour {0; 0x80, 0x80, 0x80, 0x64}), the 0x6200 emitter (texture s1 + 3)
void C8Setup71(X86Context& ctx, uint32_t self, uint32_t arg, uint32_t scene) {
    uint32_t s1 = ::kernel::G<uint16_t>(arg + 0x454);
    This(ctx, 0x10E350, kChunkLoader, {});
    This(ctx, kLoadChunk, kChunkLoader, {kPack71Sector, kPack71Sectors, 1});
    This(ctx, kLoadChunk, kChunkLoader, {0x3BB7, 0x43, 1});
    while (!This(ctx, 0x10E400, kChunkLoader, {})) {}
    static uint32_t slot = mem::AllocSystem(16, 16);
    // ours from contiguous memory of its own, registered in place (the loader's buffer is reused later)
    C8Chunk(ctx, 0, slot);
    uint32_t p = R32(slot), n = R32(slot + 4);
    static uint32_t own = 0;
    if (n && n <= kPack71Sectors * 2048) {
        if (!own) own = mem::AllocContiguous((kPack71Sectors * 2048 + 0xFFF) & ~0xFFFu, 0, 0xFFFFFFFF, 0x1000);
        std::memcpy(::kernel::HostPtr(own), ::kernel::HostPtr(p), n);
        ::kernel::G<uint32_t>(slot) = own;
        dw3::XlPackInPlace(true);
        ::kernel::CallGuest(ctx, 0xF7AD0, {arg + 0x444, slot});
        dw3::XlPackInPlace(false);
    }
    uint32_t mid = ::kernel::G<uint16_t>(arg + 0x454);
    C8Chunk(ctx, 1, slot);
    ::kernel::CallGuest(ctx, 0xF7AD0, {arg + 0x444, slot});
    uint32_t now = ::kernel::G<uint16_t>(arg + 0x454);
    if (mid != s1 + 4 || now != s1 + 5) {
        LOGW("xl celebration: cut 8 shot 71 textures %u -> %u -> %u (want +4, +1): no crystals", s1, mid, now);
        return;
    }
    g_c8fx.tex = s1;
    g_c8fx.b = now <= 256;
    uint32_t tables = C8Tables71();
    uint32_t o = ::kernel::CallGuest(ctx, 0x1414F0, {0x7980, scene});
    if (o) {
        ::kernel::G<uint32_t>(o + 0x7960) = 1;
        ::kernel::G<uint32_t>(o + 0x7964) = 0x64434D53;   // "SMCd"
        ::kernel::G<uint32_t>(o) = 0x1E6458;
        This(ctx, 0x11FDD0, o, {0, self + 0x650, tables, s1 + 4, 0, 0x64808080});
        ::kernel::G<uint32_t>(o + 0x7970) = 0;
        g_c8fx.smcd = o;
    }
    uint32_t e = ::kernel::CallGuest(ctx, 0x1414F0, {0x6200, scene});
    if (e) {
        std::memset(::kernel::HostPtr(e), 0, 0x6200);
        ::kernel::G<uint32_t>(e) = 0x1E5C98;
        This(ctx, 0x1279A0, e, {scene, 0, tables + 0x20, s1 + 3});
        g_c8fx.emitter = e;
    }
    LOGI("xl celebration: cut 8 shot 71, crystals (textures %u..%u)", s1, now - 1);
}

}  // namespace

// [[hook]] at 0x116D38 (setup's item switch; esi = this), on_true 0x1171E7: Zhang Jiao, his brothers, six soldiers
// 68 / 69: group 7's four (flags 1) and XL's props 166-169 / 170-174 (flags 0)
bool Dw3XlC8Setup(X86Context& ctx, uint8_t* base) {
    (void)base;
    std::memset(g_c8_smcd, 0, sizeof g_c8_smcd);
    g_c8fx = C8Fx{};
    for (uint32_t& d : g_c8_drift) d = 0xA0;
    if (Shot68or69()) {
        uint32_t self = ctx.esi, loader = R32(self + 4) + 0x46C;
        uint32_t g[4] = {R32(0x5A46C0), R32(0x5A46C4), R32(0x5A46C8), R32(0x5A46CC)};
        uint32_t first = g_xl_shots[8] == 68 ? 166 : 170, n = g_xl_shots[8] == 68 ? 4 : 5;
        uint32_t b[5] = {0xA0, 0xA0, 0xA0, 0xA0, 0xA0};
        for (uint32_t k = 0; k < n; k++)
            b[k] = dw3::xlc::BorrowItem(loader, first + k, {g[0], g[1], g[2], g[3], b[0], b[1], b[2], b[3]});
        for (uint32_t k = 0; k < 4; k++) {
            ::kernel::G<uint32_t>(self + 0x18 + 4 * k) = g[k];
            ::kernel::G<uint32_t>(self + 0x620 + 4 * k) = 1;
        }
        for (uint32_t k = 0; k < n; k++) ::kernel::G<uint32_t>(self + 0x28 + 4 * k) = b[k];
        if (g_xl_shots[8] == 68)
            for (uint32_t k = 0; k < 4; k++) g_c8_drift[k] = b[k];
        ::kernel::G<uint32_t>(self + 0x14) = 4 + n;
        LOGI("xl celebration: cut 8 shot %u, %u slots", g_xl_shots[8], 4 + n);
        return true;
    }
    if (Shot70() || Shot71()) {   // XL 0x5FFA78 / 0x5FFAB0: Zhang Jiao and his brothers
        uint32_t self = ctx.esi, loader = R32(self + 4) + 0x46C, lead = R32(0x5A46C0);
        uint32_t a = BorrowItem(loader, 164, {lead});
        uint32_t b = BorrowItem(loader, 165, {lead, a});
        uint32_t items[3] = {lead, a, b};
        for (uint32_t k = 0; k < 3; k++) {
            ::kernel::G<uint32_t>(self + 0x18 + 4 * k) = items[k];
            ::kernel::G<uint32_t>(self + 0x620 + 4 * k) = 1;
        }
        ::kernel::G<uint32_t>(self + 0x14) = 3;
        return true;
    }
    if (!Shot72()) return false;
    uint32_t self = ctx.esi, loader = R32(self + 4) + 0x46C, lead = R32(0x5A46C0);
    uint32_t a = BorrowItem(loader, 164, {lead, 0x80});
    uint32_t b = BorrowItem(loader, 165, {lead, 0x80, a});
    uint32_t items[9] = {lead, a, b, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80};
    for (uint32_t k = 0; k < 9; k++) {
        ::kernel::G<uint32_t>(self + 0x18 + 4 * k) = items[k];
        ::kernel::G<uint32_t>(self + 0x620 + 4 * k) = 1;
    }
    ::kernel::G<uint32_t>(self + 0x14) = 9;
    return true;
}

// [[hook]] at 0x1174AC (setup's chunk loads), on_true 0x117C29: camera, the three men's motions, six soldiers'; 68 /
// 69: camera, the four officers' motions, the props' (the Xbox loop at 0x117C29 hands them out: motion list all 0,
// chunks - 1 = slot count)
bool Dw3XlC8Load(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (Shot68or69()) {
        static constexpr uint32_t k68[9][2] = {{0x19DB, 6}, {0x19F8, 9}, {0x1A01, 7}, {0x1A08, 7}, {0x1A0F, 7},
                                               {0x19F0, 8}, {0x19EB, 8}, {0x19E1, 5}, {0x19E6, 5}};
        static constexpr uint32_t k69[10][2] = {{0x1A16, 6},  {0x1A21, 10}, {0x1A2B, 12}, {0x1A37, 13}, {0x1A45, 13},
                                                {0x1A1F, 1}, {0x1A1C, 1},  {0x1A1D, 1},  {0x1A20, 1},  {0x1A1E, 1}};
        if (g_xl_shots[8] == 68)
            for (auto& c : k68) LoadChunk(ctx, c[0], c[1]);
        else
            for (auto& c : k69) LoadChunk(ctx, c[0], c[1]);
        return true;
    }
    if (Shot70() || Shot71()) {   // camera, Zhang Jiao's and his brothers' motions (XL 0x5FFE4C)
        static constexpr uint32_t k70[4][2] = {{0x1A70, 6}, {0x1A5D, 7}, {0x1A64, 12}, {0x1A52, 11}};
        static constexpr uint32_t k71[4][2] = {{0x1A84, 6}, {0x1A7B, 5}, {0x1A80, 4}, {0x1A76, 5}};
        for (auto& c : Shot70() ? k70 : k71) LoadChunk(ctx, c[0], c[1]);
        return true;
    }
    if (!Shot72()) return false;
    static constexpr uint32_t kChunks[10][2] = {{0x1AC6, 6}, {0x1A92, 10}, {0x1A9C, 12}, {0x1A8A, 8}, {0x1AA8, 5},
                                                {0x1AAD, 5}, {0x1AB2, 5},  {0x1AB7, 5},  {0x1ABC, 5}, {0x1AC1, 5}};
    for (auto& c : kChunks) LoadChunk(ctx, c[0], c[1]);
    return true;
}

// [[hook]] at 0x117E5E (setup tail, ecx = key 8, edi = arg, esi = this), on_true 0x117FBE (eax = 0): the torches
bool Dw3XlC8Effects(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!ShotZhangJiao()) return false;
    uint32_t self = ctx.esi, arg = ctx.edi;
    uint32_t scene = kChunkLoader + R32(kChunkLoader + 0xDC) * 0x28 + 0x14;
    uint32_t particles = self + 0x650;
    ::kernel::CallGuest(ctx, 0x11D050, {scene, particles, 0x100});
    if (Shot70() || Shot71()) {
        static uint32_t own = mem::AllocSystem(0x18, 16);   // our sprites' manager (blended apart from the SMCd's)
        g_c8fx.mgr = own;
        ::kernel::CallGuest(ctx, 0x11D050, {scene, own, 0x100});
        if (Shot70()) C8Setup70(ctx);
        else C8Setup71(ctx, self, arg, scene);
        ctx.eax = 0;
        return true;
    }
    uint32_t tex = ::kernel::G<uint16_t>(arg + 0x454);
    This(ctx, 0x10E350, kChunkLoader, {});
    This(ctx, kLoadChunk, kChunkLoader, {0x3BB7, 0x43, 1});   // the Xbox's own copy of XL's pack 0x4215
    while (!This(ctx, 0x10E400, kChunkLoader, {})) {}
    static uint32_t slot = mem::AllocSystem(16, 16);
    do {
        This(ctx, kChunkStart, kChunkLoader, {});
    } while (!This(ctx, 0x1088D0, kChunkLoader, {0, slot}));
    ::kernel::CallGuest(ctx, 0xF7AD0, {arg + 0x444, slot});
    uint32_t tables = C8Tables();
    uint32_t count = R32(self + 0x14);
    for (uint32_t i = 0; i < 6; i++) {
        uint32_t o = ::kernel::CallGuest(ctx, 0x1414F0, {0x7980, scene});
        if (!o) continue;
        ::kernel::G<uint32_t>(o + 0x7960) = 1;
        ::kernel::G<uint32_t>(o + 0x7964) = 0x64434D53;   // "SMCd"
        ::kernel::G<uint32_t>(o) = 0x1E6458;
        uint32_t parent = R32(self + 0x44 + 4 * (count - 6 + i));
        This(ctx, 0x11FDD0, o, {parent, particles, tables + 0x40 * i, tex, 0, 0x643C403E});
        ::kernel::G<uint32_t>(o + 0x7970) = 0;
        g_c8_smcd[i] = o;
    }
    LOGI("xl celebration: cut 8 shot 72, six torches (texture %u)", tex);
    ctx.eax = 0;
    return true;
}

// [[hook]] at 0x1165BC (per-frame, after the camera; ebx = this): the torches' update
void Dw3XlC8Update(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_c8fx.a || g_c8fx.b) {   // 70 / 71: the objects' updates (XL 0x5FE9F8..), then the sprites
        if (g_c8fx.smcd) This(ctx, R32(R32(g_c8fx.smcd) + 0x14), g_c8fx.smcd, {0, 0x3C888889});
        if (g_c8fx.emitter) This(ctx, R32(R32(g_c8fx.emitter) + 0x14), g_c8fx.emitter, {0, 0x3C888889});
        if (g_c8fx.a) C8UpdateA(ctx);
        if (g_c8fx.b) C8UpdateB(ctx);
        g_c8fx.t += kDt;
        if (g_c8fx.smcd) ::kernel::CallGuest(ctx, 0x11D150, {ctx.ebx + 0x650, 0x3C888889});
        C8Sprites();
        return;
    }
    if (!Shot72() || !C8Effects()) return;
    for (uint32_t o : g_c8_smcd)
        if (o) This(ctx, R32(R32(o) + 0x14), o, {0, 0x3C888889});
    ::kernel::CallGuest(ctx, 0x11D150, {ctx.ebx + 0x650, 0x3C888889});
}

// [[hook]] at 0x1168EA (per-frame kingdom-3 block), on_true 0x116983: XL plays no kingdom-3 fire in shots 70-72
bool Dw3XlC8NoFire(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    return ShotZhangJiao();
}

// [[hook]] at 0x116A7F (per-frame draw; ebx = this): the torches' sprites
void Dw3XlC8Draw(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_c8fx.a || g_c8fx.b) {   // 70 / 71: the sparkles (their own draw), the SMCd's flames, our sprites additive
        uint32_t c = R32(ctx.ebx + 4);
        if (g_c8fx.emitter) This(ctx, R32(R32(g_c8fx.emitter) + 0x1C), g_c8fx.emitter, {c + 0x448, c});
        if (g_c8fx.smcd) {
            ::kernel::CallGuest(ctx, 0x108FF0, {c, 0});
            ::kernel::CallGuest(ctx, 0x11CFD0, {c});
            ::kernel::CallGuest(ctx, 0x11D570, {c + 0x448, c, ctx.ebx + 0x650});
            ::kernel::CallGuest(ctx, 0x108FF0, {c, 1});
        }
        if (R32(g_c8fx.mgr + 0x14)) {   // XL sprite +0x9C = 2: GS ALPHA 0x48 = Cs * As + Cd (SRC_ALPHA / ONE)
            ::kernel::CallGuest(ctx, 0x105B10, {1});
            ::kernel::CallGuest(ctx, 0x105B90, {1});
            ::kernel::CallGuest(ctx, 0x105AF0, {0});
            ::kernel::CallGuest(ctx, 0x108FF0, {c, 0});
            ::kernel::CallGuest(ctx, 0x11CFD0, {c});
            ::kernel::CallGuest(ctx, 0x11D570, {c + 0x448, c, g_c8fx.mgr});
            ::kernel::CallGuest(ctx, 0x108FF0, {c, 1});
            ::kernel::CallGuest(ctx, 0x105AF0, {1});
            ::kernel::CallGuest(ctx, 0x105B10, {0});
            ::kernel::CallGuest(ctx, 0x105B90, {0});
        }
        return;
    }
    if (!Shot72() || !C8Effects()) return;
    uint32_t c = R32(ctx.ebx + 4);
    ::kernel::CallGuest(ctx, 0x108FF0, {c, 0});
    ::kernel::CallGuest(ctx, 0x11CFD0, {c});
    ::kernel::CallGuest(ctx, 0x11D570, {c + 0x448, c, ctx.ebx + 0x650});
    ::kernel::CallGuest(ctx, 0x108FF0, {c, 1});
}

// [[hook]] at 0x116B9A (setup's stage type, eax = key 8, [esp+0x10] already stored; the shot-0x2F test fell
// through), on_true 0x116CE3 (eax = type): 68 / 69 take XL's stage type 0x19 = the Xbox's type 0x18 (0x141CD0 ->
// vtbl 0x1EB1FC, init 0x14EBE0) with its model chunk swapped (Dw3XlStage19Sector)
bool Dw3XlC8Stage(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_c8_stage19 = false;
    if (!Shot68or69()) return false;
    g_c8_stage19 = true;
    ctx.eax = 0x18;
    return true;
}

// [[hook]] at 0x14EBF1 (type-0x18 stage init's load loop over its sector table 0x26F910: {0x2250, 0xA4} textures,
// {0x22F4, 0x94} model; esi = entry), on_true 0x14EBF6 (edx = sector, ecx = sectors): for XL's type 0x19 the model is
// XL 0x2CCD converted (its texture chunk XL 0x2C29 is byte-identical to type 0x18's, so the Xbox's 0x2250 stays)
bool Dw3XlStage19Sector(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_c8_stage19 || !Shot68or69() || ctx.esi != 0x26F918) return false;
    g_c8_stage19 = false;
    ctx.edx = kStage19Sector;
    ctx.ecx = kStage19Sectors;
    LOGI("xl celebration: cut 8 stage type 0x19 (model from sector 0x%X)", kStage19Sector);
    return true;
}

// [[hook]] at 0x116236 (per-frame motion loop top; ebx = this, esi = ebx+0x44+4k: [esi] instance, [esi-0x2C] item;
// [esp+0x18] frame t, float): shot 68's props XL 166-169 fly off after frame 135 (XL 0x5FE4E8): before their
// motion, instance translation += base + (0, dy, 0), dy = -200/60 - 490 * ((t-135)^2 - (t-134)^2) / 3600, base
// (-1,0,0), (0,0,-1), (-1,0,0), (0,0,1) (XL 0x6592C0..0x6592F0)
void Dw3XlC8Drift(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_xl_shots[8] != 68) return;
    float t = ::kernel::G<float>(ctx.esp + 0x18);
    if (!(t > 135.0f)) return;
    uint32_t item = R32(ctx.esi - 0x2C), inst = R32(ctx.esi);
    static constexpr float kBase[4][2] = {{-1.0f, 0.0f}, {0.0f, -1.0f}, {-1.0f, 0.0f}, {0.0f, 1.0f}};   // x, z
    for (int j = 0; j < 4; j++) {
        if (g_c8_drift[j] == 0xA0 || item != g_c8_drift[j] || !inst) continue;
        const float k = 1.0f / 60.0f;
        float a = t - 135.0f, b = t - 134.0f;
        float dy = k * -200.0f - 490.0f * (k * k * a * a - k * k * b * b);
        ::kernel::G<float>(inst + 0x30) += kBase[j][0];
        ::kernel::G<float>(inst + 0x34) += dy;
        ::kernel::G<float>(inst + 0x38) += kBase[j][1];
    }
}

// ---------------------------------------------------------------------------------------------------------------
// cuts 9 / 10, XL shots 78 / 86: the fireworks finale of every variant 3 (notes/xl_celeb_cut9_10.md). The script
// keeps XL's 78 / 86 as the keys (no Xbox cut-9 / cut-10 code knows them: every switch takes its default).
// 78: phase 0 (480 frames) two of item 0x7E under the fireworks, phase 1 (300) the six of group 8; 86: the two
// props and the fireworks, then the logo tail. The fireworks themselves: xl_fireworks.cpp.
namespace dw3 {
void XlFireworksStart(X86Context& ctx, int cut, uint32_t scene_ctx, uint32_t mgr);   // src/game/xl_fireworks.cpp
void XlFireworksStop();
}
namespace {

bool Shot78() { return g_xl_shots[9] == 78; }
bool Shot86() { return g_xl_shots[10] == 86; }

}  // namespace
namespace dw3 {
bool XlShot78() { return Shot78(); }
bool XlShot86() { return Shot86(); }
}  // namespace dw3

// [[hook]] at 0xF4AD3 (engine set-up's tail), on_true 0xF4BF6: XL keeps shot 86 (the Xbox would swap key 10 for
// 60-62 by the lords' save flags)
bool Dw3XlC10KeepShot(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    return Shot86();
}

// [[hook]] at 0x1189E4 (cut 9 setup's background by kingdom), on_true 0x118A25: shot 78's is 0xE
bool Dw3XlC9Background(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Shot78()) return false;
    ctx.eax = 0xE;
    return true;
}

// [[hook]] at 0x118A64 (cut 9 setup's item switch; esi = this), on_true 0x118B7E: the six of group 8, two phases
bool Dw3XlC9Setup(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Shot78()) return false;
    uint32_t self = ctx.esi;
    for (uint32_t k = 0; k < 6; k++) {
        ::kernel::G<uint32_t>(self + 0x1C + 4 * k) = R32(0x5A46E8 + 4 * k);
        ::kernel::G<uint32_t>(self + 0x1D4C + 4 * k) = 1;
    }
    ::kernel::G<uint32_t>(self + 0x14) = 6;
    ::kernel::G<uint32_t>(self + 0x18) = 2;
    ctx.ebp = 1;
    return true;
}

// [[hook]] at 0x118BBF (cut 9 setup, items added): shot 78 also loads item 0x7E
void Dw3XlC9AddProp(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (Shot78()) This(ctx, kAddItem, R32(ctx.esi + 4) + 0x46C, {0x7E});
}

// [[hook]] at 0x118C37 (cut 9 setup, slots instanced; ctx [esp+0x18]): two of item 0x7E in slots 6 / 7
void Dw3XlC9Props(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Shot78()) return;
    uint32_t self = ctx.esi, scene = R32(ctx.esp + 0x18);
    uint32_t model = This(ctx, kItemModel, R32(self + 4) + 0x46C, {0x7E});
    for (uint32_t k = 6; k < 8; k++) ::kernel::G<uint32_t>(self + 0x44 + 4 * k) = ::kernel::CallGuest(ctx, kInstance, {scene, model});
    ::kernel::G<uint32_t>(self + 0x14) = 8;
}

// [[hook]] at 0x118C68 (cut 9 setup's chunk loads), on_true 0x11919C: shot 78's ten chunks, lip track 1 for the six
bool Dw3XlC9Load(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Shot78()) return false;
    static constexpr uint32_t kChunks[10][2] = {{0x18FE, 16}, {0x18E8, 10}, {0x18F2, 12}, {0x190E, 10}, {0x1918, 6},
                                                {0x191E, 7},  {0x1925, 20}, {0x1939, 12}, {0x1945, 11}, {0x1950, 13}};
    for (auto& c : kChunks) LoadChunk(ctx, c[0], c[1]);
    for (uint32_t k = 0; k < 6; k++) ::kernel::G<uint32_t>(ctx.esp + 0x84 + 4 * k) = 1;
    return true;
}

// [[hook]] at 0x1192A0 (cut 9 setup: chunks to slots, faces; ebp = chunks, ctx [esp+0x18], esi = this), on_true
// 0x119971 (edi = [esp+0xB0], eax = 0; skips the kingdom-3 call as XL does for 78): XL 0x603648
bool Dw3XlC9Slots(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Shot78()) return false;
    uint32_t self = ctx.esi, scene = R32(ctx.esp + 0x18), chunks = ctx.ebp, loader = R32(self + 4) + 0x46C;
    for (uint32_t i = 0; i < chunks; i++) {
        uint32_t p = 0;
        do {
            This(ctx, kChunkStart, kChunkLoader, {});
            p = This(ctx, kChunkGet, kChunkLoader, {i});
        } while (!p);
        uint32_t m = ::kernel::CallGuest(ctx, kConvert, {scene, p});
        if (i == 0 || i == 3) ::kernel::G<uint32_t>(self + 0x15C + 4 * (i / 3)) = m;   // cameras
        else if (i <= 2) ::kernel::G<uint32_t>(self + 0xE4 + 0x18 * i) = m;           // slots 6 / 7, phase 0
        else ::kernel::G<uint32_t>(self + 0x10 + 0x18 * i) = m;                       // slots 0-5, phase 1
    }
    uint32_t frames = ::kernel::G<uint16_t>(R32(self + 0x15C) + 0xE);
    for (uint32_t k = 0; k < 10; k++) {
        if (k >= R32(self + 0x14)) {
            ::kernel::G<uint32_t>(self + 0x174 + 4 * k) = 0;
            ::kernel::G<uint32_t>(self + 0x44 + 4 * k) = 0;
            continue;
        }
        uint32_t item = R32(self + 0x1C + 4 * k);
        if (item >= 0x29) {
            ::kernel::G<uint32_t>(self + 0x174 + 4 * k) = 0;
            continue;
        }
        uint32_t ch = ::kernel::CallGuest(ctx, kInstance, {scene, This(ctx, 0xF7D00, loader, {item})});
        ::kernel::G<uint32_t>(self + 0x174 + 4 * k) = ch;
        ::kernel::CallGuest(ctx, 0x10B390, {ch, R32(self + 0x44 + 4 * k), 3});
        int32_t w = int32_t(R32(ctx.esp + 0x84 + 4 * k));
        if (w <= 0) continue;
        ::kernel::G<uint32_t>(self + 0x19C + 4 * k) = This(ctx, 0xF7D10, loader, {item});
        uint32_t d = ::kernel::CallGuest(ctx, kLipTrack, {uint32_t(w)});
        for (uint32_t p = 0; p < R32(self + 0x18); p++) {
            uint32_t lip = self + 0x12D4 + 0x108 * k + 0x2C * p;
            ::kernel::CallGuest(ctx, kLipStart, {lip, d});
            ::kernel::CallGuest(ctx, kFaceStart, {self + 0x1F4 + 0x1B0 * k + 0x48 * p, lip, frames});
        }
    }
    ctx.edi = R32(ctx.esp + 0xB0);
    ctx.eax = 0;
    LOGI("xl celebration: cut 9 shot 78, %u chunks", chunks);
    return true;
}

// [[hook]] at 0x119AE5 (cut 9 setup's end; esi = this): the fireworks
void Dw3XlC9Fireworks(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (Shot78()) dw3::XlFireworksStart(ctx, 9, R32(ctx.esi + 4), ctx.esi + 0x1D78);
}

// [[hook]] at 0x11885A (cut 9 frame: the kingdom-3 fire block), on_true 0x1188F3: none in shot 78
bool Dw3XlC9NoFire(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    return Shot78();
}

// Shot 78's draws skip a slot until the module has posed it (notes/xl_celeb_cut9_10.md, "Unposed cast"). The six of
// group 8 have no motion in phase 0, so the loop never poses them there. They stay in their bind pose at the origin,
// behind phase 0's camera, as in XL. But a cast member with soft parts (Dong Zhuo's items 20 / 36 / 34) has
// CPU-built vertices that hold garbage (1e10..1e30) until the first pose. The PS2's clipper drops those triangles.
// On the PC they became screen-filling pink / orange slabs. Zhang Jiao's random cast has no such parts.
// The phase posed this frame is the module's phase, less one on the frame where the camera clip just ended (frame
// [esp+0xC] back at 0, phase [esp+0x10] already advanced). ebx = this.
static bool C9Unposed(X86Context& ctx, uint32_t k) {
    if (!Shot78() || k >= 10) return false;
    int32_t posed = int32_t(R32(ctx.esp + 0x10));
    if (::kernel::G<float>(ctx.esp + 0xC) == 0.0f) posed--;
    posed = std::min(posed, 5);
    for (int32_t p = 0; p <= posed; p++)
        if (R32(ctx.ebx + 0x6C + 0x18 * k + 4 * p)) return false;
    return true;
}
// [[hook]] at 0x1187B4 (cut 9's shadow-volume loop; edi = this + 0x44 + 4k), on_true 0x1187C9: none for an unposed slot
bool Dw3XlC9ShadowUnposed(X86Context& ctx, uint8_t* base) {
    (void)base;
    return C9Unposed(ctx, (ctx.edi - ctx.ebx - 0x44) / 4);
}
// [[hook]] at 0x1187F0 (cut 9's +0x174 draw loop; esi = this + 0x174 + 4k), on_true 0x11880B: skip an unposed slot
bool Dw3XlC9HeadUnposed(X86Context& ctx, uint8_t* base) {
    (void)base;
    return C9Unposed(ctx, (ctx.esi - ctx.ebx - 0x174) / 4);
}
// [[hook]] at 0x118822 (cut 9's model draw loop; edi = this + 0x44 + 4k), on_true 0x11883B: skip an unposed slot.
// Past the loop's mov eax, [ebx + 0x14] and add esp, 0xC (0x118835 / 0x118838): the skipped call pushed nothing, so
// landing at 0x118835 dropped 12 bytes of the frame's stack and the cut ended at once (Dong Zhuo / Zhu Rong v3)
bool Dw3XlC9BodyUnposed(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!C9Unposed(ctx, (ctx.edi - ctx.ebx - 0x44) / 4)) return false;
    ctx.eax = R32(ctx.ebx + 0x14);
    return true;
}

// [[hook]] at 0x119BAD (cut 10 setup's background), on_true 0x119BF6: shot 86's is 0xE
bool Dw3XlC10Background(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Shot86()) return false;
    ctx.eax = 0xE;
    return true;
}

// [[hook]] at 0x119F0E (cut 10 setup, past its item switch; esi = this): shot 86 has no cast
void Dw3XlC10Setup(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Shot86()) return;
    ::kernel::G<uint32_t>(ctx.esi + 0x14) = 0;
    ::kernel::G<uint32_t>(ctx.esi + 0x18) = 0;
}

// [[hook]] at 0x119F54 (cut 10 setup, items added): item 0x7E
void Dw3XlC10AddProp(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (Shot86()) This(ctx, kAddItem, R32(ctx.esi + 4) + 0x46C, {0x7E});
}

// [[hook]] at 0x119FC7 (cut 10 setup, slots instanced; ctx [esp+0x10]): two of item 0x7E in slots 0 / 1
void Dw3XlC10Props(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Shot86()) return;
    uint32_t self = ctx.esi, scene = R32(ctx.esp + 0x10);
    uint32_t model = This(ctx, kItemModel, R32(self + 4) + 0x46C, {0x7E});
    for (uint32_t k = 0; k < 2; k++) ::kernel::G<uint32_t>(self + 0x50 + 4 * k) = ::kernel::CallGuest(ctx, kInstance, {scene, model});
    ::kernel::G<uint32_t>(self + 0x14) = 2;
}

// [[hook]] at 0x119FE7 (cut 10 setup's chunk loads), on_true 0x11A61D (the common path: logo, distribution)
bool Dw3XlC10Load(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Shot86()) return false;
    LoadChunk(ctx, 0x19CB, 16);
    LoadChunk(ctx, 0x19B5, 10);
    LoadChunk(ctx, 0x19BF, 12);
    return true;
}

// [[hook]] at 0x11A960 (cut 10 setup's end: the kingdom-3 call), on_true 0x11A976: none in 86; the fireworks
bool Dw3XlC10Fireworks(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Shot86()) return false;
    dw3::XlFireworksStart(ctx, 10, R32(ctx.esi + 4), 0);
    return true;
}

// [[hook]] at 0x11B50B (cut 10 frame: the kingdom-3 block), on_true 0x11B59E: none in 86
bool Dw3XlC10NoFire(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    return Shot86();
}

// --- cut 7, XL shot 54 (Lu Bu, variants 1 / 3; notes/xl_celeb_cut7.md): two phases, item 0x21 attached to Lu Bu
// [[hook]] at 0x12BE72 (cut 7 setup's background; edx = the value XL keeps), on_true 0x12BF68: XL's {46, 51-54}
// set: 0xF / 0x10 / 0x11 / 0xE by kingdom
bool Dw3XlC7Background(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_xl_shots[7] != 54) return false;
    static constexpr uint32_t kBg[4] = {0xF, 0x10, 0x11, 0xE};
    ::kernel::G<uint32_t>(ctx.esp + 0x14) = ctx.edx;
    ctx.ebx = 0;
    ctx.eax = kBg[R32(kKingdomAddr) & 3];
    ctx.edi = R32(ctx.esp + 0x2C);
    return true;
}

// [[hook]] at 0x12C47E (cut 7 setup, after loading: attachments), on_true 0x12C7BC: item 0x21 on Lu Bu at joint 0x15
bool Dw3XlC7Attach(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_xl_shots[7] != 54) return false;
    uint32_t inst = R32(ctx.esi + 0x54);
    if (inst) {
        for (uint32_t i = 0; i < 16; i++) ::kernel::G<uint32_t>(inst + 4 * i) = (i % 5 == 0) ? 0x3F800000 : 0;
        ::kernel::CallGuest(ctx, 0x10B390, {inst, R32(ctx.esi + 0x50), 0x15});
    }
    return true;
}

// [[hook]] at 0x12CF24 (cut 7's chunk to slot for two-phase shots; ecx = chunk index, eax = chunk, edi = scene),
// on_true 0x12CFB7: XL's own map for 54 (camera A, motion A, camera B, motion B)
bool Dw3XlC7Slots(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_xl_shots[7] != 54) return false;
    static constexpr uint32_t kSlot[4] = {0xEC, 0x84, 0xF0, 0x88};
    if (ctx.ecx < 4)
        ::kernel::G<uint32_t>(ctx.esi + kSlot[ctx.ecx]) = ::kernel::CallGuest(ctx, kConvert, {ctx.edi, ctx.eax});
    return true;
}

// [[hook]] at 0xF9410 (the kingdom-3 fire / torch draw, arg = ctx + 0x448): drawn without fog in XL's scripts. The
// draws are additive with fog on, and kingdom 3's night fog is dark blue: the port's fog turned the orange flames
// blue (capture 224742: XL's orange palette bound, fog 1, fog colour 0 0 0.08)
void Dw3XlFireNoFog(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_xl_script) ::kernel::CallGuest(ctx, 0x108FF0, {R32(ctx.esp + 4) - 0x448, 0});
}
// [[hook]] at 0xF9596 (its ret): fog back on
void Dw3XlFireFogBack(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_xl_script) ::kernel::CallGuest(ctx, 0x108FF0, {R32(ctx.esp + 4) - 0x448, 1});
}

// ---------------------------------------------------------------------------------------------------------------
// xl_celebration.h
namespace dw3::xlc {
uint32_t Shot(int cut) { return cut >= 0 && cut < 11 ? g_xl_shots[cut] : 0; }
bool XlScript() { return g_xl_script; }
uint32_t This(X86Context& ctx, uint32_t fn, uint32_t self, std::initializer_list<uint32_t> args) {
    return ::This(ctx, fn, self, args);
}
void LoadChunk(X86Context& ctx, uint32_t xl_sector, uint32_t count) { ::LoadChunk(ctx, xl_sector, count); }
uint32_t ConvertChunk(X86Context& ctx, uint32_t scene, uint32_t i) {
    uint32_t p = 0;
    do {
        ::This(ctx, kChunkStart, kChunkLoader, {});
        p = ::This(ctx, kChunkGet, kChunkLoader, {i});
    } while (!p);
    return ::kernel::CallGuest(ctx, kConvert, {scene, p});
}
uint32_t BorrowItem(uint32_t loader, uint32_t xl, std::initializer_list<uint32_t> taken) {
    return ::BorrowItem(loader, xl, taken);
}
}  // namespace dw3::xlc

// ---- XL's staff roll (F1 "XL's staff credits"; research side-session-notes xl_credits_research.md) ----
// Both games draw the -CIRCUIT- staff roll as one upward scroll of stacked textures, 6272 rows, with the same timing
// (scroll from frame 60 at 1 px a frame, fade from 6880, exit at 7000). The Xbox's is one XFTX block (oped.bns sector
// 0x965D x 0x628: 12 x 512x512 + 512x128, loaded at 0x11A64A); XL's 14 x 640x448 pages (XL OPED.BNS 0xBA62) are
// re-cut into that same layout by tools/xl/make_xl_credits.py and served from oped.ovl at kXlCreditsSector
// (make_celebrations.py CREDITS_SECTOR), so the Xbox's code shows them unchanged. With XL content on, every Musou
// ending's roll is XL's (the user's rule: XL on PS2 is one game, its credits close the base stories too).
namespace {
constexpr uint32_t kXlCreditsSector = 0x3A000, kCreditsSectors = 0x628;
bool g_xl_credits = true;
}  // namespace
namespace dw3 {
bool& XlCreditsSetting() { return g_xl_credits; }
}

// [[hook]] at 0x11A64A, the staff roll's block loaded (push 2; push 0x628; push 0x965D; 0x108660; 0x108770): XL's
// block instead (on_true 0x11A662, the count of chunks loaded counted as stock)
bool Dw3XlCredits(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_xl_credits || !dw3::XlMode()) return false;
    This(ctx, kLoadChunk, kChunkLoader, {kXlCreditsSector, kCreditsSectors, 2});
    LOGI("celebration: XL's staff roll");
    return true;
}
