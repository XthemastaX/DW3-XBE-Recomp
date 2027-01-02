// Hu Tao's costume for Zhao Yun: a costume stop for Zhao Yun (officer / model type 0) wearing Hu Tao of Genshin Impact,
// with the Staff of Homa for his dragon spears, from an add-on pack the user builds from their own model files
// (tools\mods\genshin). Nothing of that game ships with the port: with the pack absent the stop doesn't exist.
// Built as Ziluan's costume is (src/game/ziluan.cpp). Research: side-session-notes hutao_import.md.
// - The select stop (costume value 2 in src/game/xl_costume_select.cpp), the key art, the face and the Game Over
//   picture go through xl_costume_select.cpp; this file loads the pack and swaps the battle files, name and voices.
// - The model is on Zhao Yun's own skeleton layout (51 bones, what DW3's motions drive) with every joint moved to
//   hers (battle\hutao.ini, same size as his .INI 296): laid over the battle's loaded copy (HuTaoSkeleton). Per type,
//   as the other costumes: every Zhao Yun of the battle wears it, enemy ones too; collision stays his.
// - Her own moves (battle\hutao_motion / action / attack.bin, optional; tools\mods\genshin\make_hutao_moveset.py): his,
//   but DW5 Zhao Yun's run, C1 and C3 = DW5 Lu Bu's, C2 = DW5 Zhao Yun's C1, C4 = his DW5 C4, C5 = DW5 Jiang Wei's, C6 =
//   DW4 Zhao Yun's, the Musou on foot = DW4 Yue Ying's, the True Musou's end = DW5 Ma Chao's. In a
//   mirror match hers alone. Her C1's shockwave costs a tenth of her life and starts 10 seconds of Attack x2 with every
//   normal and charge attack on fire and a faster C2 (Dw3HuTaoBuff*). Guard cuts her C2 short.
// - Zhao Yun vs Zhao Yun with one in the costume: a second model slot only (CostumeMirrorStart, src/game/wo2_nuwa.cpp);
//   the voices (HuTaoMirrorVoice), the name pictures (HuTaoUnitName) and the staff are then that player's alone.
// - The weapon (battle\homa.bin / homa.xft, optional): while she is worn, mesh 50 (Dragon Spear, Fierce Dragon) draws
//   the base staff and War Dragon (weapon id 130) the ascended one: HuTaoWeapon, from src/game/xl_weapon_meshes.cpp's
//   mesh lookups. Spear and Long Spear keep their meshes; damage, reach and trails stay the weapon's own
//   (Dw3HuTaoReach makes up for her shorter arms). Her height: Dw3HuTaoHips. Their names: Dw3HuTaoNames*.
// - Voices (optional): voices\pv0_hutao.wbnd, his player bank's ten slots, served past pv.bns's end as Ziluan's;
//   the enemy Zhao Yuns, who wear her too, get them from fv1.xwb's CPU bank (HuTaoCpuBank, as Nu Wa's fv2.xwb).
// - Her officer-defeated line (optional): voices\officer_line.wav for Zhao Yun's clip 2904 whatever the dub, its subtitle
//   battle\hutao_officer.txt in the English, German and French text. His stage and special lines stay his.
// - Face motion (optional): battle\hutao.fa, his poses (file 195) with her lids and mouth. Cel-shading and outline: the
//   renderer extension in src/common/widescreen.cpp, for draws with her textures (HuTaoTexture).
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "app/app.h"
#include "game/hutao_grip.h"
#include "core/log.h"
#include "game/cpu_costumes.h"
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
void CostumeMirrorEnd();
uint32_t CostumeCpuBank(X86Context& ctx, uint32_t officer, const std::vector<uint8_t>& voice, uint64_t& at,
                        std::vector<uint8_t>& bytes);
bool XlScrollOn(uint32_t unit);   // src/game/xl_items.cpp: the Scroll of Accuracy's Attack x2
uint32_t HuTaoGhostMesh();   // src/game/xl_weapon_meshes.cpp: Boo Tao's slot as loaded (0: none)
int EquipPagePlayer();   // src/game/xl_equip_bg.cpp: the Equipment / Personal page's player
int DropPicker();        // src/game/xl_bg_drops.cpp: the player who picked the weapon up
void KafkaWeaponNames(int player);    // src/game/kafka.cpp: the same pages for Zhen Ji's Kafka costume (-1: nobody's)
void KafkaWeaponGrid(int player);
bool KafkaLongName(uint32_t text);    // one of its names, drawn as the long one here
void RaidenWeaponNames(int player);   // src/game/raiden.cpp: the same for Guan Yu's Raiden Shogun costume
void RaidenWeaponGrid(int player);
bool RaidenLongName(uint32_t text);
void ZiluanWeaponNames(int player);   // src/game/ziluan.cpp: the same for Cao Cao's Ziluan costume
void ZiluanWeaponGrid(int player);
bool ZiluanLongName(uint32_t text);
void GuinaifenWeaponNames(int player);   // src/game/guinaifen.cpp: the same for Ma Chao's costume
void GuinaifenWeaponGrid(int player);
bool GuinaifenLongName(uint32_t text);
}

