// A costume for Ma Chao: costume value 2 from an add-on pack made by tools\mods\starrail. Nothing of it
// ships with the port: with the pack absent the stop doesn't exist.
// - Her height (hips at 101 where his motions write 117), her hands fitted to her staff (hutao_grip.h kGuinaifen), and the
//   reach her shorter arms take from the weapon given back.
// - Her staff for every weapon of his, 1st to 5th, with its names and pictures (GuinaifenWeapon, the menus' part).
// - Her moves (make_guinaifen_moveset.py): the True Musou ends with a firework bomb she throws (the Bomb part here): the pack's
//   own meshes, a blast that goes through a guard and the second half of her line.
// - The women's retreat and death scenes, her voice, the officer-defeated line, his seven quotes and her name, as Dong Bai's
//   (src/game/dongbai.cpp). Her clips are English in every Vocals setting.
// - Beside Ma Chao in his own outfit she takes the second model slot (the costume mirror, src/game/wo2_nuwa.cpp). Jiang Wei has
//   the same motion bank: hers keeps the stock clips and adds its own after them.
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
#include <unordered_map>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "game/cpu_costumes.h"
#include "game/hutao_grip.h"
#include "game/xl_bodyguards.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
uint32_t XlArchiveAppend(const std::vector<uint8_t>& data);   // src/game/xl_mode.cpp
uint32_t ServedPack();                                         // src/game/lang_german.cpp: 1 German, 2 French, 3 with 日本語, 4 a slot pack
uint32_t SlotPack();                                           // src/game/lang_korean.cpp: 1 Korean, 2-3 中文
bool SlotPackActive();
void CostumeMirrorStart(uint32_t type, int player, const uint32_t* files, const uint32_t* at, const uint32_t* size,
                        int n, const std::vector<uint8_t>* ini);   // src/game/wo2_nuwa.cpp
void CostumeMirrorMotions(uint32_t bank, uint32_t at, uint32_t size);
bool CostumeMirrorUnit(uint32_t unit);
uint32_t CostumeCpuBank(X86Context& ctx, uint32_t officer, const std::vector<uint8_t>& voice, uint64_t& at,
                        std::vector<uint8_t>& bytes);
uint32_t GuinaifenMesh(uint32_t i);   // src/game/xl_weapon_meshes.cpp: 0 / 1 the staff, 2 the bomb, 3-5 its burst (0: none)
int EquipPagePlayer();   // src/game/xl_equip_bg.cpp: the Equipment / Personal page's player
int DropPicker();        // src/game/xl_bg_drops.cpp: the player who picked the weapon up
void GuinaifenBattle(bool on);
}

