// XL's Battle at Chi Bi (map 8) over the Xbox's three Chi Bi sides: XL 72 over slot 16, 73 over 17, 74 over 18
// (tools/xl/port_musou_battles.py). XL keeps a second in-battle dialogue file for Zhang Jiao's (74) and Zhu Rong's (75)
// sides (LINKDAT2 2820; 2819 for 72 / 73). The Xbox loads one per map (0xC5D10: file 0x265438[map] + language into a
// buffer, its lines listed at 0x587B78 from 0xC5D47); the map's file is 2819 padded to 2820's size, and for sides 2 / 3
// in XTREME 2820 (xl\runan\msg_map8_side2.bin) is copied over it before the list is made.
// Not ported yet: for 74 / 75 a list skip (XL 0x223B28).
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace dw3 {
bool XlXtreme();   // src/game/xl_mode.cpp
bool XlJapaneseText();
uint32_t SlotPack();   // src/game/lang_korean.cpp: the Japanese slot's pack (0 none, 1 Korean, 2-3 中文)
std::filesystem::path KoreanDir();   // ... its folder
}
std::vector<uint8_t> ReadOverlay(const char* name);   // src/game/xl_ru_nan.cpp

namespace {
constexpr uint32_t kSide = 0x4117A6;
}

// [[hook]] at 0xC5D47, the battle's dialogue file just loaded (eax = its buffer; [ebp + 8] = the map). The file is the
// map's English or Japanese one by Subtitles (0x2469D0, 1 Japanese: 0xC5C92); with XL's Japanese text
// (tools/xl/port_japanese_text.py) the Japanese place holds XL's Japanese 2819 with room for its 2820, which is
// msg_map8_side2_jp.bin. Without it the Japanese buffer gets the English second file, as before.
void Dw3XlChiBiMessages(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (::kernel::R32(ctx.ebp + 8) != 8 || !dw3::XlXtreme() || ::kernel::G<uint8_t>(kSide) < 2 || !ctx.eax) return;
    // Japanese subtitles: XL's Japanese second file, or with a pack in the Japanese slot its own one
    // (src/game/lang_korean.cpp) (each read once; the LANGUAGE row switches between them while the game runs)
    static std::vector<uint8_t> second_pack[4];
    static bool read[4] = {};
    const uint32_t pack = dw3::SlotPack() < 4 ? dw3::SlotPack() : 0;
    if (pack && !read[pack]) {
        read[pack] = true;
        std::ifstream f(dw3::KoreanDir() / "xl" / "msg_map8_side2.bin", std::ios::binary);
        second_pack[pack].assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    }
    static const std::vector<uint8_t> second_ja =
        dw3::XlJapaneseText() ? ReadOverlay("msg_map8_side2_jp.bin") : std::vector<uint8_t>();
    const std::vector<uint8_t>& second_jp = pack ? second_pack[pack] : second_ja;
    bool jp = ::kernel::R32(0x2469D0) == 1 && !second_jp.empty();
    static const std::vector<uint8_t> second_en = ReadOverlay("msg_map8_side2.bin");
    const std::vector<uint8_t>& second = jp ? second_jp : second_en;
    if (second.empty()) {
        LOGW("xl chi bi: msg_map8_side2.bin missing; the side keeps 72 / 73's dialogue");
        return;
    }
    std::memcpy(::kernel::HostPtr(ctx.eax), second.data(), second.size());
    LOGI("xl chi bi: side %u's dialogue (XL 2820%s, %u lines)", ::kernel::G<uint8_t>(kSide), jp ? ", Japanese" : "",
         ::kernel::R32(ctx.eax));
}

// In-battle dialogue lines (action 2 -> 0xC706D -> 0x175D0(map, line): clip 0x1025 + [0x1F3C0C + 2 * map] + line) are
// limited to lines 0-33, the most any Xbox map has; past that the lookup gives clip 0, the placeholder (Zhao Yun's
// "Behold the spear of the Little Dragon"). XL's maps have up to 59 (Chi Bi; Chang Ban 36: Zhuge Liang's "Everyone,
// retreat" on 71 is line 35), all appended by the porter. [[hook]] at 0x175D0 (on_true "ret"): in XTREME, any line
// below 64 of a map's own
bool Dw3XlDialogueLine(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::XlXtreme()) return false;
    uint32_t map = ::kernel::R32(ctx.esp + 4), line = ::kernel::R32(ctx.esp + 8);
    // Chi Bi's sides 2 / 3 (XL 74 / 75) speak 2820's lines, whose voices follow 2819's 32 in the map's list (XL 0x174AE0:
    // line + 0x20 on slots 0x4A / 0x4B)
    bool second = map == 8 && ::kernel::G<uint8_t>(kSide) >= 2 && line < 0x3B - 0x20;
    if (second) line += 0x20;
    if (map > 0x16 || (line <= 0x21 && !second) || line >= 64) return false;
    ctx.eax = uint32_t(int32_t(::kernel::G<int16_t>(0x1F3C0C + 2 * map)) + int32_t(line) + 0x1025);
    return true;
}