namespace {
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kZhaoYun = 0;
constexpr uint32_t kFileTable = 0x22F740, kCacheFlags = 0x371330;
constexpr uint32_t kModelRow = 0x21B140 + 0x120 * kZhaoYun;   // u16: +4 / +6 model, +8 / +A texture, +1C alternate, +20 .INI
constexpr uint32_t kTypeRow = 0x23C6B8 + 16 * kZhaoYun;       // unit type: u16 +6 motion bank, +8 action table, +A attack records
constexpr uint32_t kPvTable = 0x205D60 + 16 * kZhaoYun;       // sector, size in pv.bns
constexpr uint64_t kPvSector = 0xA000;                        // past pv.bns (Nu Wa's bank at 0x8000, Ziluan's 0x9000)
constexpr uint32_t kPlayers = 0x4117B8, kPlayerSize = 0x78;   // +0x58 character, +0x64 present, +0x76 costume
constexpr uint32_t kPicBytes = 0x1E800, kFaceBytes = 0x40 + 0x40 * 0x50 + 0x400, kGameOverBytes = 0x46800;
constexpr uint32_t kIniBytes = 3360;
constexpr uint32_t kStaffPicBytes = 0x40 + 192 * 128 + 1024;   // a weapon picture, as linkdataUS 1266's
// her name (portrait\hutao_names.bin, the Ziluan pack's format) in spare cell 334 of name_us.tm2
constexpr uint32_t kName = 0, kNameCell = 334, kNameTable = 0x237568;
constexpr uint32_t kCellW = 128, kCellH = 24, kNameCells = 4;   // latin, jp, kr, zh
constexpr int kDragonMesh = 50, kWarDragonMesh = 0x60;          // weapon info +0x30
constexpr uint32_t kGhostPixels = 256 * 256;                    // ghost.xft's, past its 0x100 header
constexpr uint32_t kWarDragonInfo = 0x640000 + 0x1300;          // .xlweap INFO5's first record (weapon id 130)
// the officer-defeated line (as ziluan.cpp): event clip [0x1F3A08 + 2 * officer] + 18 + 0xB46, served at kLineSector of
// voice_us.bns / voice_adpcm.bns (Ziluan's lines are at 0x30000); its message's text entry 6 or 18 of a slot's 25
constexpr uint32_t kLineFirst = 0x1F3A08, kLineSector = 0x38000, kOfficerTexts = 0x597D00;

struct Pack {
    float hips = 1;   // her hips' height / Zhao Yun's 118.59 (node 0 of her .INI, 76 nodes)
    float hand = 1;   // her hand's size / his (node 68, the grip's place in the hand)
    struct Look {   // an outfit: her own, and Cherries Snow-Laden (the hutao2 files, optional: costume value 3)
        std::vector<uint8_t> model, tex, ini, fa, face, art, gameover;
        uint32_t at_model = 0, at_tex = 0, at_ini = 0, at_fa = 0;
        bool ready = false;
    } look[2];
    std::vector<uint8_t> names, voice, staff, staff_tex, line, pics;
    std::vector<uint8_t> ghost, ghost_tex;   // Boo Tao (tools\mods\genshin\ghost_to_dw3.py), optional
    // her own moves (tools\mods\genshin\make_hutao_moveset.py): his bank with clips appended, his tables pointed at them; optional
    std::vector<uint8_t> motion, action, attack;
    std::vector<uint8_t> scenes;   // the women's retreat and death motions (make_hutao_scenes.py), optional
    std::string name_text, line_text;
    uint32_t at_motion = 0, at_action = 0, at_attack = 0;
    bool ready = false;
} g_pack;

struct Swap {
    uint32_t file, at, size, orig[3];
};
std::vector<Swap> g_swaps;
bool g_on = false, g_mirror = false, g_name_on = false;
bool g_moves_in = false;    // this battle has her own moves
int g_fire[4] = {};         // each player's C1 state: frames left (2 / 3: a Warrior bodyguard's)
uint32_t g_buff_guard[2] = {};   // ... its unit
bool g_slam[4] = {};        // ... this slam's shockwave is out
bool g_guard[2] = {};       // ... guard button, the frame before
struct Heal {
    int hits = 0;
    uint32_t units[5] = {};
} g_heal[4];                // ... the enemies her True Musou's whirlwind has hit, as they heal her
struct Ghost {
    int age = 0, left = 0;          // frames shown; frames since the whirlwind's motion ended
    float x = 0, y = 0, z = 0, turn = 0;   // where she is, where she faces
};
struct Shown {
    bool on = false;
    int real = 0, last = 0;   // frames of a picked-up one left in it; the meter a frame ago
} g_shown[4];                // ... Versus Mode: her Attack x2 is only a meter
std::set<uint32_t> g_burning;   // ... units her fire burns at half there
std::map<uint32_t, Ghost> g_ghosts;   // Boo Tao beside a whirlwind, by unit
int g_look = 0;             // the outfit in this battle (a mirror match: the player's who wears her)
bool g_both = false;        // two players in her two outfits: g_look's is the type's, the other's in the second model slot
int g_mirror_player = -1;   // a mirror match: the player who wears her
uint32_t g_name_guest = 0, g_name_orig = 0;
uint32_t g_line_guest = 0;
uint32_t g_pv_orig[2] = {}, g_pv_mine[2] = {};
bool g_pv_in = false;
std::vector<uint8_t> g_pv_bytes;
std::mutex g_fv1_lock;             // fv1.xwb's clips past the file's end, from the loader hook to the battle's end
uint64_t g_fv1_at = 0;
std::vector<uint8_t> g_fv1_bytes;
int g_staff_logs = 0;
uint64_t g_cpu_spears[2] = {};   // the meshes CPU Zhao Yuns hold the staff for this battle, by number

std::vector<uint8_t> Read(const std::filesystem::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
uint32_t R32Of(const std::vector<uint8_t>& d, size_t at) {
    uint32_t v = 0;
    if (d.size() >= at + 4) std::memcpy(&v, d.data() + at, 4);
    return v;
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
    if (d.size() < 0x50 + 200 || std::memcmp(d.data(), "WBND", 4) || R32Of(d, 12) != 10) return false;
    for (uint32_t i = 0; i < 10; i++)
        if (0x50 + 200ull + R32Of(d, 0x50 + 20 * i + 4) + R32Of(d, 0x50 + 20 * i + 8) > d.size()) return false;
    return true;
}
bool StaffOk(const std::vector<uint8_t>& p, const std::vector<uint8_t>& tex) {   // two XKMD in the 669 pack format
    if (p.size() < 32 || R32Of(p, 0) != 2 || tex.size() < 64 || std::memcmp(tex.data(), "XFTX", 4)) return false;
    const uint64_t a = 16, b = a + R32Of(p, 4);
    return b + R32Of(p, 8) <= p.size() && b + 4 <= p.size() && !std::memcmp(p.data() + a, "XKMD", 4) &&
           !std::memcmp(p.data() + b, "XKMD", 4);
}
}  // namespace

namespace dw3 {

// image loaded (XlLoaded): <exe dir>\mods\hutao, its battle files past the archive's end
void HuTaoLoad() {
    std::filesystem::path dir = app::ExeDir() / "mods" / "hutao";
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) return;   // no pack: no stop, no log noise
    Pack& p = g_pack;
    auto tim2 = [](const std::vector<uint8_t>& d, size_t n) { return d.size() >= n && !std::memcmp(d.data(), "TIM2", 4); };
    for (int k = 0; k < 2; k++) {
        Pack::Look& l = p.look[k];
        const std::string n = k ? "hutao2" : "hutao";
        l.model = Read(dir / "battle" / (n + ".xkm"));
        l.tex = Read(dir / "battle" / (n + ".xft"));
        l.ini = Read(dir / "battle" / (n + ".ini"));
        l.fa = Read(dir / "battle" / (n + ".fa"));
        l.face = Read(dir / "portrait" / (n + "_face.tim2"));
        l.art = Read(dir / "portrait" / (n + "_art.bin"));
        l.gameover = Read(dir / "portrait" / (n + "_gameover.bin"));
        if (k && l.model.empty()) break;   // no second outfit in this pack
        if (l.model.size() < 0x100 || std::memcmp(l.model.data(), "XKMD", 4) || l.tex.size() < 0x100 ||
            std::memcmp(l.tex.data(), "XFTX", 4) || l.ini.size() != kIniBytes || !tim2(l.face, kFaceBytes) ||
            !tim2(l.art, kPicBytes)) {
            LOGW("hu tao: %s incomplete (%s: model, texture, skeleton, face or key art missing), no %s", dir.string().c_str(),
                 n.c_str(), k ? "second outfit" : "Hu Tao costume");
            if (!k) return;
            break;
        }
        if (!tim2(l.gameover, kGameOverBytes)) l.gameover.clear();   // none: Zhao Yun's own (the second outfit: her first's)
        l.ready = true;
    }
    p.staff = Read(dir / "battle" / "homa.bin");
    p.staff_tex = Read(dir / "battle" / "homa.xft");
    for (const char* f : {"homa_pic0.tm2", "homa_pic1.tm2"}) {   // the weapon pictures, both or none
        const std::vector<uint8_t> d = Read(dir / "portrait" / f);
        if (d.size() == kStaffPicBytes && !std::memcmp(d.data(), "TIM2", 4)) p.pics.insert(p.pics.end(), d.begin(), d.end());
    }
    if (p.pics.size() != 2 * kStaffPicBytes) p.pics.clear();
    p.ghost = Read(dir / "battle" / "ghost.bin");
    p.ghost_tex = Read(dir / "battle" / "ghost.xft");
    if (p.ghost.size() < 0x100 || R32Of(p.ghost, 0) != 1 || 16ull + R32Of(p.ghost, 4) > p.ghost.size() ||
        std::memcmp(p.ghost.data() + 16, "XKMD", 4) || p.ghost_tex.size() < 0x100 + kGhostPixels ||
        std::memcmp(p.ghost_tex.data(), "XFTX", 4)) {
        if (!p.ghost.empty()) LOGW("hu tao: battle\\ghost.bin / ghost.xft not as expected, no Boo Tao");
        p.ghost.clear();
    }
    p.voice = Read(dir / "voices" / "pv0_hutao.wbnd");
    if (!StaffOk(p.staff, p.staff_tex)) {
        if (!p.staff.empty()) LOGW("hu tao: battle\\homa.bin / homa.xft not as expected, Zhao Yun's spears kept");
        p.staff.clear();
    }
    if (!p.voice.empty() && !Wbnd10(p.voice)) {
        LOGW("hu tao: voices\\pv0_hutao.wbnd not a 10-entry WBND, not used");
        p.voice.clear();
    }
    p.line = Read(dir / "voices" / "officer_line.wav");
    if (!p.line.empty() && (p.line.size() < 0x40 || std::memcmp(p.line.data(), "RIFF", 4) || p.line[0x14] != 0x69 ||
                            std::memcmp(p.line.data() + 0x28, "data", 4))) {
        LOGW("hu tao: voices\\officer_line.wav not an Xbox ADPCM clip, not used");
        p.line.clear();
    }
    if (!p.line.empty()) {
        std::vector<uint8_t> t = Read(dir / "battle" / "hutao_officer.txt");
        while (!t.empty() && t.back() <= ' ') t.pop_back();
        if (t.size() < 120) p.line_text.assign(t.begin(), t.end());
    }
    std::vector<uint8_t> n = Read(dir / "portrait" / "hutao_names.bin");
    const size_t cells = size_t(kNameCells) * kCellW * kCellH;
    if (n.size() > 16 + cells && !std::memcmp(n.data(), "ZLNM", 4) && R32Of(n, 4) == kNameCells &&
        R32Of(n, 8) == kCellW && R32Of(n, 12) == kCellH && n.size() >= 17 + cells + n[16 + cells]) {
        p.names.assign(n.begin() + 16, n.begin() + 16 + cells);
        p.name_text.assign(reinterpret_cast<const char*>(n.data()) + 17 + cells, n[16 + cells]);
    } else if (!n.empty()) {
        LOGW("hu tao: portrait\\hutao_names.bin not as expected, Zhao Yun's name kept");
    }
    p.motion = Read(dir / "battle" / "hutao_motion.bin");
    p.action = Read(dir / "battle" / "hutao_action.bin");
    p.attack = Read(dir / "battle" / "hutao_attack.bin");
    // all three or none (the tables' rows name clips past the stock bank's end)
    if (p.motion.size() < 0x1000 || p.action.size() != 0x1000 || p.attack.size() < 0x20 || p.attack.size() % 0x20) {
        if (!p.motion.empty()) LOGW("hu tao: battle\\hutao_motion / action / attack.bin not as expected, Zhao Yun's moves kept");
        p.motion.clear(), p.action.clear(), p.attack.clear();
    } else {
        p.at_motion = XlArchiveAppend(p.motion);
        p.at_action = XlArchiveAppend(p.action);
        p.at_attack = XlArchiveAppend(p.attack);
        LOGI("hu tao: her own moves in the pack (%zu bytes of motions)", p.motion.size());
    }
    p.scenes = Read(dir / "battle" / "hutao_scenes.bin");
    {
        const uint32_t n = R32Of(p.scenes, 4);
        size_t at = 8 + 8 * size_t(n);
        bool good = p.scenes.size() > 16 && !std::memcmp(p.scenes.data(), "HTSC", 4) && n == 2;
        for (uint32_t k = 0; good && k < n; k++) at = ((at + 15) & ~size_t(15)) + R32Of(p.scenes, 12 + 8 * k);
        if (!good || at != p.scenes.size()) {
            if (!p.scenes.empty()) LOGW("hu tao: battle\\hutao_scenes.bin not as expected, not used");
            p.scenes.clear();
        }
    }
    std::memcpy(&p.hips, p.look[0].ini.data() + 4 + 8 * 76 + 28, 4);
    p.hips /= -118.59f;
    if (!(p.hips > 0.5f && p.hips < 1.5f)) p.hips = 1;
    std::memcpy(&p.hand, p.look[0].ini.data() + 4 + 8 * 76 + 36 * 68 + 24, 4);
    p.hand /= float(hutao_grip::kHisHand);
    if (!(p.hand > 0.4f && p.hand < 1.5f)) p.hand = 1;
    for (Pack::Look& l : p.look) {
        if (!l.ready) continue;
        l.at_model = XlArchiveAppend(l.model);
        l.at_tex = XlArchiveAppend(l.tex);
        l.at_ini = XlArchiveAppend(l.ini);
        if (!l.fa.empty()) l.at_fa = XlArchiveAppend(l.fa);
    }
    p.ready = true;
    LOGI("hu tao: pack loaded (model %zu, texture %zu, second outfit %s, staff %s, Game Over %s, name %s, voices %s, officer line %s)",
         p.look[0].model.size(), p.look[0].tex.size(), p.look[1].ready ? "yes" : "none", p.staff.empty() ? "none" : "yes", p.look[0].gameover.empty() ? "Zhao Yun's" : "own",
         p.names.empty() ? "Zhao Yun's" : "own", p.voice.empty() ? "Zhao Yun's" : "own", p.line.empty() ? "Zhao Yun's" : "own");
}

// the Mods screen's switch (settings.toml mod_hutao, on by default): off = no stop, nothing swapped
bool g_hutao_on = true;
bool& HuTaoOn() { return g_hutao_on; }
// ... her own moves (mod_hutao_moves, on by default): off, Zhao Yun's
bool g_hutao_moves = true;
bool& HuTaoMovesOn() { return g_hutao_moves; }
bool HuTaoMovesInstalled() { return g_pack.ready && !g_pack.motion.empty(); }
bool HuTaoInstalled() { return g_pack.ready; }
bool HuTaoReady() { return g_pack.ready && g_hutao_on; }
bool HuTaoAltInstalled() { return g_pack.ready && g_pack.look[1].ready; }
bool HuTaoAltReady() { return HuTaoReady() && g_pack.look[1].ready; }
const uint8_t* HuTaoArt(int k) { return HuTaoReady() && g_pack.look[k].ready ? g_pack.look[k].art.data() : nullptr; }
const uint8_t* HuTaoFace(int k) { return HuTaoReady() && g_pack.look[k].ready ? g_pack.look[k].face.data() : nullptr; }
const uint8_t* HuTaoGameOver(int k) {
    const auto& d = g_pack.look[k].gameover.empty() ? g_pack.look[0].gameover : g_pack.look[k].gameover;
    return HuTaoReady() && !d.empty() ? d.data() : nullptr;
}
// the outfit a Zhao Yun player wears by his costume value: 0 hers, 1 the second, -1 none
static int LookOf(uint32_t costume) { return costume == 2 ? 0 : costume == 3 && g_pack.look[1].ready ? 1 : -1; }

// the staff meshes and their texture, for src/game/xl_weapon_meshes.cpp (false: none to load). Loaded whenever the pack is
// there: the game's weapon loader runs once, at the start, long before a battle puts the costume on (HuTaoWeapon
// picks them only then)
bool HuTaoStaff(const std::vector<uint8_t>*& pack, const std::vector<uint8_t>*& tex) {
    if (!g_pack.ready || g_pack.staff.empty()) return false;
    pack = &g_pack.staff, tex = &g_pack.staff_tex;
    return true;
}
bool HuTaoGhost(const std::vector<uint8_t>*& pack, const std::vector<uint8_t>*& tex) {
    if (!g_pack.ready || g_pack.ghost.empty() || g_pack.motion.empty()) return false;
    pack = &g_pack.ghost, tex = &g_pack.ghost_tex;
    return true;
}
// a battle unit that is her: Zhao Yun in her costume
bool HuTaoUnit(uint32_t unit) {
    return unit && G<uint8_t>(unit + 0x252) == kZhaoYun && (!g_mirror || CostumeMirrorUnit(unit));
}
// a weapon mesh about to be looked up: 0 the base staff, 1 the ascended one, -1 the stock mesh. unit: the battle unit or
// the cutscene actor's source unit (0: an event command, whose actor isn't known: the two meshes are Zhao Yun's only);
// info: the weapon's record (0 not known)
int HuTaoWeapon(uint32_t unit, uint32_t info, int mesh) {
    if (!g_on || (unit && G<uint8_t>(unit + 0x252) != kZhaoYun)) return -1;
    const bool dragon = mesh == kDragonMesh || mesh == kWarDragonMesh || info == kWarDragonInfo;
    // a CPU Zhao Yun in her costume by the Mods window's choice: the staff for any spear, or his own weapon. In a cutscene
    // (no info) only for a spear seen in the battle: an event may put something else in a hand
    const bool spear = unit && mesh >= 0 && mesh < 0x57 && (info || (g_cpu_spears[mesh >> 6] >> (mesh & 63) & 1));
    const int cpu = dragon || spear ? CpuModelWeapon(kZhaoYun, unit) : -1;
    if (cpu == 0 || (cpu < 0 && !dragon)) return -1;
    if (cpu > 0 && info && spear) g_cpu_spears[mesh >> 6] |= 1ull << (mesh & 63);
    if (g_mirror && (!unit || !CostumeMirrorUnit(unit))) {
        if (g_staff_logs++ < 12) LOGI("hu tao: unit %08X keeps mesh %d (mirror match)", unit, mesh);
        return -1;
    }
    const int k = mesh == kWarDragonMesh || info == kWarDragonInfo ? 1 : 0;
    if (g_staff_logs++ < 12)
        LOGI("hu tao: unit %08X weapon info %08X mesh %d -> Staff of Homa (%s)", unit, info, mesh, k ? "ascended" : "base");
    return k;
}

}  // namespace dw3

