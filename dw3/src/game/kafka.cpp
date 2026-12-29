// Kafka's costume for Zhen Ji: a costume stop for Zhen Ji (officer / model type 30) from an add-on pack the user builds
// from their own model file (tools\mods\kafka), with that file's katana for her flute. Nothing of it ships with the port:
// with the pack absent the stop doesn't exist. Built as Hu Tao's costume is (src/game/hutao.cpp explains the parts).
// - Her skeleton keeps Zhen Ji's hips height (111.0), the one her motions write: no height hook.
// - The katana (battle\katana.bin, one mesh) is drawn for every flute (meshes 28, 29, 68, the 5th weapon's 0x60 + 30).
//   It is longer than they are: the right hand's hit box and swing trail are stretched to its tip (Dw3KafkaReach*); the
//   boxes of her arms, her legs and the empty left hand stay.
// - Attack records (battle\kafka_attack.bin, optional; make_kafka_attack.py): Zhen Ji's, with a sword's hit sounds on the
//   attacks made with the weapon.
// - Her moves (battle\kafka_motion.bin, kafka_action.bin with the attack records; make_kafka_moveset.py): Date Masamune's
//   charge attacks and True Musou from Samurai Warriors 2 XL (masamune.py), DW4 Zhou Tai's Musou, DW5 Sima Yi's shockwave at the True Musou's end, DW5 Zhen Ji's victory pose.
// - Her C6 (rows 164, 210-213: DW3 Sun Shang Xiang's, the same tool): the machine pistols in her hands and, for the thrown
//   chakrams, bullets: the pack's meshes 1-5 (katana_to_dw3.py), shown in her gun rows only (C6Weapons, Dw3KafkaPistols).
// - The True Musou's end (rows 181, 189: the shockwave): no katana, the grenade's pin round her finger (mesh 6; PinHand).
// - The weapons' names and pictures on her pages (KafkaWeaponNames, portrait\katana_pics.bin: katana_pictures.py).
// - Zhen Ji vs Zhen Ji with one in the costume: the costume mirror (src/game/wo2_nuwa.cpp).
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
uint32_t KafkaMesh(uint32_t i);   // src/game/xl_weapon_meshes.cpp: the weapon pack's mesh i as loaded (0: none)
uint32_t CostumeCpuBank(X86Context& ctx, uint32_t officer, const std::vector<uint8_t>& voice, uint64_t& at,
                        std::vector<uint8_t>& bytes);
int EquipPagePlayer();   // src/game/xl_equip_bg.cpp: the Equipment / Personal page's player
int DropPicker();        // src/game/xl_bg_drops.cpp: the player who picked the weapon up
}