// XL's officer lines past the Xbox's (tools/xl/port_musou_battles.py, officer_voices.bin): an officer's own line's
// voice is 0x17560(officer, line) = 0xB46 + [0x1F3A08 + 2 * officer] + line; XL gave some officers more lines than the
// Xbox has voices for (Diao Chan, Lu Bu, Zhu Rong: 25 against 19), so past the Xbox's count the lookup ran into the
// next officer's (Chi Bi, Lu Bu's line 21 played another officer's praise line with "Dummy!!!" text; the text's
// "Dummy!!!" slots are filled from XL's files by the porter). [[hook]] at 0x17560 (on_true "ret"): with XL's content
// applied, those lines take XL's clips; the Xbox's own lines keep theirs (voice packs)
namespace dw3 {
bool XlApplied();   // src/game/xl_mode.cpp
}
bool Dw3XlOfficerLine(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::XlApplied()) return false;
    struct Clip {
        uint8_t officer, line;
        uint32_t clip;
    };
    static const std::vector<Clip> clips = [] {
        std::vector<Clip> v;
        std::vector<uint8_t> d = ReadOverlay("officer_voices.bin");
        if (d.size() < 4) return v;
        uint32_t n;
        std::memcpy(&n, d.data(), 4);
        for (uint32_t i = 0; i < n && 12 + 8 * i <= d.size(); i++) {
            uint32_t c;
            std::memcpy(&c, d.data() + 8 + 8 * i, 4);
            v.push_back({d[4 + 8 * i], d[5 + 8 * i], c});
        }
        return v;
    }();
    uint32_t officer = ::kernel::R32(ctx.esp + 4), line = ::kernel::R32(ctx.esp + 8);
    for (const Clip& c : clips)
        if (c.officer == officer && c.line == line) {
            ctx.eax = c.clip;
            return true;
        }
    return false;
}

// Chi Bi's 3D map (before the battle, the pause screen): its model (file 846) and its heights (847) hold the fleet's two
// layouts, and the flag [0x310100] (XL gp-0x6DB8) picks one (0x29185 -> 0x275D0 draws the pieces of that number). It is
// set as the map opens (0x289A0: the fire's time past, else 0) and by the history's minutes (0x27780). XL 72 / 73 have it
// the other way round on every path (XL 0x2158B0, 0x217500), as Dw3XlChiBiMapPicture's picture. Only the 3D map reads it.
namespace {
void ChiBiFlagInvert() {   // XL 72 / 73 = the Xbox's slots 16 / 17 in XTREME
    uint32_t slot = ::kernel::G<uint8_t>(0x4117A4);
    if (dw3::XlXtreme() && (slot == 16 || slot == 17)) ::kernel::W32(0x310100, ::kernel::R32(0x310100) ? 0 : 1);
}
}  // namespace
// [[hook]] at 0x289E9, the battle start's flag set (both paths)
void Dw3XlChiBiFlagStart(X86Context& ctx, uint8_t* base) {
    (void)ctx; (void)base;
    ChiBiFlagInvert();
}
// [[hook]] at 0x27790, the setter's return
void Dw3XlChiBiFlagSet(X86Context& ctx, uint8_t* base) {
    (void)ctx; (void)base;
    ChiBiFlagInvert();
}

