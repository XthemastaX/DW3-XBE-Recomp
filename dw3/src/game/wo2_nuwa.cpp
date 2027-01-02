// Nu Wa's Warriors Orochi 2 costume: a third costume stop for Nu Wa (officer / model type 0x28), from an add-on pack
// the user builds from their own WO2 (PS2) disc (tools\mods\wo2\build_pack.py <exe dir>\mods\wo2_nuwa). Nothing of WO2
// ships with the port: with the pack absent the stop doesn't exist. Research: side-session-notes wo2_nuwa_import.md.
// - The select stop, the key art, the faces and the Game Over picture go through the Tactics costume code
//   (src/game/xl_costume_select.cpp, its k = 2); this file loads the pack and swaps the battle files and voices.
// - Battle files, while a present player wears costume 2 as Nu Wa (per type, as the Tactics costumes: an enemy Nu Wa
//   wears it too): the model row 0x21B140 + 0x120 * 0x28 names the files (stock: model 284, texture 136, alternate
//   texture 193, skeleton .INI 336 at +0x20). With the pack's own skeleton (battle\nuwa_wo2.ini: DW3's node layout
//   with WO2's joint positions, same size as 336) it replaces 336 too and is laid over the battle's loaded copy, as
//   the Tactics skeletons (Dw3XlTacticsSkeleton, src/game/xl_costume.cpp); without it her stock skeleton stays. The
//   collision spheres stay. Two looks, the same but for the sheet: costume 2 the main one (nuwa_wo2.xft), costume 3 the
//   second colour (nuwa_wo2_2p.xft; its own stop, k = 9). A player in a costume other than 0 wears the alternate texture slot
//   (unit +0x253 = player + 1) and the other Nu Was the normal one (0x136FB), so the alternate texture gets the (first)
//   costume player's sheet, the normal texture the other one, and every Nu Wa unit is then given the slot that has the
//   look picked for it (Wo2NuWaColour); one without a pick keeps the colour the player doesn't wear.
// - Voices: her player bank (pv.bns, table 0x205D60 + 16 * 40: sector, size) points past pv.bns's end, where the read
//   filter serves the pack's pv58_wo2.wbnd (all 10 slots, so whatever voice type is chosen). Her CPU copies in fv2.xwb
//   (officer 40 = fv2 officer 20: entries 100-104 = slots Atk2 Atk3 Dmg2 Dmg3 Defeat, or 200-209 in the all-lines
//   cpu\fv2.xwb) point at the pack's clips laid past the file's end: the bank loader (0x17CB0) reads the data from the
//   table's end to the file's end, so its size gets the clips added (hook 0x17D84) and the read filter serves them.
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "game/cpu_costumes.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace dw3 {
uint32_t XlArchiveAppend(const std::vector<uint8_t>& data);   // src/game/xl_mode.cpp
uint32_t& VoiceType();                                         // src/game/voices.cpp: the vocals setting
bool VoiceTypeInstalled(uint32_t type);
void CostumeMirrorStart(uint32_t type, int player, const uint32_t* files, const uint32_t* at, const uint32_t* size,
                        int n, const std::vector<uint8_t>* ini);
void CostumeMirrorEnd();
}