namespace {
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kZhenJi = 30;
constexpr uint32_t kFileTable = 0x22F740, kCacheFlags = 0x371330;
constexpr uint32_t kModelRow = 0x21B140 + 0x120 * kZhenJi;   // u16: +4 / +6 model, +8 / +A texture, +1C alternate, +20 .INI
constexpr uint32_t kTypeRow = 0x23C6B8 + 16 * 28;            // her unit type is 28 (0x23877C + 15 * 30), not 30: u16 +6 motion
                                                             // bank 607, +8 action table 608, +A attack records 609
constexpr uint32_t kPvTable = 0x205D60 + 16 * kZhenJi;       // sector, size in pv.bns
constexpr uint64_t kPvSector = 0xB000;                       // past pv.bns (0x8000 Nu Wa, 0x9000 Ziluan, 0xA000 Hu Tao)
constexpr uint32_t kPlayers = 0x4117B8, kPlayerSize = 0x78;  // +0x58 character, +0x64 present, +0x76 costume
constexpr uint32_t kPicBytes = 0x1E800, kFaceBytes = 0x40 + 0x40 * 0x50 + 0x400, kGameOverBytes = 0x46800;
constexpr uint32_t kIniBytes = 3392, kAttackBytes = 3392, kActionBytes = 0x1000;
constexpr uint32_t kNameCell = 333, kNameTable = 0x237568;   // her name's spare cell of name_us.tm2 (334 Hu Tao, 335 Ziluan)
constexpr uint32_t kCellW = 128, kCellH = 24, kNameCells = 4;   // latin, jp, kr, zh
constexpr uint32_t kLineFirst = 0x1F3A08, kLineSector = 0x40000, kOfficerTexts = 0x597D00;   // the officer-defeated line
constexpr uint32_t kWeaponPics = 5, kWeaponPicBytes = 0x40 + 192 * 128 + 1024;   // as linkdataUS 1266's
constexpr float kTip = 110.3f;                               // the katana's tip from the grip (katana_to_dw3.py)

struct Pack {
    std::vector<uint8_t> model, tex, ini, fa, face, art, gameover, names, voice, sword, sword_tex, line, attack, motion, action, pics;
    std::string name_text, line_text;
    uint32_t at_model = 0, at_tex = 0, at_ini = 0, at_fa = 0, at_attack = 0, at_motion = 0, at_action = 0;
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
uint32_t g_word[3] = {};   // the True Musou's last word in her voice bank: its data's place from the Musou line's, its size; that line's size
std::vector<uint8_t> g_pv_bytes;
std::mutex g_cpu_lock;   // fv2.xwb's clips past the file's end, from the loader hook to the battle's end
uint64_t g_cpu_at = 0;
std::vector<uint8_t> g_cpu_bytes;
int g_sword_logs = 0;
struct Held {
    uint32_t box[2], node[2], mesh[2];   // the flute's, to put back
    bool gun[2], flash[2];
};
std::map<uint32_t, Held> g_c6;   // her gun rows: by actor
uint32_t g_bullet_box = 0;       // two boxes: the C6's, then Masamune's moves'
constexpr float kAtRest = 1;     // (an empty grip is 3 from its origin)
std::map<uint32_t, uint32_t> g_pin;   // her True Musou's end: actor, the katana's mesh, to put back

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

// image loaded (XlLoaded): <exe dir>\mods\kafka, its battle files past the archive's end
void KafkaLoad() {
    const std::filesystem::path dir = app::ExeDir() / "mods" / "kafka", b = dir / "battle", pic = dir / "portrait";
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) return;   // no pack: no stop, no log noise
    Pack& p = g_pack;
    p.model = Read(b / "kafka.xkm"), p.tex = Read(b / "kafka.xft"), p.ini = Read(b / "kafka.ini"), p.fa = Read(b / "kafka.fa");
    p.face = Read(pic / "kafka_face.tim2"), p.art = Read(pic / "kafka_art.bin"), p.gameover = Read(pic / "kafka_gameover.bin");
    if (!Magic(p.model, "XKMD", 0x100) || !Magic(p.tex, "XFTX", 0x100) || p.ini.size() != kIniBytes ||
        !Magic(p.face, "TIM2", kFaceBytes) || !Magic(p.art, "TIM2", kPicBytes)) {
        LOGW("kafka: %s incomplete (model, texture, skeleton, face or key art missing), no Kafka costume", dir.string().c_str());
        return;
    }
    if (!Magic(p.gameover, "TIM2", kGameOverBytes)) p.gameover.clear();   // none: Zhen Ji's own
    p.sword = Read(b / "katana.bin"), p.sword_tex = Read(b / "katana.xft");
    const size_t meshes = R32Of(p.sword, 0), first = (meshes + 4) / 4 * 16;   // the katana, then (for the C6) pistols x 2, bullet, flash x 2
    if (meshes < 1 || meshes > 16 || first + R32Of(p.sword, 4) > p.sword.size() || p.sword.size() < 0x100 ||
        std::memcmp(p.sword.data() + first, "XKMD", 4) || !Magic(p.sword_tex, "XFTX", 64)) {
        if (!p.sword.empty()) LOGW("kafka: battle\\katana.bin / katana.xft not as expected, Zhen Ji's flutes kept");
        p.sword.clear();
    }
    p.pics = Read(pic / "katana_pics.bin");
    bool pics = p.pics.size() == kWeaponPics * kWeaponPicBytes && !p.sword.empty();
    for (uint32_t i = 0; pics && i < kWeaponPics; i++) pics = !std::memcmp(p.pics.data() + i * kWeaponPicBytes, "TIM2", 4);
    if (!pics) {
        if (!p.pics.empty()) LOGW("kafka: portrait\\katana_pics.bin not as expected, the flutes' pictures kept");
        p.pics.clear();
    }
    p.attack = Read(b / "kafka_attack.bin");
    if (p.attack.size() != kAttackBytes) {
        if (!p.attack.empty()) LOGW("kafka: battle\\kafka_attack.bin not as expected, not used");
        p.attack.clear();
    }
    // her moves (make_kafka_moveset.py): the motion bank and the action table, with the attack records; all or none (the
    // table's rows name clips past the stock bank's end)
    p.motion = Read(b / "kafka_motion.bin"), p.action = Read(b / "kafka_action.bin");
    if (p.attack.empty() || p.action.size() != kActionBytes || p.motion.size() < 0x1000) {
        if (!p.motion.empty() || !p.action.empty()) LOGW("kafka: battle\\kafka_motion.bin / kafka_action.bin not as expected, Zhen Ji's moves kept");
        p.motion.clear(), p.action.clear();
    }
    p.voice = Read(dir / "voices" / "pv30_kafka.wbnd");
    if (!p.voice.empty() && !Wbnd10(p.voice)) {
        LOGW("kafka: voices\\pv30_kafka.wbnd not a 10-entry WBND, not used");
        p.voice.clear();
    }
    if (!p.voice.empty()) {   // data past the last entry's: the word her True Musou's end says
        uint32_t end = 0;
        for (uint32_t i = 0; i < 10; i++) end = std::max(end, R32Of(p.voice, 0x50 + 20 * i + 4) + R32Of(p.voice, 0x50 + 20 * i + 8));
        const uint32_t size = uint32_t(p.voice.size()) - 0x50 - 200 - end;
        if (size >= 36) g_word[0] = end - R32Of(p.voice, 0x50 + 20 * 4 + 4), g_word[1] = size / 36 * 36, g_word[2] = R32Of(p.voice, 0x50 + 20 * 4 + 8);
    }
    p.line = Read(dir / "voices" / "officer_line.wav");
    if (!p.line.empty() && (!Magic(p.line, "RIFF", 0x40) || p.line[0x14] != 0x69 || std::memcmp(p.line.data() + 0x28, "data", 4))) {
        LOGW("kafka: voices\\officer_line.wav not an Xbox ADPCM clip, not used");
        p.line.clear();
    }
    if (!p.line.empty()) {
        std::vector<uint8_t> t = Read(b / "kafka_officer.txt");
        while (!t.empty() && t.back() <= ' ') t.pop_back();
        if (t.size() < 120) p.line_text.assign(t.begin(), t.end());
    }
    const std::vector<uint8_t> n = Read(pic / "kafka_names.bin");
    const size_t cells = size_t(kNameCells) * kCellW * kCellH;
    if (Magic(n, "ZLNM", 17 + cells) && R32Of(n, 4) == kNameCells && R32Of(n, 8) == kCellW && R32Of(n, 12) == kCellH &&
        n.size() >= 17 + cells + n[16 + cells]) {
        p.names.assign(n.begin() + 16, n.begin() + 16 + cells);
        p.name_text.assign(reinterpret_cast<const char*>(n.data()) + 17 + cells, n[16 + cells]);
    } else if (!n.empty()) {
        LOGW("kafka: portrait\\kafka_names.bin not as expected, Zhen Ji's name kept");
    }
    p.at_model = XlArchiveAppend(p.model);
    p.at_tex = XlArchiveAppend(p.tex);
    p.at_ini = XlArchiveAppend(p.ini);
    if (!p.fa.empty()) p.at_fa = XlArchiveAppend(p.fa);
    if (!p.attack.empty()) p.at_attack = XlArchiveAppend(p.attack);
    if (!p.motion.empty()) p.at_motion = XlArchiveAppend(p.motion), p.at_action = XlArchiveAppend(p.action);
    p.ready = true;
    auto own = [](bool o) { return o ? "own" : "Zhen Ji's"; };
    LOGI("kafka: pack loaded (model %zu, texture %zu, katana %s, its pictures %s, hit sounds %s, moves %s, Game Over %s, name %s, voices %s, officer line %s)",
         p.model.size(), p.tex.size(), p.sword.empty() ? "none" : "yes", p.pics.empty() ? "none" : "yes", own(!p.attack.empty()), own(!p.motion.empty()), own(!p.gameover.empty()),
         own(!p.names.empty()), own(!p.voice.empty()), own(!p.line.empty()));
}

// the Mods screen's switch (settings.toml mod_kafka, on by default): off = no stop, nothing swapped
bool g_kafka_on = true;
bool& KafkaOn() { return g_kafka_on; }
bool KafkaInstalled() { return g_pack.ready; }
bool KafkaReady() { return g_pack.ready && g_kafka_on; }
const uint8_t* KafkaArt() { return KafkaReady() ? g_pack.art.data() : nullptr; }
const uint8_t* KafkaFace() { return KafkaReady() ? g_pack.face.data() : nullptr; }
const uint8_t* KafkaGameOver() { return KafkaReady() && !g_pack.gameover.empty() ? g_pack.gameover.data() : nullptr; }

// the katana, for src/game/xl_weapon_meshes.cpp (false: none), loaded whenever the pack is there (the game's weapon
// loader runs once, at the start)
bool KafkaSword(const std::vector<uint8_t>*& pack, const std::vector<uint8_t>*& tex) {
    if (!g_pack.ready || g_pack.sword.empty()) return false;
    pack = &g_pack.sword, tex = &g_pack.sword_tex;
    return true;
}
// a battle unit that is her: Zhen Ji in her costume
bool KafkaUnit(uint32_t unit) {
    return unit && G<uint8_t>(unit + 0x252) == kZhenJi && (!g_mirror || CostumeMirrorUnit(unit));
}
// a weapon mesh about to be looked up (as HuTaoWeapon): true = the katana
bool KafkaWeapon(uint32_t unit, int mesh) {
    if (!g_on || (unit && G<uint8_t>(unit + 0x252) != kZhenJi)) return false;
    if (mesh != 28 && mesh != 29 && mesh != 68 && mesh != 0x60 + int(kZhenJi)) return false;
    if (g_mirror && (!unit || !CostumeMirrorUnit(unit))) return false;
    if (g_sword_logs++ < 12) LOGI("kafka: unit %08X mesh %d -> the katana", unit, mesh);
    return true;
}
}  // namespace dw3