namespace {
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kMaChao = 19, kUnitType = 21, kNodes = 77, kIniBytes = 3392;   // his officer (and model) type, his moves' type, his skeleton
constexpr uint32_t kAttackBytes = 3392, kActionBytes = 0x1000;
constexpr float kHisHips = 116.892f, kWomenHips = 111.0f;   // his hips; those the women's scene motions are written for
constexpr float kReach = 1.1f;                              // her arms are 24 units shorter than his
constexpr uint32_t kFileTable = 0x22F740, kCacheFlags = 0x371330;
constexpr uint32_t kRow = 0x21B140 + 0x120 * kMaChao;     // u16: +4 / +6 model, +8 / +A texture, +C action table 651, +E attack records 652, +14 face motion, +1C alternate, +20 .INI
constexpr uint32_t kTypeRow = 0x23C6B8 + 16 * kUnitType;  // u16: +6 motion bank 592 (shared: the stock clips stay first)
constexpr uint32_t kPvTable = 0x205D60 + 16 * kMaChao;    // sector, size in pv.bns
constexpr uint32_t kPvSector = 0x10000, kLineSector = 0x68000;   // past pv.bns, past voice_us.bns (Lu Ling Qi's second host: 0xF000, 0x60000)
constexpr uint32_t kPlayers = 0x4117B8, kPlayerSize = 0x78;      // +0x58 character, +0x64 present, +0x76 costume
constexpr uint32_t kPicBytes = 0x1E800, kFaceBytes = 0x40 + 0x40 * 0x50 + 0x400, kGameOverBytes = 0x46800;
constexpr uint32_t kNameCell = 329, kNameTable = 0x237568, kNameTableJp = 0x237968;   // her name's spare cell of name_us.tm2 (330-335: the other packs')
constexpr uint32_t kCellW = 128, kCellH = 24, kNameCells = 4;   // latin, jp, kr, zh
constexpr uint32_t kLineFirst = 0x1F3A08, kOfficerTexts = 0x597D00;   // the officer-defeated line
constexpr uint32_t kTextLangs = 6;                           // en, jp, kr, zh, de, fr
// an officer's quotes: clip s16 [kQuoteFirst + 2 * officer] + kind (0x174C0), the scene's kind, officer and text shown
constexpr uint32_t kQuotes = 7, kQuoteFirst = 0x1F37D0, kSceneQuote = 0x3C0561, kSceneOfficer = 0x3C08F4, kShown = 0x3C0568;
constexpr uint32_t kQuoteStep = 0x100;   // sectors from the officer-defeated line to a quote, and on
constexpr const char* kQuoteFile[kQuotes] = {"meet1", "meet2", "meet3", "retreat1", "retreat2", "retreat3", "death"};
constexpr uint32_t kTiers = 5, kWeaponPics = 4, kWeaponPicBytes = 0x40 + 192 * 128 + 1024;   // as linkdataUS 1266's
constexpr uint32_t kFifthInfo = 0x640000 + 0x1300 + 0x38 * kMaChao;   // .xlweap INFO5's record of his 5th weapon
constexpr uint32_t kMeshes = 6;

struct Pack {
    std::vector<uint8_t> model, tex, ini, fa, face, art, gameover, names, scenes, staff, staff_tex, pics, motion, action, attack;
    std::vector<uint8_t> voice, line, quote[kQuotes];
    std::string name_text, text[kTextLangs], quote_text[kQuotes][kTextLangs];
    uint32_t at_model = 0, at_tex = 0, at_ini = 0, at_fa = 0, at_motion = 0, at_action = 0, at_attack = 0;
    uint32_t rest[3] = {};   // the True Musou line's second half in voice: its way from the line, its size, the line's
    float hips = kHisHips, hand = 1;   // her hips' height; her hand of his
    bool ready = false;
} g_pack;
struct Swap {
    uint32_t file, at, size, orig[3];
};
bool g_enabled = true;   // settings.toml mod_guinaifen

// this battle's
bool g_on = false;
bool g_mirror = false;    // the type's slot is Ma Chao's, hers the second
bool g_moves_in = false;  // her own moves
bool g_name_on = false, g_pv_in = false, g_pv_written = false;
std::vector<Swap> g_swaps;
uint32_t g_name_orig = 0, g_pv_orig[2] = {}, g_pv_mine[2] = {};
std::vector<uint8_t> g_pv_bytes, g_cpu_bytes;
uint64_t g_cpu_at = 0;
std::mutex g_cpu_lock;   // fv1.xwb's clips past the file's end, from the loader hook to the battle's end
uint64_t g_cpu_weapons[2] = {};   // the meshes CPU Ma Chaos hold the staff for this battle, by number
int g_staff_logs = 0;
struct Eased { uint32_t clip = 0; float time = 0, from = 1; double along = 0, last_along = 0; hutao_grip::V aside, last_aside; bool on = false; };
std::unordered_map<uint32_t, Eased> g_eased;   // her staff's hold as a move eases into the next (StaffEase), by unit
uint32_t g_name_guest = 0, g_text_guest[kTextLangs] = {}, g_quote_guest[kQuotes][kTextLangs] = {}, g_last_guest[kTextLangs] = {};

struct Bomb {   // the True Musou's end, by unit
    int phase = 0, age = 0;        // 0 in her hand, 1 thrown, 2 the burst; frames of it
    float frame = -1;              // the motion's, last seen
    float from[3] = {}, to[3] = {}, face = 0;
};
std::map<uint32_t, Bomb> g_bombs;
uint32_t g_guest = 0;              // +0 the blast's attack record (32 bytes), +0x20 a place, +0x30 a turn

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
uint32_t GuestString(uint32_t& at, const std::string& s) {   // s in guest memory, made as first needed
    if (at || s.empty()) return at;
    at = mem::AllocSystem(uint32_t(s.size() + 16) & ~15u, 16);
    if (at) std::memcpy(::kernel::HostPtr(at), s.c_str(), s.size() + 1);
    return at;
}
// player p is there as Ma Chao: 1 in her costume, 0 in his own outfit, -1 not Ma Chao
int Worn(uint32_t p) {
    const uint32_t pl = kPlayers + kPlayerSize * p;
    if (!G<uint8_t>(pl + 0x64) || R32(pl + 0x58) != kMaChao) return -1;
    return g_pack.ready && G<uint8_t>(pl + 0x76) == 2;
}
// a battle unit (or a cutscene's actor) that is her
bool Hers(uint32_t unit) { return g_on && unit && G<uint8_t>(unit + 0x252) == kMaChao && (!g_mirror || dw3::CostumeMirrorUnit(unit)); }
// the officer-defeated line is a player's, found by the officer: hers unless a player is Ma Chao in his own outfit, or the
// CPU's copies alone wear her beside other ones
bool LineHers() {
    if (!g_on || g_pack.line.empty()) return false;
    const int a = Worn(0), b = Worn(1);
    return a != 0 && b != 0 && (a > 0 || b > 0 || !g_mirror);
}
// the scenes' Ma Chao (30 actors, +0x294 in use): 1 her, 0 himself, -1 none there
int SceneActor() {
    for (uint32_t i = 0; i < 30; i++)
        if (const uint32_t a = 0x3C0990 + 0x2A0 * i; G<uint8_t>(a + 0x294) && G<uint8_t>(a + 0x252) == kMaChao) return Hers(a);
    return -1;
}
// quote q of Ma Chao's is hers now: a scene's, or a Warrior bodyguard's last words (src/game/xl_warrior.cpp)
bool QuoteHers(uint32_t q) {
    if (!g_on || g_pack.quote[q].empty()) return false;
    if (!g_mirror) return true;
    if (const int a = SceneActor(); a >= 0) return a == 1;
    return dw3::xlbg::WarriorMode() && G<uint8_t>(kPlayers + 0x74) == 1 && G<uint8_t>(kPlayers + 0x75) == kMaChao && dw3::WarriorCostume(0) == 2;
}
// the text language served: 0 English, 1 日本語, 2 한국어, 3 中文, 4 Deutsch, 5 Français
int TextLang() {
    if (R32(0x2469D0) == 1) return dw3::SlotPackActive() ? (dw3::SlotPack() == 1 ? 2 : 3) : 1;
    const uint32_t p = dw3::ServedPack();
    return p == 1 ? 4 : p == 2 ? 5 : 0;
}

bool Adpcm(const std::vector<uint8_t>& w) { return Magic(w, "RIFF", 0x40) && w[0x14] == 0x69 && !std::memcmp(w.data() + 0x28, "data", 4); }
// "LQQT" / "LQTX", u32 voices (1), [u32 quotes], u32 text languages, texts x languages x {u16 size, text}
bool Texts(const std::vector<uint8_t>& t, const char* magic, uint32_t texts, size_t most, std::string (*out)[kTextLangs]) {
    const bool many = texts > 1;
    size_t at = many ? 16 : 12;
    bool ok = Magic(t, magic, at) && R32Of(t, 4) == 1 && (!many || R32Of(t, 8) == texts) && R32Of(t, many ? 12 : 8) == kTextLangs;
    for (uint32_t i = 0; ok && i < texts * kTextLangs; i++) {
        const size_t n = at + 2 <= t.size() ? t[at] | t[at + 1] << 8 : 0x10000;
        ok = n < most && at + 2 + n <= t.size();
        if (ok) out[i / kTextLangs][i % kTextLangs].assign(reinterpret_cast<const char*>(t.data()) + at + 2, n), at += 2 + n;
    }
    return ok;
}
void LoadStaff(const std::filesystem::path& b, const std::filesystem::path& pic) {
    Pack& p = g_pack;
    p.staff = Read(b / "guinaifen_weapons.bin"), p.staff_tex = Read(b / "guinaifen_weapons.xft");
    uint64_t at = (kMeshes + 4) / 4 * 16;
    bool ok = R32Of(p.staff, 0) == kMeshes && Magic(p.staff_tex, "XFTX", 0x100 + 0x10000 + 64);
    for (uint32_t i = 0; ok && i < kMeshes; i++) {
        ok = at + 4 <= p.staff.size() && !std::memcmp(p.staff.data() + at, "XKMD", 4);
        at += R32Of(p.staff, 4 + 4 * i);
    }
    if (!ok || at > p.staff.size()) {
        LOGW("guinaifen: battle\\guinaifen_weapons.bin / .xft not as expected, Ma Chao's spears kept");
        p.staff.clear();
    }
    p.pics = Read(pic / "guinaifen_pics.bin");
    ok = p.pics.size() == kWeaponPics * kWeaponPicBytes && !p.staff.empty();
    for (uint32_t i = 0; ok && i < kWeaponPics; i++) ok = !std::memcmp(p.pics.data() + i * kWeaponPicBytes, "TIM2", 4);
    if (!ok) {
        if (!p.pics.empty()) LOGW("guinaifen: portrait\\guinaifen_pics.bin not as expected, the spears' pictures kept");
        p.pics.clear();
    }
}
void LoadMoves(const std::filesystem::path& b) {   // all or none: the table's rows name clips past the stock bank's end
    Pack& p = g_pack;
    p.motion = Read(b / "guinaifen_motion.bin"), p.action = Read(b / "guinaifen_action.bin"), p.attack = Read(b / "guinaifen_attack.bin");
    if (p.attack.size() == kAttackBytes && p.action.size() == kActionBytes && p.motion.size() >= 0x1000) {
        p.at_motion = dw3::XlArchiveAppend(p.motion), p.at_action = dw3::XlArchiveAppend(p.action), p.at_attack = dw3::XlArchiveAppend(p.attack);
        return;
    }
    LOGW("guinaifen: battle\\guinaifen_motion.bin / _action.bin / _attack.bin not as expected, Ma Chao's moves kept");
    p.motion.clear(), p.action.clear(), p.attack.clear();
}
void LoadVoices(const std::filesystem::path& dir) {
    Pack& p = g_pack;
    const std::filesystem::path v = dir / "voices", b = dir / "battle";
    p.voice = Read(v / "pv19_guinaifen.wbnd"), p.line = Read(v / "officer_line.wav");
    if (!p.voice.empty() && !Wbnd10(p.voice)) {
        LOGW("guinaifen: voices\\pv19_guinaifen.wbnd not a 10-entry WBND, not used");
        p.voice.clear();
    }
    if (!p.voice.empty()) {   // data past the last entry's: the True Musou line's second half (entry 5's)
        uint32_t end = 0;
        for (uint32_t i = 0; i < 10; i++) end = std::max(end, R32Of(p.voice, 0x50 + 20 * i + 4) + R32Of(p.voice, 0x50 + 20 * i + 8));
        const uint32_t size = uint32_t(p.voice.size()) - 0x50 - 200 - end;
        if (size >= 36) p.rest[0] = end - R32Of(p.voice, 0x50 + 20 * 5 + 4), p.rest[1] = size / 36 * 36, p.rest[2] = R32Of(p.voice, 0x50 + 20 * 5 + 8);
    }
    if (!p.line.empty() && !Adpcm(p.line)) {
        LOGW("guinaifen: voices\\officer_line.wav not an Xbox ADPCM clip, not used");
        p.line.clear();
    }
    if (!Texts(Read(b / "guinaifen_officer.bin"), "LQTX", 1, 120, &p.text)) {
        LOGW("guinaifen: battle\\guinaifen_officer.bin not as expected, the officer line kept");
        p.line.clear();   // (heard only with its words)
    }
    const bool words = Texts(Read(b / "guinaifen_quotes.bin"), "LQQT", kQuotes, 240, p.quote_text);
    if (!words) LOGW("guinaifen: battle\\guinaifen_quotes.bin not as expected, her quotes not used");
    for (uint32_t q = 0; q < kQuotes; q++) {
        std::vector<uint8_t>& w = p.quote[q];
        w = Read(v / (std::string("quote_") + kQuoteFile[q] + ".wav"));
        if (!w.empty() && (!Adpcm(w) || w.size() > kQuoteStep * 2048)) LOGW("guinaifen: voices\\quote_%s.wav not an Xbox ADPCM clip, not used", kQuoteFile[q]), w.clear();
        if (!words || p.quote_text[q][0].empty()) w.clear();
    }
}
void LoadRest(const std::filesystem::path& dir) {   // the scenes' motions, her name
    Pack& p = g_pack;
    // "HTSC", u32 clips, {u32 row, u32 bytes} each, the clips (make_hutao_scenes.py)
    p.scenes = Read(dir / "battle" / "guinaifen_scenes.bin");
    size_t end = 8 + 8 * 2;
    for (uint32_t i = 0; i < 2; i++) end = ((end + 15) & ~size_t(15)) + R32Of(p.scenes, 12 + 8 * i);
    if (!Magic(p.scenes, "HTSC", 40) || R32Of(p.scenes, 4) != 2 || end != p.scenes.size()) {
        if (!p.scenes.empty()) LOGW("guinaifen: battle\\guinaifen_scenes.bin not as expected, not used");
        p.scenes.clear();
    }
    const std::vector<uint8_t> n = Read(dir / "portrait" / "guinaifen_names.bin");
    const size_t cells = size_t(kNameCells) * kCellW * kCellH;
    if (Magic(n, "ZLNM", 17 + cells) && R32Of(n, 4) == kNameCells && R32Of(n, 8) == kCellW && R32Of(n, 12) == kCellH &&
        n.size() >= 17 + cells + n[16 + cells]) {
        p.names.assign(n.begin() + 16, n.begin() + 16 + cells);
        p.name_text.assign(reinterpret_cast<const char*>(n.data()) + 17 + cells, n[16 + cells]);
    } else if (!n.empty()) {
        LOGW("guinaifen: portrait\\guinaifen_names.bin not as expected, the officer's name kept");
    }
}
}  // namespace