// Chi Bi's fires after a Continue. The Xbox takes "group 2 is open" for "the fire has been": it starts the 13 fires again
// (0x60910) and takes the stage's after-fire light zones, the red sky (0x9AE09 -> 0x9A520, [0x454114]). On Lu Bu's and
// Dong Zhuo's sides the group says only that the ships have moved (XlChiBiFleetStart; builds before 24 Dec had it open from
// the start, so an interim save made before Li Ru's fire came back burning: X). There the marker [0x587860] says it (it is in the save, and 0xC5D80 has it
// back before either runs). The base game's fire scene sets it to 1 (command 16, 0xC5C30); XL's scene for these sides only
// lights the fires (event files 2487 / 2488: command 38, 3-15), so the port adds kFiresLit as they are lit. Only that
// counts: other scenes of these sides move the fleet, bit 0, with no fire (72's event 5, script 14; 73's, script 5).
namespace {
constexpr uint32_t kChiBiMarker = 0x587860, kFiresLit = 2;   // the marker's bit 0 is the game's own (the fleet moved)
bool ChiBiXlSide() {
    uint8_t slot = ::kernel::G<uint8_t>(0x4117A4);
    return dw3::XlXtreme() && (slot == 16 || slot == 17);
}
bool ChiBiBeforeFire() { return ChiBiXlSide() && !(::kernel::R32(kChiBiMarker) & kFiresLit); }
}

// [[hook]] at 0x9AD90, a stage effect starts ([esp + 4] = its number)
void Dw3XlChiBiFireLit(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t effect = ::kernel::R32(ctx.esp + 4);
    if (effect < 3 || effect > 15 || !ChiBiXlSide()) return;
    uint32_t marker = ::kernel::R32(kChiBiMarker);
    if (marker & kFiresLit) return;
    ::kernel::W32(kChiBiMarker, marker | kFiresLit);
    LOGI("xl chi bi: the fires are lit (marker %u)", marker | kFiresLit);
}

// [[hook]] at 0x60910, on_true = 0x609E1 (nothing to start again)
bool Dw3XlChiBiNoFiresYet(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    if (!ChiBiBeforeFire()) return false;
    LOGI("xl chi bi: a continue from before the fire: the fires stay out");
    return true;
}

// [[hook]] at 0x6091A, "is group 2 open" just asked there (eax): past the hook above the fires have been, ships moved or not
void Dw3XlChiBiFiresAgain(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ChiBiXlSide()) ctx.eax = 1;
}

// [[hook]] at 0x9AE0E, the stage's light zones just picked as it loads
void Dw3XlChiBiLightBeforeFire(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    if (ChiBiXlSide()) ::kernel::W32(0x454114, ChiBiBeforeFire() ? 0 : 1);
}