namespace {
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kNuWa = 0x28;
constexpr uint32_t kFileTable = 0x22F740, kCacheFlags = 0x371330;
constexpr uint32_t kModelRow = 0x21B140 + 0x120 * kNuWa;   // u16: +4 / +6 model, +8 / +A texture, +1C alternate
constexpr uint32_t kPvTable = 0x205D60 + 16 * kNuWa;       // sector, size in pv.bns
constexpr uint64_t kPvSector = 0x8000;                     // 64 MB: far past any pv.bns
constexpr uint32_t kFv2Bank = 10, kCounts = 0x218360, kSound = 0x274840, kBankTable = 0x16C60;

struct Pack {
    std::vector<uint8_t> model, tex, tex2p, face, art, art2, gameover, voice, voice_jp, ini;   // voice: English, voice_jp
    // her DW5 XL Rapier moveset (tools\mods\dw5\make_dw5_moveset.py): DW3 Nu Wa's motion bank (634) with the converted
    // DW5 clips appended, her action table (635) and attack records (636) pointed at them; optional
    std::vector<uint8_t> motion5, action5, attack5;
    uint32_t at_model = 0, at_tex = 0, at_tex2p = 0, at_ini = 0;   // sectors past the archive's end (XlArchiveAppend)
    uint32_t at_motion5 = 0, at_action5 = 0, at_attack5 = 0;
    bool ready = false, second = false;   // second: the pack has the second colour's sheet
} g_pack;

// the battle's swap
struct Swap {
    uint32_t file, at, size, orig[3];
};
std::vector<Swap> g_swaps;        // the mirror's (any type)
std::vector<Swap> g_type_swaps;   // Nu Wa's own, for every Nu Wa of the battle: both can be in at once
bool g_type_in = false;
// a mirror match with her DW5 moveset: the type's motion bank is the pack's for the whole battle (DW3's 186 clips
// unchanged + the DW5 ones appended), outside the second slot's swaps; g_mirror_dw5 gives the WO2 unit the second
// slot's action table / attack records (Dw3Wo2MirrorMoves)
Swap g_bank{};
bool g_bank_in = false, g_mirror_dw5 = false;
bool g_swaps_in = false;   // the file table holds the WO2 files now
bool g_on = false;
// this battle's Nu Wa files are every Nu Wa's (no mirror): the look (0 main, 1 second colour) in the alternate texture's
// slot, and the player whose slot that is; -1: no player is Nu Wa, all wear the normal texture
int g_alt_look = 0, g_alt_player = -1;
// DW3 Nu Wa vs WO2 Nu Wa (both players Nu Wa, one in costume 2): a second Nu Wa model slot with the WO2 files for that
// player's unit (and its cutscene actor); everyone else, CPU Nu Wa included, keeps the stock model, face and CPU lines
// The same split serves the Tactics costumes (Lu Bu 0xC, Sun Shang Xiang 0xD; src/game/xl_costume.cpp,
// CostumeMirrorStart): g_mirror_type the character type, g_swaps its files, g_mirror_ini its skeleton (or none).
bool g_mirror = false;
uint32_t g_mirror_type = 0;
const std::vector<uint8_t>* g_mirror_ini = nullptr;
int g_mirror_player = -1, g_mirror_entry = -1;   // the costume's player; the type's second model list entry
uint32_t g_player_unit[2] = {};                   // each player's own unit (0x1303B / 0x13067)
std::vector<uint32_t> g_mirror_actors;            // cutscene actors of the WO2 player's character (0x5EFEB)
bool g_mirror_cpu = false;                        // the CPU's units of the type wear it (src/game/cpu_costumes.cpp); the
                                                  // player too, or no player (g_mirror_player -1)
bool g_mirror_guard_only = false;                 // the guard below alone, not the CPU's
bool g_mirror_guard = false;                      // ... and the player's bodyguard of the type (the mod "any officer as
                                                  // Warrior bodyguard": the player's own officer in another outfit)
bool g_mirror_guard_too = false;                  // the guard wears it beside the costume's player, the CPU's copies not
bool g_mirror_type_worn = false;                  // the type's own slot has a costume too: who isn't in the second one wears it
std::vector<uint32_t> g_cpu_actors;               // cutscene actors that are the CPU's copy of a player's officer
uint32_t g_cpu_force = ~0u;                       // the type a CPU look wants a second slot for
constexpr uint32_t kModelList = 0x3946F0, kListMax = 0x1B, kPlayers = 0x4117B8, kPlayerSize = 0x78;
uint32_t g_pv_orig[2] = {}, g_pv_mine[2] = {};
bool g_pv_in = false;
std::vector<uint8_t> g_pv_bytes;   // the bank padded to whole sectors (the loader reads 0x50 past its size)
// her bank this battle: the Japanese one (voices\jp\dw3, from the user's Musou Orochi disc) with the original
// (Japanese) vocals, the English one with Type B / C / German; English when there's no Japanese bank
const std::vector<uint8_t>* g_voice = nullptr;

// fv2.xwb's clips past the file's end, from the loader hook to the battle's end
std::mutex g_fv2_lock;
uint64_t g_fv2_at = 0;
std::vector<uint8_t> g_fv2_bytes;

std::vector<uint8_t> Read(const std::filesystem::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

void DropCopy(uint32_t file) {
    G<uint8_t>(kCacheFlags + file) = 0;
    std::filesystem::path z = ::kernel::ResolvePath("Z:\\", 0);
    if (z.empty()) return;
    char nm[16];
    std::snprintf(nm, sizeof(nm), "DATA%04u", file);
    std::error_code ec;
    std::filesystem::remove(z / nm, ec);
}

bool EndsWith(const std::string& s, const char* tail) {
    size_t n = std::strlen(tail);
    if (s.size() < n) return false;
    for (size_t i = 0; i < n; i++)
        if (std::toupper(uint8_t(s[s.size() - n + i])) != std::toupper(uint8_t(tail[i]))) return false;
    return true;
}

// a WBND v1 with 10 entries (the pv bank layout), else false
bool Wbnd10(const std::vector<uint8_t>& d) {
    if (d.size() < 0x50 + 200 || std::memcmp(d.data(), "WBND", 4)) return false;
    uint32_t n;
    std::memcpy(&n, d.data() + 12, 4);
    if (n != 10) return false;
    for (uint32_t i = 0; i < 10; i++) {
        uint32_t off, len;
        std::memcpy(&off, d.data() + 0x50 + 20 * i + 4, 4);
        std::memcpy(&len, d.data() + 0x50 + 20 * i + 8, 4);
        if (0x50 + 200ull + off + len > d.size()) return false;
    }
    return true;
}

// copy the part of [at, at + bytes) inside [pos, pos + want) into buf; the valid count grown when contiguous
size_t Serve(uint64_t at, const std::vector<uint8_t>& bytes, uint64_t pos, uint8_t* buf, size_t want, size_t got) {
    uint64_t lo = std::max<uint64_t>(at, pos), hi = std::min<uint64_t>(at + bytes.size(), pos + want);
    if (lo >= hi) return got;
    std::memcpy(buf + (lo - pos), bytes.data() + (lo - at), size_t(hi - lo));
    return lo - pos <= got ? std::max<size_t>(got, size_t(hi - pos)) : got;
}

// the file table entries of g_swaps at the WO2 files (in) or their own (out); the game's cached copies dropped
void SetFiles(const std::vector<Swap>& swaps, bool& is_in, bool in) {
    if (in == is_in) return;
    for (const Swap& s : swaps) {
        uint32_t e = kFileTable + 16 * s.file;
        if (in) {
            W32(e, s.at);
            W32(e + 4, (s.size + 2047) / 2048);
            W32(e + 8, s.size);
        } else {
            for (int j = 0; j < 3; j++) W32(e + 4 * j, s.orig[j]);
        }
        DropCopy(s.file);
    }
    is_in = in;
}
void SetSwaps(bool in) { SetFiles(g_swaps, g_swaps_in, in); }
bool NuWaMirror() { return g_mirror && g_mirror_type == kNuWa; }
// a unit of the mirror's type that wears the costume: the costume player's own or its cutscene actor, the CPU's
bool MirrorWears(uint32_t unit) {
    for (uint32_t a : g_cpu_actors)
        if (a == unit) return g_mirror_cpu && !g_mirror_guard_only;
    if (g_mirror_player >= 0 && unit == g_player_unit[g_mirror_player]) return true;
    // a player's own unit (class 0) when only that player is this character: also if the spawn hooks took another unit
    if (g_mirror_player >= 0 && unit && !(unit >= 0x3C0990 && unit < 0x3C0990 + 0x1E * 0x2A0) && G<uint8_t>(unit + 0x242) == 0 &&
        G<uint8_t>(unit + 0x252) == g_mirror_type) {
        const uint32_t two = 0x4117B8 + 0x78 * uint32_t(1 - g_mirror_player);
        if (!G<uint8_t>(two + 0x64) || R32(two + 0x58) != g_mirror_type) return true;
    }
    for (uint32_t a : g_mirror_actors)
        if (a == unit) return true;
    if (((g_mirror_cpu && g_mirror_guard) || g_mirror_guard_too) && unit && G<uint8_t>(unit + 0x242) == 1 && G<uint8_t>(unit + 0x252) == g_mirror_type)
        return true;
    return g_mirror_cpu && !g_mirror_guard_only && unit != g_player_unit[0] && unit != g_player_unit[1] && dw3::CpuOfficerUnit(unit);
}
}  // namespace

namespace dw3 {

// image loaded (XlLoaded): <exe dir>\mods\wo2_nuwa, its battle files past the archive's end
void Wo2NuWaLoad() {
    std::filesystem::path dir = app::ExeDir() / "mods" / "wo2_nuwa";
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) return;   // no pack: no stop, no log noise
    Pack& p = g_pack;
    p.model = Read(dir / "battle" / "nuwa_wo2.xkm");
    p.tex = Read(dir / "battle" / "nuwa_wo2.xft");
    p.tex2p = Read(dir / "battle" / "nuwa_wo2_2p.xft");
    p.ini = Read(dir / "battle" / "nuwa_wo2.ini");   // optional: the costume's own skeleton
    p.face = Read(dir / "portrait" / "wo2_nuwa_face.tim2");
    p.art = Read(dir / "portrait" / "wo2_nuwa_art.bin");
    p.art2 = Read(dir / "portrait" / "wo2_nuwa_art_alt.bin");   // the second colour's; none: the main one
    p.gameover = Read(dir / "portrait" / "wo2_nuwa_gameover.bin");
    p.voice = Read(dir / "voices" / "dw3" / "pv58_wo2.wbnd");
    p.voice_jp = Read(dir / "voices" / "jp" / "dw3" / "pv58_wo2.wbnd");
    p.motion5 = Read(dir / "battle" / "nuwa_dw5_motion.bin");
    p.action5 = Read(dir / "battle" / "nuwa_dw5_action.bin");
    p.attack5 = Read(dir / "battle" / "nuwa_dw5_attack.bin");
    auto tim2 = [](const std::vector<uint8_t>& d, size_t n) { return d.size() >= n && !std::memcmp(d.data(), "TIM2", 4); };
    p.second = p.tex2p.size() >= 0x100;
    if (!p.second) p.tex2p = p.tex;
    if (!tim2(p.art2, 0x1E800)) p.art2.clear();
    if (p.model.size() < 0x100 || p.tex.size() < 0x100 || !tim2(p.face, 0x40 + 0x40 * 0x50 + 0x400) ||
        !tim2(p.art, 0x1E800)) {
        LOGW("wo2 nu wa: %s incomplete (model, texture, face or key art missing), no WO2 costume",
             dir.string().c_str());
        return;
    }
    if (!tim2(p.gameover, 0x46800)) p.gameover.clear();
    if (!Wbnd10(p.voice)) {
        if (!p.voice.empty()) LOGW("wo2 nu wa: pv58_wo2.wbnd not a 10-entry WBND, her own voices kept");
        p.voice.clear();
    }
    if (!Wbnd10(p.voice_jp)) {
        if (!p.voice_jp.empty()) LOGW("wo2 nu wa: voices\\jp\\dw3\\pv58_wo2.wbnd not a 10-entry WBND, not used");
        p.voice_jp.clear();
    }
    p.at_model = XlArchiveAppend(p.model);
    p.at_tex = XlArchiveAppend(p.tex);
    p.at_tex2p = XlArchiveAppend(p.tex2p);
    if (p.ini.size() >= 0x100) p.at_ini = XlArchiveAppend(p.ini);   // stock 336: 3392 bytes
    else p.ini.clear();
    if (p.motion5.size() >= 0x100 && p.action5.size() == 0x1000 && p.attack5.size() == 0xD40) {
        p.at_motion5 = XlArchiveAppend(p.motion5);
        p.at_action5 = XlArchiveAppend(p.action5);
        p.at_attack5 = XlArchiveAppend(p.attack5);
    } else {
        p.motion5.clear(), p.action5.clear(), p.attack5.clear();
    }
    p.ready = true;
    LOGI("wo2 nu wa: pack loaded (model %zu, texture %zu, second colour %s, skeleton %s, Game Over %s, voices %s)", p.model.size(),
         p.tex.size(), !p.second ? "off" : p.art2.empty() ? "on, the main key art" : "on", p.ini.empty() ? "stock" : "own", p.gameover.empty() ? "off" : "on",
         p.voice.empty() ? "off" : p.voice_jp.empty() ? "English" : "English + Japanese");
    if (!p.motion5.empty()) LOGI("wo2 nu wa: DW5 Rapier moveset in the pack (%zu bytes of motions)", p.motion5.size());
}

// the Mods screen's switch (settings.toml mod_wo2_nuwa, on by default): off = no stop, nothing swapped
bool g_wo2_on = true;
// the Mods screen's moveset switch (mod_wo2_nuwa_dw5, on by default): her WO2 costume moves with DW5 XL's Rapier
bool g_dw5_moveset = true;
bool& Wo2NuWaDw5On() { return g_dw5_moveset; }
bool Wo2NuWaDw5Installed() { return g_pack.ready && !g_pack.motion5.empty(); }
bool& Wo2NuWaOn() { return g_wo2_on; }
bool Wo2NuWaInstalled() { return g_pack.ready; }
bool Wo2NuWaReady() { return g_pack.ready && g_wo2_on; }
bool Wo2NuWaSecondInstalled() { return g_pack.ready && g_pack.second; }   // her second colour (costume 3)
bool Wo2NuWaSecondReady() { return Wo2NuWaReady() && g_pack.second; }
const uint8_t* Wo2NuWaArt(bool second) {
    return !g_pack.ready ? nullptr : second && !g_pack.art2.empty() ? g_pack.art2.data() : g_pack.art.data();
}
const uint8_t* Wo2NuWaFace() { return g_pack.ready ? g_pack.face.data() : nullptr; }
const uint8_t* Wo2NuWaGameOver() { return Wo2NuWaReady() && !g_pack.gameover.empty() ? g_pack.gameover.data() : nullptr; }

namespace {
// a costume value's look: 0 the main colours, 1 the second, -1 not a WO2 costume
int LookOf(uint8_t costume) { return costume == 2 ? 0 : costume == 3 ? (g_pack.second ? 1 : 0) : -1; }
int CpuLookOf() {   // the look the CPU's Nu Wa is to wear, or -1
    const int l = CpuLook(kNuWa);
    return l == kCpuModel ? 0 : l == kCpuModel2 ? (g_pack.second ? 1 : 0) : -1;
}
int GuardLook() {   // a player's Warrior bodyguard Nu Wa's, or -1
    if (!CpuCostumeWarrior(kNuWa)) return -1;
    for (int p = 0; p < 2; p++) {
        const uint32_t pl = kPlayers + kPlayerSize * p;
        if (G<uint8_t>(pl + 0x64) && G<uint8_t>(pl + 0x74) == 1 && G<uint8_t>(pl + 0x75) == kNuWa) return LookOf(WarriorCostume(uint32_t(p)));
    }
    return -1;
}
}  // namespace

// the texture slot (+0x253) of a Nu Wa unit while her WO2 files are every Nu Wa's: the one with the look picked for it.
// player: whose own unit (or its cutscene actor) it is, or -1; guard: a player's Warrior bodyguard. -1: as the game set it
int Wo2NuWaColour(int player, bool guard) {
    if (!g_on || NuWaMirror()) return -1;
    if (g_alt_player < 0) return 0;   // one look for all, on the normal texture
    const int look = player >= 0 ? LookOf(G<uint8_t>(kPlayers + kPlayerSize * player + 0x76)) : guard ? GuardLook() : CpuLookOf();
    if (look < 0) return -1;
    return look != g_alt_look ? 0 : (player >= 0 ? player : g_alt_player) + 1;
}

// the WO2 files and voices in (a battle's start) or the stock ones back (its end)
void Wo2NuWaBattle(bool on) {
    if (!g_pack.ready || (on && !g_wo2_on)) return;
    if (on && g_on) Wo2NuWaBattle(false);   // a battle left without its end (soft reset): start clean
    if (on == g_on) return;
    if (on) {
        // a mirror match: both players present as Nu Wa, exactly one of them in costume 2
        int wo2 = -1, stock = -1;
        for (int p = 0; p < 2; p++) {
            uint32_t pl = kPlayers + kPlayerSize * p;
            if (!G<uint8_t>(pl + 0x64) || R32(pl + 0x58) != kNuWa) continue;
            if (LookOf(G<uint8_t>(pl + 0x76)) < 0) stock = p;
            else if (wo2 < 0) wo2 = p;   // (both in it, in either colour: the first)
        }
        const bool mirror = (wo2 >= 0 && stock >= 0) || CpuMirrorForced(kNuWa);
        // the look of the files' first wearer: the player, else the Warrior bodyguard, else the CPU's Nu Wa
        const int look = wo2 >= 0            ? LookOf(G<uint8_t>(kPlayers + kPlayerSize * wo2 + 0x76))
                         : GuardLook() >= 0  ? GuardLook()
                                             : std::max(CpuLookOf(), 0);
        const uint32_t at_mine = look ? g_pack.at_tex2p : g_pack.at_tex, at_other = look ? g_pack.at_tex : g_pack.at_tex2p;
        const size_t size_mine = look ? g_pack.tex2p.size() : g_pack.tex.size(),
                     size_other = look ? g_pack.tex.size() : g_pack.tex2p.size();
        g_alt_look = look, g_alt_player = mirror ? -1 : wo2;
        const bool moves = !g_pack.motion5.empty() && CpuModelMoves(kNuWa, wo2 >= 0, g_dw5_moveset);
        if (mirror) CostumeMirrorStart(kNuWa, wo2, nullptr, nullptr, nullptr, 0, &g_pack.ini);
        std::vector<Swap>& swaps = mirror ? g_swaps : g_type_swaps;
        swaps.clear();
        auto add = [&swaps](uint32_t file, uint32_t at, size_t size) {
            if (!file || file >= 0x1000) return;
            for (const Swap& s : swaps)
                if (s.file == file) return;
            Swap s{file, at, uint32_t(size), {}};
            for (int j = 0; j < 3; j++) s.orig[j] = R32(kFileTable + 16 * file + 4 * j);
            swaps.push_back(s);
        };
        uint32_t m1 = G<uint16_t>(kModelRow + 4), m2 = G<uint16_t>(kModelRow + 6), t1 = G<uint16_t>(kModelRow + 8),
                 t2 = G<uint16_t>(kModelRow + 0xA), alt = G<uint16_t>(kModelRow + 0x1C);
        uint32_t ini = G<uint16_t>(kModelRow + 0x20);
        LOGI("wo2 nu wa: model row: model %u / %u, texture %u / %u, alternate %u, skeleton %u", m1, m2, t1, t2, alt,
             ini);
        if (!g_pack.ini.empty()) add(ini, g_pack.at_ini, g_pack.ini.size());
        add(m1, g_pack.at_model, g_pack.model.size());
        add(m2, g_pack.at_model, g_pack.model.size());
        if (mirror) {
            // the second slot only: its own texture (the WO2 unit draws with the slot's, Dw3Wo2MirrorInstance) is the
            // wearer's sheet; the alternate texture stays stock
            add(t1, at_mine, size_mine);
            add(t2, at_mine, size_mine);
            // her DW5 moveset (user, 2026-11-13: she keeps it against her DW3 self): the second slot's action table
            // and attack records (model row +0xC / +0xE) are the pack's, the WO2 unit takes that slot's
            // (Dw3Wo2MirrorMoves); the type's motion bank (loaded per type, outside the slot passes) is the pack's for
            // the whole battle: its first 186 clips are DW3's own, so the DW3 player's moves don't change
            const uint32_t type_row = 0x23C6B8 + 16 * 37;
            const uint32_t bank = G<uint16_t>(type_row + 6), act = G<uint16_t>(kModelRow + 0xC),
                           atk = G<uint16_t>(kModelRow + 0xE);
            if (moves && bank && bank < 0x1000 && G<uint16_t>(type_row + 8) == act) {
                add(act, g_pack.at_action5, g_pack.action5.size());
                add(atk, g_pack.at_attack5, g_pack.attack5.size());
                g_bank = Swap{bank, g_pack.at_motion5, uint32_t(g_pack.motion5.size()), {}};
                const uint32_t e = kFileTable + 16 * bank;
                for (int j = 0; j < 3; j++) g_bank.orig[j] = R32(e + 4 * j);
                W32(e, g_bank.at);
                W32(e + 4, (g_bank.size + 2047) / 2048);
                W32(e + 8, g_bank.size);
                DropCopy(bank);
                g_bank_in = g_mirror_dw5 = true;
                LOGI("wo2 nu wa: mirror match, the WO2 player keeps the DW5 Rapier moveset (files %u / %u / %u)", bank,
                     act, atk);
            }
        } else {
            // the costume player's slot: that player's sheet, the normal texture the other (Wo2NuWaColour); no player
            // in it: the one look on the normal texture
            add(alt, at_mine, size_mine);
            add(t1, wo2 >= 0 ? at_other : at_mine, wo2 >= 0 ? size_other : size_mine);
            add(t2, wo2 >= 0 ? at_other : at_mine, wo2 >= 0 ? size_other : size_mine);
            // her DW5 moveset: her type's motion bank, action table and attack records (unit type row 37 of
            // 0x23C6B8: u16 +6 / +8 / +A; its +8 is the model row's +0xC). A mirror match: above, per slot
            const uint32_t type_row = 0x23C6B8 + 16 * 37;
            if (moves && G<uint16_t>(type_row + 8) == G<uint16_t>(kModelRow + 0xC)) {
                add(G<uint16_t>(type_row + 6), g_pack.at_motion5, g_pack.motion5.size());
                add(G<uint16_t>(type_row + 8), g_pack.at_action5, g_pack.action5.size());
                add(G<uint16_t>(type_row + 0xA), g_pack.at_attack5, g_pack.attack5.size());
                LOGI("wo2 nu wa: DW5 Rapier moveset (files %u / %u / %u)", G<uint16_t>(type_row + 6),
                     G<uint16_t>(type_row + 8), G<uint16_t>(type_row + 0xA));
            } else if (moves) {
                LOGW("wo2 nu wa: type row 37 isn't Nu Wa's (action %u, model row %u): DW3 moves",
                     G<uint16_t>(type_row + 8), G<uint16_t>(kModelRow + 0xC));
            }
            SetFiles(g_type_swaps, g_type_in, true);
        }
        // her bank: follows the vocals setting (src/game/voices.cpp: 0 the original Japanese, or a type not installed)
        const uint32_t vt = VoiceType();
        const bool jp = vt == 0 || !VoiceTypeInstalled(vt);
        g_voice = jp && !g_pack.voice_jp.empty() ? &g_pack.voice_jp
                  : !g_pack.voice.empty()        ? &g_pack.voice
                  : !g_pack.voice_jp.empty()     ? &g_pack.voice_jp
                                                 : nullptr;
        if (g_voice) {
            g_pv_bytes = *g_voice;
            g_pv_bytes.resize((g_voice->size() + 0x50 + 2047) / 2048 * 2048);
            LOGI("wo2 nu wa: her %s voices", g_voice == &g_pack.voice_jp ? "Japanese" : "English");
            g_pv_orig[0] = R32(kPvTable), g_pv_orig[1] = R32(kPvTable + 4);
            g_pv_mine[0] = uint32_t(kPvSector), g_pv_mine[1] = uint32_t(g_voice->size());
            if (!mirror) {   // a mirror match sets it per player bank (Dw3Wo2MirrorVoice)
                W32(kPvTable, g_pv_mine[0]);
                W32(kPvTable + 4, g_pv_mine[1]);
            }
            g_pv_in = true;
        }
        if (mirror) LOGI("wo2 nu wa: mirror match, player %d wears WO2, player %d DW3 (0: the CPU)", wo2 + 1, stock + 1);
    } else {
        SetFiles(g_type_swaps, g_type_in, false);
        g_type_swaps.clear();
        if (NuWaMirror()) CostumeMirrorEnd();
        // her bank's table entry back, unless the voice setting rewrote it meanwhile
        if (g_pv_in && R32(kPvTable) == g_pv_mine[0] && R32(kPvTable + 4) == g_pv_mine[1]) {
            W32(kPvTable, g_pv_orig[0]);
            W32(kPvTable + 4, g_pv_orig[1]);
        }
        g_pv_in = false;
        std::lock_guard<std::mutex> lock(g_fv2_lock);
        g_fv2_at = 0;
        g_fv2_bytes.clear();
    }
    g_on = on;
    if (on) LOGI("wo2 nu wa: WO2 files in (%s)", g_alt_look ? "second colour" : "main colours");
    else LOGI("wo2 nu wa: WO2 files out");
}

uint32_t CostumeMirrorType() { return g_mirror ? g_mirror_type : ~0u; }   // (type 0 is Zhao Yun)
// a unit of a mirror match drawn in the costume: the costume player's own unit or one of its cutscene actors
bool CostumeMirrorUnit(uint32_t unit) {
    if (!g_mirror || !unit || G<uint8_t>(unit + 0x252) != g_mirror_type) return false;
    return MirrorWears(unit);
}

// the costume player's unit in a mirror match (0: none)
uint32_t CostumeMirrorPlayerUnit() { return g_mirror && g_mirror_player >= 0 ? g_player_unit[g_mirror_player] : 0; }

// a Tactics costume's mirror match (src/game/xl_costume.cpp): its files served for the second model slot only
void CostumeMirrorStart(uint32_t type, int player, const uint32_t* files, const uint32_t* at, const uint32_t* size,
                        int n, const std::vector<uint8_t>* ini) {
    CostumeMirrorEnd();
    SetSwaps(false);
    g_swaps.clear();
    for (int i = 0; i < n; i++) {
        if (!files[i] || !at[i]) continue;
        Swap s{files[i], at[i], size[i], {}};
        for (int j = 0; j < 3; j++) s.orig[j] = R32(kFileTable + 16 * files[i] + 4 * j);
        g_swaps.push_back(s);
    }
    g_mirror = true, g_mirror_type = type, g_mirror_player = player, g_mirror_entry = -1;
    g_mirror_ini = ini && !ini->empty() ? ini : nullptr;
    g_mirror_actors.clear();
    g_mirror_cpu = player < 0;   // no player wears it: the CPU's copies do
    if (player < 0) LOGI("costume mirror: type %X, the CPU's copies in the costume, the player not", type);
    else LOGI("costume mirror: type %X, player %d in the costume, the others not", type, player + 1);
}
void CpuMirrorForce(uint32_t c) { g_cpu_force = c; }
bool CpuMirrorForced(uint32_t c) { return g_cpu_force == c; }
void CostumeMirrorCpu(bool on) { g_mirror_cpu = on; }
void CostumeMirrorGuard(bool on, bool only) { g_mirror_guard = on, g_mirror_guard_only = on && only, g_mirror_guard_too = false; }
void CostumeMirrorGuardToo(bool on) { g_mirror_guard_too = on; }
void CostumeMirrorTypeWorn(bool on) { g_mirror_type_worn = on; }
// a cutscene's actor being set up (0x5EFEB; the 30 units are used again from scene to scene): who it was is forgotten
void CostumeActorNew(uint32_t unit, bool cpu) {
    std::erase(g_mirror_actors, unit);
    std::erase(g_cpu_actors, unit);
    if (cpu) g_cpu_actors.push_back(unit);
}
uint32_t CostumeMirrorEntry() { return g_mirror ? uint32_t(g_mirror_entry) : ~0u; }
// the CPU's copies of a costume player's officer stay in their stock outfit: their lines too
bool CpuCostumeKeepsVoice(uint32_t c) {
    if (CpuLook(c) == kCpuAlternate) return true;
    if (!g_mirror || g_mirror_type != c || g_mirror_type_worn) return false;
    return !g_mirror_cpu || g_mirror_guard_only;
}
// a battle's set-up: no player unit known yet (the last battle's could match a CPU unit of this one)
void CostumeUnitsReset() { g_player_unit[0] = g_player_unit[1] = 0, g_cpu_actors.clear(); }
uint32_t CostumePlayerUnit(uint32_t p) { return g_player_unit[p & 1]; }
namespace {
// a mirror match's motion bank back
void MirrorBankOut() {
    if (g_bank_in) {
        const uint32_t e = kFileTable + 16 * g_bank.file;
        for (int j = 0; j < 3; j++) W32(e + 4 * j, g_bank.orig[j]);
        DropCopy(g_bank.file);
        g_bank_in = false;
    }
    g_mirror_dw5 = false;
}
}  // namespace
// ... whose costume has its own moves (right after CostumeMirrorStart, with the action table and attack records among its
// files): `bank` is the type's motion bank, the stock clips first, for the whole battle; the costume player's unit takes
// the second slot's tables (Dw3Wo2MirrorMoves)
void CostumeMirrorMotions(uint32_t bank, uint32_t at, uint32_t size) {
    if (!g_mirror || !bank || bank >= 0x1000 || !at) return;
    MirrorBankOut();
    g_bank = Swap{bank, at, size, {}};
    const uint32_t e = kFileTable + 16 * bank;
    for (int j = 0; j < 3; j++) g_bank.orig[j] = R32(e + 4 * j);
    W32(e, at);
    W32(e + 4, (size + 2047) / 2048);
    W32(e + 8, size);
    DropCopy(bank);
    g_bank_in = g_mirror_dw5 = true;
}
// a battle's end: any mirror match over (Nu Wa's also ends in Wo2NuWaBattle(false))
void CostumeMirrorEnd() {
    MirrorBankOut();   // (also when the second slot could not be made)
    if (!g_mirror) return;
    SetSwaps(false);
    g_swaps.clear();
    g_mirror_cpu = false;
    g_mirror = false, g_mirror_type = 0, g_mirror_ini = nullptr, g_mirror_player = -1, g_mirror_entry = -1;
    g_mirror_type_worn = false;
    g_mirror_actors.clear();
}
// the battle's models loaded (Dw3XlTacticsSkeleton, 0x45F89), list entry `entry` of `type`: the mirror's own skeleton
// over the second slot's copy
void CostumeMirrorSkeleton(uint32_t entry, uint32_t type, uint32_t ini) {
    if (!g_mirror || type != g_mirror_type || int(entry) != g_mirror_entry || !g_mirror_ini || !ini) return;
    std::memcpy(::kernel::HostPtr(ini), g_mirror_ini->data(), g_mirror_ini->size());
    LOGI("costume mirror: type %X's second slot (list entry %u) has the costume's skeleton", type, entry);
}

// the battle's models loaded (Dw3XlTacticsSkeleton, 0x45F89): the costume's skeleton over the copy read for type 0x28
// list entry `entry` (whatever the file cache served); in a mirror match the second slot's only
void Wo2NuWaSkeleton(uint32_t entry, uint32_t ini) {
    if (!g_on || g_pack.ini.empty() || !ini || NuWaMirror()) return;   // a mirror match: CostumeMirrorSkeleton
    std::memcpy(::kernel::HostPtr(ini), g_pack.ini.data(), g_pack.ini.size());
    LOGI("wo2 nu wa: her skeleton read (list entry %u) -> the costume's own", entry);
}
// ... all loaded: a mirror match's files back to stock (the second slot has its own now)
void Wo2NuWaLoaded() {
    if (g_mirror) SetSwaps(false);
}

// a cutscene actor of a present player's character in a costume (src/game/xl_costume.cpp, 0x5EFEB): the WO2 player's
// in a mirror match draws with the second slot too
void Wo2NuWaActor(uint32_t unit, uint32_t player) {
    if (g_mirror && int(player) == g_mirror_player) g_mirror_actors.push_back(unit);
}

// the archive read filter (src/game/xl_mode.cpp): her voice bank past pv.bns's end, her CPU clips past fv2.xwb's
size_t Wo2NuWaFilter(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got) {
    if (!g_on) return got;
    if (g_pv_in && EndsWith(xbox, "\\PV.BNS")) return Serve(kPvSector * 2048, g_pv_bytes, pos, buf, want, got);
    if (EndsWith(xbox, "\\FV2.XWB")) {
        std::lock_guard<std::mutex> lock(g_fv2_lock);
        if (g_fv2_at) return Serve(g_fv2_at, g_fv2_bytes, pos, buf, want, got);
    }
    return got;
}

}  // namespace dw3