namespace dw3 {

// image loaded (XlLoaded): <exe dir>\mods\guinaifen, its battle files past the archive's end
void GuinaifenLoad() {
    const std::filesystem::path dir = app::ExeDir() / "mods" / "guinaifen", b = dir / "battle", q = dir / "portrait";
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) return;   // no pack: no stop, no log noise
    Pack& p = g_pack;
    p.model = Read(b / "guinaifen.xkm"), p.tex = Read(b / "guinaifen.xft"), p.ini = Read(b / "guinaifen.ini"), p.fa = Read(b / "guinaifen.fa");
    p.face = Read(q / "guinaifen_face.tim2"), p.art = Read(q / "guinaifen_art.bin"), p.gameover = Read(q / "guinaifen_gameover.bin");
    if (!Magic(p.model, "XKMD", 0x100) || !Magic(p.tex, "XFTX", 0x100) || p.ini.size() != kIniBytes || !Magic(p.face, "TIM2", kFaceBytes) ||
        !Magic(p.art, "TIM2", kPicBytes)) {
        LOGW("guinaifen: %s incomplete (model, texture, skeleton, face or key art missing), no Guinaifen costume", dir.string().c_str());
        return;
    }
    if (!Magic(p.gameover, "TIM2", kGameOverBytes)) p.gameover.clear();   // none: Ma Chao's own
    auto place = [&](uint32_t node, uint32_t axis) {   // of a node, from the skeleton file
        float v = 0;
        std::memcpy(&v, p.ini.data() + 4 + 8 * kNodes + 36 * node + 24 + 4 * axis, 4);
        return std::fabs(v);
    };
    if (const float h = place(0, 1); h > 40 && h < 200) p.hips = h;
    if (const float h = place(69, 0); h > 3 && h < 15) p.hand = h / float(hutao_grip::kMaChaoHand);
    p.at_model = XlArchiveAppend(p.model), p.at_tex = XlArchiveAppend(p.tex), p.at_ini = XlArchiveAppend(p.ini);
    if (!p.fa.empty()) p.at_fa = XlArchiveAppend(p.fa);
    LoadStaff(b, q), LoadMoves(b), LoadVoices(dir), LoadRest(dir);
    p.ready = true;
    uint32_t quotes = 0;
    for (const auto& w : p.quote) quotes += !w.empty();
    LOGI("guinaifen: pack loaded (hips %.1f, hand %.2f of his, staff %s, pictures %s, moves %s, name %s, voice %s, its second half %s, officer line %s, "
         "quotes %u of %u, scenes %s)", p.hips, p.hand, p.staff.empty() ? "his" : "own", p.pics.empty() ? "his" : "own", p.at_motion ? "own" : "his",
         p.names.empty() ? "his" : "own", p.voice.empty() ? "his" : "own", p.rest[1] ? "yes" : "no", p.line.empty() ? "his" : "own", quotes, kQuotes,
         p.scenes.empty() ? "none" : "own");
}

// the Mods screen's switch (settings.toml mod_guinaifen, on by default): off = no stop, nothing swapped
bool& GuinaifenOn() { return g_enabled; }
bool GuinaifenInstalled() { return g_pack.ready; }
bool GuinaifenReady() { return g_pack.ready && g_enabled; }
const uint8_t* GuinaifenArt() { return GuinaifenReady() ? g_pack.art.data() : nullptr; }
const uint8_t* GuinaifenFace() { return GuinaifenReady() ? g_pack.face.data() : nullptr; }
const uint8_t* GuinaifenGameOver() { return GuinaifenReady() && !g_pack.gameover.empty() ? g_pack.gameover.data() : nullptr; }