// The weapon's hit box and its trail reach the katana's tip. The game copies a box {x y z w h d} and stretches its length w
// by the reach factor (1, more with the Wind Scroll); actor +0x1230 is the right hand's box, +0xB8 its unit. A limb's box
// and the left hand's are other ones and stay.
namespace {
bool BulletBox(uint32_t box) { return g_bullet_box && (box == g_bullet_box || box == g_bullet_box + 0x20); }
float KafkaStretch(uint32_t actor, uint32_t box, uint32_t hand) {
    if (!g_on || hand || !box || BulletBox(box) || g_pack.sword.empty() || box != R32(actor + 0x1230) || !dw3::KafkaUnit(R32(actor + 0xB8))) return 1;
    const float x = G<float>(box), w = G<float>(box + 0xC);
    const float k = w > 1 ? (kTip - x) / w : 1;
    static bool told = false;
    if (k > 1 && !told) told = true, LOGI("kafka: the weapon's reach x%.2f, to the katana's tip", k);
    return k > 1 && k < 4 ? k : 1;
}
}  // namespace
// [[hook]] at 0x16166 in 0x15FE0 (hits on things): [ebp - 0x34] the copied box's length stored, esi past the box
void Dw3KafkaReachThings(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_on) G<float>(ctx.ebp - 0x34) *= KafkaStretch(R32(ctx.ebp + 8), ctx.esi - 0x18, ctx.ebx);
}
// [[hook]] at 0x162E5 in 0x161D0 (hits on units): the same, [esp + 0x44]; [esp + 0x18] the hand
void Dw3KafkaReachUnits(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_on) G<float>(ctx.esp + 0x44) *= KafkaStretch(R32(ctx.ebp + 8), ctx.esi - 0x18, R32(ctx.esp + 0x18));
}
// [[hook]] at 0x85804 (the swing trail): ecx the factor about to be passed, ebx the box, [ebp - 8] the hand, edi - 0x10 the
// actor's +0xB8
void Dw3KafkaReachTrail(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_on) return;
    if (!g_pin.empty() && !R32(ctx.ebp - 8) && g_pin.count(ctx.edi - 0x10 - 0xB8)) {   // no blade, no trail
        ctx.ecx = 0;
        return;
    }
    float f;
    std::memcpy(&f, &ctx.ecx, 4);
    f *= KafkaStretch(ctx.edi - 0x10 - 0xB8, ctx.ebx, R32(ctx.ebp - 8));
    std::memcpy(&ctx.ecx, &f, 4);
}

// Her gun rows (the C6; C1-C4 and the True Musou, Date Masamune's, masamune.py): the grips' places in the motion say what each
// hand holds: its own (the katana, right; nothing, left) where every other motion has the grip, a pistol at the grip's
// origin, a pistol and its bullet there when far from it. A hand with a pistol: the actor's weapon (+0x1240, drawn at its
// grip, node 32 / 33) is the bullet, with its own hit box (+0x1230) on that grip (+0x1238), which the motion sends flying; a
// bullet at rest is not drawn. The pistols and the muzzle flashes are drawn over them, in the wrists' frames (Dw3KafkaPistols).
namespace {
// the guest memory her moves use: the two hit boxes, +0x40 a place and +0x50 a turn for 0x31660, +0x60 the blast's attack record
bool GuestBlock() {
    if (g_bullet_box) return true;
    g_bullet_box = mem::AllocSystem(0x80, 16);
    if (!g_bullet_box) return false;
    // x y z, then the sizes: as wide as a chakram's, longer than a frame's flight; wider for shots that spread
    const float box[2][8] = {{-60, -30, -30, 130, 60, 60}, {-70, -50, -50, 150, 100, 100}};
    std::memcpy(::kernel::HostPtr(g_bullet_box), box, sizeof box);
    std::memset(::kernel::HostPtr(g_bullet_box + 0x40), 0, 0x20);
    // as Lu Bu's C1 (a ring on the ground, hit volume 0), but more up than away
    const uint8_t blast[32] = {0, 0, 0, 0, 0, 8, 0x0A, 0, 0, 0xFF, 6, 0x10, 0, 15, 0x30, 0x32, 5, 0x10, 0x69, 0, 5, 0x10, 0x69, 0xFF, 0xFF, 5, 0, 0xFF, 0, 0, 0, 0};
    std::memcpy(::kernel::HostPtr(g_bullet_box + 0x60), blast, sizeof blast);
    return true;
}
// the True Musou's rows: 1 the sweep, 2 the leaping spin, whose shots are lasers (Dw3KafkaLasers)
int LaserRow(uint32_t row) { return row == 174 || row == 175 || row == 182 || row == 183 ? 1 : (row >= 176 && row <= 178) || (row >= 184 && row <= 186) ? 2 : 0; }
bool GunRow(uint32_t row) {
    return g_pack.at_motion && (row == 158 || row == 164 || (row >= 173 && row <= 178) || (row >= 182 && row <= 186) || (row >= 210 && row <= 241)) &&
           dw3::KafkaMesh(5);
}
void GunDown(uint32_t actor, const Held& h, int i) {   // (an actor given to another unit meanwhile has its own again)
    const uint32_t a = actor + 4 * i;
    if (BulletBox(R32(a + 0x1230))) W32(a + 0x1230, h.box[i]), W32(a + 0x1238, h.node[i]), W32(a + 0x1240, h.mesh[i]);
}
void C6End(std::map<uint32_t, Held>::iterator it) {
    for (int i = 0; i < 2; i++) GunDown(it->first, it->second, i);
    g_c6.erase(it);
}
// the actor's local matrices just made; nodes: its node array. True in a gun row
bool C6Weapons(uint32_t actor, uint32_t unit, uint32_t nodes) {
    auto it = g_c6.find(actor);
    const uint32_t row = G<uint16_t>(unit + 0x3C);
    if (!GunRow(row)) {
        if (it != g_c6.end()) C6End(it);
        return false;
    }
    if (!GuestBlock()) return false;
    bool fresh = it == g_c6.end();
    for (int i = 0; i < 2 && !fresh; i++) fresh = it->second.gun[i] && !BulletBox(R32(actor + 0x1230 + 4 * i));
    if (fresh) {
        if (it != g_c6.end()) C6End(it);
        Held h{};
        for (int i = 0; i < 2; i++) h.box[i] = R32(actor + 0x1230 + 4 * i), h.node[i] = R32(actor + 0x1238 + 4 * i), h.mesh[i] = R32(actor + 0x1240 + 4 * i);
        it = g_c6.insert_or_assign(actor, h).first;
        static bool told = false;
        if (!told) told = true, LOGI("kafka: her machine pistols out (row %u)", row);
    }
    const uint32_t shot = g_bullet_box + (row == 164 || (row >= 210 && row <= 213) ? 0 : 0x20);
    for (uint32_t i = 0; i < 2; i++) {
        const uint32_t at = nodes + 0xA0 * (32 + i) + 0x50 + 0x30;
        const float x = G<float>(at), y = G<float>(at + 4), z = G<float>(at + 8), far = std::sqrt(x * x + y * y + z * z);
        it->second.gun[i] = far < kAtRest || far > 20;
        it->second.flash[i] = far > 20 && far < 60;
        if (!it->second.gun[i]) {
            GunDown(actor, it->second, i);
            continue;
        }
        W32(actor + 0x1230 + 4 * i, shot);
        W32(actor + 0x1238 + 4 * i, 32 + i);
        W32(actor + 0x1240 + 4 * i, far > 20 && !LaserRow(row) ? dw3::KafkaMesh(3) : 0);
    }
    return true;
}
void PinEnd(std::map<uint32_t, uint32_t>::iterator it) {
    if (!R32(it->first + 0x1240)) W32(it->first + 0x1240, it->second);
    g_pin.erase(it);
}
// The True Musou's end (181, the Double's 189): the katana put away, the pin of the grenade in her hand
void PinHand(uint32_t actor, uint32_t unit) {
    const uint32_t row = G<uint16_t>(unit + 0x3C);
    const auto it = g_pin.find(actor);
    if (!g_pack.at_motion || (row != 181 && row != 189) || !dw3::KafkaMesh(6)) {
        if (it != g_pin.end()) PinEnd(it);
        return;
    }
    if (const uint32_t mesh = R32(actor + 0x1240)) {
        g_pin[actor] = mesh;
        W32(actor + 0x1240, 0);
        static bool told = false;
        if (!told) told = true, LOGI("kafka: the grenade's pin in her hand (row %u)", row);
    }
}
// one mesh of the pack in the actor's hand i's object, in node's frame, drawn as the game draws a weapon
void DrawAt(X86Context& ctx, uint32_t actor, uint32_t i, uint32_t node, uint32_t mesh) {
    const uint32_t obj = R32(actor + 0x1248 + 4 * i), world = R32(R32(R32(actor + 0xBC) + 8) + 0xA0 * node + 0x90);
    if (!obj || !world || !R32(obj + 0x44) || !mesh || !R32(mesh + 0x88)) return;
    const uint32_t was = R32(obj + 0x40);
    W32(obj + 0x40, R32(mesh + 0x88));
    std::memcpy(::kernel::HostPtr(R32(obj + 0x44)), ::kernel::HostPtr(world), 0x40);
    ::kernel::CallGuest(ctx, 0x82190, {obj, 0x3ADE68, 0});
    W32(obj + 0x40, was);
}
}  // namespace
// [[hook]] at 0x8BE6B (the loop that draws the battle's actors): actor esi's own two weapons done. Each is drawn here as the game
// draws those: the mesh into the hand's object (+0x1248), the node's world matrix into its own, 0x82190
void Dw3KafkaPistols(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t actor = ctx.esi;
    if (!g_pin.empty() && g_pin.count(actor)) DrawAt(ctx, actor, 0, 18, dw3::KafkaMesh(6));
    if (g_c6.empty()) return;
    const auto it = g_c6.find(actor);
    if (it == g_c6.end()) return;
    for (uint32_t i = 0; i < 2; i++) {
        if (!it->second.gun[i] || !BulletBox(R32(actor + 0x1230 + 4 * i))) continue;
        DrawAt(ctx, actor, i, 18 + i, dw3::KafkaMesh(1 + i));
        if (it->second.flash[i]) DrawAt(ctx, actor, i, 18 + i, dw3::KafkaMesh(4 + i));
    }
}