namespace dw3 {
void HuTaoCpuBank(X86Context& ctx);    // src/game/hutao.cpp
void KafkaCpuBank(X86Context& ctx);    // src/game/kafka.cpp
void RaidenCpuBank(X86Context& ctx);   // src/game/raiden.cpp
void LingQiCpuBank(X86Context& ctx);   // src/game/lingqi.cpp
int LingQiShout(uint32_t unit);
void DongBaiCpuBank(X86Context& ctx);   // src/game/dongbai.cpp
int DongBaiShout(uint32_t unit);
void GuinaifenCpuBank(X86Context& ctx);   // src/game/guinaifen.cpp
int GuinaifenShout(uint32_t unit);
void ZiluanCpuBank(X86Context& ctx);   // src/game/ziluan.cpp
// The entries of an officer's lines in the CPU's bank, stock and the costume's: one bank serves the CPU's copies and the
// Warrior bodyguards, who may wear another outfit than those (the user, 26 Dec 2026: a bodyguard Zhen Ji in her own outfit spoke as
// Kafka, whom the CPU's were to wear). The costume's are in the table; a shout of a unit in the stock outfit has the others
namespace {
struct CpuLines {
    uint32_t table = 0, per = 0;   // (table: the officer's first entry; 0: the bank is stock)
    uint8_t stock[200], mine[200];
} g_cpu_lines[41];
uint32_t g_cpu_shout = ~0u;        // the officer whose stock entries are in, inside 0x69590
void KeepStockLines(uint32_t officer, uint32_t table, uint32_t per) {   // the costume's are about to be written
    CpuLines& l = g_cpu_lines[officer];
    l.table = table, l.per = per;
    std::memcpy(l.stock, ::kernel::HostPtr(table), 20 * per);
}
}  // namespace
void CpuVoiceShout(uint32_t unit) {
    const uint32_t c = G<uint8_t>(unit + 0x252);
    if (c >= 41 || !g_cpu_lines[c].table) return;
    if (const int hers = c == 17 ? DongBaiShout(unit) : c == 19 ? GuinaifenShout(unit) : LingQiShout(unit); hers >= 0) {   // Lu Ling Qi, Dong Bai, Ma Chao's costume: her other host's outfits all have his own voice
        if (hers) return;
    } else if (!g_mirror || g_mirror_type != c || g_mirror_type_worn || MirrorWears(unit)) {
        return;
    }
    CpuLines& l = g_cpu_lines[c];
    std::memcpy(l.mine, ::kernel::HostPtr(l.table), 20 * l.per);
    std::memcpy(::kernel::HostPtr(l.table), l.stock, 20 * l.per);
    g_cpu_shout = c;
    static int logs = 0;
    if (logs++ < 8) LOGI("costume: unit %08X (officer %u, class %u) in the stock outfit: its own lines", unit, c, G<uint8_t>(unit + 0x242));
}
void CpuVoiceShoutEnd() {
    if (g_cpu_shout >= 41) return;
    const CpuLines& l = g_cpu_lines[g_cpu_shout];
    std::memcpy(::kernel::HostPtr(l.table), l.mine, 20 * l.per);
    g_cpu_shout = ~0u;
}

// For a costume every CPU copy of its officer wears: at the loader's hook below, fv1.xwb (bank 9, officers 0-19) gets the
// costume's player bank's clips (voice, a 10-entry WBND) past its end and the officer's entries, 5 (or the 10 of the
// all-lines cpu\fv1.xwb), pointed at them; officers 20-40 the same in fv2.xwb (bank 10). at / bytes: what the costume's read filter serves. Returns the entries set, 0
// for another bank; a second costume's go after the first's
uint32_t CostumeCpuBank(X86Context& ctx, uint32_t officer, const std::vector<uint8_t>& voice, uint64_t& at,
                        std::vector<uint8_t>& bytes) {
    const uint32_t bank = officer < 20 ? 9 : 10, k = officer < 20 ? officer : officer - 20, all = officer < 20 ? 100 : 105;
    if (ctx.edi != bank || ctx.ebx != kSound) return 0;
    static const uint32_t kFive[5] = {1, 2, 7, 8, 9};   // Atk2 Atk3 Dmg2 Dmg3 Defeat
    const uint32_t count = R32(kCounts + 4 * bank), size = ctx.eax, per = count == all ? 5 : count == 2 * all ? 10 : 0;
    if (!per) {
        LOGW("costume: the CPU bank with %u entries, officer %u's CPU lines kept", count, officer);
        return 0;
    }
    const uint32_t eax = ctx.eax, ecx = ctx.ecx, edx = ctx.edx;
    ctx.ecx = ctx.ebx;
    const uint32_t table = ::kernel::CallGuest(ctx, kBankTable, {0, bank});
    ctx.eax = eax, ctx.ecx = ecx, ctx.edx = edx;
    if (!table) return 0;
    const uint32_t pad = (16 - size % 16) % 16;
    bytes.assign(pad, 0);
    bytes.insert(bytes.end(), voice.begin() + 0x50 + 200, voice.end());
    KeepStockLines(officer, table + 20 * (k * per), per);
    for (uint32_t i = 0; i < per; i++) {
        uint32_t e[5];
        std::memcpy(e, voice.data() + 0x50 + 20 * (per == 5 ? kFive[i] : i), 20);
        e[1] += size + pad;
        std::memcpy(::kernel::HostPtr(table + 20 * (k * per + i)), e, 20);
    }
    at = uint64_t(ctx.ebp) + size;
    ctx.eax = size + uint32_t(bytes.size());
    return per;
}
}
// [[hook]] at 0x17D84 in the bank loader (0x17CB0; ebx the sound object, edi the bank, ebp the data's start (the entry
// table's end), eax its size (the file's end - ebp), the entry table read): fv2.xwb (bank 10) with the WO2 costume on
// gets Nu Wa's clips past its end and her entries pointed at them; fv1.xwb with Ziluan or
// Hu Tao worn: CostumeCpuBank, Ziluan's first as the read filters are chained (xl_mode.cpp Filter)
void Dw3Wo2NuWaCpuBank(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.ebx == kSound && (ctx.edi == 9 || ctx.edi == 10))   // read anew, stock
        for (uint32_t c = ctx.edi == 9 ? 0 : 20; c < (ctx.edi == 9 ? 20u : 41u); c++) dw3::g_cpu_lines[c].table = 0;
    dw3::ZiluanCpuBank(ctx);
    dw3::HuTaoCpuBank(ctx);
    dw3::RaidenCpuBank(ctx);
    dw3::LingQiCpuBank(ctx);
    dw3::DongBaiCpuBank(ctx);
    dw3::GuinaifenCpuBank(ctx);
    dw3::KafkaCpuBank(ctx);
    if (!g_on || dw3::CpuCostumeKeepsVoice(kNuWa) || !g_voice || ctx.edi != kFv2Bank || ctx.ebx != kSound) return;
    uint32_t count = R32(kCounts + 4 * kFv2Bank), size = ctx.eax;
    uint32_t first, per;
    static const uint32_t kFive[5] = {1, 2, 7, 8, 9};   // Atk2 Atk3 Dmg2 Dmg3 Defeat
    if (count == 105) first = 100, per = 5;
    else if (count == 210) first = 200, per = 10;
    else {
        LOGW("wo2 nu wa: fv2.xwb with %u entries, her CPU lines kept", count);
        return;
    }
    uint32_t eax = ctx.eax, ecx = ctx.ecx, edx = ctx.edx;
    ctx.ecx = ctx.ebx;
    uint32_t table = ::kernel::CallGuest(ctx, kBankTable, {0, kFv2Bank});
    ctx.eax = eax, ctx.ecx = ecx, ctx.edx = edx;
    if (!table) return;
    const std::vector<uint8_t>& v = *g_voice;
    const uint32_t data = 0x50 + 200, pad = (16 - size % 16) % 16;
    std::vector<uint8_t> bytes(pad, 0);
    bytes.insert(bytes.end(), v.begin() + data, v.end());
    dw3::KeepStockLines(kNuWa, table + 20 * first, per);
    for (uint32_t i = 0; i < per; i++) {
        uint32_t slot = per == 5 ? kFive[i] : i, e[5];
        std::memcpy(e, v.data() + 0x50 + 20 * slot, 20);
        e[1] += size + pad;
        std::memcpy(::kernel::HostPtr(table + 20 * (first + i)), e, 20);
    }
    {
        std::lock_guard<std::mutex> lock(g_fv2_lock);
        g_fv2_at = uint64_t(ctx.ebp) + size;
        g_fv2_bytes = std::move(bytes);
        ctx.eax = size + uint32_t(g_fv2_bytes.size());
    }
    LOGI("wo2 nu wa: fv2.xwb entries %u-%u are her WO2 lines", first, first + per - 1);
}