// media\name_us.tm2 about to be converted: her cell for the served language into spare cell 329 (as HuTaoNameCell)
void GuinaifenNameCell(uint8_t* file, size_t size) {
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
bool GuinaifenNameActive() { return g_name_on; }
uint32_t GuinaifenNameNumber(uint32_t n) { return g_name_on && n == kMaChao ? kNameCell : n; }
uint32_t GuinaifenUnitName(uint32_t unit, uint32_t n) { return n == kMaChao && !g_pack.names.empty() && Hers(unit) ? kNameCell : n; }

namespace {
void NameSwap(bool on) {   // the name pictures (all languages) and the messages' name (the English table)
    if (on && !g_pack.names.empty()) {
        g_name_on = true;
        const uint32_t at = kNameTable + 4 * kMaChao;
        if (!g_name_orig && ServedPack() < 3 && GuestString(g_name_guest, g_pack.name_text)) g_name_orig = R32(at), W32(at, g_name_guest);
    } else if (!on) {
        if (g_name_orig && R32(kNameTable + 4 * kMaChao) == g_name_guest) W32(kNameTable + 4 * kMaChao, g_name_orig);
        g_name_orig = 0;
        g_name_on = false;
    }
}
// her bank's entry in the player voice table in (mine) or the value it replaced back
void PvWrite(bool mine) {
    if (mine && g_pv_in && !g_pv_written) {
        g_pv_orig[0] = R32(kPvTable), g_pv_orig[1] = R32(kPvTable + 4);
        W32(kPvTable, g_pv_mine[0]), W32(kPvTable + 4, g_pv_mine[1]);
        g_pv_written = true;
    } else if (!mine && g_pv_written) {
        if (R32(kPvTable) == g_pv_mine[0] && R32(kPvTable + 4) == g_pv_mine[1]) W32(kPvTable, g_pv_orig[0]), W32(kPvTable + 4, g_pv_orig[1]);
        g_pv_written = false;
    }
}
}  // namespace
void GuinaifenPvTable(bool mine) { PvWrite(mine && g_on && !g_mirror); }   // around each pv.bns open (src/game/voices.cpp)
// player p's bank about to be read (0x1802F, src/game/wo2_nuwa.cpp Dw3Wo2MirrorVoice), its officer c: hers for who wears her
void GuinaifenMirrorVoice(uint32_t c, int p) {
    if (c == kMaChao && g_on && g_pv_in) PvWrite(Worn(uint32_t(p)) == 1);
}

// her files in (a battle's start, somebody present wears her) or the stock ones back (its end)
void GuinaifenBattle(bool on) {
    if (!g_pack.ready || (on && !g_enabled)) return;
    if (on && g_on) GuinaifenBattle(false);   // a battle left without its end (soft reset): start clean
    if (on == g_on) return;
    g_bombs.clear();
    if (on) {
        const Pack& p = g_pack;
        const uint32_t m1 = G<uint16_t>(kRow + 4), m2 = G<uint16_t>(kRow + 6), t1 = G<uint16_t>(kRow + 8), t2 = G<uint16_t>(kRow + 0xA),
                       alt = G<uint16_t>(kRow + 0x1C), ini = G<uint16_t>(kRow + 0x20), fa = p.at_fa ? G<uint16_t>(kRow + 0x14) : 0u,
                       bank = G<uint16_t>(kTypeRow + 6), act = G<uint16_t>(kRow + 0xC), atk = G<uint16_t>(kRow + 0xE);   // (his type's tables, 593 / 594, are the other spear officers')
        LOGI("guinaifen: Ma Chao's model row: model %u / %u, texture %u / %u, alternate %u, skeleton %u, face %u", m1, m2, t1, t2, alt, ini, fa);
        int mine = -1, other = -1;
        for (int i = 0; i < 2; i++)
            if (const int w = Worn(uint32_t(i)); w >= 0) (w ? mine : other) = i;
        g_mirror = (mine >= 0 && other >= 0) || CpuMirrorForced(kMaChao);
        const bool moves = g_moves_in = p.at_motion && CpuModelMoves(kMaChao, mine >= 0, true);
        g_staff_logs = 0, g_cpu_weapons[0] = g_cpu_weapons[1] = 0, g_eased.clear();
        auto n = [](const std::vector<uint8_t>& d) { return uint32_t(d.size()); };
        g_swaps.clear();
        if (g_mirror) {
            const uint32_t files[6] = {m1, m2 != m1 ? m2 : 0u, t1, fa, moves ? act : 0u, moves ? atk : 0u};
            const uint32_t at[6] = {p.at_model, p.at_model, p.at_tex, p.at_fa, p.at_action, p.at_attack};
            const uint32_t size[6] = {n(p.model), n(p.model), n(p.tex), n(p.fa), n(p.action), n(p.attack)};
            CostumeMirrorStart(kMaChao, mine, files, at, size, 6, &g_pack.ini);
            if (moves) CostumeMirrorMotions(bank, p.at_motion, n(p.motion));
        } else {
            auto add = [&](uint32_t file, uint32_t at, const std::vector<uint8_t>& d) {
                if (!file || file >= 0x1000 || !at) return;
                for (const Swap& s : g_swaps)
                    if (s.file == file) return;
                Swap s{file, at, n(d), {}};
                for (int j = 0; j < 3; j++) s.orig[j] = R32(kFileTable + 16 * file + 4 * j);
                g_swaps.push_back(s);
            };
            add(m1, p.at_model, p.model), add(m2, p.at_model, p.model), add(t1, p.at_tex, p.tex), add(t2, p.at_tex, p.tex), add(alt, p.at_tex, p.tex);
            add(ini, p.at_ini, p.ini), add(fa, p.at_fa, p.fa);
            if (moves) add(bank, p.at_motion, p.motion), add(act, p.at_action, p.action), add(atk, p.at_attack, p.attack);
            for (const Swap& s : g_swaps) {
                const uint32_t e = kFileTable + 16 * s.file;
                W32(e, s.at), W32(e + 4, (s.size + 2047) / 2048), W32(e + 8, s.size);
                DropCopy(s.file);
            }
        }
        g_on = true;
        if (!p.voice.empty()) {
            g_pv_bytes = p.voice;   // (whole sectors: the loader reads 0x50 past its size)
            g_pv_bytes.resize((p.voice.size() + 0x50 + 2047) / 2048 * 2048);
            g_pv_mine[0] = kPvSector, g_pv_mine[1] = n(p.voice);
            g_pv_in = true;
            PvWrite(!g_mirror);
        }
        if (!g_mirror) NameSwap(true);
        LOGI("guinaifen: in %s, player %d wears her, player %d is Ma Chao; %s moves (files %u / %u / %u)", g_mirror ? "the second model slot" : "the type's slot",
             mine + 1, other + 1, moves ? "her own" : "Ma Chao's", bank, act, atk);
    } else {
        for (const Swap& s : g_swaps) {
            for (int j = 0; j < 3; j++) W32(kFileTable + 16 * s.file + 4 * j, s.orig[j]);
            DropCopy(s.file);
        }
        g_swaps.clear();   // (a mirror match's files: CostumeMirrorEnd, xl_costume_select.cpp's battle end)
        PvWrite(false);
        g_pv_in = false;
        {
            std::lock_guard<std::mutex> lock(g_cpu_lock);
            g_cpu_at = 0;
            g_cpu_bytes.clear();
        }
        g_mirror = g_moves_in = false;
        NameSwap(false);
        g_on = false;
        LOGI("guinaifen: Ma Chao's own files back");
    }
}
// one of Ma Chao's files while hers are in its place: the stock entry of the file table (sector, sectors, size), false it is his
// own now. For an NPC with his moves (src/game/mods.cpp), who doesn't get hers
bool GuinaifenStockFile(uint32_t file, uint32_t entry[3]) {
    for (const Swap& s : g_swaps)
        if (s.file == file) {
            std::copy(std::begin(s.orig), std::end(s.orig), entry);
            return true;
        }
    return false;
}

// the battle's models loaded (Dw3XlTacticsSkeleton, 0x45F89): her skeleton over the copy read for the type's list entry
// (the second slot's: CostumeMirrorSkeleton)
void GuinaifenSkeleton(uint32_t entry, uint32_t ini) {
    if (!g_on || g_mirror || !ini || entry == CostumeMirrorEntry()) return;
    std::memcpy(::kernel::HostPtr(ini), g_pack.ini.data(), g_pack.ini.size());
    LOGI("guinaifen: Ma Chao's skeleton read (list entry %u) -> the costume's own", entry);
}

// a texture bound for a draw (src/common/widescreen.cpp, on the render thread): her sheet or the staff's, told by 64 bytes of
// its picture (0x100 into the XFTX), where that is no flat patch
bool GuinaifenTexture(uint32_t data, uint32_t format, uint32_t w, uint32_t h) {
    constexpr uint32_t kP8 = 0x0B, kAt[2] = {0xB4000, 0x60000};
    if (!g_on || format != kP8 || w != 1024 || h != 1024) return false;
    const std::vector<uint8_t>* t[2] = {&g_pack.tex, &g_pack.staff_tex};
    for (int i = 0; i < 2; i++)
        if (t[i]->size() >= 0x100 + kAt[i] + 64 && !std::memcmp(::kernel::HostPtr(data + kAt[i]), t[i]->data() + 0x100 + kAt[i], 64)) return true;
    return false;
}

// ---- her quotes ----
// a scene paragraph's text just set (0x601A5, src/game/ziluan.cpp); caller: where 0x60140 returns to, 0x6028C for a quote.
// (The lips go by the text the game has, which it keeps in hand)
void GuinaifenSceneText(uint32_t caller) {
    const uint32_t q = G<uint8_t>(kSceneQuote);
    if (caller != 0x6028C || q >= kQuotes || G<uint8_t>(kSceneOfficer) != kMaChao || !QuoteHers(q)) return;
    const int lang = TextLang();
    const std::string& s = g_pack.quote_text[q][lang];
    if (const uint32_t g = GuestString(g_quote_guest[q][lang], s.empty() ? g_pack.quote_text[q][0] : s)) W32(kShown, g);
    LOGI("guinaifen: scene quote %s: hers (text language %d)", kQuoteFile[q], lang);
}
// a Warrior bodyguard's last words with officer c's death quote (a message: no newline): hers, or 0
uint32_t GuinaifenLastWords(uint32_t c) {
    if (c != kMaChao || !QuoteHers(kQuotes - 1)) return 0;
    const int lang = TextLang();
    std::string s = g_pack.quote_text[kQuotes - 1][lang];
    if (s.empty()) s = g_pack.quote_text[kQuotes - 1][0];
    while (!s.empty() && s.back() == '\n') s.pop_back();
    return GuestString(g_last_guest[lang], s);
}

// the officer-defeated line and the quotes: a clip's table entry (src/game/xl_extend.cpp), the sectors, the message
bool GuinaifenClip(uint32_t clip, uint32_t word, uint32_t& out) {
    const uint32_t q = clip - uint32_t(int32_t(G<int16_t>(kQuoteFirst + 2 * kMaChao)));
    if (g_on && q < kQuotes && QuoteHers(q)) {
        out = word ? uint32_t(g_pack.quote[q].size()) : kLineSector + kQuoteStep * (1 + q);
        return true;
    }
    if (!g_on || clip != uint32_t(int32_t(G<int16_t>(kLineFirst + 2 * kMaChao)) + 18 + 0xB46) || !LineHers()) return false;
    out = word ? uint32_t(g_pack.line.size()) : kLineSector;
    return true;
}
size_t GuinaifenLineRead(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got) {
    if (!g_on || (!EndsWith(xbox, "\\VOICE_US.BNS") && !EndsWith(xbox, "\\VOICE_ADPCM.BNS"))) return got;
    if (!g_pack.line.empty()) got = Serve(uint64_t(kLineSector) * 2048, g_pack.line, pos, buf, want, got);
    for (uint32_t q = 0; q < kQuotes; q++)
        got = Serve(uint64_t(kLineSector + kQuoteStep * (1 + q)) * 2048, g_pack.quote[q], pos, buf, want, got);
    return got;
}
// sprintf (0x14F517) with a message's format ("<name> \"<line>\"", as KafkaSprintf): the words of the clip that is heard
void GuinaifenSprintf(uint32_t esp) {
    if (!LineHers()) return;
    const uint32_t f = R32(esp + 8);
    if (f != 0x1D70D4 && f != 0x1D70E4 && f != 0x1D70F4 && f != 0x1D7104) return;
    const uint32_t name = R32(esp + 0xC), text = R32(esp + 0x10), ours = R32((R32(0x2469D0) == 1 ? kNameTableJp : kNameTable) + 4 * kMaChao);
    if (!name || !text || !ours) return;
    if (name != ours && std::strncmp(static_cast<const char*>(::kernel::HostPtr(name)), static_cast<const char*>(::kernel::HostPtr(ours)), 64)) return;
    bool line = false;
    for (uint32_t k = 0; k < 80 * 25 && !line; k++) line = (k % 25 == 6 || k % 25 == 18) && R32(kOfficerTexts + 4 * k) == text;
    if (!line) return;
    const int lang = TextLang();
    const uint32_t g = GuestString(g_text_guest[lang], g_pack.text[lang].empty() ? g_pack.text[0] : g_pack.text[lang]);
    if (!g) return;
    W32(esp + 0x10, g);
    if (R32(0x2469D0) != 1 && GuestString(g_name_guest, g_pack.name_text)) W32(esp + 0xC, g_name_guest);   // (beside a Ma Chao too)
    static int told = 0;
    if (told++ < 4) LOGI("guinaifen: officer-defeated message: hers (text language %d)", lang);
}

// the archive read filter (src/game/xl_mode.cpp): her voice bank past pv.bns's end, her CPU clips past fv1.xwb's
size_t GuinaifenFilter(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got) {
    if (!g_on || !g_pv_in) return got;
    if (EndsWith(xbox, "\\PV.BNS")) return Serve(uint64_t(kPvSector) * 2048, g_pv_bytes, pos, buf, want, got);
    if (EndsWith(xbox, "\\FV1.XWB")) {
        std::lock_guard<std::mutex> lock(g_cpu_lock);
        if (g_cpu_at) return Serve(g_cpu_at, g_cpu_bytes, pos, buf, want, got);
    }
    return got;
}
// fv1.xwb being loaded (Dw3Wo2NuWaCpuBank): Ma Chao's CPU lines are hers; a unit that isn't her says his (CpuVoiceShout)
void GuinaifenCpuBank(X86Context& ctx) {
    if (!g_on || g_pack.voice.empty()) return;
    std::lock_guard<std::mutex> lock(g_cpu_lock);
    if (const uint32_t per = CostumeCpuBank(ctx, kMaChao, g_pack.voice, g_cpu_at, g_cpu_bytes)) LOGI("guinaifen: Ma Chao's %u CPU lines are hers", per);
}
// whose lines a unit has from that bank: 1 hers, 0 his own, -1 not Ma Chao, or no costume of his in this battle
int GuinaifenShout(uint32_t unit) {
    if (!g_on || g_pack.voice.empty() || !unit || G<uint8_t>(unit + 0x252) != kMaChao) return -1;
    return Hers(unit);
}

// ---- her staff ----
bool GuinaifenStaff(const std::vector<uint8_t>*& pack, const std::vector<uint8_t>*& tex) {   // (src/game/xl_weapon_meshes.cpp, once as the game starts)
    if (!g_pack.ready || g_pack.staff.empty()) return false;
    pack = &g_pack.staff, tex = &g_pack.staff_tex;
    return true;
}
// a weapon mesh about to be looked up (as RaidenWeapon): the staff for any of his five (meshes 6, 7, 81 for the 3rd and the
// 4th, 0x73 the 5th's). unit 0 (an event command): only the meshes nobody else has (81 is another officer's too)
bool GuinaifenWeapon(uint32_t unit, uint32_t info, int mesh) {
    if (!g_on || g_pack.staff.empty() || (unit && G<uint8_t>(unit + 0x252) != kMaChao)) return false;
    const bool own = mesh == 6 || mesh == 7 || (mesh == 81 && unit) || mesh == 0x60 + int(kMaChao) || info == kFifthInfo;
    // a CPU Ma Chao in her costume by the Mods window's choice: the staff for any weapon, or his own (RaidenWeapon)
    const bool any = unit && mesh >= 0 && mesh < 0x57 && (info || (g_cpu_weapons[mesh >> 6] >> (mesh & 63) & 1));
    const int cpu = own || any ? CpuModelWeapon(kMaChao, unit) : -1;
    if (cpu == 0 || (cpu < 0 && !own)) return false;
    if (cpu > 0 && info && any) g_cpu_weapons[mesh >> 6] |= 1ull << (mesh & 63);
    if (g_mirror && (!unit || !CostumeMirrorUnit(unit))) return false;
    if (g_staff_logs++ < 12) LOGI("guinaifen: unit %08X mesh %d -> her staff", unit, mesh);
    return true;
}

// ... on the menus, as Ziluan's swords (src/game/hutao.cpp's hooks at the pages' draws call these; its long-name packet draws
// the names, longer than a page's 16 letters)
namespace {
constexpr uint32_t kWeaponNames = 0x641C00;
constexpr uint32_t kIds[kTiers] = {6, 7, 67, 108, 149};   // Ma Chao's 1st to 5th weapons
constexpr int kPicOf[kTiers] = {0, 1, 2, 2, 3};
const char* const kStaffNames[kTiers] = {"Standing Ovation", "Skill Showcase", "Blazing Welcome", "Watch This Showstopper", "PatrAeon Benefits"};
uint32_t g_id_orig[kTiers] = {}, g_staff_str = 0, g_pics = 0;
bool g_names_hers = false, g_grid_hers = false;   // the page / the weapon grid being drawn is hers

int Picture(uint32_t id) {
    for (uint32_t i = 0; i < kTiers; i++)
        if (kIds[i] == id) return kPicOf[i];
    return -1;
}
bool WearsHer(int p) { return GuinaifenReady() && !g_pack.staff.empty() && Worn(uint32_t(p)) == 1; }
// the page of player p (-1: nobody's, as the Database) is hers; p not Ma Chao: any player who wears her
bool PageHers(int p) { return p >= 0 && (Worn(uint32_t(p & 1)) >= 0 ? WearsHer(p & 1) : WearsHer(0) || WearsHer(1)); }
}  // namespace
// a page of player p about to be drawn: the five names in the game's table
void GuinaifenWeaponNames(int p) {
    g_names_hers = PageHers(p);
    if (!g_staff_str) {
        if (!g_names_hers) return;
        g_staff_str = mem::AllocSystem(32 * kTiers, 16);
        if (!g_staff_str) return;
        for (uint32_t i = 0; i < kTiers; i++) {
            std::memcpy(::kernel::HostPtr(g_staff_str + 32 * i), kStaffNames[i], std::strlen(kStaffNames[i]) + 1);
            g_id_orig[i] = R32(kWeaponNames + 4 * kIds[i]);
        }
        LOGI("guinaifen: Ma Chao's spears named hers on her pages");
    }
    for (uint32_t i = 0; i < kTiers; i++) W32(kWeaponNames + 4 * kIds[i], g_names_hers ? g_staff_str + 32 * i : g_id_orig[i]);
}
void GuinaifenWeaponGrid(int p) { g_grid_hers = PageHers(p); }
bool GuinaifenLongName(uint32_t text) { return g_staff_str && text >= g_staff_str && text < g_staff_str + 32 * kTiers; }
// their pictures: entries after Ziluan's in the weapon picture tables (src/game/xl_weapons.cpp)
uint32_t GuinaifenPictures() {
    if (!g_pack.ready || g_pack.pics.empty()) return 0;
    if (!g_pics) {
        g_pics = mem::AllocSystem(uint32_t(g_pack.pics.size()), 64);
        if (g_pics) std::memcpy(::kernel::HostPtr(g_pics), g_pack.pics.data(), g_pack.pics.size());
    }
    return g_pics ? kWeaponPics : 0;
}
uint32_t GuinaifenPictureFile(uint32_t k) { return g_pics + k % kWeaponPics * kWeaponPicBytes; }
int GuinaifenPictureHud(uint32_t id, int player) { return GuinaifenPictures() && WearsHer(player) ? Picture(id) : -1; }
int GuinaifenPictureShown(uint32_t id, uint32_t from) {   // (from: 0x89E00's return address)
    const int k = Picture(id);
    if (k < 0 || !GuinaifenPictures()) return -1;
    bool hers = false;
    if (from == 0x1E251 || from == 0x1E3FE || from == 0x1E5B9) hers = PageHers(EquipPagePlayer());   // the Weapon page
    else if (from == 0x2DC3C || from == 0x7D85A) hers = g_names_hers;                                // the panel, the box
    else if (from == 0x24531) hers = g_grid_hers;                                                    // the weapon grid
    else if (from == 0x7DC3E) hers = PageHers(DropPicker());                                         // choose again
    return hers ? k : -1;
}
}  // namespace dw3