// Her height: the model is the Qiao sisters' size (hutao_to_dw3.py), her hips at 94.7 where Zhao Yun's are at 118.6, the height
// every one of his motions writes. [[hook]] at 0x74C79, a node's local matrix (ebp) just made from its motion, for every
// battle unit and cutscene actor (edi; +0xB8 its unit, +0xBC its nodes, +0xC8 its place): node 0's height is made hers,
// but not on a horse, where node 0 hangs from the saddle and not from her place in the world (0x4638C)
void Dw3HuTaoHips(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace dw3;
    if (!g_on || g_pack.hips > 0.99f) return;
    const uint32_t actor = ctx.edi, node = ctx.esi;
    if (node != R32(R32(actor + 0xBC) + 8) || G<uint8_t>(actor + 0xD2) != 0) return;
    if (!HuTaoUnit(R32(actor + 0xB8)) || R32(node + 0x98) != R32(actor + 0xC8) + 0x40) return;
    G<float>(ctx.ebp + 0x34) *= g_pack.hips;
    static bool told = false;
    if (!told) told = true, LOGI("hu tao: her own height, hips at %.3f of his", g_pack.hips);
}

// Her hands on the staff (hutao_grip.h). [[hook]] at 0x74CC8: every local matrix of the actor (edi) is made, its world
// matrices not yet. The joints it turns all hang from the chest, so nothing here needs her place in the world
void Dw3HuTaoGrip(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace dw3;
    using namespace hutao_grip;
    if (!g_on) return;
    const uint32_t actor = ctx.edi, set = R32(actor + 0xBC), nodes = R32(set + 8);
    if (G<uint8_t>(actor + 0xD2) != 0 || G<uint16_t>(set + 0x14) < 76 || !HuTaoUnit(R32(actor + 0xB8))) return;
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
    const double on = Solve(arm[0], arm[1], g_pack.hand);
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
    if (on > 0.99 && !told) told = true, LOGI("hu tao: both hands on the staff (hand size %.2f of his)", g_pack.hand);
}

// Her reach: the hit boxes and the swing trail hang from her hand, 18 units nearer her than his. The weapon's reach
// factor (1, more with the Wind Scroll), just stored by each of its three readers, gives them back: the blade's box is
// 132 to 174 long
static void Dw3HuTaoReach(uint32_t unit, uint32_t at) {
    using namespace dw3;
    if (!g_on || g_pack.hips > 0.99f || !HuTaoUnit(unit)) return;
    G<float>(at) *= 1.1f;
}
void Dw3HuTaoReachThings(X86Context& ctx, uint8_t* base) { (void)base; Dw3HuTaoReach(ctx.edi, ctx.ebp - 0x14); }
void Dw3HuTaoReachUnits(X86Context& ctx, uint8_t* base) { (void)base; Dw3HuTaoReach(ctx.ecx, ctx.esp + 0x10); }
void Dw3HuTaoReachTrail(X86Context& ctx, uint8_t* base) { (void)base; Dw3HuTaoReach(ctx.eax, ctx.ebp - 0x10); }