// Her C3's two pairs of shots are waves, Huang Zhong's C6 (hit volume 1). The game would send each the way its hand lies from her
// middle, which is up to 35 degrees off the barrel, and at the hand's height; here they go ahead and behind, then to both
// sides, at her middle's height (what they hit is measured to there). Dw3KafkaLasers' hook
namespace {
bool Waves(X86Context& ctx, uint32_t actor, uint32_t unit) {
    const uint32_t row = G<uint16_t>(unit + 0x3C), rec = R32(unit + 0x2C);
    if ((row != 232 && row != 233) || G<uint8_t>(rec + 0x1C) != 1 || !GuestBlock()) return false;
    if (int(G<float>(unit)) != G<uint8_t>(rec + 0xC)) return true;
    const uint32_t nodes = R32(R32(actor + 0xBC) + 8), buf = R32(0x5982A0) ^ 1;
    constexpr float kRight = 1.57079633f;
    for (uint32_t i = 0; i < 2; i++) {
        const uint32_t w = R32(nodes + 0xA0 * (18 + i) + 0x90 + 4 * buf);   // the wrist's world matrix: +x the barrel
        if (!w) continue;
        const float barrel = std::atan2(G<float>(w), G<float>(w + 8)), face = G<float>(unit + 0x54);
        float way = face + kRight * std::round((barrel - face) / kRight);
        if (std::cos(way - barrel) < 0.9f) way = barrel;
        const uint32_t pos = g_bullet_box + 0x40, turn = g_bullet_box + 0x50;
        G<float>(pos) = G<float>(w + 0x30), G<float>(pos + 4) = G<float>(unit + 0x164), G<float>(pos + 8) = G<float>(w + 0x38), G<float>(pos + 12) = 1;
        G<float>(turn) = 0, G<float>(turn + 4) = way, G<float>(turn + 8) = 0, G<float>(turn + 12) = 0;
        if (const uint32_t v = ::kernel::CallGuest(ctx, 0x31660, {pos, turn, unit, 1})) G<float>(v + 0x50) = 70;   // its radius
        static int told = 0;
        if (told < 4) told++, LOGI("kafka: C3 wave (row %u): %.0f degrees from where she faces, barrel %.0f", row, (way - face) * 57.2958f, (barrel - face) * 57.2958f);
    }
    return true;
}
}  // namespace

// The True Musou's shots are lasers, Sima Yi's (hit volume 9: 50 units a frame for 60 frames, through everyone). The game would
// send one a frame from each hand, away from her middle; here each pistol sends one every fourth frame (the spin: third), when its flash shows
// (masamune.py), the way its barrel points. In the leaping spin they slant down, and are as tall as she is high. [[hook]] at
// 0x167A0 (esi an actor in its attack's window: make its hit volumes); on_true 0x168F2 (ret)
bool Dw3KafkaLasers(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t actor = ctx.esi;
    if (!g_on || !g_pack.at_motion || !dw3::KafkaUnit(R32(actor + 0xB8))) return false;
    const uint32_t unit = R32(actor + 0xB8), row = G<uint16_t>(unit + 0x3C), rec = R32(unit + 0x2C);
    if (Waves(ctx, actor, unit)) return true;
    const bool leap = LaserRow(row) == 2;
    if (!LaserRow(row) || G<uint8_t>(rec + 0x1C) != 9 || !GuestBlock()) return false;
    const int since = int(G<float>(unit)) - G<uint8_t>(rec + 0xC);
    if (since < 0 || since % (leap ? 3 : 4)) return true;
    const uint32_t nodes = R32(R32(actor + 0xBC) + 8), buf = R32(0x5982A0) ^ 1;
    for (uint32_t i = 0; i < 2; i++) {
        const uint32_t w = R32(nodes + 0xA0 * (18 + i) + 0x90 + 4 * buf);   // the wrist's world matrix: +x the barrel
        if (!w) continue;
        float x = G<float>(w), z = G<float>(w + 8);
        const float flat = std::sqrt(x * x + z * z), high = G<float>(w + 0x34) - G<float>(unit + 0x64);
        if (flat < 0.05f) continue;
        x /= flat, z /= flat;
        const uint32_t pos = g_bullet_box + 0x40, turn = g_bullet_box + 0x50;
        G<float>(pos) = G<float>(w + 0x30) + 25 * x, G<float>(pos + 4) = G<float>(w + 0x34), G<float>(pos + 8) = G<float>(w + 0x38) + 25 * z;
        G<float>(pos + 12) = 1;
        G<float>(turn) = 0, G<float>(turn + 4) = std::atan2(x, z), G<float>(turn + 8) = 0, G<float>(turn + 12) = 0;
        const uint32_t v = ::kernel::CallGuest(ctx, 0x31660, {pos, turn, unit, 9});
        if (!v) continue;
        G<float>(v + 0x50) = 45;                         // its radius; +0x10 its way, a frame
        if (leap) {
            G<float>(v + 0x14) = (high < 0 ? 0.2f : -0.2f) * G<float>(v + 0x48);
            G<float>(v + 0x50) = std::clamp(std::fabs(high) - 90, 45.0f, 140.0f);
        }
        static bool told = false;
        if (!told) told = true, LOGI("kafka: lasers from the pistols (row %u)", row);
    }
    return true;
}