// Her height. [[hook]] at 0x74C79, a node's local matrix (ebp) just made from its motion, for every battle unit and cutscene
// actor (edi; +0xB8 its unit, +0xBC its nodes, +0xC8 its place; esi the node), as Dw3DongBaiHips: node 0's height, which the
// motions write for his hips, is made hers, but not on a horse, where node 0 hangs from the saddle. The women's retreat and
// death motions (the stage's event bank, set 0x27, rows 0x55-0x59) are written for hips at 111
void Dw3GuinaifenHips(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_on) return;
    const uint32_t actor = ctx.edi, node = ctx.esi;
    if (node != R32(R32(actor + 0xBC) + 8) || G<uint8_t>(actor + 0xD2) != 0) return;
    const uint32_t unit = R32(actor + 0xB8);
    if (!Hers(unit) || R32(node + 0x98) != R32(actor + 0xC8) + 0x40) return;
    const uint32_t row = G<uint16_t>(unit + 0x3C);
    const bool scene = G<uint8_t>(unit + 0x19E) == 0x27 && row >= 0x55 && row <= 0x59;
    G<float>(ctx.ebp + 0x34) *= g_pack.hips / (scene ? kWomenHips : kHisHips);
    static bool told = false;
    if (!told) told = true, LOGI("guinaifen: her own height, hips at %.1f for his %.1f", g_pack.hips, kHisHips);
}