namespace dw3 {

// media\name_us.tm2 about to be converted: her cell for the served language into spare cell 334 (as ZiluanNameCell)
void HuTaoNameCell(uint8_t* file, size_t size) {
    if (g_pack.names.empty() || size < 0x40 + 1024 * 640 / 2) return;
    const uint32_t pack = ServedPack();
    const uint32_t lang = pack < 3 ? 0 : pack == 3 ? 1 : SlotPack() == 1 ? 2 : 3;
    const uint8_t* src = g_pack.names.data() + size_t(lang) * kCellW * kCellH;
    const uint32_t c = kNameCell / 2, layer = kNameCell & 1;
    const uint32_t cx = (c % 8) * kCellW, cy = (c / 8) * kCellH;
    for (uint32_t y = 0; y < kCellH; y++)
        for (uint32_t x = 0; x < kCellW; x++) {
            const uint32_t px = cx + x, py = cy + y, shift = (px & 1) * 4 + layer * 2;
            uint8_t& b = file[0x40 + (py * 1024 + px) / 2];
            b = uint8_t((b & ~(3u << shift)) | ((src[y * kCellW + x] & 3u) << shift));
        }
}
// a name picture's number about to be drawn: Zhao Yun's is her cell in her costume's battle
uint32_t HuTaoNameNumber(uint32_t n) { return g_name_on && n == kName ? kNameCell : n; }
bool HuTaoNameActive() { return g_name_on; }
// ... the same for a unit's own name, in a mirror match too: only the unit that is her
uint32_t HuTaoUnitName(uint32_t unit, uint32_t n) {
    return g_on && n == kName && !g_pack.names.empty() && HuTaoUnit(unit) ? kNameCell : n;
}

namespace {
// her name in and out: the name pictures (all languages) and the messages' (the English half of the name table)
void NameSwap(bool on) {
    if (on && !g_pack.names.empty()) {
        g_name_on = true;
        if (!g_pack.name_text.empty() && ServedPack() < 3) {
            if (!g_name_guest) {
                g_name_guest = mem::AllocSystem(uint32_t(g_pack.name_text.size() + 16) & ~15u, 16);
                if (g_name_guest)
                    std::memcpy(::kernel::HostPtr(g_name_guest), g_pack.name_text.c_str(), g_pack.name_text.size() + 1);
            }
            if (g_name_guest) {
                g_name_orig = R32(kNameTable + 4 * kName);
                W32(kNameTable + 4 * kName, g_name_guest);
            }
        }
        LOGI("hu tao: Zhao Yun's name drawn as hers%s", g_name_orig ? ", the messages' name too" : "");
    } else if (!on) {
        if (g_name_orig && R32(kNameTable + 4 * kName) == g_name_guest) W32(kNameTable + 4 * kName, g_name_orig);
        g_name_orig = 0;
        g_name_on = false;
    }
}
}  // namespace

// her bank's entry in the player voice table in (mine) or the value it replaced back; also around each pv.bns open
// (src/game/voices.cpp), as ZiluanPvTable
static void PvWrite(bool mine) {
    static bool written = false;
    if (mine && g_pv_in && !written) {
        g_pv_orig[0] = R32(kPvTable), g_pv_orig[1] = R32(kPvTable + 4);
        W32(kPvTable, g_pv_mine[0]);
        W32(kPvTable + 4, g_pv_mine[1]);
        written = true;
    } else if (!mine && written) {
        if (R32(kPvTable) == g_pv_mine[0] && R32(kPvTable + 4) == g_pv_mine[1]) {
            W32(kPvTable, g_pv_orig[0]);
            W32(kPvTable + 4, g_pv_orig[1]);
        }
        written = false;
    }
}

void HuTaoPvTable(bool mine) { PvWrite(mine && !g_mirror); }
// a mirror match: player p's bank about to be read (0x1802F, src/game/wo2_nuwa.cpp Dw3Wo2MirrorVoice)
void HuTaoMirrorVoice(int p) {
    if (!g_on || !g_mirror || !g_pv_in) return;
    PvWrite(p == g_mirror_player);
    LOGI("hu tao: player %d's voices: %s", p + 1, p == g_mirror_player ? "hers" : "Zhao Yun's");
}

// the costume's files in (a battle's start, some present Zhao Yun in costume 2) or the stock ones back (its end)
// look: the outfit when no player wears her (a CPU officer's). cpu: the CPU's copies wear this one, in the second slot,
// beside the player's / the guard's (-1: no such)
void HuTaoBattle(bool on, int look, int cpu) {
    if (!g_pack.ready || (on && !g_hutao_on)) return;
    if (on && g_on) HuTaoBattle(false, 0, -1);   // a battle left without its end (soft reset): start clean
    if (on == g_on) return;
    if (on) {
        const uint32_t m1 = G<uint16_t>(kModelRow + 4), m2 = G<uint16_t>(kModelRow + 6),
                       t1 = G<uint16_t>(kModelRow + 8), t2 = G<uint16_t>(kModelRow + 0xA),
                       alt = G<uint16_t>(kModelRow + 0x1C), ini = G<uint16_t>(kModelRow + 0x20);
        LOGI("hu tao: model row: model %u / %u, texture %u / %u, alternate %u, skeleton %u", m1, m2, t1, t2, alt, ini);
        const Pack& p = g_pack;
        int mine = -1, other = -1, worn[2] = {-1, -1};
        for (int i = 0; i < 2; i++) {
            uint32_t pl = kPlayers + kPlayerSize * i;
            if (!G<uint8_t>(pl + 0x64) || R32(pl + 0x58) != kZhaoYun) continue;
            worn[i] = LookOf(G<uint8_t>(pl + 0x76));
            (worn[i] >= 0 ? mine : other) = i;
        }
        g_look = mine >= 0 ? worn[mine] : look == 1 && p.look[1].ready ? 1 : 0;
        g_both = worn[0] >= 0 && worn[1] >= 0 && worn[0] != worn[1];
        if (g_both) g_look = worn[0];   // player 1's for the type, player 2's in the second slot (below)
        // a player in one outfit, the own officer as Warrior bodyguard picked in the other (src/game/xl_costume_select.cpp):
        // the same, the second slot for the guard
        bool guard = false;
        if (!g_both && mine >= 0 && other < 0 && worn[1 - mine] < 0 && CpuCostumeWarrior(kZhaoYun)) {
            const uint32_t pl = kPlayers + kPlayerSize * uint32_t(mine);
            const int his = G<uint8_t>(pl + 0x74) == 1 && G<uint8_t>(pl + 0x75) == kZhaoYun ? LookOf(WarriorCostume(uint32_t(mine))) : -1;
            guard = g_both = his >= 0 && his != worn[mine];
        }
        const bool cpu_other = !g_both && cpu >= 0 && cpu != g_look && p.look[cpu & 1].ready;
        if (cpu_other) g_both = true;
        const Pack::Look& l = p.look[g_look];
        g_mirror = !g_both && ((mine >= 0 && other >= 0) || CpuMirrorForced(kZhaoYun));
        g_mirror_player = g_mirror ? mine : -1;
        g_staff_logs = 0;
        g_cpu_spears[0] = g_cpu_spears[1] = 0;
        if (!p.voice.empty()) {
            g_pv_bytes = p.voice;   // (whole sectors: the loader reads 0x50 past its size)
            g_pv_bytes.resize((p.voice.size() + 0x50 + 2047) / 2048 * 2048);
            g_pv_mine[0] = uint32_t(kPvSector), g_pv_mine[1] = uint32_t(p.voice.size());
            g_pv_in = true;
            HuTaoPvTable(true);   // (a mirror match: per player, HuTaoMirrorVoice)
            LOGI("hu tao: her voices");
        }
        // her moves: the type's motion bank, action table and attack records (the model row's +C / +E are the same tables)
        const uint32_t bank = G<uint16_t>(kTypeRow + 6), act = G<uint16_t>(kTypeRow + 8), atk = G<uint16_t>(kTypeRow + 0xA);
        const bool moves = p.at_motion && CpuModelMoves(kZhaoYun, mine >= 0, g_hutao_moves) && G<uint16_t>(kModelRow + 0xC) == act &&
                           G<uint16_t>(kModelRow + 0xE) == atk;
        g_moves_in = moves;
        for (int i = 0; i < 4; i++) g_fire[i] = 0, g_slam[i] = false, g_heal[i] = {}, g_shown[i] = {};
        g_ghosts.clear();
        g_burning.clear();
        for (int i = 0; i < 2; i++) g_buff_guard[i] = 0, g_guard[i] = false;
        LOGI("hu tao: %s moves (files %u / %u / %u)", moves ? "her own" : "Zhao Yun's", bank, act, atk);
        if (g_mirror) {
            // (the face motion too: each slot loads its own, and a unit's skeleton takes its slot's, 0x45B34)
            const uint32_t files[6] = {m1, m2 != m1 ? m2 : 0u, t1, l.at_fa ? G<uint16_t>(kModelRow + 0x14) : 0u,
                                       moves ? act : 0u, moves ? atk : 0u};
            const uint32_t at[6] = {l.at_model, l.at_model, l.at_tex, l.at_fa, p.at_action, p.at_attack};
            const uint32_t size[6] = {uint32_t(l.model.size()), uint32_t(l.model.size()), uint32_t(l.tex.size()),
                                      uint32_t(l.fa.size()), uint32_t(p.action.size()), uint32_t(p.attack.size())};
            CostumeMirrorStart(kZhaoYun, mine, files, at, size, 6, &l.ini);
            if (moves) CostumeMirrorMotions(bank, p.at_motion, uint32_t(p.motion.size()));
            LOGI("hu tao: mirror match, player %d wears Hu Tao, player %d Zhao Yun", mine + 1, other + 1);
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
            add(m1, l.at_model, l.model.size()), add(m2, l.at_model, l.model.size());
            add(t1, l.at_tex, l.tex.size()), add(t2, l.at_tex, l.tex.size()), add(alt, l.at_tex, l.tex.size());
            add(ini, l.at_ini, l.ini.size());
            // her face motion (tools\\mods\\genshin\\face.py: his poses, her lids and mouth)
            if (l.at_fa) add(G<uint16_t>(kModelRow + 0x14), l.at_fa, l.fa.size());
            if (moves) {
                add(bank, p.at_motion, p.motion.size());
                add(act, p.at_action, p.action.size());
                add(atk, p.at_attack, p.attack.size());
            }
            for (const Swap& s : g_swaps) {
                const uint32_t e = kFileTable + 16 * s.file;
                W32(e, s.at);
                W32(e + 4, (s.size + 2047) / 2048);
                W32(e + 8, s.size);
                DropCopy(s.file);
            }
            if (g_both) {   // (after the files above: what the second slot's pass puts back is the type's outfit)
                const Pack::Look& o = p.look[1 - g_look];
                const uint32_t files[4] = {m1, m2 != m1 ? m2 : 0u, t1, o.at_fa ? G<uint16_t>(kModelRow + 0x14) : 0u};
                const uint32_t at[4] = {o.at_model, o.at_model, o.at_tex, o.at_fa};
                const uint32_t size[4] = {uint32_t(o.model.size()), uint32_t(o.model.size()), uint32_t(o.tex.size()),
                                          uint32_t(o.fa.size())};
                CostumeMirrorStart(kZhaoYun, guard || cpu_other ? -1 : 1, files, at, size, 4, &o.ini);
                if (cpu_other) LOGI("hu tao: the CPU's Hu Tao in %s", g_look ? "her first outfit" : "Cherries Snow-Laden");
                else if (guard) LOGI("hu tao: player %d and the bodyguard are Hu Tao, the %s in Cherries Snow-Laden", mine + 1,
                                g_look ? "player" : "bodyguard");
                else LOGI("hu tao: both players are Hu Tao, player %d in Cherries Snow-Laden", g_look ? 1 : 2);
            }
            NameSwap(true);   // (a mirror match: both are Zhao Yun by number, so the messages keep his name)
        }
    } else {
        if (g_both) CostumeMirrorEnd();   // first: it puts the type's outfit's files back
        g_both = false;
        for (const Swap& s : g_swaps) {
            for (int j = 0; j < 3; j++) W32(kFileTable + 16 * s.file + 4 * j, s.orig[j]);
            DropCopy(s.file);
        }
        g_swaps.clear();   // a mirror match's files: CostumeMirrorEnd (xl_costume_select.cpp's battle end)
        HuTaoPvTable(false);
        g_pv_in = false;
        {
            std::lock_guard<std::mutex> lock(g_fv1_lock);
            g_fv1_at = 0;
            g_fv1_bytes.clear();
        }
        g_mirror = false;
        g_moves_in = false;
        NameSwap(false);
    }
    g_on = on;
    LOGI("hu tao: costume files %s%s", on ? "in" : "out", on && g_look ? " (Cherries Snow-Laden)" : "");
}

// the battle's models loaded (Dw3XlTacticsSkeleton, 0x45F89): her skeleton over the copy read for type 0's list entry
void HuTaoSkeleton(uint32_t entry, uint32_t ini) {
    if (!g_on || g_mirror || !ini) return;
    std::memcpy(::kernel::HostPtr(ini), g_pack.look[g_look].ini.data(), g_pack.look[g_look].ini.size());
    LOGI("hu tao: Zhao Yun's skeleton read (list entry %u) -> the costume's own", entry);
}

// a texture bound for a draw (src/common/widescreen.cpp, on the render thread): hers, the costume's sheet or the staff's?
// Told by the sheet's size and 64 bytes of its picture (0x100 into the XFTX)
bool HuTaoTexture(uint32_t data, uint32_t format, uint32_t w, uint32_t h) {
    constexpr uint32_t kP8 = 0x0B, kAt = 0x10000;
    if (!g_on || format != kP8) return false;
    auto is = [&](const std::vector<uint8_t>& t) {
        return t.size() >= 0x100 + kAt + 64 && !std::memcmp(::kernel::HostPtr(data + kAt), t.data() + 0x100 + kAt, 64);
    };
    if (w == 512 && h == 1024) return is(g_pack.look[0].tex) || is(g_pack.look[1].tex);
    if (w == 256 && h == 256)   // Boo Tao's
        return !g_pack.ghost.empty() && !std::memcmp(::kernel::HostPtr(data), g_pack.ghost_tex.data() + 0x100, kGhostPixels);
    return w == 256 && h == 512 && is(g_pack.staff_tex);
}

// a clip's table entry being read (src/game/xl_extend.cpp ExtraClip; word 0 sector, 1 size)
bool HuTaoClip(uint32_t clip, uint32_t word, uint32_t& out) {
    if (!g_on || g_mirror || g_pack.line.empty()) return false;
    if (clip != uint32_t(int32_t(G<int16_t>(kLineFirst + 2 * kZhaoYun)) + 18 + 0xB46)) return false;
    out = word ? uint32_t(g_pack.line.size()) : kLineSector;
    static int logged = 0;
    if (!word && logged++ < 4) LOGI("hu tao: officer-defeated clip %u -> hers", clip);
    return true;
}
// voice_us.bns / voice_adpcm.bns reads (xl_mode.cpp Filter): the line at kLineSector
size_t HuTaoLineRead(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got) {
    if (!g_on || g_pack.line.empty() || !(EndsWith(xbox, "\\VOICE_US.BNS") || EndsWith(xbox, "\\VOICE_ADPCM.BNS")))
        return got;
    const uint64_t at = uint64_t(kLineSector) * 2048;
    const uint64_t lo = std::max<uint64_t>(at, pos), hi = std::min<uint64_t>(at + g_pack.line.size(), pos + want);
    if (lo >= hi) return got;
    std::memcpy(buf + (lo - pos), g_pack.line.data() + (lo - at), size_t(hi - lo));
    return lo - pos <= got ? std::max<size_t>(got, size_t(hi - pos)) : got;
}
// sprintf (0x14F517, from lang_german.cpp's hook) with a message's format ("<name> \"<line>\""; the name and the line at
// [esp + 0xC] / [esp + 0x10]): Zhao Yun's officer-defeated line gets hers (as ZiluanSprintf). Not in the Japanese
// slot's text ([0x2469D0] = 1): the pack has no line for it
void HuTaoSprintf(uint32_t esp) {
    if (!g_on || g_mirror || g_pack.line_text.empty() || R32(0x2469D0) == 1) return;
    const uint32_t f = R32(esp + 8);
    if (f != 0x1D70D4 && f != 0x1D70E4 && f != 0x1D70F4 && f != 0x1D7104) return;
    const uint32_t name = R32(esp + 0xC), text = R32(esp + 0x10), ours = R32(kNameTable + 4 * kName);
    if (!name || !text || !ours) return;
    if (name != ours && std::strncmp(static_cast<const char*>(::kernel::HostPtr(name)),
                                     static_cast<const char*>(::kernel::HostPtr(ours)), 64))
        return;
    bool line = false;
    for (uint32_t k = 0; k < 80 * 25 && !line; k++)
        line = (k % 25 == 6 || k % 25 == 18) && R32(kOfficerTexts + 4 * k) == text;
    static int logged = 0;
    if (!line) {
        if (logged++ < 8) LOGI("hu tao: a message of Zhao Yun's, not the officer line (text %08X)", text);
        return;
    }
    if (!g_line_guest) {
        g_line_guest = mem::AllocSystem(uint32_t(g_pack.line_text.size() + 16) & ~15u, 16);
        if (!g_line_guest) return;
        std::memcpy(::kernel::HostPtr(g_line_guest), g_pack.line_text.c_str(), g_pack.line_text.size() + 1);
    }
    W32(esp + 0x10, g_line_guest);
    static int shown = 0;
    if (shown++ < 4) LOGI("hu tao: officer-defeated message -> hers");
}

// the archive read filter (src/game/xl_mode.cpp): her voice bank past pv.bns's end, her CPU clips past fv1.xwb's
size_t HuTaoFilter(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got) {
    if (!g_on || !g_pv_in) return got;
    auto serve = [&](uint64_t at, const std::vector<uint8_t>& d) {
        uint64_t lo = std::max<uint64_t>(at, pos), hi = std::min<uint64_t>(at + d.size(), pos + want);
        if (lo >= hi) return got;
        std::memcpy(buf + (lo - pos), d.data() + (lo - at), size_t(hi - lo));
        return lo - pos <= got ? std::max<size_t>(got, size_t(hi - pos)) : got;
    };
    if (EndsWith(xbox, "\\PV.BNS")) return serve(kPvSector * 2048, g_pv_bytes);
    if (EndsWith(xbox, "\\FV1.XWB")) {
        std::lock_guard<std::mutex> lock(g_fv1_lock);
        if (g_fv1_at) return serve(g_fv1_at, g_fv1_bytes);
    }
    return got;
}

// fv1.xwb being loaded (Dw3Wo2NuWaCpuBank, src/game/wo2_nuwa.cpp): every CPU Zhao Yun of the battle wears her, so his
// lines there are hers. Not in a mirror match (they are him there)
void HuTaoCpuBank(X86Context& ctx) {
    if (!g_on || CpuCostumeKeepsVoice(kZhaoYun) || g_pack.voice.empty()) return;
    std::lock_guard<std::mutex> lock(g_fv1_lock);
    const uint32_t per = CostumeCpuBank(ctx, kZhaoYun, g_pack.voice, g_fv1_at, g_fv1_bytes);
    if (!per) return;
    LOGI("hu tao: the enemy Zhao Yuns' %u lines are hers", per);
}

}  // namespace dw3