// Her C2's slam: the first enemy it throws down makes a shockwave where it hits the ground, Lu Bu's, that sends those around up.
namespace {
constexpr uint32_t kSlamRow = 229;
struct Slam { uint32_t by; int frames; };
std::map<uint32_t, Slam> g_slams;        // the units thrown
// each frame of hers (unit): has one of them come down (rows 0x2B-0x30: on the ground)?
void SlamLands(X86Context& ctx, uint32_t unit) {
    for (auto it = g_slams.begin(); it != g_slams.end();) {
        if (it->second.by != unit) { ++it; continue; }
        const uint32_t row = G<uint16_t>(it->first + 0x3C);
        if (row >= 0x2B && row <= 0x30 && GuestBlock()) {
            const uint32_t pos = g_bullet_box + 0x40, turn = g_bullet_box + 0x50;
            std::memcpy(::kernel::HostPtr(pos), ::kernel::HostPtr(it->first + 0x160), 16);
            std::memset(::kernel::HostPtr(turn), 0, 16);
            if (const uint32_t v = ::kernel::CallGuest(ctx, 0x31660, {pos, turn, unit, 0})) {
                W32(v + 0x44, g_bullet_box + 0x60);      // its attack record
                G<uint16_t>(v + 0x56) = 15;              // frames: 30 units each
            }
            ::kernel::CallGuest(ctx, 0x1A210, {G<uint8_t>(unit + 0x242) ? 2u : 1u, 0x27, 0x3C, pos});
            static bool told = false;
            if (!told) told = true, LOGI("kafka: the C2's slam, a shockwave where the enemy landed");
            for (auto k = g_slams.begin(); k != g_slams.end();) k = k->second.by == unit ? g_slams.erase(k) : std::next(k);
            return;
        }
        it = --it->second.frames > 0 ? std::next(it) : g_slams.erase(it);
    }
}
}  // namespace
// [[hook]] at 0x154E5 (0x150B0, a hit that counts: esi the unit hit, [ebp + 8] who by, [ebp + 0x10] the attack's record)
void Dw3KafkaSlamHit(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_on || !g_pack.at_motion) return;
    const uint32_t by = R32(ctx.ebp + 8);
    if (dw3::KafkaUnit(by) && G<uint16_t>(by + 0x3C) == kSlamRow && R32(ctx.ebp + 0x10) == R32(by + 0x2C)) g_slams[ctx.esi] = {by, 90};
}
// The True Musou's opening stuns as a lost or drawn deadlock does, reaction 0x6F. A hit from behind has the next number, which is
// another motion for this one: the same is kept. [[hook]] at 0x155E2 (inc edx, the reaction); on_true 0x155E7
bool Dw3KafkaStun(X86Context& ctx, uint8_t* base) {
    (void)base;
    return g_on && ctx.edx == 0x6F;
}

// Sounds at a motion's frame, each frame of hers (unit): the True Musou's start has its own sound in its row, so its shockwave's
// is made here; her line's last word ("Boom!") is said as the grenade goes off, not at the line's own pace.
namespace {
constexpr float kWaveFrame = 10, kBlastFrame = 39;
struct Seen { uint32_t row; float frame; };
std::map<uint32_t, Seen> g_seen;
void Sounds(X86Context& ctx, uint32_t unit) {
    const uint32_t row = G<uint16_t>(unit + 0x3C);
    const float now = G<float>(unit);
    const Seen was = g_seen.count(unit) && g_seen[unit].row == row && g_seen[unit].frame <= now ? g_seen[unit] : Seen{row, -1};
    g_seen[unit] = {row, now};
    auto passes = [&](float f) { return was.frame < f && now >= f; };
    const bool cpu = G<uint8_t>(unit + 0x242) != 0;
    if (row == 173 && passes(kWaveFrame)) ::kernel::CallGuest(ctx, 0x1A210, {cpu ? 2u : 1u, 0x27, 0x3C, unit + 0x160});
    if ((row != 181 && row != 189) || !passes(kBlastFrame) || cpu || !g_word[1]) return;
    // the bank's Musou line (entry 4 of the player's, in the sound object) is the word while it is started
    const uint32_t line = 0x274840 + (::kernel::CallGuest(ctx, 0x42630, {unit}) ? 0x22F0 : 0x1224) + 20 * 4;
    if (R32(line + 8) != g_word[2]) return;   // not her pack's bank
    const uint32_t at = R32(line + 4);
    W32(line + 4, at + g_word[0]), W32(line + 8, g_word[1]);
    ::kernel::CallGuest(ctx, 0x69590, {unit, 8});
    W32(line + 4, at), W32(line + 8, g_word[2]);
    static bool told = false;
    if (!told) told = true, LOGI("kafka: the True Musou's last word as the grenade goes off (row %u, frame %.0f)", row, now);
}
}  // namespace