// One move easing into the next (a motion's time below 0, 0x97FE0): the game eases the staff's turn and its place in the hand
// each by itself. Ma Chao holds his spear near the grip's own place; her moves hold the staff 47 to 115 along it, and half way
// between two such holds its place is off its own line: it floated beside her hand, the more when a move was cut short (X, 1 Jan
// 2027). Here how far along it she holds it is eased, and its place follows from its turn. s: the staff as the game has it
// (hutao_grip.h's axes)
static void StaffEase(uint32_t unit, uint32_t actor, uint32_t node, hutao_grip::M& s) {
    using namespace hutao_grip;
    auto line = [&](uint32_t at) {   // the staff's line for the turn at `at` (about x, y, z), as the game makes the matrix (0x38770)
        const double y = G<float>(at + 4), z = G<float>(at + 8);
        return V{std::cos(y) * std::cos(z), -std::cos(y) * std::sin(z), std::sin(y)};
    };
    const V d = Unit(s.r[0]);
    const uint32_t move = R32(actor + 0xC8), clip = R32(move + 0x30);
    const float time = G<float>(move);
    const auto [it, fresh] = g_eased.try_emplace(unit);
    Eased& e = it->second;
    if (time < 0 && !fresh && Dot(line(node + 0x10), d) > 0.999) {
        if (!e.on || time < e.time || clip != e.clip) e.on = true, e.from = std::max(-time, 1.0f), e.along = e.last_along, e.aside = e.last_aside;
        const V to = line(node + 0x30), t = {G<float>(node + 0x40), -G<float>(node + 0x44), -G<float>(node + 0x48)};
        const double k = std::clamp((e.from + time + 1.0) / e.from, 0.0, 1.0), along = Dot(t, to);
        const V aside = e.aside * (1 - k) + (t - to * along) * k;
        s.t = d * (e.along * (1 - k) + along * k) + aside - d * Dot(aside, d);
    } else {
        e.on = false;
    }
    e.clip = clip, e.time = time, e.last_along = Dot(s.t, d), e.last_aside = s.t - d * e.last_along;
}

// Her hands on the staff (hutao_grip.h kGuinaifen), as Dw3RaidenGrip. [[hook]] at 0x74CC8
void Dw3GuinaifenGrip(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace hutao_grip;
    if (!g_on || g_pack.staff.empty()) return;
    // an arm's nodes as hutao_grip.h has them, in Ma Chao's skeleton
    static constexpr int kArms[2][kAll] = {{64, 13, 66, 15, 17, 68, 19, 70, 33, 21, 23, 25, 27, 29, 31},
                                           {63, 12, 65, 14, 16, 67, 18, 69, 32, 20, 22, 24, 26, 28, 30}};
    const uint32_t actor = ctx.edi, set = R32(actor + 0xBC), nodes = R32(set + 8);
    if (G<uint8_t>(actor + 0xD2) != 0 || G<uint16_t>(set + 0x14) != kNodes || !Hers(R32(actor + 0xB8))) return;
    auto local = [&](int n) { return nodes + 0xA0 * n + 0x50; };
    // (the .INI's axes, as the fit has them: the game turns y and z round)
    auto turned = [](V v, double f) { return V{v.x * f, -v.y * f, -v.z * f}; };
    Arm arm[2];
    for (int s = 0; s < 2; s++)
        for (int i = 0; i < kAll; i++) {
            const int n = kArms[s][i], up = i ? kArms[s][i - 1] : 10;
            if (i < kArm && R32(nodes + 0xA0 * n + 0x98) != nodes + 0xA0 * up) return;   // not his skeleton
            const uint32_t a = local(n);
            auto row = [&](uint32_t at, double f) { return turned({G<float>(at), G<float>(at + 4), G<float>(at + 8)}, f); };
            arm[s].l[i] = {{row(a, 1), row(a + 0x10, -1), row(a + 0x20, -1)}, row(i == 8 ? nodes + 0xA0 * n + 0x20 : a + 0x30, 1)};
        }
    StaffEase(R32(actor + 0xB8), actor, nodes + 0xA0 * 32, arm[1].l[8]);
    const double on = Solve(arm[0], arm[1], g_pack.hand, kGuinaifen);
    auto put = [](uint32_t at, const V& v) { G<float>(at) = float(v.x), G<float>(at + 4) = float(v.y), G<float>(at + 8) = float(v.z); };
    for (int s = 0; s < 2; s++)
        for (int i = 0; i < kAll; i++) {   // the shoulder, elbow, wrist, grip, fingers
            if (i < kArm && i != 3 && i != 4 && i != 6 && i != 8) continue;
            const uint32_t a = local(kArms[s][i]);
            for (int r = 0; r < 3; r++) put(a + 0x10 * r, turned(arm[s].l[i].r[r], r ? -1 : 1));
            if (i == 8) put(a + 0x30, turned(arm[s].l[i].t, 1));
        }
    static bool told = false;
    if (on > 0.99 && !told) told = true, LOGI("guinaifen: both hands on the staff (hand size %.2f of his)", g_pack.hand);
}