// The fleet of Lu Bu's and Dong Zhuo's sides (XL 72 / 73, slots 16 / 17). The map has its ships twice: group 1's pieces
// (type 4) are shown until the group opens, group 2's (type 3) once it does. These sides start with the second set and get
// the first as the boats arrive (72's event 5, script 14; 73's, script 5: command 15 opens both, command 16 moves the
// fleet), the other way round from the base game. XL's battle start (0x146154 -> 0x167A10) swaps the types, 3 <-> 4 (0x164AB0), and
// the ways through, 2 <-> 4 (0x13D590), and swings the ships' gates a quarter turn, with no mask bit: the event's open is
// still to come. The port opened both groups at the start instead, so the event changed nothing and the boats sailed
// through the ships (X, capture 175632).
namespace {
constexpr uint32_t kGroupMask = 0x452CD0, kFleetGroups = 6;   // bits 1 and 2
constexpr uint32_t kCellsBefore = 0x265220, kCellsAfter = 0x265208;   // 9 and 11 pairs (XL 0x28EC70, 0x28EC50)
constexpr uint32_t kShipCells = 0x265234;   // 8: the cell in the first layout, the cell in the second (XL 0x28EC90)
constexpr float kCell = 5000.0f;

void SwapFleetTypes() {
    auto fleet = [](uint32_t group) { return group == 1 || group == 2; };
    // the drawn pieces (as 0x92210 walks them): 0x10 = hidden
    for (uint32_t o = ::kernel::R32(0x3E4BC8), n = 0; o && n < 4096; o = ::kernel::R32(o + 0x84), n++) {
        if (!fleet(::kernel::G<uint8_t>(o + 0x96)) || ::kernel::G<uint8_t>(o + 0x94)) continue;
        uint8_t& type = ::kernel::G<uint8_t>(o + 0x97);
        if (type == 3) type = 4, ::kernel::W32(o + 0x90, ::kernel::R32(o + 0x90) & ~0x10u);
        else if (type == 4) type = 3, ::kernel::W32(o + 0x90, ::kernel::R32(o + 0x90) | 0x10u);
    }
    // the solid ones: 1 = there
    for (uint32_t o = ::kernel::R32(0x372FEC), n = 0; o && n < 4096; o = ::kernel::R32(o + 0x44), n++) {
        if (!fleet(::kernel::G<uint8_t>(o + 0x5D)) || ::kernel::G<uint8_t>(o + 0x5B)) continue;
        uint8_t& type = ::kernel::G<uint8_t>(o + 0x5F);
        uint16_t& flags = ::kernel::G<uint16_t>(o + 0x56);
        if (type == 3) type = 4, flags |= 1;
        else if (type == 4) type = 3, flags &= 0xFFFE;
    }
    // the ways (as 0x685E0 walks them): 2 opens with its group, 4 shuts with it, 8 = open now
    for (uint32_t list : {0x3D1630u, 0x3D7040u})
        for (uint32_t w = ::kernel::R32(list), n = ::kernel::R32(list + 4); n && n < 4096; w += 0x20, n--) {
            if (!fleet(::kernel::G<uint16_t>(w + 0x1E))) continue;
            uint16_t& flags = ::kernel::G<uint16_t>(w + 0x1C);
            if (flags & 2) flags = uint16_t((flags & ~2) | 4 | 8);
            else if (flags & 4) flags = uint16_t((flags & ~(4 | 8)) | 2);
        }
}

// The map cells of the two layouts' ships (0x3743D0, by 0x40090): 3 = the layout that is gone, 2 = the one that is there
void FleetCells(X86Context& ctx, bool second) {
    auto set = [&](uint32_t list, uint32_t count, uint32_t state) {
        for (uint32_t i = 0; i < count; i++)
            ::kernel::CallGuest(ctx, 0x40090, {::kernel::G<uint8_t>(list + 2 * i), ::kernel::G<uint8_t>(list + 2 * i + 1), state});
    };
    X86Context saved = ctx;
    set(kCellsBefore, 9, second ? 3 : 2);
    set(kCellsAfter, 11, second ? 2 : 3);
    ::kernel::CallGuest(ctx, 0x6F2C0, {0});   // the routes, as 0xC3770 ends
    ctx = saved;
}

// Someone at x, z (map cell cx, cz) on a ship of the second layout: how far the ship goes. XL's boxes (0x28ECB0, 0x28ECE0)
// are the ships' edges outside their cells. XL takes the cells one after the other, so that some go twice (6, 6 -> 6, 5 ->
// 6, 4 ...); here once
bool FleetShift(float x, float z, int cx, int cz, float& dx, float& dz) {
    static const float kEdges[8][6] = {   // from x, z to x, z -> x, z
        {44500, 37200, 45000, 37800, 43800, 27100}, {54900, 25200, 55000, 28000, 54200, 17200},
        {45000, 37200, 45200, 37800, 44300, 27100}, {55000, 25200, 55500, 28000, 54300, 17200},
        {29850, 27200, 30000, 27800, 30300, 22200}, {35000, 27200, 35150, 27800, 35200, 27200},
        {39850, 32200, 40000, 32800, 39650, 32200}, {32250, 35000, 32750, 35650, 32250, 35700}};
    for (const auto& e : kEdges)
        if (x >= e[0] && x < e[2] && z >= e[1] && z < e[3]) {
            dx = e[4] - e[0], dz = e[5] - e[1];
            return true;
        }
    for (uint32_t i = 0; i < 8; i++) {
        const uint32_t c = kShipCells + 4 * i;
        if (cx != ::kernel::G<uint8_t>(c + 2) || cz != ::kernel::G<uint8_t>(c + 3)) continue;
        dx = (float(::kernel::G<uint8_t>(c)) - float(cx)) * kCell;
        dz = (float(::kernel::G<uint8_t>(c + 1)) - float(cz)) * kCell;
        return true;
    }
    return false;
}
// a position (x at pos, z at pos + zoff) moved, and its map cell's two bytes with it
void MoveWithShip(uint32_t pos, uint32_t zoff, uint32_t cell, float dx, float dz) {
    float& x = ::kernel::G<float>(pos);
    float& z = ::kernel::G<float>(pos + zoff);
    x += dx, z += dz;
    if (!cell) return;
    ::kernel::G<uint8_t>(cell) = uint8_t(int(x) / 5000);
    ::kernel::G<uint8_t>(cell + 1) = uint8_t(int(z) / 5000);
}
}  // namespace

