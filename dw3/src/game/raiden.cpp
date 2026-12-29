// The Raiden Shogun's costume for Guan Yu (Genshin Impact): a costume stop for Guan Yu (officer / model type 1) from an add-on
// pack the user builds from their own model files (tools\mods\raiden), with her polearm Engulfing Lightning for his blades.
// Nothing of it ships with the port: with the pack absent the stop doesn't exist. Built as Hu Tao's costume is
// (src/game/hutao.cpp explains the parts), the pack's loading as Kafka's (src/game/kafka.cpp).
// - Her height: hips at 98.8 where his motions write 133 (Dw3RaidenHips); both hands on the shaft (hutao_grip.h kRaiden,
//   Dw3RaidenGrip); the reach her hand loses given back (Dw3RaidenReach*).
// - battle\raiden_weapons.bin: mesh 0 Engulfing Lightning (the 3rd and 4th weapons: Guan Yu's mesh 51, which is Zhang
//   Liao's 3rd too, so by unit), 1 the ascended one (the 5th, 0x61), 2 the Musou Isshin. His first two weapons stay.
// - The weapons' names and pictures on her pages (portrait\raiden_pics.bin: polearm_pictures.py).
// - Her moves (make_raiden_moveset.py): Ina's stance, run and hit reactions (Samurai Warriors 2 XL), C1 the ruler sword's, C2 the slap that
//   ends Zhen Ji's DW5 C3, C4 and C6 Zhang Liao's, the True Musou's end DW5 Zhou Tai's; the rest is Guan Yu's. The Musou
//   Isshin takes the polearm's place in C1 and that end, the polearm is held at its middle in her idle, run and hit reactions
//   (WeaponHand); a shockwave as the True Musou's end starts (Wave). C1 is Steel and gives Attack x2 for 10 seconds, C2 Defense
//   x2 for 30, both lightning on every attack (Dw3RaidenBuff*).
// - The women's retreat and death scenes (battle\raiden_scenes.bin), as Hu Tao's.
// - Guan Yu vs Guan Yu with one in the costume: the costume mirror (src/game/wo2_nuwa.cpp).
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "game/cpu_costumes.h"
#include "game/hutao_grip.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
uint32_t XlArchiveAppend(const std::vector<uint8_t>& data);   // src/game/xl_mode.cpp
uint32_t ServedPack();                                         // src/game/lang_german.cpp: 3 with 日本語, 4 a slot pack
uint32_t SlotPack();                                           // src/game/lang_korean.cpp: 1 Korean, 2-3 中文
void CostumeMirrorStart(uint32_t type, int player, const uint32_t* files, const uint32_t* at, const uint32_t* size,
                        int n, const std::vector<uint8_t>* ini);   // src/game/wo2_nuwa.cpp
void CostumeMirrorMotions(uint32_t bank, uint32_t at, uint32_t size);
bool CostumeMirrorUnit(uint32_t unit);
uint32_t CostumeCpuBank(X86Context& ctx, uint32_t officer, const std::vector<uint8_t>& voice, uint64_t& at,
                        std::vector<uint8_t>& bytes);
uint32_t RaidenMesh(uint32_t i);   // src/game/xl_weapon_meshes.cpp: 2 the Musou Isshin, 3 / 4 0 / 1 held at the middle (0: none)
int EquipPagePlayer();   // src/game/xl_equip_bg.cpp: the Equipment / Personal page's player
int DropPicker();        // src/game/xl_bg_drops.cpp: the player who picked the weapon up
}