// Her reach: the hit boxes and the swing trail hang from her hand. [[hook]]s at 0x16058, 0x16235, 0x857C8, as Dw3RaidenReach*
static void Stretch(uint32_t unit, uint32_t at) {
    if (Hers(unit)) G<float>(at) *= kReach;
}
void Dw3GuinaifenReachThings(X86Context& ctx, uint8_t* base) { (void)base; Stretch(ctx.edi, ctx.ebp - 0x14); }
void Dw3GuinaifenReachUnits(X86Context& ctx, uint8_t* base) { (void)base; Stretch(ctx.ecx, ctx.esp + 0x10); }
void Dw3GuinaifenReachTrail(X86Context& ctx, uint8_t* base) { (void)base; Stretch(ctx.eax, ctx.ebp - 0x10); }

// ---- the True Musou's end: a firework bomb ----
// Rows 181 / 189 are DW5 Dong Zhuo's motion (make_guinaifen_moveset.py): her left hand lets go of it at frame 21, and it goes off
// 30 frames later, as his does, where he is blown over by it. The rows hit nothing themselves: the blast is the game's
// ring on the ground (hit volume 0, Lu Bu's C1) with a record of its own, which throws up as DW5's does (reaction 0x21, lift
// 0x12) and no guard stops. Then the fireworks, three of them, and the rest of her line.
namespace {
constexpr float kThrow = 21;
constexpr int kFlight = 30, kBurst = 52, kBlastFrames = 10;   // the ring: 30 units a frame
constexpr float kFar = 220, kArc = 75, kBall = 9;             // how far ahead it lands, how high it flies, its radius
struct Firework { int at; float right, up, ahead, size; };    // frames after the blast, from where it landed; x 100 units
constexpr Firework kShow[3] = {{0, 0, 70, 0, 2.1f}, {7, -150, 230, 40, 1.5f}, {13, 140, 270, 20, 1.6f}};

bool EndRow(uint32_t row) { return row == 181 || row == 189; }
bool Guest() {
    if (g_guest) return true;
    g_guest = mem::AllocSystem(0x40, 16);
    if (!g_guest) return false;
    // row 181's own flags with the ring's (0xA0000) and fire; damage 20, as his strongest hits
    const uint8_t blast[32] = {0, 0, 0, 0, 0x08, 0x09, 0x0A, 0x02, 0, 0xFF, 6, 20, 0, 15, 0x3C, 0x32, 0, 0x12, 0x21, 0, 0, 0x12, 0x21, 0xFF, 0xFF, 5, 0, 0xFF, 0, 0, 0, 0};
    std::memcpy(::kernel::HostPtr(g_guest), blast, sizeof blast);
    std::memset(::kernel::HostPtr(g_guest + 0x20), 0, 0x20);
    return true;
}
uint32_t LeftHand(uint32_t actor) {   // its world matrix, as last made (0: none)
    const uint32_t set = actor ? R32(actor + 0xBC) : 0, nodes = set ? R32(set + 8) : 0;
    return nodes && G<uint16_t>(set + 0x14) == kNodes ? R32(nodes + 0xA0 * 19 + 0x90 + 4 * (R32(0x5982A0) ^ 1)) : 0;
}
// the bomb's middle in her open hand: a little along the fingers, its surface on the palm
void InHand(uint32_t w, float (&at)[3]) {
    for (uint32_t k = 0; k < 3; k++) at[k] = G<float>(w + 0x30 + 4 * k) + 6 * G<float>(w + 4 * k) + (kBall + 2) * G<float>(w + 0x20 + 4 * k);
}
void Blast(X86Context& ctx, uint32_t unit, const Bomb& b) {
    if (!Guest()) return;
    const uint32_t pos = g_guest + 0x20, turn = g_guest + 0x30;
    G<float>(pos) = b.to[0], G<float>(pos + 4) = b.to[1] + kBall - 100, G<float>(pos + 8) = b.to[2], G<float>(pos + 12) = 1;   // (the hits are measured to the body's middle)
    std::memset(::kernel::HostPtr(turn), 0, 16);
    if (const uint32_t v = ::kernel::CallGuest(ctx, 0x31660, {pos, turn, unit, 0})) W32(v + 0x44, g_guest), G<uint16_t>(v + 0x56) = kBlastFrames;
    const bool cpu = G<uint8_t>(unit + 0x242) != 0;
    ::kernel::CallGuest(ctx, 0x1A210, {cpu ? 2u : 1u, 0x27, 0x3C, pos});
    for (int i = 0; i < 5; i++) {   // the game's flames, the middle and four around it
        const float a = b.face + 1.5708f * float(i), r = i ? 90.0f : 0.0f;
        G<float>(pos) = b.to[0] + r * std::sin(a), G<float>(pos + 4) = b.to[1] - 20, G<float>(pos + 8) = b.to[2] + r * std::cos(a);
        ::kernel::CallGuest(ctx, 0x4E200, {pos});
    }
    static int told = 0;
    if (told++ < 4) LOGI("guinaifen: the bomb goes off (row %u, frame %.0f), %.0f ahead of her", G<uint16_t>(unit + 0x3C), G<float>(unit),
                         std::hypot(b.to[0] - G<float>(unit + 0x160), b.to[2] - G<float>(unit + 0x168)));
    if (cpu || !g_pack.rest[1]) return;
    // the bank's True Musou line (entry 5 of the player's, in the sound object) is its second half while it is started
    const uint32_t line = 0x274840 + (::kernel::CallGuest(ctx, 0x42630, {unit}) ? 0x22F0 : 0x1224) + 20 * 5;
    if (R32(line + 8) != g_pack.rest[2]) return;   // not her pack's bank
    const uint32_t at = R32(line + 4);
    W32(line + 4, at + g_pack.rest[0]), W32(line + 8, g_pack.rest[1]);
    ::kernel::CallGuest(ctx, 0x69590, {unit, 9});
    W32(line + 4, at), W32(line + 8, g_pack.rest[2]);
}
// one mesh of the pack with a world matrix, through the actor's right hand's object, as the game draws a weapon
void Draw(X86Context& ctx, uint32_t actor, uint32_t mesh, const float (&m)[16]) {
    const uint32_t obj = R32(actor + 0x1248), built = mesh ? R32(mesh + 0x88) : 0;
    if (!obj || !built || !R32(obj + 0x44)) return;
    const uint32_t was = R32(obj + 0x40);
    W32(obj + 0x40, built);
    std::memcpy(::kernel::HostPtr(R32(obj + 0x44)), m, sizeof m);
    ::kernel::CallGuest(ctx, 0x82190, {obj, 0x3ADE68, 0});
    W32(obj + 0x40, was);
}
struct Keep {   // the registers a hooked place still needs
    X86Context& c;
    uint32_t r[6];
    explicit Keep(X86Context& ctx) : c(ctx), r{ctx.eax, ctx.ecx, ctx.edx, ctx.ebx, ctx.esi, ctx.edi} {}
    ~Keep() { c.eax = r[0], c.ecx = r[1], c.edx = r[2], c.ebx = r[3], c.esi = r[4], c.edi = r[5]; }
};
}  // namespace
// A unit's set-up (0x45690) starts row 0 from its type's shared action table (0x455AE, 0x45679) and only then gives it its
// officer's (0x456BB): Ma Chao's stand until that clip ends, 70 frames into the battle. Hers is started at once
void FirstIdle(X86Context& ctx, uint32_t unit) {
    static bool failed = false;
    const uint32_t table = R32(unit + 0x20);
    if (failed || G<uint16_t>(unit + 0x3C) != 0 || !table || !Hers(unit) || R32(unit + 0x30) == R32(table + 4)) return;
    Keep keep(ctx);
    ::kernel::CallGuest(ctx, 0x69920, {0, 0, unit});   // (frame, row, unit)
    failed = R32(unit + 0x30) != R32(table + 4);
    LOGI("guinaifen: unit %08X stood as Ma Chao, %s", unit, failed ? "and still does" : "her own stand now");
}
// [[hook]] at 0x793F4, a unit's power-up timers counted down, once a frame (eax the unit)
void Dw3GuinaifenTick(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_on || !g_moves_in) return;
    const uint32_t unit = ctx.eax;
    FirstIdle(ctx, unit);
    const bool end = EndRow(G<uint16_t>(unit + 0x3C)) && Hers(unit);
    auto it = g_bombs.find(unit);
    if (it == g_bombs.end()) {
        if (!end || G<float>(unit) >= kThrow) return;
        it = g_bombs.emplace(unit, Bomb{}).first;
    }
    Bomb& b = it->second;
    const float now = G<float>(unit), was = b.frame;
    b.frame = now;
    if (b.phase && end && now < was && now < kThrow) b = Bomb{}, b.frame = now;   // another one already
    if (!b.phase) {
        if (!end) {   // hit before she threw it, or the scene is another
            g_bombs.erase(it);
            return;
        }
        if (now < kThrow) return;
        Keep keep(ctx);
        b.phase = 1, b.age = 0, b.face = G<float>(unit + 0x54);
        const float s = std::sin(b.face), c = std::cos(b.face), x = G<float>(unit + 0x160), z = G<float>(unit + 0x168), ground = G<float>(unit + 0x64);
        const uint32_t w = LeftHand(R32(unit + 0x1C0));
        if (w) InHand(w, b.from);
        // (a unit without an actor of its own is not in the picture: about where the motion has her hand)
        if (!w || std::hypot(b.from[0] - x, b.from[2] - z) > 250) b.from[0] = x + 115 * s, b.from[1] = ground - 90, b.from[2] = z + 115 * c;
        b.to[0] = x + kFar * s, b.to[1] = ground - kBall, b.to[2] = z + kFar * c;
        return;
    }
    b.age = b.phase == 1 && end ? int(now - kThrow) : b.age + 1;   // (in step with her motion, which a close-up slows)
    if (b.phase == 1 && b.age >= kFlight) {
        Keep keep(ctx);
        b.phase = 2, b.age = 0;
        Blast(ctx, unit, b);
    } else if (b.phase == 2 && b.age >= kBurst + kShow[2].at) {
        g_bombs.erase(it);
    }
}
// [[hook]] at 0x8BE6B (the loop that draws the battle's actors, as Dw3HuTaoGhostDraw): actor esi's weapons done
void Dw3GuinaifenBombDraw(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_bombs.empty() || G<uint8_t>(ctx.esi + 0xD2)) return;
    const uint32_t actor = ctx.esi, unit = R32(actor + 0xB8);
    const auto it = g_bombs.find(unit);
    if (it == g_bombs.end() || (R32(unit + 0x1C0) != actor && R32(unit + 0x1C4) != actor)) return;   // a view's actor of the unit, not a cutscene's
    const Bomb b = it->second;
    Keep keep(ctx);
    if (b.phase < 2) {
        float m[16] = {};
        const uint32_t w = LeftHand(actor);
        if (!b.phase) {
            if (!w) return;
            std::memcpy(m, ::kernel::HostPtr(w), sizeof m);
            float at[3];
            InHand(w, at);
            std::memcpy(m + 12, at, sizeof at);
        } else {   // its fuse turning over and over along the way it flies
            const float t = float(b.age) / kFlight, a = 0.32f * float(b.age), s = std::sin(b.face), c = std::cos(b.face), ca = std::cos(a), sa = std::sin(a);
            const float r[9] = {c, 0, -s, s * sa, -ca, c * sa, -s * ca, -sa, -c * ca};
            for (int i = 0; i < 9; i++) m[i / 3 * 4 + i % 3] = r[i];
            for (int k = 0; k < 3; k++) m[12 + k] = b.from[k] + (b.to[k] - b.from[k]) * t;
            m[13] -= 4 * kArc * t * (1 - t);
        }
        m[15] = 1;
        Draw(ctx, actor, dw3::GuinaifenMesh(2), m);
        return;
    }
    const float s = std::sin(b.face), c = std::cos(b.face);
    for (int i = 0; i < 3; i++) {
        const Firework& f = kShow[i];
        const int age = b.age - f.at;
        if (age < 0 || age >= kBurst) continue;
        const float t = float(age + 1) / kBurst, size = f.size * (1 - (1 - t) * (1 - t) * (1 - t)) + 0.12f, fall = 60 * t * t, turn = b.face + 2.1f * float(i);
        const float sx = std::sin(turn) * size, cx = std::cos(turn) * size;
        const float m[16] = {cx, 0, -sx, 0, 0, -size, 0, 0, -sx, 0, -cx, 0,
                             b.to[0] + f.ahead * s + f.right * c, b.to[1] - f.up + fall, b.to[2] + f.ahead * c - f.right * s, 1};
        Draw(ctx, actor, dw3::GuinaifenMesh(t < 0.35f ? 3 : t < 0.65f ? 4 : 5), m);
    }
}
// [[hook]] at 0x152B5, a hit on a unit on guard (its record ebx); on_true 0x15344, as if it were not
bool Dw3GuinaifenUnblockable(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_on || !g_guest || ctx.ebx != g_guest) return false;
    LOGI("guinaifen: the bomb through the guard of unit %08X", ctx.esi);
    return true;
}