// ---- the weapons' names while a player wears her ----
// The names (0x641C00, by weapon id) are read by three draws only: the Equipment / Personal page (0x2BAD0, the pause's
// too), the detail panel (0x2D1A0) and the weapon box (0x7CC40: GET ITEM, choose again). Each sets the three dragon
// spears' entries for the player it shows as it starts (each frame), so Zhao Yun's own pages and the Database keep his.
// Their packets hold 16 letters: the ascended staff's 24 go out in a packet of ours right after the page's.
namespace dw3 {
namespace {
constexpr uint32_t kWeaponNames = 0x641C00, kFontSetup = 0x80030, kText = 0x7F3F0, kPacket = 0xC8B60, kSend = 0xE7390;
constexpr uint32_t kFrameBuffer = 0x5982A0, kDrawLists = 0x456BC0, kLetter = 0xD0;
constexpr uint32_t kStaffIds[3] = {48, 89, 130};   // Dragon Spear, Fierce Dragon, War Dragon (Zhao Yun's alone)
const char* const kStaffNames[3] = {"Staff of Homa", "Staff of Homa EX", "Staff of Homa (Ascended)"};
constexpr uint32_t kLongLetters = 32, kLongSize = 0x10 + kLongLetters * kLetter, kNameBuffer = 0x8000;
uint32_t g_staff_str[3] = {}, g_blank_str = 0, g_staff_low = 0;
uint32_t g_staff_orig[3] = {};
struct LongName {   // the long name of the page being drawn: its text, box and alpha (-1: as drawn)
    bool on = false;
    uint32_t text, box[8];
    int alpha;
} g_long;
bool g_grid_hers = false;    // the weapon grid being drawn is (0x24290)
bool g_names_hers = false;   // the page being drawn is hers

// the long names' packets
bool LongBuffer() {
    static bool tried = false;
    if (tried) return g_staff_low != 0;
    tried = true;
    const uint32_t s = mem::AllocSystem(16, 16);
    uint32_t base = 0, size = 2 * kNameBuffer;   // (the draw chain's 28-bit addresses: low memory)
    if (!s || mem::AllocateVirtual(base, size, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */) != 0 || !base ||
        base + 2 * kNameBuffer > 0x10000000u) {
        LOGW("hu tao: no memory for the long weapon names");
        return false;
    }
    g_blank_str = s;
    G<uint8_t>(g_blank_str) = 0;
    g_staff_low = base;
    return true;
}
bool StaffStrings() {
    if (g_staff_str[0]) return true;
    if (!LongBuffer()) return false;
    const uint32_t s = mem::AllocSystem(96, 16);
    if (!s) return false;
    for (uint32_t i = 0; i < 3; i++) {
        g_staff_str[i] = s + 32 * i;
        std::memcpy(::kernel::HostPtr(g_staff_str[i]), kStaffNames[i], std::strlen(kStaffNames[i]) + 1);
        g_staff_orig[i] = R32(kWeaponNames + 4 * kStaffIds[i]);
    }
    return true;
}
// player p wears her (p not Zhao Yun: the page's player isn't known, any player who does)
bool Wears(int p) {
    auto zhao = [](int i) {
        const uint32_t pl = kPlayers + kPlayerSize * uint32_t(i);
        return G<uint8_t>(pl + 0x64) && R32(pl + 0x58) == kZhaoYun;
    };
    auto hers = [&](int i) { return zhao(i) && LookOf(G<uint8_t>(kPlayers + kPlayerSize * uint32_t(i) + 0x76)) >= 0; };
    if (!HuTaoReady()) return false;
    return zhao(p & 1) ? hers(p & 1) : hers(0) || hers(1);
}
void StaffNames(bool on) {
    g_long.on = false;
    g_names_hers = on;
    if (!g_staff_str[0] && !on) return;
    if (!StaffStrings()) return;
    for (int i = 0; i < 3; i++) W32(kWeaponNames + 4 * kStaffIds[i], on ? g_staff_str[i] : g_staff_orig[i]);
    static int logged = 0;
    if (on && !logged++) LOGI("hu tao: the dragon spears named Staff of Homa on her pages");
}
int StaffPicture(uint32_t id) { return id == 48 || id == 89 ? 0 : id == 130 ? 1 : -1; }
}  // namespace

// ---- and their pictures (portrait\homa_pic0 / 1.tm2, tools\mods\genshin\staff_pictures.py) ----
// Two entries after XL's 131 in the weapon picture tables (src/game/xl_weapons.cpp): made and released with the rest
uint32_t g_pics = 0;
uint32_t HuTaoPictures() {
    if (!g_pack.ready || g_pack.pics.empty()) return 0;
    if (!g_pics) {
        g_pics = mem::AllocSystem(uint32_t(g_pack.pics.size()), 64);
        if (g_pics) std::memcpy(::kernel::HostPtr(g_pics), g_pack.pics.data(), g_pack.pics.size());
    }
    return g_pics ? 2 : 0;
}
uint32_t HuTaoPictureFile(uint32_t k) { return g_pics + (k & 1) * kStaffPicBytes; }
int HuTaoPictureHud(uint32_t id, int player) {
    const uint32_t pl = kPlayers + kPlayerSize * uint32_t(player);
    return HuTaoPictures() && HuTaoReady() && R32(pl + 0x58) == kZhaoYun && LookOf(G<uint8_t>(pl + 0x76)) >= 0 ? StaffPicture(id) : -1;
}
int HuTaoPictureShown(uint32_t id, uint32_t from) {
    const int k = StaffPicture(id);
    if (k < 0 || !HuTaoPictures()) return -1;
    bool hers = false;
    if (from == 0x1E251 || from == 0x1E3FE || from == 0x1E5B9) hers = Wears(EquipPagePlayer());   // the Weapon page
    else if (from == 0x2DC3C || from == 0x7D85A) hers = g_names_hers;                             // the panel, the box
    else if (from == 0x24531) hers = g_grid_hers;                                                 // the weapon grid
    else if (from == 0x7DC3E) hers = Wears(DropPicker());                                         // choose again
    return hers ? k : -1;
}
}  // namespace dw3