namespace {
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kGuanYu = 1;
constexpr uint32_t kFileTable = 0x22F740, kCacheFlags = 0x371330;
constexpr uint32_t kModelRow = 0x21B140 + 0x120 * kGuanYu;   // u16: +4 / +6 model, +8 / +A texture, +1C alternate, +20 .INI
constexpr uint32_t kTypeRow = 0x23C6B8 + 16 * 1;             // his unit type is 1: u16 +6 motion bank 532, +8 action table 533,
                                                             // +A attack records 534
constexpr uint32_t kPvTable = 0x205D60 + 16 * kGuanYu;       // sector, size in pv.bns
constexpr uint64_t kPvSector = 0xC000;                       // past pv.bns (0x8000 Nu Wa, 0x9000 Ziluan, 0xA000 Hu Tao, 0xB000 Kafka)
constexpr uint32_t kPlayers = 0x4117B8, kPlayerSize = 0x78;  // +0x58 character, +0x64 present, +0x76 costume
constexpr uint32_t kPicBytes = 0x1E800, kFaceBytes = 0x40 + 0x40 * 0x50 + 0x400, kGameOverBytes = 0x46800;
constexpr uint32_t kIniBytes = 3360, kAttackBytes = 3392, kActionBytes = 0x1000;
constexpr uint32_t kNameCell = 332, kNameTable = 0x237568;   // her name's spare cell of name_us.tm2 (333 Kafka, 334 Hu Tao, 335 Ziluan)
constexpr uint32_t kCellW = 128, kCellH = 24, kNameCells = 4;   // latin, jp, kr, zh
constexpr uint32_t kLineFirst = 0x1F3A08, kLineSector = 0x48000, kOfficerTexts = 0x597D00;   // the officer-defeated line
constexpr uint32_t kWeaponPics = 2, kWeaponPicBytes = 0x40 + 192 * 128 + 1024;   // as linkdataUS 1266's
constexpr int kThirdMesh = 51, kFifthMesh = 0x60 + 1;        // weapon info +0x30
constexpr uint32_t kFifthInfo = 0x640000 + 0x1300 + 0x38;    // .xlweap INFO5's record of weapon id 131
constexpr float kReach = 1.08f;                              // her hand is 11 units nearer her than his

struct Pack {
    std::vector<uint8_t> model, tex, ini, fa, face, art, gameover, names, voice, pole, pole_tex, line, attack, motion, action, pics, scenes;
    std::string name_text, line_text;
    uint32_t special[4] = {};   // the two Special takes in voice's data: offset, size
    uint32_t at_model = 0, at_tex = 0, at_ini = 0, at_fa = 0, at_attack = 0, at_motion = 0, at_action = 0;
    float hips = 1, hand = 1;   // of his
    bool ready = false;
} g_pack;

struct Swap {
    uint32_t file, at, size, orig[3];
};
std::vector<Swap> g_swaps;
bool g_on = false, g_mirror = false, g_name_on = false, g_pv_in = false;
int g_mirror_player = -1;   // a mirror match: the player who wears her
uint32_t g_name_guest = 0, g_name_orig = 0, g_line_guest = 0;
uint32_t g_pv_orig[2] = {}, g_pv_mine[2] = {};
std::vector<uint8_t> g_pv_bytes;
std::mutex g_cpu_lock;   // fv1.xwb's clips past the file's end, from the loader hook to the battle's end
uint64_t g_cpu_at = 0;
std::vector<uint8_t> g_cpu_bytes;
int g_pole_logs = 0;
std::map<uint32_t, uint32_t> g_sword;   // the actors with another weapon mesh of ours out -> their own weapon's mesh
std::map<uint32_t, std::pair<uint32_t, float>> g_wave_seen;   // each of her units: its row and frame last seen
struct Boost {   // her C1's and C2's states
    int attack = 0, attack_wait = 0, defense = 0, defense_wait = 0;   // frames left; frames until she can have it again
    bool struck = false, slapped = false;                             // this C1 / C2 has landed
    bool steel = false, in_c1 = false;                                // this C1 is Steel: it started with no Attack x2 of hers on or waiting
};
Boost g_boost[4];                  // the players', 2 / 3 a Warrior bodyguard's
uint32_t g_boost_guard[2] = {};    // ... its unit
uint64_t g_cpu_weapons[2] = {};   // the meshes CPU Guan Yus hold the polearm for this battle, by number

std::vector<uint8_t> Read(const std::filesystem::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
uint32_t R32Of(const std::vector<uint8_t>& d, size_t at) {
    uint32_t v = 0;
    if (d.size() >= at + 4) std::memcpy(&v, d.data() + at, 4);
    return v;
}
bool Magic(const std::vector<uint8_t>& d, const char* m, size_t least) {
    return d.size() >= least && d.size() >= 4 && !std::memcmp(d.data(), m, 4);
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
bool Wbnd10(const std::vector<uint8_t>& d) {   // a WBND v1 with 10 entries (the pv bank layout)
    if (!Magic(d, "WBND", 0x50 + 200) || R32Of(d, 12) != 10) return false;
    for (uint32_t i = 0; i < 10; i++)
        if (0x50 + 200ull + R32Of(d, 0x50 + 20 * i + 4) + R32Of(d, 0x50 + 20 * i + 8) > d.size()) return false;
    return true;
}
size_t Serve(uint64_t at, const std::vector<uint8_t>& d, uint64_t pos, uint8_t* buf, size_t want, size_t got) {
    const uint64_t lo = std::max<uint64_t>(at, pos), hi = std::min<uint64_t>(at + d.size(), pos + want);
    if (lo >= hi) return got;
    std::memcpy(buf + (lo - pos), d.data() + (lo - at), size_t(hi - lo));
    return lo - pos <= got ? std::max<size_t>(got, size_t(hi - pos)) : got;
}
}  // namespace

namespace dw3 {

// image loaded (XlLoaded): <exe dir>\mods\raiden, its battle files past the archive's end
void RaidenLoad() {
    const std::filesystem::path dir = app::ExeDir() / "mods" / "raiden", b = dir / "battle", pic = dir / "portrait";
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) return;   // no pack: no stop, no log noise
    Pack& p = g_pack;
    p.model = Read(b / "raiden.xkm"), p.tex = Read(b / "raiden.xft"), p.ini = Read(b / "raiden.ini"), p.fa = Read(b / "raiden.fa");
    p.face = Read(pic / "raiden_face.tim2"), p.art = Read(pic / "raiden_art.bin"), p.gameover = Read(pic / "raiden_gameover.bin");
    if (!Magic(p.model, "XKMD", 0x100) || !Magic(p.tex, "XFTX", 0x100) || p.ini.size() != kIniBytes ||
        !Magic(p.face, "TIM2", kFaceBytes) || !Magic(p.art, "TIM2", kPicBytes)) {
        LOGW("raiden: %s incomplete (model, texture, skeleton, face or key art missing), no Raiden costume", dir.string().c_str());
        return;
    }
    if (!Magic(p.gameover, "TIM2", kGameOverBytes)) p.gameover.clear();   // none: Guan Yu's own
    p.pole = Read(b / "raiden_weapons.bin"), p.pole_tex = Read(b / "raiden_weapons.xft");
    const size_t meshes = R32Of(p.pole, 0), first = (meshes + 4) / 4 * 16;   // the polearm, the ascended one, the sword (and the two held at the middle)
    if ((meshes != 3 && meshes != 5) || first + R32Of(p.pole, 4) > p.pole.size() || std::memcmp(p.pole.data() + first, "XKMD", 4) ||
        !Magic(p.pole_tex, "XFTX", 0x100 + 0x10000 + 64)) {
        if (!p.pole.empty()) LOGW("raiden: battle\\raiden_weapons.bin / .xft not as expected, Guan Yu's blades kept");
        p.pole.clear();
    }
    p.pics = Read(pic / "raiden_pics.bin");
    bool pics = p.pics.size() == kWeaponPics * kWeaponPicBytes && !p.pole.empty();
    for (uint32_t i = 0; pics && i < kWeaponPics; i++) pics = !std::memcmp(p.pics.data() + i * kWeaponPicBytes, "TIM2", 4);
    if (!pics) {
        if (!p.pics.empty()) LOGW("raiden: portrait\\raiden_pics.bin not as expected, his weapons' pictures kept");
        p.pics.clear();
    }
    p.attack = Read(b / "raiden_attack.bin");
    if (p.attack.size() != kAttackBytes) {
        if (!p.attack.empty()) LOGW("raiden: battle\\raiden_attack.bin not as expected, not used");
        p.attack.clear();
    }
    // her moves (make_raiden_moveset.py): the motion bank and the action table, with the attack records; all or none (the
    // table's rows name clips past the stock bank's end)
    p.motion = Read(b / "raiden_motion.bin"), p.action = Read(b / "raiden_action.bin");
    if (p.attack.empty() || p.action.size() != kActionBytes || p.motion.size() < 0x1000) {
        if (!p.motion.empty() || !p.action.empty()) LOGW("raiden: battle\\raiden_motion.bin / raiden_action.bin not as expected, Guan Yu's moves kept");
        p.motion.clear(), p.action.clear();
    }
    p.voice = Read(dir / "voices" / "pv1_raiden.wbnd");
    if (!p.voice.empty() && !Wbnd10(p.voice)) {
        LOGW("raiden: voices\\pv1_raiden.wbnd not a 10-entry WBND, not used");
        p.voice.clear();
    }
    // a second Special line (make_raiden_voices.py), after the bank's own clips; the two take turns (RaidenSpecial)
    const std::vector<uint8_t> second = Read(dir / "voices" / "special2.bin");
    if (!p.voice.empty() && !second.empty() && second.size() % 36 == 0) {
        while ((p.voice.size() - 0x50 - 200) % 36) p.voice.push_back(0);
        p.special[0] = R32Of(p.voice, 0x50 + 20 * 3 + 4), p.special[1] = R32Of(p.voice, 0x50 + 20 * 3 + 8);
        p.special[2] = uint32_t(p.voice.size() - 0x50 - 200), p.special[3] = uint32_t(second.size());
        p.voice.insert(p.voice.end(), second.begin(), second.end());
    }
    p.line = Read(dir / "voices" / "officer_line.wav");
    if (!p.line.empty() && (!Magic(p.line, "RIFF", 0x40) || p.line[0x14] != 0x69 || std::memcmp(p.line.data() + 0x28, "data", 4))) {
        LOGW("raiden: voices\\officer_line.wav not an Xbox ADPCM clip, not used");
        p.line.clear();
    }
    if (!p.line.empty()) {
        std::vector<uint8_t> t = Read(b / "raiden_officer.txt");
        while (!t.empty() && t.back() <= ' ') t.pop_back();
        if (t.size() < 120) p.line_text.assign(t.begin(), t.end());
    }
    const std::vector<uint8_t> n = Read(pic / "raiden_names.bin");
    const size_t cells = size_t(kNameCells) * kCellW * kCellH;
    if (Magic(n, "ZLNM", 17 + cells) && R32Of(n, 4) == kNameCells && R32Of(n, 8) == kCellW && R32Of(n, 12) == kCellH &&
        n.size() >= 17 + cells + n[16 + cells]) {
        p.names.assign(n.begin() + 16, n.begin() + 16 + cells);
        p.name_text.assign(reinterpret_cast<const char*>(n.data()) + 17 + cells, n[16 + cells]);
    } else if (!n.empty()) {
        LOGW("raiden: portrait\\raiden_names.bin not as expected, Guan Yu's name kept");
    }
    p.scenes = Read(b / "raiden_scenes.bin");
    {
        const uint32_t k = R32Of(p.scenes, 4);
        size_t at = 8 + 8 * size_t(k);
        bool good = Magic(p.scenes, "HTSC", 17) && k == 2;
        for (uint32_t i = 0; good && i < k; i++) at = ((at + 15) & ~size_t(15)) + R32Of(p.scenes, 12 + 8 * i);
        if (!good || at != p.scenes.size()) {
            if (!p.scenes.empty()) LOGW("raiden: battle\\raiden_scenes.bin not as expected, not used");
            p.scenes.clear();
        }
    }
    std::memcpy(&p.hips, p.ini.data() + 4 + 8 * 76 + 28, 4);
    p.hips /= -133.0f;
    if (!(p.hips > 0.5f && p.hips < 1.5f)) p.hips = 1;
    std::memcpy(&p.hand, p.ini.data() + 4 + 8 * 76 + 36 * 68 + 24, 4);
    p.hand /= float(hutao_grip::kGuanYuHand);
    if (!(p.hand > 0.4f && p.hand < 1.5f)) p.hand = 1;
    p.at_model = XlArchiveAppend(p.model);
    p.at_tex = XlArchiveAppend(p.tex);
    p.at_ini = XlArchiveAppend(p.ini);
    if (!p.fa.empty()) p.at_fa = XlArchiveAppend(p.fa);
    if (!p.attack.empty()) p.at_attack = XlArchiveAppend(p.attack);
    if (!p.motion.empty()) p.at_motion = XlArchiveAppend(p.motion), p.at_action = XlArchiveAppend(p.action);
    p.ready = true;
    auto own = [](bool o) { return o ? "own" : "Guan Yu's"; };
    LOGI("raiden: pack loaded (model %zu, texture %zu, weapons %s, their pictures %s, hit sounds %s, moves %s, Game Over %s, name %s, voices %s, officer line %s)",
         p.model.size(), p.tex.size(), p.pole.empty() ? "none" : "yes", p.pics.empty() ? "none" : "yes", own(!p.attack.empty()), own(!p.motion.empty()), own(!p.gameover.empty()),
         own(!p.names.empty()), own(!p.voice.empty()), own(!p.line.empty()));
}

// the Mods screen's switch (settings.toml mod_raiden, on by default): off = no stop, nothing swapped
bool g_raiden_on = true;
bool& RaidenOn() { return g_raiden_on; }
bool RaidenInstalled() { return g_pack.ready; }
bool RaidenReady() { return g_pack.ready && g_raiden_on; }
const uint8_t* RaidenArt() { return RaidenReady() ? g_pack.art.data() : nullptr; }
const uint8_t* RaidenFace() { return RaidenReady() ? g_pack.face.data() : nullptr; }
const uint8_t* RaidenGameOver() { return RaidenReady() && !g_pack.gameover.empty() ? g_pack.gameover.data() : nullptr; }

// her weapons, for src/game/xl_weapon_meshes.cpp (false: none), loaded whenever the pack is there
bool RaidenPole(const std::vector<uint8_t>*& pack, const std::vector<uint8_t>*& tex) {
    if (!g_pack.ready || g_pack.pole.empty()) return false;
    pack = &g_pack.pole, tex = &g_pack.pole_tex;
    return true;
}
// a battle unit that is her: Guan Yu in her costume
bool RaidenUnit(uint32_t unit) {
    return unit && G<uint8_t>(unit + 0x252) == kGuanYu && (!g_mirror || CostumeMirrorUnit(unit));
}
// a weapon mesh about to be looked up (as HuTaoWeapon): 0 the polearm, 1 the ascended one, -1 the stock mesh. unit 0 (an
// event command): the 5th weapon's mesh only, the 3rd's may be Zhang Liao's
int RaidenWeapon(uint32_t unit, uint32_t info, int mesh) {
    if (!g_on || (unit && G<uint8_t>(unit + 0x252) != kGuanYu)) return -1;
    const bool own = (mesh == kThirdMesh && unit) || mesh == kFifthMesh || info == kFifthInfo;
    // a CPU Guan Yu in her costume by the Mods window's choice: the polearm for any weapon, or his own (HuTaoWeapon)
    const bool any = unit && mesh >= 0 && mesh < 0x57 && (info || (g_cpu_weapons[mesh >> 6] >> (mesh & 63) & 1));
    const int cpu = own || any ? CpuModelWeapon(kGuanYu, unit) : -1;
    if (cpu == 0 || (cpu < 0 && !own)) return -1;
    if (cpu > 0 && info && any) g_cpu_weapons[mesh >> 6] |= 1ull << (mesh & 63);
    if (g_mirror && (!unit || !CostumeMirrorUnit(unit))) return -1;
    const int k = mesh == kFifthMesh || info == kFifthInfo ? 1 : 0;
    if (g_pole_logs++ < 12) LOGI("raiden: unit %08X mesh %d -> Engulfing Lightning (%s)", unit, mesh, k ? "ascended" : "base");
    return k;
}
}  // namespace dw3

// Her height, as Dw3HuTaoHips has it: node 0's height, which his motions write for his hips. [[hook]] at 0x74C79
void Dw3RaidenHips(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace dw3;
    if (!g_on || g_pack.hips > 0.99f) return;
    const uint32_t actor = ctx.edi, node = ctx.esi;
    if (node != R32(R32(actor + 0xBC) + 8) || G<uint8_t>(actor + 0xD2) != 0) return;
    if (!RaidenUnit(R32(actor + 0xB8)) || R32(node + 0x98) != R32(actor + 0xC8) + 0x40) return;
    G<float>(ctx.ebp + 0x34) *= g_pack.hips;
    static bool told = false;
    if (!told) told = true, LOGI("raiden: her own height, hips at %.3f of his", g_pack.hips);
}

// The weapon in her right hand (the actor's mesh +0x1240; the hit box +0x1230 stays the polearm's): the Musou Isshin (mesh 2) in C1
// and the True Musou's end, whatever her weapon; her polearm held at its middle (3 / 4 for 0 / 1) in the rows that play Ina's
// clips (idle, run, hit reactions: make_raiden_moveset.py), held at the butt as Guan Yu holds his in the rest (user, 20 Dec)
namespace {
constexpr uint32_t kC1Row = 158, kC2Row = 159;
constexpr uint16_t kJiangWeiLast = 220;   // her C3's last row (make_raiden_moveset.py: Jiang Wei's 222)
bool EmptyRow(uint32_t row) { return row == kC2Row; }   // the slap: no weapon in her hand (user, 20 Dec)
bool SwordRow(uint32_t row) { return row == kC1Row || row == 181 || row == 189 || row == 210 || row == 211; }
// the rows of Ina's clips: idle, run, flinches, dizzy, 25 / 26, stagger (by row: the clips' numbers are the pack's own)
bool MiddleRow(uint32_t row) { return row <= 5 || (row >= 17 && row <= 22) || row == 49 || row == 63 || (row >= 107 && row <= 111); }
void WeaponHand(uint32_t actor, uint32_t unit) {
    using dw3::RaidenMesh;
    const uint32_t mesh = R32(actor + 0x1240), row = unit ? G<uint16_t>(unit + 0x3C) : 0;
    const auto it = g_sword.find(actor);
    const bool ours = (!mesh && it != g_sword.end()) || (mesh && (mesh == RaidenMesh(2) || mesh == RaidenMesh(3) || mesh == RaidenMesh(4)));
    if ((!mesh && !ours) || (it == g_sword.end() && ours)) return;
    const uint32_t own = it != g_sword.end() && ours ? it->second : mesh;   // the weapon the game gave it
    uint32_t want = own;
    if (unit && g_pack.at_motion) {
        if (EmptyRow(row)) want = 0;
        else if (SwordRow(row) && RaidenMesh(2)) want = RaidenMesh(2);
        else if (MiddleRow(row) && own == RaidenMesh(0) && RaidenMesh(3)) want = RaidenMesh(3);
        else if (MiddleRow(row) && own == RaidenMesh(1) && RaidenMesh(4)) want = RaidenMesh(4);
    }
    if (want != mesh) W32(actor + 0x1240, want);
    if (want == own) {
        if (it != g_sword.end()) g_sword.erase(it);
        return;
    }
    g_sword[actor] = own;
    const int k = !want ? 2 : want == RaidenMesh(2);
    static bool told3[3] = {};
    if (!told3[k]) told3[k] = true, LOGI("raiden: %s (row %u)", k == 2 ? "no weapon in her hand" : k ? "the Musou Isshin out" : "the polearm held at its middle", row);
}
// As the True Musou's end starts (rows 181 / 189, Zhou Tai's: user, 20 Dec) its record's shockwave goes off (make_raiden_moveset.py);
// its sound, as Kafka's True Musou start's (0x1A210: side, sound 0x27, 0x3C, the place)
void Wave(X86Context& ctx, uint32_t unit) {
    const uint32_t row = G<uint16_t>(unit + 0x3C);
    const float now = G<float>(unit);
    const auto was = g_wave_seen.count(unit) ? g_wave_seen[unit] : std::pair<uint32_t, float>{0, -1};
    g_wave_seen[unit] = {row, now};
    if (row != 181 && row != 189) return;
    const float at = 0, before = was.first == row && was.second <= now ? was.second : -1;
    if (!(before < at && now >= at)) return;
    const uint32_t keep[6] = {ctx.eax, ctx.ecx, ctx.edx, ctx.ebx, ctx.esi, ctx.edi};
    ::kernel::CallGuest(ctx, 0x1A210, {G<uint8_t>(unit + 0x242) != 0 ? 2u : 1u, 0x27, 0x3C, unit + 0x160});
    ctx.eax = keep[0], ctx.ecx = keep[1], ctx.edx = keep[2], ctx.ebx = keep[3], ctx.esi = keep[4], ctx.edi = keep[5];
    static bool told = false;
    if (!told) told = true, LOGI("raiden: the True Musou's cut, its shockwave's sound (row %u, frame %.0f)", row, now);
}
}  // namespace
// Her hands on the polearm (hutao_grip.h kRaiden), as Dw3HuTaoGrip. [[hook]] at 0x74CC8
void Dw3RaidenGrip(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace dw3;
    using namespace hutao_grip;
    if (!g_on) return;
    const uint32_t actor = ctx.edi, set = R32(actor + 0xBC), nodes = R32(set + 8);
    if (!g_sword.empty() && g_sword.count(actor) && !RaidenUnit(R32(actor + 0xB8))) WeaponHand(actor, 0);   // given to another unit
    if (G<uint8_t>(actor + 0xD2) != 0 || G<uint16_t>(set + 0x14) < 76 || !RaidenUnit(R32(actor + 0xB8))) return;
    WeaponHand(actor, R32(actor + 0xB8));
    if (g_pack.at_motion) Wave(ctx, R32(actor + 0xB8));
    auto local = [&](int n) { return nodes + 0xA0 * n + 0x50; };
    // the solver works in the .INI's axes; the game turns y and z round as it reads one (0x45A05 .. 0x45A54), and the
    // motions alike: the same change both ways, on the rows (f) and within them
    auto turned = [](V v, double f) { return V{v.x * f, -v.y * f, -v.z * f}; };
    Arm arm[2];
    for (int s = 0; s < 2; s++)
        for (int i = 0; i < kAll; i++) {
            const int n = s ? kRight[i] : kLeft[i], up = i ? (s ? kRight[i - 1] : kLeft[i - 1]) : 10;
            if (i < kArm && R32(nodes + 0xA0 * n + 0x98) != nodes + 0xA0 * up) return;   // not his skeleton
            const uint32_t a = local(n);
            auto row = [&](uint32_t at, double f) { return turned({G<float>(at), G<float>(at + 4), G<float>(at + 8)}, f); };
            arm[s].l[i] = {{row(a, 1), row(a + 0x10, -1), row(a + 0x20, -1)},
                           row(i == 8 ? nodes + 0xA0 * n + 0x20 : a + 0x30, 1)};
        }
    // the polearm in her left hand (the end of Jiang Wei's C3, her row 220: the grip is put there, far from the right hand): as
    // the motion has it, the hands not fitted to it (the fit scales the grip's place by her hand size: out of her fist). Only
    // that row: his horseback clips and Zhang Liao's C4 / C6 hold it far from the hand too
    if (G<uint16_t>(R32(actor + 0xB8) + 0x3C) == kJiangWeiLast && Len(arm[1].l[8].t) > 30) return;
    const double on = Solve(arm[0], arm[1], g_pack.hand, kRaiden);
    auto put = [](uint32_t at, const V& v) {
        G<float>(at) = float(v.x), G<float>(at + 4) = float(v.y), G<float>(at + 8) = float(v.z);
    };
    for (int s = 0; s < 2; s++)
        for (int i = 0; i < kAll; i++) {   // the shoulder, elbow, wrist, grip, fingers
            if (i < kArm && i != 3 && i != 4 && i != 6 && i != 8) continue;
            const uint32_t a = local(s ? kRight[i] : kLeft[i]);
            for (int r = 0; r < 3; r++) put(a + 0x10 * r, turned(arm[s].l[i].r[r], r ? -1 : 1));
            if (i == 8) put(a + 0x30, turned(arm[s].l[i].t, 1));
        }
    static bool told = false;
    if (on > 0.99 && !told) told = true, LOGI("raiden: both hands on the polearm (hand size %.2f of his)", g_pack.hand);
}

// Her reach: the hit boxes and the swing trail hang from her hand. [[hook]]s at 0x16058, 0x16235, 0x857C8, as Dw3HuTaoReach*
static void Stretch(uint32_t unit, uint32_t at, float by = kReach) {
    using namespace dw3;
    if (!g_on || g_pack.hips > 0.99f || !RaidenUnit(unit)) return;
    G<float>(at) *= by;
}
void Dw3RaidenReachThings(X86Context& ctx, uint8_t* base) { (void)base; Stretch(ctx.edi, ctx.ebp - 0x14); }
void Dw3RaidenReachUnits(X86Context& ctx, uint8_t* base) { (void)base; Stretch(ctx.ecx, ctx.esp + 0x10); }
void Dw3RaidenReachTrail(X86Context& ctx, uint8_t* base) { (void)base; Stretch(ctx.eax, ctx.ebp - 0x10); }

namespace dw3 {
// media\name_us.tm2 about to be converted: her cell for the served language into spare cell 332 (as HuTaoNameCell)
void RaidenNameCell(uint8_t* file, size_t size) {
    if (g_pack.names.empty() || size < 0x40 + 1024 * 640 / 2) return;
    const uint32_t pack = ServedPack(), lang = pack < 3 ? 0 : pack == 3 ? 1 : SlotPack() == 1 ? 2 : 3;
    const uint8_t* src = g_pack.names.data() + size_t(lang) * kCellW * kCellH;
    const uint32_t c = kNameCell / 2, layer = kNameCell & 1, cx = (c % 8) * kCellW, cy = (c / 8) * kCellH;
    for (uint32_t y = 0; y < kCellH; y++)
        for (uint32_t x = 0; x < kCellW; x++) {
            const uint32_t px = cx + x, py = cy + y, shift = (px & 1) * 4 + layer * 2;
            uint8_t& b = file[0x40 + (py * 1024 + px) / 2];
            b = uint8_t((b & ~(3u << shift)) | ((src[y * kCellW + x] & 3u) << shift));
        }
}
uint32_t RaidenNameNumber(uint32_t n) { return g_name_on && n == kGuanYu ? kNameCell : n; }
bool RaidenNameActive() { return g_name_on; }
uint32_t RaidenUnitName(uint32_t unit, uint32_t n) {
    return g_on && n == kGuanYu && !g_pack.names.empty() && RaidenUnit(unit) ? kNameCell : n;
}

namespace {
void NameSwap(bool on) {   // the name pictures (all languages) and the messages' name (the English table)
    if (on && !g_pack.names.empty()) {
        g_name_on = true;
        if (!g_pack.name_text.empty() && ServedPack() < 3) {
            if (!g_name_guest) {
                g_name_guest = mem::AllocSystem(uint32_t(g_pack.name_text.size() + 16) & ~15u, 16);
                if (g_name_guest)
                    std::memcpy(::kernel::HostPtr(g_name_guest), g_pack.name_text.c_str(), g_pack.name_text.size() + 1);
            }
            if (g_name_guest) {
                g_name_orig = R32(kNameTable + 4 * kGuanYu);
                W32(kNameTable + 4 * kGuanYu, g_name_guest);
            }
        }
    } else if (!on) {
        if (g_name_orig && R32(kNameTable + 4 * kGuanYu) == g_name_guest) W32(kNameTable + 4 * kGuanYu, g_name_orig);
        g_name_orig = 0;
        g_name_on = false;
    }
}
// her bank's entry in the player voice table in (mine) or the value it replaced back
void PvWrite(bool mine) {
    static bool written = false;
    if (mine && g_pv_in && !written) {
        g_pv_orig[0] = R32(kPvTable), g_pv_orig[1] = R32(kPvTable + 4);
        W32(kPvTable, g_pv_mine[0]), W32(kPvTable + 4, g_pv_mine[1]);
        written = true;
    } else if (!mine && written) {
        if (R32(kPvTable) == g_pv_mine[0] && R32(kPvTable + 4) == g_pv_mine[1])
            W32(kPvTable, g_pv_orig[0]), W32(kPvTable + 4, g_pv_orig[1]);
        written = false;
    }
}
}  // namespace
void RaidenPvTable(bool mine) { PvWrite(mine && !g_mirror); }   // around each pv.bns open (src/game/voices.cpp)
// a mirror match: player p's bank about to be read (0x1802F, src/game/wo2_nuwa.cpp Dw3Wo2MirrorVoice)
void RaidenMirrorVoice(int p) {
    if (g_on && g_mirror && g_pv_in) PvWrite(p == g_mirror_player);
}

// ---- her weapons on the menus, as Hu Tao's staff (src/game/hutao.cpp, whose hooks at the pages' draws call these, and whose
// long-name packet draws the names: they are longer than a page's 16 letters)
namespace {
constexpr uint32_t kWeaponNames = 0x641C00, kTiers = 3;
constexpr uint32_t kBladeIds[kTiers] = {49, 90, 131};   // Guan Yu's 3rd, 4th and 5th weapons
const char* const kPoleNames[kTiers] = {"Engulfing Lightning", "Engulfing Lightning EX", "Engulfing Lightning (Ascended)"};
uint32_t g_blade_orig[kTiers] = {}, g_pole_str = 0, g_pics = 0;
bool g_names_hers = false, g_grid_hers = false;   // the page / the weapon grid being drawn is hers

int Picture(uint32_t id) {   // 0 the polearm, 1 the ascended one
    return id == kBladeIds[0] || id == kBladeIds[1] ? 0 : id == kBladeIds[2] ? 1 : -1;
}
bool WearsHer(int p) {
    const uint32_t pl = kPlayers + kPlayerSize * uint32_t(p);
    return RaidenReady() && !g_pack.pole.empty() && G<uint8_t>(pl + 0x64) && R32(pl + 0x58) == kGuanYu && G<uint8_t>(pl + 0x76) == 2;
}
// the page of player p (-1: nobody's, as the Database) is hers; p not Guan Yu: any player who wears her
bool Hers(int p) {
    if (p < 0) return false;
    const uint32_t pl = kPlayers + kPlayerSize * uint32_t(p & 1);
    return G<uint8_t>(pl + 0x64) && R32(pl + 0x58) == kGuanYu ? WearsHer(p & 1) : WearsHer(0) || WearsHer(1);
}
}  // namespace
// a page of player p about to be drawn: the names in the game's table
void RaidenWeaponNames(int p) {
    g_names_hers = Hers(p);
    if (!g_pole_str) {
        if (!g_names_hers) return;
        g_pole_str = mem::AllocSystem(32 * kTiers, 16);
        if (!g_pole_str) return;
        for (uint32_t i = 0; i < kTiers; i++) {
            std::memcpy(::kernel::HostPtr(g_pole_str + 32 * i), kPoleNames[i], std::strlen(kPoleNames[i]) + 1);
            g_blade_orig[i] = R32(kWeaponNames + 4 * kBladeIds[i]);
        }
        LOGI("raiden: his blades named Engulfing Lightning on her pages");
    }
    for (uint32_t i = 0; i < kTiers; i++) W32(kWeaponNames + 4 * kBladeIds[i], g_names_hers ? g_pole_str + 32 * i : g_blade_orig[i]);
}
void RaidenWeaponGrid(int p) { g_grid_hers = Hers(p); }
bool RaidenLongName(uint32_t text) { return g_pole_str && text >= g_pole_str && text < g_pole_str + 32 * kTiers; }
// their pictures: entries after Kafka's in the weapon picture tables (src/game/xl_weapons.cpp)
uint32_t RaidenPictures() {
    if (!g_pack.ready || g_pack.pics.empty()) return 0;
    if (!g_pics) {
        g_pics = mem::AllocSystem(uint32_t(g_pack.pics.size()), 64);
        if (g_pics) std::memcpy(::kernel::HostPtr(g_pics), g_pack.pics.data(), g_pack.pics.size());
    }
    return g_pics ? kWeaponPics : 0;
}
uint32_t RaidenPictureFile(uint32_t k) { return g_pics + k % kWeaponPics * kWeaponPicBytes; }
int RaidenPictureHud(uint32_t id, int player) { return RaidenPictures() && WearsHer(player) ? Picture(id) : -1; }
int RaidenPictureShown(uint32_t id, uint32_t from) {   // (from: 0x89E00's return address)
    const int k = Picture(id);
    if (k < 0 || !RaidenPictures()) return -1;
    bool hers = false;
    if (from == 0x1E251 || from == 0x1E3FE || from == 0x1E5B9) hers = Hers(EquipPagePlayer());   // the Weapon page
    else if (from == 0x2DC3C || from == 0x7D85A) hers = g_names_hers;                            // the panel, the box
    else if (from == 0x24531) hers = g_grid_hers;                                                // the weapon grid
    else if (from == 0x7DC3E) hers = Hers(DropPicker());                                         // choose again
    return hers ? k : -1;
}

// the costume's files in (a battle's start, some present Guan Yu in costume 2) or the stock ones back (its end)
void RaidenBattle(bool on) {
    if (!g_pack.ready || (on && !g_raiden_on)) return;
    if (on && g_on) RaidenBattle(false);   // a battle left without its end (soft reset): start clean
    if (on == g_on) return;
    if (on) {
        const Pack& p = g_pack;
        const uint32_t m1 = G<uint16_t>(kModelRow + 4), m2 = G<uint16_t>(kModelRow + 6), t1 = G<uint16_t>(kModelRow + 8),
                       t2 = G<uint16_t>(kModelRow + 0xA), alt = G<uint16_t>(kModelRow + 0x1C), ini = G<uint16_t>(kModelRow + 0x20),
                       fa = p.at_fa ? G<uint16_t>(kModelRow + 0x14) : 0u, bank = G<uint16_t>(kTypeRow + 6),
                       act = G<uint16_t>(kTypeRow + 8), atk = p.at_attack ? G<uint16_t>(kTypeRow + 0xA) : 0u;
        LOGI("raiden: model row: model %u / %u, texture %u / %u, alternate %u, skeleton %u", m1, m2, t1, t2, alt, ini);
        int mine = -1, other = -1;
        for (int i = 0; i < 2; i++) {
            const uint32_t pl = kPlayers + kPlayerSize * i;
            if (!G<uint8_t>(pl + 0x64) || R32(pl + 0x58) != kGuanYu) continue;
            (G<uint8_t>(pl + 0x76) == 2 ? mine : other) = i;
        }
        g_mirror = (mine >= 0 && other >= 0) || CpuMirrorForced(kGuanYu);
        g_mirror_player = g_mirror ? mine : -1;
        for (Boost& b : g_boost) b = Boost{};
        g_boost_guard[0] = g_boost_guard[1] = 0;
        g_sword.clear();
        g_wave_seen.clear();
        g_pole_logs = 0, g_cpu_weapons[0] = g_cpu_weapons[1] = 0;
        if (!p.voice.empty()) {
            g_pv_bytes = p.voice;   // (whole sectors: the loader reads 0x50 past its size)
            g_pv_bytes.resize((p.voice.size() + 0x50 + 2047) / 2048 * 2048);
            g_pv_mine[0] = uint32_t(kPvSector), g_pv_mine[1] = uint32_t(p.voice.size());
            g_pv_in = true;
            RaidenPvTable(true);
        }
        auto n = [](const std::vector<uint8_t>& d) { return uint32_t(d.size()); };
        if (g_mirror) {
            // the second slot's attack records go with its action table (Dw3Wo2MirrorMoves takes both): the stock one, as is
            const uint32_t act_e = kFileTable + 16 * act, bank_e = kFileTable + 16 * bank;
            const bool mv = p.at_motion != 0;
            const uint32_t files[6] = {m1, m2 != m1 ? m2 : 0u, t1, fa, atk ? act : 0u, atk};
            const uint32_t at[6] = {p.at_model, p.at_model, p.at_tex, p.at_fa, mv ? p.at_action : R32(act_e), p.at_attack};
            const uint32_t size[6] = {n(p.model), n(p.model), n(p.tex), n(p.fa), mv ? n(p.action) : R32(act_e + 8), n(p.attack)};
            CostumeMirrorStart(kGuanYu, mine, files, at, size, 6, &g_pack.ini);
            if (atk) CostumeMirrorMotions(bank, mv ? p.at_motion : R32(bank_e), mv ? n(p.motion) : R32(bank_e + 8));
            LOGI("raiden: mirror match, player %d wears Raiden, player %d Guan Yu", mine + 1, other + 1);
        } else {
            g_swaps.clear();
            auto add = [](uint32_t file, uint32_t at, size_t size) {
                if (!file || file >= 0x1000 || !at) return;
                for (const Swap& s : g_swaps)
                    if (s.file == file) return;
                Swap s{file, at, uint32_t(size), {}};
                for (int j = 0; j < 3; j++) s.orig[j] = R32(kFileTable + 16 * file + 4 * j);
                g_swaps.push_back(s);
            };
            add(m1, p.at_model, p.model.size()), add(m2, p.at_model, p.model.size());
            add(t1, p.at_tex, p.tex.size()), add(t2, p.at_tex, p.tex.size()), add(alt, p.at_tex, p.tex.size());
            add(ini, p.at_ini, p.ini.size());
            add(fa, p.at_fa, p.fa.size());
            add(atk, p.at_attack, p.attack.size());
            add(bank, p.at_motion, p.motion.size());
            add(act, p.at_action, p.action.size());
            for (const Swap& s : g_swaps) {
                const uint32_t e = kFileTable + 16 * s.file;
                W32(e, s.at), W32(e + 4, (s.size + 2047) / 2048), W32(e + 8, s.size);
                DropCopy(s.file);
            }
            NameSwap(true);   // (a mirror match: both are Guan Yu by number, so the messages keep her name)
        }
    } else {
        for (const Swap& s : g_swaps) {
            for (int j = 0; j < 3; j++) W32(kFileTable + 16 * s.file + 4 * j, s.orig[j]);
            DropCopy(s.file);
        }
        g_swaps.clear();   // a mirror match's files: CostumeMirrorEnd
        RaidenPvTable(false);
        g_pv_in = false;
        {
            std::lock_guard<std::mutex> lock(g_cpu_lock);
            g_cpu_at = 0;
            g_cpu_bytes.clear();
        }
        g_mirror = false;
        NameSwap(false);
    }
    g_on = on;
    LOGI("raiden: costume files %s", on ? "in" : "out");
}

// the battle's models loaded (Dw3XlTacticsSkeleton, 0x45F89): her skeleton over the copy read for type 30's list entry
void RaidenSkeleton(uint32_t entry, uint32_t ini) {
    if (!g_on || g_mirror || !ini) return;
    std::memcpy(::kernel::HostPtr(ini), g_pack.ini.data(), g_pack.ini.size());
    LOGI("raiden: Guan Yu's skeleton read (list entry %u) -> the costume's own", entry);
}

// a texture bound for a draw (src/common/widescreen.cpp, on the render thread): her sheet or the weapons' (HuTaoTexture)
bool RaidenTexture(uint32_t data, uint32_t format, uint32_t w, uint32_t h) {
    constexpr uint32_t kP8 = 0x0B, kAt = 0x10000;
    if (!g_on || format != kP8) return false;
    const std::vector<uint8_t>* t = w == 512 && h == 1024 ? &g_pack.tex : w == 512 && h == 512 ? &g_pack.pole_tex : nullptr;
    if (!t || t->size() < 0x100 + kAt + 64) return false;
    return !std::memcmp(::kernel::HostPtr(data + kAt), t->data() + 0x100 + kAt, 64);
}

// the officer-defeated line: its clip's table entry (src/game/xl_extend.cpp), its sectors, its message (as HuTao's)
bool RaidenClip(uint32_t clip, uint32_t word, uint32_t& out) {
    if (!g_on || g_mirror || g_pack.line.empty()) return false;
    if (clip != uint32_t(int32_t(G<int16_t>(kLineFirst + 2 * kGuanYu)) + 18 + 0xB46)) return false;
    out = word ? uint32_t(g_pack.line.size()) : kLineSector;
    return true;
}
size_t RaidenLineRead(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got) {
    if (!g_on || g_pack.line.empty() || !(EndsWith(xbox, "\\VOICE_US.BNS") || EndsWith(xbox, "\\VOICE_ADPCM.BNS"))) return got;
    return Serve(uint64_t(kLineSector) * 2048, g_pack.line, pos, buf, want, got);
}
void RaidenSprintf(uint32_t esp) {
    if (!g_on || g_mirror || g_pack.line_text.empty() || R32(0x2469D0) == 1) return;
    const uint32_t f = R32(esp + 8);
    if (f != 0x1D70D4 && f != 0x1D70E4 && f != 0x1D70F4 && f != 0x1D7104) return;
    const uint32_t name = R32(esp + 0xC), text = R32(esp + 0x10), ours = R32(kNameTable + 4 * kGuanYu);
    if (!name || !text || !ours) return;
    if (name != ours && std::strncmp(static_cast<const char*>(::kernel::HostPtr(name)),
                                     static_cast<const char*>(::kernel::HostPtr(ours)), 64))
        return;
    bool line = false;
    for (uint32_t k = 0; k < 80 * 25 && !line; k++)
        line = (k % 25 == 6 || k % 25 == 18) && R32(kOfficerTexts + 4 * k) == text;
    if (!line) return;
    if (!g_line_guest) {
        g_line_guest = mem::AllocSystem(uint32_t(g_pack.line_text.size() + 16) & ~15u, 16);
        if (!g_line_guest) return;
        std::memcpy(::kernel::HostPtr(g_line_guest), g_pack.line_text.c_str(), g_pack.line_text.size() + 1);
    }
    W32(esp + 0x10, g_line_guest);
}

// the archive read filter (src/game/xl_mode.cpp): her voice bank past pv.bns's end, her CPU clips past fv1.xwb's
size_t RaidenFilter(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got) {
    if (!g_on || !g_pv_in) return got;
    if (EndsWith(xbox, "\\PV.BNS")) return Serve(kPvSector * 2048, g_pv_bytes, pos, buf, want, got);
    if (EndsWith(xbox, "\\FV1.XWB")) {
        std::lock_guard<std::mutex> lock(g_cpu_lock);
        if (g_cpu_at) return Serve(g_cpu_at, g_cpu_bytes, pos, buf, want, got);
    }
    return got;
}
// A voice about to be looked up (src/game/voices.cpp Dw3CpuVoiceEntry): the Special's table entry (20 bytes: format, offset, size
// ...) made the next of her two takes. A player's bank (types 8 / 15) by its place in the sound object, her CPU lines by theirs
void RaidenSpecialAt(uint32_t entry) {
    const uint32_t* s = g_pack.special;
    if (!g_on || !s[3] || !entry) return;
    static std::map<uint32_t, bool> other;   // an entry's next take is the second
    const uint32_t size = R32(entry + 8), now = size == s[1] ? 0 : size == s[3] ? 1 : 2, want = other[entry] ? 1 : 0;
    if (now == 2) return;   // not her bank
    if (now != want) W32(entry + 4, R32(entry + 4) + s[2 * want] - s[2 * now]), W32(entry + 8, s[2 * want + 1]);
    other[entry] = !other[entry];
}
void RaidenSpecial(uint32_t type, uint32_t code) {
    if (code == 3 && (type == 8 || type == 15)) RaidenSpecialAt(0x274840 + (type == 8 ? 0x1224 : 0x22F0) + 20 * 3);
}
// fv1.xwb being loaded (Dw3Wo2NuWaCpuBank): every CPU Guan Yu of the battle wears her, so her lines there are Raiden's
void RaidenCpuBank(X86Context& ctx) {
    if (!g_on || CpuCostumeKeepsVoice(kGuanYu) || g_pack.voice.empty()) return;
    std::lock_guard<std::mutex> lock(g_cpu_lock);
    if (const uint32_t per = CostumeCpuBank(ctx, kGuanYu, g_pack.voice, g_cpu_at, g_cpu_bytes))
        LOGI("raiden: the enemy Guan Yus' %u lines are hers", per);
}
}  // namespace dw3

// ---- her C1's and C2's states (the user, 20 Dec) ----
// C1, the Musou Isshin's sweep, is Steel (the weapon element that kills troops and takes a quarter of an officer's life) whatever
// her weapon has, when it starts with no boost of its own on or waiting. As its hit window opens she gets the game's own Attack x2 (state +0x1A8 bit 4, timer +0x210, the meter's full
// value +0x212) for 600 frames with its message, and can have it again 1200 frames after that. C2, the slap: Defense x2 (bit 8,
// +0x214 / +0x216) for 1800 frames, and again 600 after it has run out. A picked-up one that is still on is added to. While either
// lasts, each attack she starts, Musou aside, takes its record from a copy of her table with lightning (0x4000000) in place of
// the weapon's element (0x40000), as Hu Tao's fire (hutao.cpp). For the players and a Warrior bodyguard who are her.
namespace {
constexpr uint32_t kUnits = 0x5428B8, kUnitsSize = 0x60, kUnitAt = 0x24;   // each player's unit
constexpr int kAttackFrames = 600, kAttackAgain = 1200, kDefenseFrames = 1800, kDefenseAgain = 600;
constexpr uint32_t kLightning = 0x4000000, kElements = 0x6040000, kAttackMessage = 25, kDefenseMessage = 20;
uint32_t g_lightning_table = 0;

// 0 / 1 the player's own unit, 2 / 3 a Warrior bodyguard (-1: none), as hutao.cpp BuffPlayer
int BoostPlayer(uint32_t unit) {
    if (!g_on || !g_pack.at_motion || !dw3::RaidenUnit(unit)) return -1;
    for (int p = 0; p < 2; p++) {
        if (R32(kUnits + kUnitsSize * p + kUnitAt) != unit) continue;
        const uint32_t pl = kPlayers + kPlayerSize * p;
        return G<uint8_t>(pl + 0x64) && R32(pl + 0x58) == kGuanYu && G<uint8_t>(pl + 0x76) == 2 ? p : -1;
    }
    if (G<uint8_t>(unit + 0x242) != 1) return -1;
    bool hers = false;
    for (int p = 0; p < 2; p++) {
        const uint32_t pl = kPlayers + kPlayerSize * p;
        hers |= G<uint8_t>(pl + 0x64) && G<uint8_t>(pl + 0x74) == 1 && G<uint8_t>(pl + 0x75) == kGuanYu && dw3::WarriorCostume(uint32_t(p)) == 2;
    }
    if (!hers) return -1;
    for (int k = 0; k < 2; k++)
        if (g_boost_guard[k] == unit) return 2 + k;
    for (int k = 0; k < 2; k++)
        if (!g_boost_guard[k]) {
            g_boost_guard[k] = unit;
            return 2 + k;
        }
    return -1;
}
const char* Who(int p) { return p == 0 ? "player 1" : p == 1 ? "player 2" : "the bodyguard"; }
uint32_t HitFrame(uint32_t row) { return g_pack.attack[32 * (row - 150) + 12]; }
bool LightningTable() {
    if (g_lightning_table) return true;
    const auto &act = g_pack.action, &atk = g_pack.attack;
    const uint32_t at = mem::AllocSystem(uint32_t(atk.size()), 16);
    if (!at) return false;
    std::memcpy(::kernel::HostPtr(at), atk.data(), atk.size());
    for (size_t k = 0; 32 * k < atk.size() && 16 * (150 + k) < act.size(); k++) {
        if (!atk[32 * k + 11] || (R32Of(act, 16 * (150 + k)) & 0x2000)) continue;   // no hit, or a Musou
        const uint32_t f = at + uint32_t(32 * k) + 4;
        W32(f, (R32(f) & ~kElements) | kLightning);
    }
    g_lightning_table = at;
    return true;
}
// one of the game's power-ups for `frames`, on top of what is left of a picked-up one
void PowerUp(X86Context& ctx, uint32_t unit, uint32_t bit, uint32_t timer, int frames, uint32_t message) {
    const int had = (R32(unit + 0x1A8) & bit) ? std::max(0, int(G<int16_t>(unit + timer))) : 0;
    G<uint16_t>(unit + timer) = uint16_t(had + frames);
    G<uint16_t>(unit + timer + 2) = uint16_t(std::max(had + frames, had ? int(G<int16_t>(unit + timer + 2)) : 0));
    W32(unit + 0x1A8, R32(unit + 0x1A8) | bit);
    const uint32_t eax = ctx.eax, ecx = ctx.ecx, edx = ctx.edx;
    ::kernel::CallGuest(ctx, 0x4DF70, {unit + 0x160});   // its sound and flash
    ::kernel::CallGuest(ctx, 0x7E010, {message, unit});
    ctx.eax = eax, ctx.ecx = ecx, ctx.edx = edx;
}
}  // namespace
// [[hook]] at 0x793F4, a unit's power-up timers counted down, once a frame (eax the unit)
void Dw3RaidenBuffTick(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t unit = ctx.eax;
    const int p = BoostPlayer(unit);
    if (p < 0) return;
    Boost& b = g_boost[p];
    const uint32_t state = R32(unit + 0x1A8), row = G<uint16_t>(unit + 0x3C);
    if (b.attack > 0 && (--b.attack == 0 || !(state & 4))) b.attack = 0, LOGI("raiden: %s's Attack x2 over", Who(p));
    if (b.attack_wait > 0) b.attack_wait--;
    if (b.defense_wait > 0) b.defense_wait--;
    if (b.defense > 0 && (--b.defense == 0 || !(state & 8))) b.defense = 0, b.defense_wait = kDefenseAgain, LOGI("raiden: %s's Defense x2 over", Who(p));
    if (row == kC1Row && !b.in_c1) b.steel = !b.attack_wait;   // (user, 20 Dec: no Steel while her boost or its cooldown lasts)
    b.in_c1 = row == kC1Row;
    if (row != kC1Row) b.struck = false;
    if (row != kC2Row) b.slapped = false;
    if (G<int16_t>(unit + 0x22C) <= 0) return;
    const float frame = G<float>(unit);
    if (row == kC1Row && !b.struck && frame >= float(HitFrame(row))) {
        b.struck = true;
        if (!b.attack_wait && LightningTable()) {
            b.attack = kAttackFrames, b.attack_wait = kAttackAgain;
            PowerUp(ctx, unit, 4, 0x210, kAttackFrames, kAttackMessage);
            LOGI("raiden: %s's C1: Attack x2 and lightning", Who(p));
        }
    }
    if (row == kC2Row && !b.slapped && frame >= float(HitFrame(row))) {
        b.slapped = true;
        if (!b.defense && !b.defense_wait && LightningTable()) {
            b.defense = kDefenseFrames;
            PowerUp(ctx, unit, 8, 0x214, kDefenseFrames, kDefenseMessage);
            LOGI("raiden: %s's C2: Defense x2 and lightning", Who(p));
        }
    }
}
// [[hook]] at 0x69A60, a unit's new motion set up (ecx the unit; + 0x3C its row, + 0x2C its attack record)
void Dw3RaidenBuffAttack(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t unit = ctx.ecx, row = G<uint16_t>(unit + 0x3C);
    if (!g_on || row < 150 || 32 * (row - 150) >= g_pack.attack.size()) return;
    // her C1 says the Musou and the True Musou lines in turn (record byte 23: 4 / 5), her C2 the Special (3: RaidenSpecial
    // gives its two takes in turn) (user, 20 Dec)
    static bool other = false;
    if (row == kC1Row && g_pack.at_motion && dw3::RaidenUnit(unit) && R32(unit + 0x2C)) {
        G<uint8_t>(R32(unit + 0x2C) + 23) = other ? 5 : 4;
        if (g_lightning_table) G<uint8_t>(g_lightning_table + 32 * (row - 150) + 23) = other ? 5 : 4;
        other = !other;
    }
    const int p = BoostPlayer(unit);
    if (p >= 0 && (g_boost[p].attack > 0 || g_boost[p].defense > 0) && g_lightning_table) W32(unit + 0x2C, g_lightning_table + 32 * (row - 150));
}
// [[hook]] at 0x1517C, a hit's damage about to be worked out (attacker [ebp + 8]); on_true 0x15192, the Steel element's
bool Dw3RaidenSteel(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_on) return false;
    const uint32_t unit = R32(ctx.ebp + 8);
    const int p = unit && G<uint16_t>(unit + 0x3C) == kC1Row ? BoostPlayer(unit) : -1;
    return p >= 0 && g_boost[p].steel;
}
// The glow of a charge attack on the weapon drawn ([esp + 0x10] the unit, [[esp + 0xC] + 0x2C] its attack record).
// [[hook]] at 0x8B3C0; on_true 0x8B41C, Steel's: her C1
bool Dw3RaidenSteelGlow(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_on) return false;
    const uint32_t unit = R32(ctx.esp + 0x10);
    const int p = unit && G<uint16_t>(unit + 0x3C) == kC1Row ? BoostPlayer(unit) : -1;
    return p >= 0 && g_boost[p].steel;
}
// [[hook]] at 0x8B3EA, the weapon's element not fire; on_true 0x8B3FA, lightning's: her records that have it
bool Dw3RaidenLightningGlow(X86Context& ctx, uint8_t* base) {
    (void)base;
    return g_on && g_pack.at_motion && dw3::RaidenUnit(R32(ctx.esp + 0x10)) && (R32(R32(R32(ctx.esp + 0xC) + 0x2C) + 4) & kLightning);
}