// The 5th weapon's Fire (the Half Moon Flute's, "Kafka's Sword (Mythic)") is on every hit of her C4: XL has it on the first
// slash alone (record 11; src/game/xl_weapon_fx.cpp asks here for the others). The slashes after it and the leaping spin
namespace {
bool C4Row(uint32_t row) { return row == 161 || (row >= 235 && row <= 238) || row == 240; }
}  // namespace
namespace dw3 {
uint64_t XlWeaponXlFlags(uint32_t unit);   // src/game/xl_weapons.cpp
bool KafkaElement(uint32_t rec, uint32_t unit) {
    if (!g_on || !g_pack.at_motion || !KafkaUnit(unit)) return false;
    const uint32_t table = R32(unit + 0x28);
    return table && rec >= table && (rec - table) % 32 == 0 && C4Row(150 + (rec - table) / 32);
}
}  // namespace dw3
// With the same weapon her C1's opening shot (row 158) and her whole C6 (164, 210-213; a hit a row) are Steel, and the shots of the flip that ends it (218-221) and the C3's
// waves (232, 233) are lightning (user, 22 Dec). By the hit's record: a wave is still on its way when the next row plays
namespace {
bool Fifth(uint32_t unit) { return dw3::XlWeaponXlFlags(unit) >> 46 & 1; }
uint32_t RecordRow(uint32_t rec, uint32_t unit) {   // the row of an attack record of hers (0: not one)
    if (!g_on || !g_pack.at_motion || !dw3::KafkaUnit(unit)) return 0;
    const uint32_t table = R32(unit + 0x28);
    return table && rec >= table && (rec - table) % 32 == 0 && rec - table < kAttackBytes ? 150 + (rec - table) / 32 : 0;
}
bool Steel(uint32_t row) { return row == 158 || row == 164 || (row >= 210 && row <= 213); }
bool Lightning(uint32_t row) { return (row >= 218 && row <= 221) || row == 232 || row == 233; }
}  // namespace
// [[hook]] at 0x1517C, a hit's damage about to be worked out (attacker [ebp + 8], record ebx); on_true 0x15192, Steel's
bool Dw3KafkaSteel(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t unit = R32(ctx.ebp + 8), row = RecordRow(ctx.ebx, unit);
    if (!Steel(row) || !Fifth(unit)) return false;
    LOGI("kafka: the C%d's shot (row %u), Steel, on unit %08X: life %d", row == 158 ? 1 : 6, row, ctx.esi, int(G<int16_t>(ctx.esi + 0x22C)));
    return true;
}
// [[hook]] at 0x8B3C0, a charge attack's glow (the actor's unit [esp + 0x10]); on_true 0x8B41C, Steel's
bool Dw3KafkaSteelGlow(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t unit = R32(ctx.esp + 0x10);
    if (!unit) return false;
    const uint32_t row = G<uint16_t>(unit + 0x3C);
    return Steel(row) && RecordRow(R32(unit + 0x2C), unit) == row && Fifth(unit);
}
// [[hook]] at 0x15344 (the first two elements; attacker [ebp + 8], record ebx); on_true 0x1537B, lightning's
bool Dw3KafkaLightning(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t unit = R32(ctx.ebp + 8), row = RecordRow(ctx.ebx, unit);
    if (!Lightning(row) || !Fifth(unit)) return false;
    static uint32_t told = 0;
    if (told != row) told = row, LOGI("kafka: lightning (row %u) on unit %08X", row, ctx.esi);
    return true;
}
// The C1's shot breaks a guard, as the game has it for a C1 (0x15301), but not for a hit of more than 80, which goes through. Steel's
// keeps that rule (user, 22 Dec): a quarter of a healthy officer's life beats the guard, less breaks it. The plain shot always
// breaks it. [[hook]] at 0x152B5, a hit on a unit on guard (from its front when [esp + 0x20] is set); on_true 0x152D4, past that
// (edx its item against broken guards)
bool Dw3KafkaGuardBreak(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!R32(ctx.esp + 0x20) || RecordRow(ctx.ebx, R32(ctx.ebp + 8)) != 158) return false;
    const uint32_t item = R32(ctx.esi + 0x280) & 0x400000;
    if (Fifth(R32(ctx.ebp + 8))) {   // (edi the damage)
        LOGI("kafka: the C1's Steel shot (%d) on the guard of unit %08X: %s", int(ctx.edi), ctx.esi,
             item ? "held by its item" : int(ctx.edi) > 0x50 ? "through it" : "broken");
        return false;
    }
    ctx.edx = item;
    LOGI("kafka: the C1's shot on the guard of unit %08X: %s", ctx.esi, ctx.edx ? "held by its item" : "broken");
    return true;
}
// The flames on what hits, for the C4's records without a charge attack's glow, and the lightning's. [[hook]] at 0x8B4D5 (each hand's weapon drawn, such a
// record: unit [esp + 0x10], the hand's hit box's middle esp + 0x30)
void Dw3KafkaFlames(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t unit = R32(ctx.esp + 0x10), row = unit ? G<uint16_t>(unit + 0x3C) : 0;
    if (Lightning(row) && RecordRow(R32(unit + 0x2C), unit) == row && Fifth(unit)) {
        const uint32_t rec = R32(unit + 0x2C);
        const float from = G<uint8_t>(rec + 0xC), to = row >= 232 ? from + 8 : G<uint8_t>(rec + 0xD), now = G<float>(unit);
        if (now >= from && now <= to) ::kernel::CallGuest(ctx, 0x4E220, {ctx.esp + 0x30});
        return;
    }
    if (!g_on || (row != 236 && row != 238 && row != 240) || !dw3::KafkaElement(R32(unit + 0x2C), unit)) return;
    if (!Fifth(unit) || !(R32(unit + 0x280) & 0x8000000)) return;   // the 5th, and Fire
    const uint32_t rec = R32(unit + 0x2C);
    const float now = G<float>(unit);
    if (now < G<uint8_t>(rec + 0xC) || now > G<uint8_t>(rec + 0xD)) return;
    ::kernel::CallGuest(ctx, 0x4E200, {ctx.esp + 0x30});
    static bool told = false;
    if (!told) told = true, LOGI("kafka: the 5th weapon's fire on her C4 (row %u)", row);
}
// The grenade that ends her True Musou goes through a guard. [[hook]] at 0x152B5, a hit on a unit on guard (attacker [ebp + 8]);
// on_true 0x15344, as if it were not
bool Dw3KafkaUnblockable(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t unit = R32(ctx.ebp + 8);
    if (!g_on || !g_pack.at_motion || !dw3::KafkaUnit(unit)) return false;
    const uint32_t row = G<uint16_t>(unit + 0x3C);
    if (row != 181 && row != 189) return false;
    LOGI("kafka: the grenade through the guard of unit %08X", ctx.esi);
    return true;
}

// Her right fist on the katana's hilt. The motions hold a thin flute, so the fingers are closed round the hilt as fitted to
// her mesh (tools\mods\kafka\grip_fit.py); where the hilt sits in her palm is the skeleton's (kafka_to_dw3.py GRIP). Only
// while the grip lies across the palm, as nearly every motion has it: when a pose points the weapon along the fingers they
// stay the motion's. (Her Musou holds it the other way round, the blade out of the little finger's side.) [[hook]] at 0x74CC8, as Dw3HuTaoGrip: the actor's (edi) local matrices made, its world ones not yet
void Dw3KafkaGrip(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace hutao_grip;
    if (!g_on || g_pack.sword.empty()) return;
    const uint32_t actor = ctx.edi, set = R32(actor + 0xBC), nodes = R32(set + 8);
    if ((!g_c6.empty() || !g_pin.empty()) && !dw3::KafkaUnit(R32(actor + 0xB8))) {   // an actor given to another unit meanwhile
        if (const auto it = g_c6.find(actor); it != g_c6.end()) C6End(it);
        if (const auto it = g_pin.find(actor); it != g_pin.end()) PinEnd(it);
    }
    if (G<uint8_t>(actor + 0xD2) != 0 || G<uint16_t>(set + 0x14) != 77 || !dw3::KafkaUnit(R32(actor + 0xB8))) return;
    auto local = [&](uint32_t n) { return nodes + 0xA0 * n + 0x50; };
    if (R32(nodes + 0xA0 * 32 + 0x98) != nodes + 0xA0 * 69) return;   // not her skeleton
    PinHand(actor, R32(actor + 0xB8));
    Sounds(ctx, R32(actor + 0xB8));
    if (!g_slams.empty()) SlamLands(ctx, R32(actor + 0xB8));
    if (C6Weapons(actor, R32(actor + 0xB8), nodes)) return;   // (those motions have the fists)
    // (the .INI's axes, as the fit has them: the game turns y and z round)
    auto turned = [](V v, double f) { return V{v.x * f, -v.y * f, -v.z * f}; };
    auto row = [&](uint32_t at, double f) { return turned({G<float>(at), G<float>(at + 4), G<float>(at + 8)}, f); };
    const double across = std::abs(Unit(row(local(32), 1)).y), c = std::clamp((across - 0.8) / 0.15, 0.0, 1.0), w = c * c * (3 - 2 * c);
    if (w <= 0) return;
    static constexpr uint32_t kFinger[6] = {20, 22, 24, 26, 28, 30};
    static constexpr V kFist[6] = {{-0.541, 0.479, -0.379}, {0, 0, -0.996}, {0, 0, -1.036}, {0, 0, -1.006}, {0, 0, -0.721}, {0, 0, -0.4}};
    for (int i = 0; i < 6; i++) {
        const uint32_t a = local(kFinger[i]);
        const M shut = Euler(kFist[i]);
        V r0 = row(a, 1) * (1 - w) + shut.r[0] * w, r1 = row(a + 0x10, -1) * (1 - w) + shut.r[1] * w;
        if (Len(Cross(r0, r1)) < 0.05) continue;
        r0 = Unit(r0), r1 = Unit(r1 - r0 * Dot(r0, r1));
        const V r[3] = {r0, r1, Cross(r0, r1)};
        for (int k = 0; k < 3; k++) {
            const V o = turned(r[k], k ? -1 : 1);
            const uint32_t at = a + 0x10 * k;
            G<float>(at) = float(o.x), G<float>(at + 4) = float(o.y), G<float>(at + 8) = float(o.z);
        }
    }
    static bool told = false;
    if (!told) told = true, LOGI("kafka: her fist closed on the hilt");
}