// The battle's first check pass (Dw3XlVictoryRelist, xl_victory.cpp), fresh or after a continue
namespace dw3 {
void XlChiBiFleetStart(X86Context& ctx, bool fresh) {
    if (!ChiBiXlSide()) return;
    uint32_t mask = ::kernel::R32(kGroupMask);
    const bool swung = (mask & kFleetGroups) != 0;   // a continue has turned an open group's gates already (0x932F0)
    const bool moved = !fresh && (::kernel::R32(kChiBiMarker) & 1);
    // a save from a build before 24 Dec has both groups open from the start: not opened yet, unless the fleet has moved
    if (!moved) ::kernel::W32(kGroupMask, mask &= ~kFleetGroups);
    SwapFleetTypes();
    X86Context saved = ctx;
    int gates = 0;
    if (!swung)
        for (uint32_t gate = ::kernel::R32(0x452CF4), n = 0; gate && n < 256; gate = ::kernel::R32(gate + 0x44), n++) {
            uint8_t group = ::kernel::G<uint8_t>(gate + 0x4C), dir = ::kernel::G<uint8_t>(gate + 0x4D);
            if ((group != 1 && group != 2) || dir > 1) continue;
            // 0x929F0: ebx = the gate, eax = the axis, ecx = the frames; the angle a frame, 1 = all of them now
            ctx.ebx = gate;
            ctx.eax = 1;
            ctx.ecx = 0xB4;
            ::kernel::CallGuest(ctx, 0x929F0, {dir == 0 ? 0x3C0EFA35u : 0xBC0EFA35u, 1});
            gates++;
        }
    if (moved)
        for (uint32_t group = 1; group <= 2; group++) ::kernel::CallGuest(ctx, 0x92660, {group});
    ctx = saved;
    FleetCells(ctx, !moved);
    LOGI("xl chi bi: the fleet %s (%s, %d gates swung, group mask %08X)", moved ? "has moved" : "in its first place",
         fresh ? "battle start" : "continue", gates, ::kernel::R32(kGroupMask));
}
}  // namespace dw3

// [[hook]] at 0x60794, on_true "ret": a scene moves the fleet (command 16, 0: 0xC3770). XL runs 0x228250 for 72 / 73 (XL
// 0x12FED0): the fleet goes from the second layout to the first, with everyone who stands on it
bool Dw3XlChiBiFleetBack(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!ChiBiXlSide()) return false;
    FleetCells(ctx, false);
    int units = 0, bodies = 0, players = 0;
    float dx, dz;
    // the units: +0 its record (+5 its post's cell), +4 / +8 where it is, +0x14 / +0x18 where it goes, their cells at
    // +0x22 and +0x26; +0x39 0x4A = not on the field as people now (those below are)
    for (uint32_t side = 0; side < 2; side++)
        for (uint32_t n = 0; n < 255; n++) {
            const uint32_t u = 0x3986F8 + side * 0x47B8 + n * 0x48;
            if (::kernel::G<uint8_t>(u + 0x39) == 0x4A)
                for (uint32_t at : {0x04u, 0x14u}) {
                    const uint32_t cell = at == 0x04 ? u + 0x22 : u + 0x26;
                    if (!FleetShift(::kernel::G<float>(u + at), ::kernel::G<float>(u + at + 4), ::kernel::G<uint8_t>(cell),
                                    ::kernel::G<uint8_t>(cell + 1), dx, dz))
                        continue;
                    MoveWithShip(u + at, 4, cell, dx, dz);
                    if (at == 0x04) units++;
                }
            const uint32_t record = ::kernel::R32(u);
            if (!record) continue;
            uint8_t& post = ::kernel::G<uint8_t>(record + 5);
            for (uint32_t i = 0; i < 8; i++) {
                const uint32_t c = kShipCells + 4 * i;
                if ((post >> 4) != ::kernel::G<uint8_t>(c + 2) || (post & 15) != ::kernel::G<uint8_t>(c + 3)) continue;
                post = uint8_t(::kernel::G<uint8_t>(c) << 4 | ::kernel::G<uint8_t>(c + 1));
                break;
            }
        }
    // the squads on the field: 9 people each (+0x60 / +0x68, cell +0x228; +0x160 / +0x168 as last drawn)
    const uint32_t squads = ::kernel::R32(0x3743C8);
    for (uint32_t s = 0; squads && s < 0x4A; s++) {
        const uint32_t q = squads + 0x30 * s;
        if (::kernel::G<uint8_t>(q + 0x2E) || ::kernel::G<uint8_t>(q + 0x2F) == 0xFF) continue;
        for (uint32_t i = 0; i < 9; i++) {
            const uint32_t a = ::kernel::R32(q + 4 * i);
            if (!a || !FleetShift(::kernel::G<float>(a + 0x160), ::kernel::G<float>(a + 0x168), ::kernel::G<uint8_t>(a + 0x228),
                                  ::kernel::G<uint8_t>(a + 0x229), dx, dz))
                continue;
            MoveWithShip(a + 0x60, 8, a + 0x228, dx, dz);
            bodies++;
        }
    }
    // the players
    for (uint32_t p = 0; p < 2; p++) {
        const uint32_t a = ::kernel::G<uint16_t>(0x5428CA + 0x60 * p) ? ::kernel::R32(0x5428E8 + 0x60 * p) : 0;
        if (!a) continue;
        const float x = ::kernel::G<float>(a + 0x160), z = ::kernel::G<float>(a + 0x168);
        if (!FleetShift(x, z, int(x) / 5000, int(z) / 5000, dx, dz)) continue;
        MoveWithShip(a + 0x60, 8, 0, dx, dz);
        players++;
    }
    const uint32_t lit = ::kernel::R32(kChiBiMarker) & kFiresLit;
    X86Context saved = ctx;
    ::kernel::CallGuest(ctx, 0xC5C30, {});   // the marker's bit 0 and the time, as 0xC3770 ends
    ctx = saved;
    ::kernel::W32(kChiBiMarker, ::kernel::R32(kChiBiMarker) | lit);
    LOGI("xl chi bi: the fleet moves back, with %d units, %d people and %d players on it", units, bodies, players);
    return true;
}