// Her retreat and death scenes (the generic ones: kind [0x3C08F0] 1 / 2, officer [0x3C08F4]): the women's motions (0x57 /
// 0x59) and retreat camera (0x12), as the game's tables give every woman, for Ma Chao's number while the actor is her. The
// motions come from the stage's event bank ([0x3C5858]: 16-byte rows, +4 the clip; [0x3C5854] the bank), which has them
// only where a woman can play them: else the pack's copies. (As Dw3HuTaoScene)
namespace {
uint32_t g_scenes_guest = 0;
bool SceneMotion(uint32_t row) {
    const uint32_t bank = R32(0x3C5854), rows = R32(0x3C5858);
    if (!bank || !rows || G<uint16_t>(0x3C5850) <= row) return false;
    const uint32_t clip = rows + 16 * row + 4;
    // 0x63840 points a row with an empty clip at the bank's first clip
    if (R32(clip) != bank + ((R32(bank) + 4) >> 2 << 4) + 4) return true;
    const std::vector<uint8_t>& s = g_pack.scenes;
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
            LOGI("guinaifen: scene motion %02X lent to the stage's bank", row);
            return true;
        }
        at += R32Of(s, 12 + 8 * k);
    }
    return false;
}
// the scene's Ma Chao is her: with him in his own outfit in the battle too, by the scene's actor
bool SceneHers() { return g_on && (!g_mirror || SceneActor() == 1); }
}  // namespace
// [[hook]] at 0x615F0 (the scene's motion) and 0x61F10 (its camera), before they read the tables
void Dw3GuinaifenScene(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    static uint8_t his[3];
    static bool in = false;   // his table entries are the women's now
    uint8_t &retreat = G<uint8_t>(0x220100 + kMaChao), &death = G<uint8_t>(0x220134 + kMaChao), &camera = G<uint8_t>(0x2202E4 + kMaChao);
    if (in) retreat = his[0], death = his[1], camera = his[2], in = false;
    const uint8_t kind = G<uint8_t>(0x3C08F0);
    if (G<uint8_t>(0x3C08F4) != kMaChao || (kind != 1 && kind != 2) || !SceneHers()) return;
    if (!SceneMotion(kind == 1 ? 0x57 : 0x59)) {
        LOGW("guinaifen: no women's %s motion here, Ma Chao's kept", kind == 1 ? "retreat" : "death");
        return;
    }
    his[0] = retreat, his[1] = death, his[2] = camera, in = true;
    if (kind == 1) {
        retreat = 0x57;
        const uint32_t tracks = R32(0x3C0908);
        if (tracks && R32(tracks) > 0x12) camera = 0x12;
    } else {
        death = 0x59;
    }
    LOGI("guinaifen: the women's %s scene", kind == 1 ? "retreat" : "death");
}