// ---- a mirror match (g_mirror): DW3 Nu Wa vs WO2 Nu Wa, or a Tactics costume vs its normal outfit ----
// [[hook]] at 0x45F7F, the battle about to load its models (0x44670(0x3946F0): one type byte per entry, 0x39 ends it):
// a second Nu Wa entry, for the WO2 player
void Dw3Wo2MirrorList(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    if (!g_mirror) return;
    const uint32_t type = g_mirror_type;
    if (g_mirror_player < 0 && !g_mirror_guard && !dw3::CpuOfficerInRoster(type)) {   // (a guard has no roster record)
        LOGI("costume mirror: the CPU has no type %X in this battle, no second slot", type);
        return;
    }
    uint32_t n = 0, first = kListMax;
    int seen = 0;
    for (; n < kListMax && G<uint8_t>(kModelList + n) != 0x39; n++)
        if (G<uint8_t>(kModelList + n) == type && seen++ == 0) first = n;
    if (seen == 0) {
        LOGW("costume mirror: type %X not in the model list, no second slot", type);
        g_mirror = false;
        return;
    }
    if (seen >= 2) {   // already there (the list kept from before): the second one
        for (uint32_t i = first + 1; i < n; i++)
            if (G<uint8_t>(kModelList + i) == type) g_mirror_entry = int(i);
    } else if (n + 1 < kListMax) {
        G<uint8_t>(kModelList + n) = uint8_t(type);
        G<uint8_t>(kModelList + n + 1) = 0x39;
        g_mirror_entry = int(n);
    } else {
        LOGW("costume mirror: model list full (%u), no second slot for type %X", n, type);
        g_mirror = false;
        return;
    }
    LOGI("costume mirror: second model slot for type %X, list entry %d", type, g_mirror_entry);
}