// Chi Bi's map picture is 0x228 + the marker [0x587860] (0 as the battle starts, 1 from the fire: 0xC5C30), the fleet's
// two layouts. XL 72 / 73 have them the other way round: 1 from the start (0x176FBC -> 0x229220), 0 from their fire
// (0x228250), as their ships already stand in the other layout. The marker itself stays the Xbox's, so that interim saves
// from before are right too. [[hook]]s at 0x8E464 and 0x8EF97, the marker just read (ecx) by the two map drawers
void Dw3XlChiBiMapPicture(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t slot = ::kernel::G<uint8_t>(0x4117A4);
    if (dw3::XlXtreme() && (slot == 16 || slot == 17) && ctx.ecx <= 3) ctx.ecx = (ctx.ecx & 1) ^ 1;   // without kFiresLit
}

// An officer's own line's text (0xD60E0, id >= 0x26): the battle's 12 loaded officer text files (classes at
// 0x598248, pointers 0x597D00 + (slot * 25 + id) * 4); the slot is found by the speaker's class (0xD6210 scan).
// [[hook]] at 0xD6323 (eax = the slot found, ebx = the id, ecx = the officer * 15): logged in XTREME, to see why
// Chi Bi 72's Lu Bu line 21 showed another officer's text
void Dw3XlOfficerTextLog(X86Context& ctx, uint8_t* base) {
    (void)base;
    static int lines = 0;
    if (!dw3::XlXtreme() || lines >= 40) return;
    lines++;
    uint32_t officer = ctx.ecx / 15, cls = ::kernel::G<uint8_t>(0x23877A + ctx.ecx);
    char loaded[64];
    int n = 0;
    for (int k = 0; k < 12; k++) n += std::snprintf(loaded + n, sizeof(loaded) - size_t(n), "%u ", ::kernel::G<uint8_t>(0x598248 + uint32_t(k)));
    uint32_t p = ::kernel::R32(0x597D00 + 4 * (ctx.eax * 25 + ctx.ebx));
    char text[48] = {};
    if (p) std::memcpy(text, ::kernel::HostPtr(p), sizeof(text) - 1);
    LOGI("officer line text: officer %u (class %u) id %u (line %u) -> slot %u \"%s\"; loaded classes %s", officer, cls,
         ctx.ebx, ctx.ebx - 0x26, ctx.eax, text, loaded);
}

// Chi Bi's map files (log): the Xbox's block for map 8 holds two sets (texture 839 / cb2 849 / gb2 850, which the porter
// replaces with XL's, and texture 843 / cb2 857 / gb2 858, the base game's other version); which one a side loads
// decides the overview map, the minimap and the fleet. [[hook]] at 0x32F50, an archive file loaded ([esp + 4] = the
// file): files 837-860 logged with the caller, in XTREME
void Dw3XlChiBiFileLog(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t f = ::kernel::R32(ctx.esp + 4);
    if (f < 837 || f > 860 || !dw3::XlXtreme()) return;
    static int lines = 0;
    if (lines++ >= 80) return;
    LOGI("chi bi map file %u loaded (caller %08X, slot %u, variant %u)", f, ::kernel::R32(ctx.esp),
         ::kernel::G<uint8_t>(0x4117A4), ::kernel::G<uint8_t>(0x4117A8));
}