// [[hook]] at 0x2BAD6, the Equipment / Personal page's draw
void Dw3HuTaoNamesPage(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    dw3::StaffNames(dw3::Wears(dw3::EquipPagePlayer()));
    dw3::KafkaWeaponNames(dw3::EquipPagePlayer());
    dw3::RaidenWeaponNames(dw3::EquipPagePlayer());
    dw3::ZiluanWeaponNames(dw3::EquipPagePlayer());
    dw3::GuinaifenWeaponNames(dw3::EquipPagePlayer());
}
// [[hook]] at 0x2D1A0, the detail panel's draw ([esp] its return address): the preparation's and the choose-again
// screen's; the others are the Database's, his own names
void Dw3HuTaoNamesPanel(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t from = R32(ctx.esp);
    dw3::StaffNames(from == 0x2FD9C ? dw3::Wears(dw3::EquipPagePlayer())
                                    : from == 0x7A53F && dw3::Wears(dw3::DropPicker()));
    dw3::KafkaWeaponNames(from == 0x2FD9C ? dw3::EquipPagePlayer() : from == 0x7A53F ? dw3::DropPicker() : -1);
    dw3::RaidenWeaponNames(from == 0x2FD9C ? dw3::EquipPagePlayer() : from == 0x7A53F ? dw3::DropPicker() : -1);
    dw3::ZiluanWeaponNames(from == 0x2FD9C ? dw3::EquipPagePlayer() : from == 0x7A53F ? dw3::DropPicker() : -1);
    dw3::GuinaifenWeaponNames(from == 0x2FD9C ? dw3::EquipPagePlayer() : from == 0x7A53F ? dw3::DropPicker() : -1);
}
// [[hook]] at 0x24290, the weapon grid's draw: the same screens
void Dw3HuTaoNamesGrid(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t from = R32(ctx.esp);
    dw3::g_grid_hers = from == 0x2FDBF ? dw3::Wears(dw3::EquipPagePlayer())
                                       : from == 0x7A53A && dw3::Wears(dw3::DropPicker());
    dw3::KafkaWeaponGrid(from == 0x2FDBF ? dw3::EquipPagePlayer() : from == 0x7A53A ? dw3::DropPicker() : -1);
    dw3::RaidenWeaponGrid(from == 0x2FDBF ? dw3::EquipPagePlayer() : from == 0x7A53A ? dw3::DropPicker() : -1);
    dw3::ZiluanWeaponGrid(from == 0x2FDBF ? dw3::EquipPagePlayer() : from == 0x7A53A ? dw3::DropPicker() : -1);
    dw3::GuinaifenWeaponGrid(from == 0x2FDBF ? dw3::EquipPagePlayer() : from == 0x7A53A ? dw3::DropPicker() : -1);
}
// [[hook]] at 0x7CC40, the weapon box's fill
void Dw3HuTaoNamesBox(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    dw3::StaffNames(dw3::Wears(dw3::DropPicker()));
    dw3::KafkaWeaponNames(dw3::DropPicker());
    dw3::RaidenWeaponNames(dw3::DropPicker());
    dw3::ZiluanWeaponNames(dw3::DropPicker());
    dw3::GuinaifenWeaponNames(dw3::DropPicker());
}
namespace {
void LongNameTake(X86Context& ctx, int alpha) {
    using namespace dw3;
    const uint32_t text = R32(ctx.esp + 0x10);
    if (!text || (text != g_staff_str[2] && !KafkaLongName(text) && !RaidenLongName(text) && !ZiluanLongName(text) && !GuinaifenLongName(text)) || !LongBuffer()) return;
    // 0x80030's arguments back from what it stored: size, line height, width, height, x, y, depth; then the colour
    const uint32_t x = R32(0x406668), y = R32(0x404838);
    const uint32_t box[8] = {R32(0x404820), R32(0x404848), R32(0x404824) - x, R32(0x404830) - y,
                             x,             y,             R32(0x404818),     R32(0x404828)};
    std::memcpy(g_long.box, box, sizeof box);
    g_long.text = text;
    g_long.alpha = alpha;
    g_long.on = true;
    W32(ctx.esp + 0x10, g_blank_str);
}
}  // namespace
// [[hook]]s at the name's drawing (call 0x7F3F0: [esp + 0x10] the text, its box just set up): 0x2C240 and 0x2D3E8, and
// 0x7CE7F in the weapon box (bl its alpha). The ascended staff's is left blank there and kept for Dw3HuTaoNamesSend
void Dw3HuTaoNamesDraw(X86Context& ctx, uint8_t* base) {
    (void)base;
    LongNameTake(ctx, -1);
}
void Dw3HuTaoNamesDrawBox(X86Context& ctx, uint8_t* base) {
    (void)base;
    LongNameTake(ctx, int(ctx.ebx & 0xFF));
}
// [[hook]]s at 0x2C9BA, 0x2DC68, 0x7D86C, 0x7DCEF, a page just sent (0xE7390): the kept name after it, whole
void Dw3HuTaoNamesSend(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace dw3;
    if (!g_long.on) return;
    g_long.on = false;
    static int buf_was = -1;
    static uint32_t at = 0;
    const uint32_t buf = R32(kFrameBuffer) & 1;
    if (int(buf) != buf_was) buf_was = int(buf), at = 0;
    if (at + kLongSize > kNameBuffer) at = 0;
    const uint32_t start = g_staff_low + buf * kNameBuffer + at;
    at += kLongSize;
    const uint32_t eax = ctx.eax, ecx = ctx.ecx, edx = ctx.edx, *b = g_long.box;
    ::kernel::CallGuest(ctx, kFontSetup, {b[0], b[1], b[2], b[3], b[4], b[5], b[6]});
    W32(0x404828, b[7]);
    ::kernel::CallGuest(ctx, kText, {start + 0x10, 1, kLongLetters, 1, g_long.text});
    if (g_long.alpha >= 0)
        for (uint32_t i = 0; i < kLongLetters; i++)
            for (uint32_t v = 0; v < 4; v++) G<uint8_t>(start + 0x10 + i * kLetter + 0x73 + v * 0x18) = uint8_t(g_long.alpha);
    const uint32_t qw = kLongLetters * kLetter / 16;
    ::kernel::CallGuest(ctx, kPacket, {start, qw});
    ::kernel::CallGuest(ctx, kSend, {kDrawLists + buf * 32, start, qw + 1, 0, 0, 0});
    ctx.eax = eax, ctx.ecx = ecx, ctx.edx = edx;
}