// the model loader's two passes (0x44670): the WO2 files only while the second Nu Wa entry loads
namespace {
void MirrorEntry(uint32_t list_at) {
    if (!g_mirror || g_mirror_entry < 0 || list_at < kModelList || list_at >= kModelList + kListMax) return;
    SetSwaps(int(list_at - kModelList) == g_mirror_entry);
}
}  // namespace
// [[hook]] at 0x44690, the first pass's entry ([ebp-8] the list entry): skeleton, textures, motions
void Dw3Wo2MirrorLoad1(X86Context& ctx, uint8_t* base) {
    (void)base;
    MirrorEntry(R32(ctx.ebp - 8));
}
// [[hook]] at 0x446F0, the second pass's entry (ebx the list entry): the model
void Dw3Wo2MirrorLoad2(X86Context& ctx, uint8_t* base) {
    (void)base;
    MirrorEntry(ctx.ebx);
}

// [[hook]] at 0x456B8 in a unit's motion set-up (0x45690; esi the unit, eax the model slot 0x3AF770 + 0x90 i of its
// character's model, whose +0x14 / +0x18 become the unit's action table +0x20 / attack records +0x28): in a mirror
// match with her DW5 moveset, the WO2 player's unit takes the second slot's (the pack's files)
void Dw3Wo2MirrorMoves(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_mirror || !g_mirror_dw5 || g_mirror_entry < 0 || G<uint8_t>(ctx.esi + 0x252) != g_mirror_type ||
        !MirrorWears(ctx.esi))
        return;
    ctx.eax = 0x3AF770 + 0x90 * uint32_t(g_mirror_entry);
    LOGI("costume mirror: unit %08X (player %d) moves from the second slot (list entry %d)", ctx.esi, g_mirror_player + 1,
         g_mirror_entry);
}