namespace dw3 {
// media\name_us.tm2 about to be converted: her cell for the served language into spare cell 333 (as HuTaoNameCell)
void KafkaNameCell(uint8_t* file, size_t size) {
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
uint32_t KafkaNameNumber(uint32_t n) { return g_name_on && n == kZhenJi ? kNameCell : n; }
bool KafkaNameActive() { return g_name_on; }
uint32_t KafkaUnitName(uint32_t unit, uint32_t n) {
    return g_on && n == kZhenJi && !g_pack.names.empty() && KafkaUnit(unit) ? kNameCell : n;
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
                g_name_orig = R32(kNameTable + 4 * kZhenJi);
                W32(kNameTable + 4 * kZhenJi, g_name_guest);
            }
        }
    } else if (!on) {
        if (g_name_orig && R32(kNameTable + 4 * kZhenJi) == g_name_guest) W32(kNameTable + 4 * kZhenJi, g_name_orig);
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
void KafkaPvTable(bool mine) { PvWrite(mine && !g_mirror); }   // around each pv.bns open (src/game/voices.cpp)
// a mirror match: player p's bank about to be read (0x1802F, src/game/wo2_nuwa.cpp Dw3Wo2MirrorVoice)
void KafkaMirrorVoice(int p) {
    if (g_on && g_mirror && g_pv_in) PvWrite(p == g_mirror_player);
}

// ---- her weapons on the menus: Zhen Ji's five flutes as the katana, by tier (as Hu Tao's staff, src/game/hutao.cpp, whose
// hooks at the pages' draws call these; the names are longer than a page's 16 letters, so its long-name packet draws them)
namespace {
constexpr uint32_t kWeaponNames = 0x641C00;
constexpr uint32_t kFluteIds[kWeaponPics] = {28, 29, 78, 119, 160};   // Iron, Steel, Moon, Dark Moon, Half Moon Flute
const char* const kKatanaNames[kWeaponPics] = {"Kafka's Sword (Common)", "Kafka's Sword (Uncommon)", "Kafka's Sword (Epic)",
                                               "Kafka's Sword (Legendary)", "Kafka's Sword (Mythic)"};
uint32_t g_flute_orig[kWeaponPics] = {}, g_katana_str = 0, g_pics = 0;
bool g_names_hers = false, g_grid_hers = false;   // the page / the weapon grid being drawn is hers

int Tier(uint32_t id) {
    for (uint32_t i = 0; i < kWeaponPics; i++)
        if (kFluteIds[i] == id) return int(i);
    return -1;
}
bool WearsHer(int p) {
    const uint32_t pl = kPlayers + kPlayerSize * uint32_t(p);
    return KafkaReady() && !g_pack.sword.empty() && G<uint8_t>(pl + 0x64) && R32(pl + 0x58) == kZhenJi && G<uint8_t>(pl + 0x76) == 2;
}
// the page of player p (-1: nobody's, as the Database) is hers; p not Zhen Ji: any player who wears her
bool Hers(int p) {
    if (p < 0) return false;
    const uint32_t pl = kPlayers + kPlayerSize * uint32_t(p & 1);
    return G<uint8_t>(pl + 0x64) && R32(pl + 0x58) == kZhenJi ? WearsHer(p & 1) : WearsHer(0) || WearsHer(1);
}
}  // namespace
// a page of player p about to be drawn: the five names in the game's table
void KafkaWeaponNames(int p) {
    g_names_hers = Hers(p);
    if (!g_katana_str) {
        if (!g_names_hers) return;
        g_katana_str = mem::AllocSystem(32 * kWeaponPics, 16);
        if (!g_katana_str) return;
        for (uint32_t i = 0; i < kWeaponPics; i++) {
            std::memcpy(::kernel::HostPtr(g_katana_str + 32 * i), kKatanaNames[i], std::strlen(kKatanaNames[i]) + 1);
            g_flute_orig[i] = R32(kWeaponNames + 4 * kFluteIds[i]);
        }
        LOGI("kafka: the flutes named Kafka's Sword on her pages");
    }
    for (uint32_t i = 0; i < kWeaponPics; i++) W32(kWeaponNames + 4 * kFluteIds[i], g_names_hers ? g_katana_str + 32 * i : g_flute_orig[i]);
}
void KafkaWeaponGrid(int p) { g_grid_hers = Hers(p); }
bool KafkaLongName(uint32_t text) { return g_katana_str && text >= g_katana_str && text < g_katana_str + 32 * kWeaponPics; }
// their pictures: entries after Hu Tao's in the weapon picture tables (src/game/xl_weapons.cpp)
uint32_t KafkaPictures() {
    if (!g_pack.ready || g_pack.pics.empty()) return 0;
    if (!g_pics) {
        g_pics = mem::AllocSystem(uint32_t(g_pack.pics.size()), 64);
        if (g_pics) std::memcpy(::kernel::HostPtr(g_pics), g_pack.pics.data(), g_pack.pics.size());
    }
    return g_pics ? kWeaponPics : 0;
}
uint32_t KafkaPictureFile(uint32_t k) { return g_pics + k % kWeaponPics * kWeaponPicBytes; }
int KafkaPictureHud(uint32_t id, int player) { return KafkaPictures() && WearsHer(player) ? Tier(id) : -1; }
int KafkaPictureShown(uint32_t id, uint32_t from) {   // (from: 0x89E00's return address)
    const int k = Tier(id);
    if (k < 0 || !KafkaPictures()) return -1;
    bool hers = false;
    if (from == 0x1E251 || from == 0x1E3FE || from == 0x1E5B9) hers = Hers(EquipPagePlayer());   // the Weapon page
    else if (from == 0x2DC3C || from == 0x7D85A) hers = g_names_hers;                            // the panel, the box
    else if (from == 0x24531) hers = g_grid_hers;                                                // the weapon grid
    else if (from == 0x7DC3E) hers = Hers(DropPicker());                                         // choose again
    return hers ? k : -1;
}

// the costume's files in (a battle's start, some present Zhen Ji in costume 2) or the stock ones back (its end)
void KafkaBattle(bool on) {
    if (!g_pack.ready || (on && !g_kafka_on)) return;
    if (on && g_on) KafkaBattle(false);   // a battle left without its end (soft reset): start clean
    if (on == g_on) return;
    if (on) {
        const Pack& p = g_pack;
        const uint32_t m1 = G<uint16_t>(kModelRow + 4), m2 = G<uint16_t>(kModelRow + 6), t1 = G<uint16_t>(kModelRow + 8),
                       t2 = G<uint16_t>(kModelRow + 0xA), alt = G<uint16_t>(kModelRow + 0x1C), ini = G<uint16_t>(kModelRow + 0x20),
                       fa = p.at_fa ? G<uint16_t>(kModelRow + 0x14) : 0u, bank = G<uint16_t>(kTypeRow + 6),
                       act = G<uint16_t>(kTypeRow + 8), atk = p.at_attack ? G<uint16_t>(kTypeRow + 0xA) : 0u;
        LOGI("kafka: model row: model %u / %u, texture %u / %u, alternate %u, skeleton %u", m1, m2, t1, t2, alt, ini);
        int mine = -1, other = -1;
        for (int i = 0; i < 2; i++) {
            const uint32_t pl = kPlayers + kPlayerSize * i;
            if (!G<uint8_t>(pl + 0x64) || R32(pl + 0x58) != kZhenJi) continue;
            (G<uint8_t>(pl + 0x76) == 2 ? mine : other) = i;
        }
        g_mirror = (mine >= 0 && other >= 0) || CpuMirrorForced(kZhenJi);
        g_mirror_player = g_mirror ? mine : -1;
        g_sword_logs = 0;
        if (!p.voice.empty()) {
            g_pv_bytes = p.voice;   // (whole sectors: the loader reads 0x50 past its size)
            g_pv_bytes.resize((p.voice.size() + 0x50 + 2047) / 2048 * 2048);
            g_pv_mine[0] = uint32_t(kPvSector), g_pv_mine[1] = uint32_t(p.voice.size());
            g_pv_in = true;
            KafkaPvTable(true);
        }
        auto n = [](const std::vector<uint8_t>& d) { return uint32_t(d.size()); };
        if (g_mirror) {
            // the second slot's attack records go with its action table (Dw3Wo2MirrorMoves takes both): the stock one, as is
            const uint32_t act_e = kFileTable + 16 * act, bank_e = kFileTable + 16 * bank;
            const bool mv = p.at_motion != 0;
            const uint32_t files[6] = {m1, m2 != m1 ? m2 : 0u, t1, fa, atk ? act : 0u, atk};
            const uint32_t at[6] = {p.at_model, p.at_model, p.at_tex, p.at_fa, mv ? p.at_action : R32(act_e), p.at_attack};
            const uint32_t size[6] = {n(p.model), n(p.model), n(p.tex), n(p.fa), mv ? n(p.action) : R32(act_e + 8), n(p.attack)};
            CostumeMirrorStart(kZhenJi, mine, files, at, size, 6, &g_pack.ini);
            if (atk) CostumeMirrorMotions(bank, mv ? p.at_motion : R32(bank_e), mv ? n(p.motion) : R32(bank_e + 8));
            LOGI("kafka: mirror match, player %d wears Kafka, player %d Zhen Ji", mine + 1, other + 1);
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
            NameSwap(true);   // (a mirror match: both are Zhen Ji by number, so the messages keep her name)
        }
    } else {
        for (const Swap& s : g_swaps) {
            for (int j = 0; j < 3; j++) W32(kFileTable + 16 * s.file + 4 * j, s.orig[j]);
            DropCopy(s.file);
        }
        g_swaps.clear();   // a mirror match's files: CostumeMirrorEnd
        KafkaPvTable(false);
        g_pv_in = false;
        {
            std::lock_guard<std::mutex> lock(g_cpu_lock);
            g_cpu_at = 0;
            g_cpu_bytes.clear();
        }
        g_c6.clear(), g_seen.clear();
        g_pin.clear();
        g_mirror = false;
        NameSwap(false);
    }
    g_on = on;
    LOGI("kafka: costume files %s", on ? "in" : "out");
}

// the battle's models loaded (Dw3XlTacticsSkeleton, 0x45F89): her skeleton over the copy read for type 30's list entry
void KafkaSkeleton(uint32_t entry, uint32_t ini) {
    if (!g_on || g_mirror || !ini) return;
    std::memcpy(::kernel::HostPtr(ini), g_pack.ini.data(), g_pack.ini.size());
    LOGI("kafka: Zhen Ji's skeleton read (list entry %u) -> the costume's own", entry);
}

// a texture bound for a draw (src/common/widescreen.cpp, on the render thread): her sheet or the katana's (HuTaoTexture)
bool KafkaTexture(uint32_t data, uint32_t format, uint32_t w, uint32_t h) {
    constexpr uint32_t kP8 = 0x0B, kAt = 0x10000;
    if (!g_on || format != kP8) return false;
    const std::vector<uint8_t>* t = w == 512 && h == 1024 ? &g_pack.tex : w == 256 && h == 512 ? &g_pack.sword_tex : nullptr;
    if (!t || t->size() < 0x100 + kAt + 64) return false;
    return !std::memcmp(::kernel::HostPtr(data + kAt), t->data() + 0x100 + kAt, 64);
}

// the officer-defeated line: its clip's table entry (src/game/xl_extend.cpp), its sectors, its message (as HuTao's)
bool KafkaClip(uint32_t clip, uint32_t word, uint32_t& out) {
    if (!g_on || g_mirror || g_pack.line.empty()) return false;
    if (clip != uint32_t(int32_t(G<int16_t>(kLineFirst + 2 * kZhenJi)) + 18 + 0xB46)) return false;
    out = word ? uint32_t(g_pack.line.size()) : kLineSector;
    return true;
}
size_t KafkaLineRead(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got) {
    if (!g_on || g_pack.line.empty() || !(EndsWith(xbox, "\\VOICE_US.BNS") || EndsWith(xbox, "\\VOICE_ADPCM.BNS"))) return got;
    return Serve(uint64_t(kLineSector) * 2048, g_pack.line, pos, buf, want, got);
}
void KafkaSprintf(uint32_t esp) {
    if (!g_on || g_mirror || g_pack.line_text.empty() || R32(0x2469D0) == 1) return;
    const uint32_t f = R32(esp + 8);
    if (f != 0x1D70D4 && f != 0x1D70E4 && f != 0x1D70F4 && f != 0x1D7104) return;
    const uint32_t name = R32(esp + 0xC), text = R32(esp + 0x10), ours = R32(kNameTable + 4 * kZhenJi);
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

// the archive read filter (src/game/xl_mode.cpp): her voice bank past pv.bns's end, her CPU clips past fv2.xwb's
size_t KafkaFilter(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got) {
    if (!g_on || !g_pv_in) return got;
    if (EndsWith(xbox, "\\PV.BNS")) return Serve(kPvSector * 2048, g_pv_bytes, pos, buf, want, got);
    if (EndsWith(xbox, "\\FV2.XWB")) {
        std::lock_guard<std::mutex> lock(g_cpu_lock);
        if (g_cpu_at) return Serve(g_cpu_at, g_cpu_bytes, pos, buf, want, got);
    }
    return got;
}
// fv2.xwb being loaded (Dw3Wo2NuWaCpuBank): every CPU Zhen Ji of the battle wears her, so her lines there are Kafka's
void KafkaCpuBank(X86Context& ctx) {
    if (!g_on || CpuCostumeKeepsVoice(kZhenJi) || g_pack.voice.empty()) return;
    std::lock_guard<std::mutex> lock(g_cpu_lock);
    if (const uint32_t per = CostumeCpuBank(ctx, kZhenJi, g_pack.voice, g_cpu_at, g_cpu_bytes))
        LOGI("kafka: the enemy Zhen Jis' %u lines are hers", per);
}
}  // namespace dw3