// ---- her C1's state (user, 2026-12-19) ----
// Row 158 (the sweep) runs on into row 223 (the slam). When the slam's shockwave goes off (its record's hit window
// opens; a C1 cut short never gets there) she pays a tenth of the life she has and gets 600 frames of the game's own
// Attack x2 (state + 0x1A8 bit 4, timer + 0x210, the meter's full value + 0x212) with its flash and XL's "Attack x2 10
// Secs" over her. Not again while her own state is on (no cost either); on top of a picked-up Attack x2 it adds its 600
// frames to what is left. While it lasts, each attack she starts, Musou aside (that has its own element), takes its record from a
// copy of her table with the fire flag (0x2000000) in place of the weapon's element (0x40000), and her C2 plays at 1.5
// times the speed (the state's + 8, frames a frame: its voice and sound, at frames 28 and 40, go off only on a frame that
// is reached, as they are at 1.5; check them again with another speed).
// Her C2 alone, with or without that state: guard pressed during it goes into the guard (DW3 Remaster's guard cancel),
// queued as the game queues a unit's next motion (0x69A80: this one ends at once). Guard held from before doesn't count.
// While any Attack x2 is on her (her own, the Axe's, the Scroll of Accuracy's) her C2 goes through a guard.
// In Versus Mode (user, 2026-12-20) her own Attack x2 does nothing but fill the meter, as the time left of her state (what is
// left of a picked-up one still counts), and those her fire attacks set alight burn at half the rate. The cost stays.
// A Warrior bodyguard who is her has the state too (user, 2026-12-19), her own, not the guard cancel: that is a press.
namespace {
constexpr uint32_t kUnits = 0x5428B8, kUnitsSize = 0x60, kUnitAt = 0x24;   // each player's unit
constexpr uint32_t kC2Row = 159, kGuardRow = 6, kGuardBit = 0x4000;
constexpr float kC2Speed = 1.5f;
constexpr uint32_t kMode = 0x411928, kVersus = 9;   // u16 the mode being played
constexpr uint32_t kSlamRow = 223, kBuffFrames = 600, kFireFlag = 0x2000000, kElementFlags = 0x6040000;
uint32_t g_fire_table = 0;   // the records' copy, on fire

// whose state a unit has, as Hu Tao with her own moves: 0 / 1 the player's own unit, 2 / 3 a Warrior bodyguard (-1: none)
int BuffPlayer(uint32_t unit) {
    if (!g_on || !g_moves_in || !unit) return -1;
    for (int p = 0; p < 2; p++) {
        const uint32_t pl = kPlayers + kPlayerSize * p;
        if (R32(kUnits + kUnitsSize * p + kUnitAt) != unit) continue;
        return G<uint8_t>(pl + 0x64) && R32(pl + 0x58) == kZhaoYun && dw3::LookOf(G<uint8_t>(pl + 0x76)) >= 0 &&
                       G<uint8_t>(unit + 0x252) == kZhaoYun
                   ? p
                   : -1;
    }
    // a bodyguard (+0x242 class 1) of his type in her costume: only a player's Warrior bodyguard is one
    if (G<uint8_t>(unit + 0x242) != 1 || !dw3::HuTaoUnit(unit)) return -1;
    bool hers = false;
    for (int p = 0; p < 2; p++) {
        const uint32_t pl = kPlayers + kPlayerSize * p;
        hers |= G<uint8_t>(pl + 0x64) && G<uint8_t>(pl + 0x74) == 1 && G<uint8_t>(pl + 0x75) == kZhaoYun &&
                dw3::LookOf(dw3::WarriorCostume(uint32_t(p))) >= 0;
    }
    if (!hers) return -1;
    for (int k = 0; k < 2; k++)
        if (g_buff_guard[k] == unit) return 2 + k;
    for (int k = 0; k < 2; k++)
        if (!g_buff_guard[k]) {
            g_buff_guard[k] = unit;
            LOGI("hu tao: the bodyguard %08X has her C1's state too", unit);
            return 2 + k;
        }
    return -1;
}
const char* Who(int p) { return p == 0 ? "player 1" : p == 1 ? "player 2" : "the bodyguard"; }
bool FireTable() {
    if (g_fire_table) return true;
    const auto &act = g_pack.action, &atk = g_pack.attack;
    const uint32_t at = mem::AllocSystem(uint32_t(atk.size()), 16);
    if (!at) return false;
    std::memcpy(::kernel::HostPtr(at), atk.data(), atk.size());
    for (size_t k = 0; 32 * k < atk.size() && 16 * (150 + k) < act.size(); k++) {
        if (!atk[32 * k + 11] || (R32Of(act, 16 * (150 + k)) & 0x2000)) continue;   // no hit, or a Musou
        const uint32_t f = at + uint32_t(32 * k) + 4;
        W32(f, (R32(f) & ~kElementFlags) | kFireFlag);
    }
    g_fire_table = at;
    return true;
}
}  // namespace
// The whirlwind that ends her True Musou on foot (rows 210, the Double's 211; user, 2026-12-20): each enemy it hits, five at
// most, gives her back a twentieth of her full life, as her burst does in Genshin Impact (Spirit Soother): the game's own
// recovery (0x79580, a Meat Bun's), its power-up flash and "Health" message at the first. And Boo Tao comes out beside
// her, for any Hu Tao with her moves: it circles her, then rises and is gone.
namespace {
constexpr int kHealHits = 5, kHealPart = 20;
constexpr uint32_t kMessages = 0x5B2E00, kHealMessage = 26;   // .xlitem's message rows (tools\xl\items_xbe.py): the first free
constexpr int kGhostIn = 14, kGhostOut = 45;                 // frames it grows over, and leaves over
constexpr float kGhostSize = 1.35f, kGhostRound = 125, kGhostTurn = 6.2832f / 85;   // x 100 units; from her; a frame
bool WindRow(uint32_t unit) {
    const uint32_t row = G<uint16_t>(unit + 0x3C);
    return row == 210 || row == 211;
}
void GhostTick(uint32_t unit) {
    auto it = g_ghosts.find(unit);
    const bool wind = dw3::HuTaoUnit(unit) && WindRow(unit);
    if (it == g_ghosts.end()) {
        if (!wind || !dw3::HuTaoGhostMesh()) return;
        it = g_ghosts.emplace(unit, Ghost{}).first;
        it->second.turn = G<float>(unit + 0x54);
        LOGI("hu tao: Boo Tao out with the whirlwind of unit %08X", unit);
    }
    Ghost& g = it->second;
    if (wind && g.left) g = Ghost{}, g.turn = G<float>(unit + 0x54);   // another one already
    g.age++;
    if (wind) g.x = G<float>(unit + 0x160), g.y = G<float>(unit + 0x164), g.z = G<float>(unit + 0x168);
    else if (++g.left >= kGhostOut) g_ghosts.erase(it);
}
void BurnBy(uint32_t unit, uint32_t target, uint32_t record) {   // Versus Mode: whose fire the target burns with
    if (G<uint16_t>(kMode) != kVersus) return;
    const uint32_t f = R32(record + 4);
    if ((f & kFireFlag) && dw3::HuTaoUnit(unit)) {
        if (g_burning.insert(target).second) LOGI("hu tao: Versus Mode, unit %08X burns at half", target);
    } else if ((f & kFireFlag) || ((f & 0x40000) && (R32(unit + 0x280) & 0x8000000))) {
        g_burning.erase(target);   // another's fire, or a fire orb's
    }
}
}  // namespace
namespace dw3 {
bool HuTaoAttackShown(uint32_t unit) {
    if (!g_on || G<uint16_t>(kMode) != kVersus) return false;
    const int p = BuffPlayer(unit);
    return p >= 0 && g_shown[p].on && g_shown[p].real <= 0;
}
}  // namespace dw3
// [[hook]] at 0x14C7F, a hit's damage about to be doubled by attack up (attacker edi); on_true 0x14C81, past it
bool Dw3HuTaoNoDouble(X86Context& ctx, uint8_t* base) {
    (void)base;
    return dw3::HuTaoAttackShown(ctx.edi);
}
// [[hook]] at 0x6A50E, a burning unit's life about to go down (unit [esp], tenths [esp + 4], -2)
void Dw3HuTaoBurn(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_burning.empty() && G<uint16_t>(kMode) == kVersus && g_burning.count(R32(ctx.esp))) W32(ctx.esp + 4, uint32_t(-1));
}
// [[hook]] at 0x152B5, a hit on a unit on guard (attacker [ebp + 8], the attack's flags eax); on_true 0x15344, as if it were not
bool Dw3HuTaoUnblockable(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t unit = R32(ctx.ebp + 8);
    if (!g_on || !g_moves_in || !unit || G<uint16_t>(unit + 0x3C) != kC2Row) return false;
    const int p = BuffPlayer(unit);
    if (p < 0 || !(g_fire[p] > 0 || (R32(unit + 0x1A8) & 4) || dw3::XlScrollOn(unit))) return false;
    LOGI("hu tao: %s's C2 through the guard of unit %08X", Who(p), ctx.esi);
    return true;
}
// [[hook]] at 0x1541E, a hit that landed, past a guard (attacker [ebp + 8], target esi)
void Dw3HuTaoHeal(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_on || !g_moves_in) return;
    const uint32_t unit = R32(ctx.ebp + 8), target = ctx.esi;
    BurnBy(unit, target, ctx.ebx);
    if (!WindRow(unit)) return;
    const int p = BuffPlayer(unit);
    if (p < 0 || G<int16_t>(unit + 0x22C) <= 0) return;
    Heal& h = g_heal[p];
    if (h.hits >= kHealHits || std::find(h.units, h.units + h.hits, target) != h.units + h.hits) return;
    h.units[h.hits++] = target;
    const int life = G<int16_t>(unit + 0x22C), full = G<int16_t>(unit + 0x230);
    if (life < full) {
        const uint32_t eax = ctx.eax, ecx = ctx.ecx, edx = ctx.edx;
        ::kernel::CallGuest(ctx, 0x79580, {uint32_t(std::max(1, (full + kHealPart / 2) / kHealPart)), unit});
        if (h.hits == 1) {
            ::kernel::CallGuest(ctx, 0x4DF70, {unit + 0x160});
            if (R32(0x7E569) == kMessages) {   // (pieces: the health icon, "recovery", nothing, nothing)
                const uint32_t row[4] = {0, 8, 27, 27};
                std::memcpy(::kernel::HostPtr(kMessages + 16 * kHealMessage), row, sizeof row);
                ::kernel::CallGuest(ctx, 0x7E010, {kHealMessage, unit});
            }
        }
        ctx.eax = eax, ctx.ecx = ecx, ctx.edx = edx;
    }
    LOGI("hu tao: %s's whirlwind, enemy %d: life %d -> %d of %d", Who(p), h.hits, life, int(G<int16_t>(unit + 0x22C)), full);
}
// [[hook]] at 0x8BE6B (the loop that draws the battle's actors, as Dw3KafkaPistols): actor esi's weapons done. Boo Tao is drawn
// as they are, with a matrix of its own: the hand's object + 0x40 the mesh, [+ 0x44] its place in the world (- y is up)
void Dw3HuTaoGhostDraw(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_ghosts.empty() || G<uint8_t>(ctx.esi + 0xD2)) return;
    const auto it = g_ghosts.find(R32(ctx.esi + 0xB8));
    const uint32_t slot = dw3::HuTaoGhostMesh(), mesh = slot ? R32(slot + 0x88) : 0, obj = R32(ctx.esi + 0x1248);
    if (it == g_ghosts.end() || !mesh || !obj || !R32(obj + 0x44)) return;
    if (R32(it->first + 0x1C0) != ctx.esi && R32(it->first + 0x1C4) != ctx.esi) return;   // a view's actor of the unit, not a cutscene's
    const Ghost& g = it->second;
    const float in = std::min(1.0f, float(g.age) / kGhostIn), out = float(g.left) / kGhostOut;
    const float size = kGhostSize * in * (2 - in) * (1 - out * out), a = g.turn + kGhostTurn * float(g.age);
    const float far = kGhostRound * in, s = std::sin(a), c = std::cos(a), bob = 10 * std::sin(float(g.age) * 0.15f);
    // rows: its right, up and front (along the way it circles), then its place
    const float m[16] = {s * size, 0, c * size, 0, 0, -size, 0, 0, c * size, 0, -s * size, 0,
                         g.x + s * far, g.y - 25 - bob - 130 * out, g.z + c * far, 1};
    const uint32_t was = R32(obj + 0x40), eax = ctx.eax, ecx = ctx.ecx, edx = ctx.edx;
    W32(obj + 0x40, mesh);
    std::memcpy(::kernel::HostPtr(R32(obj + 0x44)), m, sizeof m);
    ::kernel::CallGuest(ctx, 0x82190, {obj, 0x3ADE68, 0});
    W32(obj + 0x40, was);
    ctx.eax = eax, ctx.ecx = ecx, ctx.edx = edx;
}
// [[hook]] at 0x793F4, a unit's power-up timers counted down, once a frame (eax the unit)
void Dw3HuTaoBuffTick(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t unit = ctx.eax;
    if (g_on && g_moves_in) GhostTick(unit);
    const int p = BuffPlayer(unit);
    if (p < 0) return;
    if (!WindRow(unit)) g_heal[p].hits = 0;
    const bool doubled = R32(unit + 0x1A8) & 4;
    if (Shown& s = g_shown[p]; s.on) {
        const int t = G<int16_t>(unit + 0x210);
        if (!doubled) s.on = false;
        else if (t != s.last && t != s.last - 1) s.real = t;   // an Axe picked up meanwhile
        else if (s.real > 0) s.real--;
        s.last = t;
    }
    if (g_fire[p] > 0 && (!doubled || --g_fire[p] == 0)) g_fire[p] = 0, LOGI("hu tao: %s's fire over", Who(p));
    const bool guard = p < 2 && (R32(unit + 0x1A4) & kGuardBit), pressed = guard && !g_guard[p];
    if (p < 2) g_guard[p] = guard;
    if (pressed && G<uint16_t>(unit + 0x3C) == kC2Row && G<int16_t>(unit + 0x22C) > 0) {
        LOGI("hu tao: %s's C2 cut short by guard at frame %.1f", Who(p), G<float>(unit));
        const uint32_t eax = ctx.eax, ecx = ctx.ecx, edx = ctx.edx;
        ::kernel::CallGuest(ctx, 0x69A80, {R32(unit), kGuardRow, unit});
        ctx.eax = eax, ctx.ecx = ecx, ctx.edx = edx;
    }
    if (G<uint16_t>(unit + 0x3C) != kSlamRow) {
        g_slam[p] = false;
        return;
    }
    const uint8_t hit = g_pack.attack[32 * (kSlamRow - 150) + 12];
    const int life = G<int16_t>(unit + 0x22C);
    if (g_slam[p] || G<float>(unit) < float(hit) || life <= 0) return;
    g_slam[p] = true;
    if (g_fire[p] > 0) {
        LOGI("hu tao: %s's C1 shockwave, her fire still on (%d frames left): nothing more", Who(p), g_fire[p]);
        return;
    }
    const uint32_t eax = ctx.eax, ecx = ctx.ecx, edx = ctx.edx;
    if (life >= 10) ::kernel::CallGuest(ctx, 0x69820, {unit, uint32_t(-(life / 10))});   // life changed by
    const int had = doubled ? std::max(0, int(G<int16_t>(unit + 0x210))) : 0, frames = had + int(kBuffFrames);
    G<uint16_t>(unit + 0x210) = uint16_t(frames);
    G<uint16_t>(unit + 0x212) = uint16_t(std::max(frames, had ? int(G<int16_t>(unit + 0x212)) : 0));   // the meter's full value
    W32(unit + 0x1A8, R32(unit + 0x1A8) | 4);
    ::kernel::CallGuest(ctx, 0x4DF70, {unit + 0x160});   // the power-up's sound and flash, as the scroll's
    const bool versus = G<uint16_t>(kMode) == kVersus;
    if (versus) g_shown[p] = {true, g_shown[p].on ? g_shown[p].real : had, frames};
    else ::kernel::CallGuest(ctx, 0x7E010, {0x19, unit});     // "Attack x2 10 Secs"
    ctx.eax = eax, ctx.ecx = ecx, ctx.edx = edx;
    if (FireTable()) g_fire[p] = kBuffFrames;
    LOGI("hu tao: %s's C1 shockwave: life %d -> %d, fire for %u frames, Attack x2 for %d (%d of it was left)%s", Who(p),
         life, int(G<int16_t>(unit + 0x22C)), kBuffFrames, frames, had, versus ? ", Versus Mode: shown only" : "");
}
// [[hook]] at 0x69A60, a unit's new motion set up (ecx the unit; + 0x3C its row, + 0x2C its attack record)
void Dw3HuTaoBuffAttack(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t unit = ctx.ecx, row = G<uint16_t>(unit + 0x3C);
    if (row < 150 || 32 * (row - 150) >= g_pack.attack.size()) return;
    const int p = BuffPlayer(unit);
    if (p < 0 || g_fire[p] <= 0) return;
    W32(unit + 0x2C, g_fire_table + 32 * (row - 150));
    if (row == kC2Row) {
        G<float>(unit + 8) = kC2Speed;
        LOGI("hu tao: %s's C2 at %.1f speed", Who(p), kC2Speed);
    }
}
// Her retreat and death scenes (the generic ones: kind [0x3C08F0] 1 / 2, officer [0x3C08F4]): the women's motions (0x57 /
// 0x59) and retreat camera (0x12), as the game's tables give every woman, for Zhao Yun's number while she is worn. The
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
            LOGI("hu tao: scene motion %02X lent to the stage's bank", row);
            return true;
        }
        at += R32Of(s, 12 + 8 * k);
    }
    return false;
}
}  // namespace
// [[hook]] at 0x615F0 (the scene's motion) and 0x61F10 (its camera), before they read the tables
void Dw3HuTaoScene(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    static uint8_t his[3];
    static bool in = false;
    uint8_t &retreat = G<uint8_t>(0x220100 + kZhaoYun), &death = G<uint8_t>(0x220134 + kZhaoYun),
            &camera = G<uint8_t>(0x2202E4 + kZhaoYun);
    if (in) retreat = his[0], death = his[1], camera = his[2], in = false;
    const uint8_t kind = G<uint8_t>(0x3C08F0);
    if (!g_on || g_mirror || G<uint8_t>(0x3C08F4) != kZhaoYun || (kind != 1 && kind != 2)) return;
    his[0] = retreat, his[1] = death, his[2] = camera;
    if (!SceneMotion(kind == 1 ? 0x57 : 0x59)) {
        LOGW("hu tao: no women's %s motion here, Zhao Yun's kept", kind == 1 ? "retreat" : "death");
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
    LOGI("hu tao: the women's %s scene", kind == 1 ? "retreat" : "death");
}
// [[hook]] at 0x8B42E, a charge attack's glow on the weapon drawn ([esp + 0x10] the unit, [[esp + 0xC] + 0x2C] its attack
// record): the game's plain one, on_true (0x8B3D8) its fire, for her attacks on fire
bool Dw3HuTaoBuffGlow(X86Context& ctx, uint8_t* base) {
    (void)base;
    return BuffPlayer(R32(ctx.esp + 0x10)) >= 0 && (R32(R32(R32(ctx.esp + 0xC) + 0x2C) + 4) & kFireFlag);
}