// [[hook]] at 0x1303B / 0x13067 in the unit set-up (0x12B20; esi the unit): its spawn record is player 1's / player 2's
void Dw3Wo2PlayerUnit1(X86Context& ctx, uint8_t* base) {
    (void)base;
    // the first only: a Warrior's bodyguards spawn from the player's record too, right after him (log dw3_574)
    if (!g_player_unit[0]) g_player_unit[0] = ctx.esi;
}
void Dw3Wo2PlayerUnit2(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_player_unit[1]) g_player_unit[1] = ctx.esi;
}

// [[hook]] at 0x46CDF in a unit's render instance set-up (0x46CA0; edi the unit, [esp+0x18] the model slot found for
// its type (first match), [esp+0x14] its +0x253 alternate texture copy): the WO2 player's unit and cutscene actor get
// the second slot, with the slot's own texture
void Dw3Wo2MirrorInstance(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_mirror || g_mirror_entry < 0 || G<uint8_t>(ctx.edi + 0x252) != g_mirror_type) return;
    if (!MirrorWears(ctx.edi)) {
        if (G<uint8_t>(ctx.edi + 0x242) == 0)
            LOGI("costume mirror: player unit %08X draws with the type's slot (players' units %08X / %08X)", ctx.edi,
                 g_player_unit[0], g_player_unit[1]);
        return;
    }
    W32(ctx.esp + 0x18, uint32_t(g_mirror_entry));
    W32(ctx.esp + 0x14, 0);
    LOGI("costume mirror: unit %08X (class %u) draws with the costume's slot", ctx.edi, G<uint8_t>(ctx.edi + 0x242));
}