// Her retreat and death scenes (the generic ones: kind [0x3C08F0] 1 / 2, officer [0x3C08F4]): the women's motions (0x57 /
// 0x59) and retreat camera (0x12), as the game's tables give every woman, for Guan Yu's number while she is worn. The
// motions come from the stage's event bank ([0x3C5858]: 16-byte rows, +4 the clip; [0x3C5854] the bank), which has them
// only where a woman can play them: else the pack's copies.
namespace {
uint32_t g_scenes_guest = 0;
bool SceneMotion(uint32_t row) {
    const uint32_t bank = R32(0x3C5854), rows = R32(0x3C5858);
    if (!bank || !rows || G<uint16_t>(0x3C5850) <= row) return false;
    const uint32_t clip = rows + 16 * row + 4;
    // 0x63840 points a row with an empty clip at the bank's first clip
    if (R32(clip) != bank + ((R32(bank) + 4) >> 2 << 4) + 4) return true;
    const auto& s = g_pack.scenes;
    if (s.empty()) return false;
    if (!g_scenes_guest) {
        g_scenes_guest = mem::AllocSystem(uint32_t(s.size()), 16);
        if (!g_scenes_guest) return false;
        std::memcpy(::kernel::HostPtr(g_scenes_guest), s.data(), s.size());
    }
    uint32_t at = 8 + 8 * R32Of(s, 4);
    for (uint32_t k = 0; k < R32Of(s, 4); k++) {
        at = (at + 15) & ~15u;
        if (R32Of(s, 8 + 8 * k) == row) {
            W32(clip, g_scenes_guest + at + 4);   // (until the battle's bank goes)
            LOGI("raiden: scene motion %02X lent to the stage's bank", row);
            return true;
        }
        at += R32Of(s, 12 + 8 * k);
    }
    return false;
}
}  // namespace
// [[hook]] at 0x615F0 (the scene's motion) and 0x61F10 (its camera), before they read the tables
void Dw3RaidenScene(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    static uint8_t his[3];
    static bool in = false;
    uint8_t &retreat = G<uint8_t>(0x220100 + kGuanYu), &death = G<uint8_t>(0x220134 + kGuanYu),
            &camera = G<uint8_t>(0x2202E4 + kGuanYu);
    if (in) retreat = his[0], death = his[1], camera = his[2], in = false;
    const uint8_t kind = G<uint8_t>(0x3C08F0);
    if (!g_on || g_mirror || G<uint8_t>(0x3C08F4) != kGuanYu || (kind != 1 && kind != 2)) return;
    his[0] = retreat, his[1] = death, his[2] = camera;
    if (!SceneMotion(kind == 1 ? 0x57 : 0x59)) {
        LOGW("raiden: no women's %s motion here, Guan Yu's kept", kind == 1 ? "retreat" : "death");
        return;
    }
    in = true;
    if (kind == 1) {
        retreat = 0x57;
        const uint32_t tracks = R32(0x3C0908);
        if (tracks && R32(tracks) > 0x12) camera = 0x12;
    } else {
        death = 0x59;
    }
    LOGI("raiden: the women's %s scene", kind == 1 ? "retreat" : "death");
}