// [[hook]] at 0x1802F in the player voice bank loader (0x17FD0; edi the bank: 8 player 1, else player 2; eax the
// character * 16 about to index 0x205D60): in a mirror match only the WO2 player's bank is the pack's
namespace dw3 { void HuTaoMirrorVoice(int player); void ZiluanMirrorVoice(int player); void KafkaMirrorVoice(int player); void RaidenMirrorVoice(int player); void LingQiMirrorVoice(uint32_t officer, int player); void DongBaiMirrorVoice(uint32_t officer, int player); void GuinaifenMirrorVoice(uint32_t officer, int player); }   // (the same for theirs)
void Dw3Wo2MirrorVoice(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.eax == 0) dw3::HuTaoMirrorVoice(ctx.edi == 8 ? 0 : 1);            // Zhao Yun
    if (ctx.eax == 0xB * 16) dw3::ZiluanMirrorVoice(ctx.edi == 8 ? 0 : 1);   // Cao Cao
    if (ctx.eax == 30 * 16) dw3::KafkaMirrorVoice(ctx.edi == 8 ? 0 : 1);     // Zhen Ji
    if (ctx.eax == 1 * 16) dw3::RaidenMirrorVoice(ctx.edi == 8 ? 0 : 1);     // Guan Yu
    dw3::LingQiMirrorVoice(ctx.eax / 16, ctx.edi == 8 ? 0 : 1);              // Lu Bu
    dw3::DongBaiMirrorVoice(ctx.eax / 16, ctx.edi == 8 ? 0 : 1);             // Dong Zhuo
    dw3::GuinaifenMirrorVoice(ctx.eax / 16, ctx.edi == 8 ? 0 : 1);           // Ma Chao
    if (!g_on || !g_mirror || g_mirror_type != kNuWa || !g_pv_in || ctx.eax != kNuWa * 16) return;
    int p = ctx.edi == 8 ? 0 : 1;
    bool wo2 = p == g_mirror_player;
    W32(kPvTable, wo2 ? g_pv_mine[0] : g_pv_orig[0]);
    W32(kPvTable + 4, wo2 ? g_pv_mine[1] : g_pv_orig[1]);
    LOGI("wo2 nu wa: player %d's voices: %s", p + 1, wo2 ? "WO2" : "DW3");
}

