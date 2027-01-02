// Ziluan's costume for Cao Cao: a costume stop for Cao Cao (officer / model type 0xB) wearing Ziluan's DW3-style
// ("classic") outfit from Dynasty Warriors 3 Complete Edition Remastered, from an add-on pack the user builds from their
// own export of the Remaster (tools\mods\dw3re\build_pack.py <exe dir>\mods\ziluan). Nothing of the Remaster ships
// with the port: with the pack absent the stop doesn't exist. Research: side-session-notes dw3re_ziluan_import.md.
// - The select stop (costume value 2, k = 4 in src/game/xl_costume_select.cpp), the key art and the face go through
//   the costume code of xl_costume_select.cpp; this file loads the pack and swaps the battle files and voices.
// - The model is on Cao Cao's own skeleton layout (78 nodes / 53 bones, what DW3's motions drive) with every joint moved
//   to Ziluan's (battle\ziluan.ini, same size as SOUSOU.INI 307), as WO2 Nu Wa's: while the costume is on the model row
//   0x21B140 + 0x120 * 0xB (stock: model 216, texture 107, alternate texture 164, skeleton 307 at +0x20) names the
//   pack's files, and the skeleton is laid over the battle's loaded copy (Dw3XlTacticsSkeleton -> ZiluanSkeleton).
//   Per type, as the other costumes: every Cao Cao of the battle wears it, enemy ones too. The collision spheres stay
//   Cao Cao's.
// - His moves (optional; battle\ziluan_motion.bin, ziluan_action.bin, ziluan_attack.bin from
//   tools\mods\dw3re\make_ziluan_moveset.py): Cao Cao's motion bank with the Remaster's clips of Ziluan appended, his
//   action table and attack records pointed at them (the Remaster's hit frames and power). All three or none: the unit
//   type row 0x23C6B8 + 16 * 0xB (u16 +6 bank 562, +8 actions 563, +A attacks 564) names the pack's while the costume is on.
//   With them his horseback moves, defeat (in that bank) and his victory and mounting (battle\ziluan_motion_b.bin: the
//   players' bank B, the model row's +0x12, 497; not in a mirror match, where the other Cao Cao would share it).
// - Cao Cao vs Cao Cao with one in the costume and the other in the normal outfit / alternate colour: the costume's
//   files and skeleton for a second model slot only (CostumeMirrorStart, src/game/wo2_nuwa.cpp); the combat voices and
//   the name pictures are then that player's alone (ZiluanMirrorVoice, ZiluanUnitName).
// - Voices (optional): his player bank (pv.bns, table 0x205D60 + 16 * 0xB: sector, size) points past pv.bns's end,
//   where the read filter serves the pack's bank (10 slots, the user's takes): voices\zh with a Chinese dub, else
//   voices\jp with the original voice type, else voices\en; the first one present when that one isn't. The enemy Cao
//   Caos, who wear it too, get the same lines in fv1.xwb's CPU bank (ZiluanCpuBank).
// - His swords (optional; battle\ziluan_weapons.bin / .xft from tools\mods\dw3re\make_ziluan_weapons.py): the Remaster's
//   five for Cao Cao's five by tier (ZiluanWeapon: 1st Longsword, 2nd General's Sword, 3rd Commander's Sword, 4th Celestial
//   Sword, 5th Lurking Luan), loaded into slots of their own by src/game/xl_weapon_meshes.cpp. A battle unit's tier is its
//   weapon id (+0x257: 2, 3, 59, 100, 141), as the 4th shares the 3rd's info record and mesh (61). Their names and
//   pictures on his pages (ZiluanWeaponNames, portrait\ziluan_pics.bin: make_ziluan_weapon_pictures.py).
#include <algorithm>
#include <chrono>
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
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
uint32_t XlArchiveAppend(const std::vector<uint8_t>& data);   // src/game/xl_mode.cpp
uint32_t& VoiceType();                                         // src/game/voices.cpp: the combat voice type
bool VoiceTypeInstalled(uint32_t type);
uint32_t VocalsDub();
uint32_t ServedPack();                                         // src/game/lang_german.cpp: 3 with 日本語, 4 a slot pack
uint32_t SlotPack();                                           // src/game/lang_korean.cpp: 1 Korean, 2-3 中文
bool SlotPackActive();                                         // ... a pack in the Japanese slot is in use
void CostumeMirrorStart(uint32_t type, int player, const uint32_t* files, const uint32_t* at, const uint32_t* size,
                        int n, const std::vector<uint8_t>* ini);   // src/game/wo2_nuwa.cpp
bool CostumeMirrorUnit(uint32_t unit);
void CostumeMirrorMotions(uint32_t bank, uint32_t at, uint32_t size);   // src/game/wo2_nuwa.cpp
uint32_t CostumeCpuBank(X86Context& ctx, uint32_t officer, const std::vector<uint8_t>& voice, uint64_t& at,
                        std::vector<uint8_t>& bytes);
int EquipPagePlayer();   // src/game/xl_equip_bg.cpp: the Equipment / Personal page's player
int DropPicker();        // src/game/xl_bg_drops.cpp: the player who picked the weapon up
}

namespace {
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kCaoCao = 0xB;
constexpr uint32_t kFileTable = 0x22F740, kCacheFlags = 0x371330;
constexpr uint32_t kModelRow = 0x21B140 + 0x120 * kCaoCao;   // u16: +4 / +6 model, +8 / +A texture, +1C alternate, +20 .INI
constexpr uint32_t kPvTable = 0x205D60 + 16 * kCaoCao;       // sector, size in pv.bns
constexpr uint64_t kPvSector = 0x9000;                       // 72 MB: past any pv.bns (WO2 Nu Wa's bank is at 0x8000)
constexpr uint32_t kPlayers = 0x4117B8, kPlayerSize = 0x78;  // +0x58 character, +0x64 present, +0x76 costume
constexpr uint32_t kPicBytes = 0x1E800, kFaceBytes = 0x40 + 0x40 * 0x50 + 0x400;
constexpr uint32_t kGameOverBytes = 0x46800;                 // linkdataUS 5's 0x8D-sector chunk (TIM2 640 x 448)
constexpr uint32_t kIniBytes = 3440;
constexpr uint32_t kTypeRow = 0x23C6B8 + 16 * kCaoCao;        // unit type 11: u16 +6 motion bank, +8 actions, +A attacks
constexpr uint32_t kActionBytes = 256 * 16, kAttackBytes = 106 * 32;
// his swords: Cao Cao's weapon ids and meshes (weapon info +0x30) by tier; the 3rd and 4th share mesh 61
constexpr uint32_t kTiers = 5, kWeaponPicBytes = 0x40 + 192 * 128 + 1024;   // (pictures as linkdataUS 1266's)
constexpr uint32_t kSwordIds[kTiers] = {2, 3, 59, 100, 141};   // Broad Sword, Long Sword, Sword of Heaven, Wrath of Heaven, 5th
constexpr int kSwordMeshes[kTiers] = {2, 3, 61, 61, 0x60 + int(kCaoCao)};
constexpr uint32_t kEventWeapon = 0x3C08F6;   // GUESS (xl_weapon_meshes.cpp): the player's weapon id for an event's actor
// his name (portrait\ziluan_names.bin, tools\mods\dw3re\make_ziluan_names.py): the name pictures' cell for each
// language written into spare cell 335 of media\name_us.tm2 as it is converted (src/game/xl_japanese_text.cpp
// Dw3XlNameUsPlace, jp_names.cpp Read: 335 is past the Japanese names' spare cells), drawn for Cao Cao's name number
// in a battle with the costume (jp_names.cpp Dw3JpSpareCellOk); the messages' name (the name table's English half)
constexpr uint32_t kCaoCaoName = 11, kZiluanCell = 335, kNameTable = 0x237568;
constexpr uint32_t kCellW = 128, kCellH = 24, kNameCells = 4;   // latin, jp, kr, zh
// his officer-defeated line (tools\mods\dw3re\make_ziluan_officer_line.py): an officer's battle line is event clip
// [0x1F3A08 + 2 * officer] + line + 0xB46 (0x17560); Cao Cao's line 18 ("I defeated an Officer!") gets the pack's
// clip at kLineSector of voice_us.bns / voice_adpcm.bns (past both and their overlays, before the dub packs' 0x40000000)
// through the clip table reads (src/game/xl_extend.cpp ExtraClip)
constexpr uint32_t kLineFirst = 0x1F3A08, kLineSlot = 18, kLineSector = 0x30000;
// his stage lines (tools\mods\dw3re\make_ziluan_stage_lines.py): Cao Cao's character lines on maps 20-22 (event clips
// 0x174F0(map, k, 11), 9 in all, in a different order in the English and the Japanese clip table: [0x2469CC] = 1 the
// Japanese one) from voices\<language>\stage_lines.bin, served at kStageSector; their text, and the officer-defeated
// line's, from battle\ziluan_text.bin: a scene paragraph's text ([0x3C0568], set at 0x601A0) and an officer's message
// (0xD6348 / 0xD6378) that is Cao Cao's gets Ziluan's in the text language served ([0x2469D0] = 1 the Japanese slot's)
constexpr uint32_t kStageSector = kLineSector + 0x100, kShown = 0x3C0568, kJpVoices = 0x2469CC, kJpText = 0x2469D0;
// (line 9: the Mountain Bandit Campaign's special line, clip 4103, its text from files 1999 / 2000: copied by 0xC5C80
// into 0x587870 + 192 * (line + 2 * player), shown by a message sprintf'd at 0xC6211 / 0xC6254)
constexpr uint32_t kTextLines = 11, kTextLangs = 6, kSpecialText = 9, kOfficerText = 10, kAnyLine = 0xFF;
constexpr uint32_t kOfficerTexts = 0x597D00, kOfficerClasses = 80, kOfficerLines = 25;

struct Pack {
    std::vector<uint8_t> model, tex, ini, face, art, gameover;   // gameover: optional
    std::vector<uint8_t> names;                                   // optional: kNameCells cells of 2-bit levels
    std::string name_text;                                        // ... and the messages' name (Latin)
    std::vector<uint8_t> voice[4];   // en, jp, zh, kr (optional)
    std::vector<uint8_t> line[4];    // ... the officer-defeated line, a RIFF clip (optional)
    struct Clip {
        uint16_t clip;
        uint8_t table, line;
        uint32_t off, size;
    };
    std::vector<uint8_t> stage[4];   // ... the stage lines (stage_lines.bin, optional)
    std::vector<Clip> stage_clips[4];
    struct Match {
        uint8_t line;   // kAnyLine: a placeholder ("Dmy"), any of his lines
        bool alone;     // only Cao Cao's block has it in its file
        std::string text;
    };
    std::string text[kTextLines][kTextLangs];   // Ziluan's lines by text language (en, jp, kr, zh, de, fr), empty: none
    std::vector<Match> matches;                 // the versions of Cao Cao's lines a pack, XL or the stock game shows
    std::vector<uint8_t> motion, action, attack;   // his moves (optional, all or none)
    std::vector<uint8_t> motion_b;                 // ... his victory and mounting (the players' bank B; optional)
    std::vector<uint8_t> swords, swords_tex, pics;   // his five swords and their pictures (optional)
    uint32_t at_model = 0, at_tex = 0, at_ini = 0, at_motion = 0, at_action = 0, at_attack = 0, at_motion_b = 0;
    bool ready = false;
} g_pack;
const char* const kVoiceDir[4] = {"en", "jp", "zh", "kr"};

struct Swap {
    uint32_t file, at, size, orig[3];
};
std::vector<Swap> g_swaps;
bool g_on = false, g_mirror = false;
int g_sword_logs = 0;                      // his swords' lookups logged this battle
int g_mirror_player = -1;                  // a mirror match: the player who wears him
int g_line = -1;                           // the officer-defeated line in play (en, jp, zh, kr), -1 none
int g_stage = -1;                          // the stage lines in play (en, jp, zh, kr), -1 none
uint32_t g_text_guest[kTextLines][kTextLangs] = {};   // Ziluan's lines in guest memory (made as first needed)
uint32_t g_pending = 0;                    // a shown text that may be his (shared with others / a placeholder)
int g_heard = -1;                          // his stage line whose clip was asked for last, and when
std::chrono::steady_clock::time_point g_heard_at;
bool g_name_on = false;                    // Cao Cao's name number draws Ziluan's cell
uint32_t g_name_guest = 0, g_name_orig = 0;   // the messages' name (guest copy) and the table's own pointer
uint32_t g_pv_orig[2] = {}, g_pv_mine[2] = {};
bool g_pv_in = false;
std::vector<uint8_t> g_pv_bytes;   // the bank padded to whole sectors (the loader reads 0x50 past its size)
std::mutex g_fv1_lock;             // fv1.xwb's clips past the file's end, from the loader hook to the battle's end
uint64_t g_fv1_at = 0;
std::vector<uint8_t> g_fv1_bytes;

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
// a WBND v1 with 10 entries (the pv bank layout)
uint32_t R32Of(const std::vector<uint8_t>& d, size_t at) {
    uint32_t v = 0;
    if (d.size() >= at + 4) std::memcpy(&v, d.data() + at, 4);
    return v;
}
uint32_t LineClip() { return uint32_t(int32_t(G<int16_t>(kLineFirst + 2 * kCaoCao)) + int32_t(kLineSlot) + 0xB46); }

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
}  // namespace

namespace dw3 {

// image loaded (XlLoaded): <exe dir>\mods\ziluan, its battle files past the archive's end
void ZiluanLoad() {
    std::filesystem::path dir = app::ExeDir() / "mods" / "ziluan";
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) return;   // no pack: no stop, no log noise
    Pack& p = g_pack;
    p.model = Read(dir / "battle" / "ziluan.xkm");
    p.tex = Read(dir / "battle" / "ziluan.xft");
    p.ini = Read(dir / "battle" / "ziluan.ini");
    p.face = Read(dir / "portrait" / "ziluan_face.tim2");
    p.art = Read(dir / "portrait" / "ziluan_art.bin");
    p.gameover = Read(dir / "portrait" / "ziluan_gameover.bin");   // make_ziluan_portraits.py (Lu Bu's "Other" scheme)
    auto tim2 = [](const std::vector<uint8_t>& d, size_t n) { return d.size() >= n && !std::memcmp(d.data(), "TIM2", 4); };
    if (p.model.size() < 0x100 || std::memcmp(p.model.data(), "XKMD", 4) || p.tex.size() < 0x100 ||
        std::memcmp(p.tex.data(), "XFTX", 4) || p.ini.size() != kIniBytes || !tim2(p.face, kFaceBytes) ||
        !tim2(p.art, kPicBytes)) {
        LOGW("ziluan: %s incomplete (model, texture, skeleton, face or key art missing), no Ziluan costume",
             dir.string().c_str());
        return;
    }
    if (!tim2(p.gameover, kGameOverBytes)) p.gameover.clear();   // none: Cao Cao's own
    {
        std::vector<uint8_t> n = Read(dir / "portrait" / "ziluan_names.bin");
        uint32_t h[3] = {};
        if (n.size() >= 16) std::memcpy(h, n.data() + 4, 12);
        const size_t cells = size_t(kNameCells) * kCellW * kCellH;
        if (n.size() > 16 + cells && !std::memcmp(n.data(), "ZLNM", 4) && h[0] == kNameCells && h[1] == kCellW &&
            h[2] == kCellH && n.size() >= 17 + cells + n[16 + cells]) {
            p.names.assign(n.begin() + 16, n.begin() + 16 + cells);
            p.name_text.assign(reinterpret_cast<const char*>(n.data()) + 17 + cells, n[16 + cells]);
        } else if (!n.empty()) {
            LOGW("ziluan: portrait\\ziluan_names.bin not as expected, Cao Cao's name kept");
        }
    }
    std::string voices;
    for (int i = 0; i < 4; i++) {
        p.voice[i] = Read(dir / "voices" / kVoiceDir[i] / "pv11_ziluan.wbnd");
        if (!p.voice[i].empty() && !Wbnd10(p.voice[i])) {
            LOGW("ziluan: voices\\%s\\pv11_ziluan.wbnd not a 10-entry WBND, not used", kVoiceDir[i]);
            p.voice[i].clear();
        }
        if (!p.voice[i].empty()) voices += std::string(voices.empty() ? "" : " ") + kVoiceDir[i];
        p.line[i] = Read(dir / "voices" / kVoiceDir[i] / "officer_line.wav");
        if (!p.line[i].empty() && (p.line[i].size() < 0x40 || std::memcmp(p.line[i].data(), "RIFF", 4) ||
                                   p.line[i][0x14] != 0x69 || std::memcmp(p.line[i].data() + 0x28, "data", 4))) {
            LOGW("ziluan: voices\\%s\\officer_line.wav not an Xbox ADPCM clip, not used", kVoiceDir[i]);
            p.line[i].clear();
        }
        if (!p.line[i].empty()) voices += std::string("+line");
        // stage_lines.bin: "ZLSV", u32 n, n x {u16 clip, u8 table, u8 line, u32 offset, u32 size}, the clips
        std::vector<uint8_t> s = Read(dir / "voices" / kVoiceDir[i] / "stage_lines.bin");
        const uint32_t n = R32Of(s, 4);
        bool ok = s.size() >= 8 + 12ull * n && !std::memcmp(s.data(), "ZLSV", 4) && n <= 64;
        for (uint32_t k = 0; ok && k < n; k++) {
            Pack::Clip c;
            std::memcpy(&c.clip, s.data() + 8 + 12 * k, 2);
            c.table = s[8 + 12 * k + 2], c.line = s[8 + 12 * k + 3];
            c.off = R32Of(s, 8 + 12 * k + 4), c.size = R32Of(s, 8 + 12 * k + 8);
            ok = c.off % 2048 == 0 && uint64_t(c.off) + c.size <= s.size() && c.line < kTextLines - 1 && c.table < 2;
            p.stage_clips[i].push_back(c);
        }
        if (!ok && !s.empty()) LOGW("ziluan: voices\\%s\\stage_lines.bin not as expected, not used", kVoiceDir[i]);
        if (ok && n) {
            p.stage[i] = std::move(s);
            voices += "+stage";
        } else {
            p.stage_clips[i].clear();
        }
    }
    // ziluan_text.bin: "ZLTX", u32 lines, u32 languages, lines x languages x {u16 size, text}; u32 n, n x {u8 line,
    // u8 alone, u16 size, text}
    if (std::vector<uint8_t> t = Read(dir / "battle" / "ziluan_text.bin"); !t.empty()) {
        size_t at = 12;
        bool ok = t.size() >= 12 && !std::memcmp(t.data(), "ZLTX", 4) && R32Of(t, 4) == kTextLines && R32Of(t, 8) == kTextLangs;
        auto take = [&](size_t n, std::string& out) {
            if (!ok || at + n > t.size()) return void(ok = false);
            out.assign(reinterpret_cast<const char*>(t.data()) + at, n);
            at += n;
        };
        auto u16 = [&]() -> uint16_t {
            uint16_t v = 0;
            if (!ok || at + 2 > t.size()) return ok = false, 0;
            std::memcpy(&v, t.data() + at, 2);
            at += 2;
            return v;
        };
        for (uint32_t l = 0; l < kTextLines; l++)
            for (uint32_t g = 0; g < kTextLangs; g++) take(u16(), p.text[l][g]);
        const uint32_t n = ok ? R32Of(t, at) : 0;
        at += 4;
        for (uint32_t k = 0; ok && k < n && k < 4096; k++) {
            if (at + 4 > t.size()) { ok = false; break; }
            Pack::Match m{t[at], t[at + 1] != 0, {}};
            at += 2;
            take(u16(), m.text);
            if (m.line != kAnyLine && m.line >= kTextLines - 1) ok = false;
            p.matches.push_back(std::move(m));
        }
        if (!ok) {
            LOGW("ziluan: battle\\ziluan_text.bin not as expected, Cao Cao's text kept");
            p.matches.clear();
            for (auto& l : p.text)
                for (auto& g : l) g.clear();
        }
    }
    p.motion = Read(dir / "battle" / "ziluan_motion.bin");
    p.action = Read(dir / "battle" / "ziluan_action.bin");
    p.attack = Read(dir / "battle" / "ziluan_attack.bin");
    if (p.motion.size() < 0x1000 || p.action.size() != kActionBytes || p.attack.size() != kAttackBytes) {
        if (!p.motion.empty() || !p.action.empty() || !p.attack.empty())
            LOGW("ziluan: battle\\ziluan_motion.bin / _action.bin / _attack.bin not as expected, Cao Cao's moves kept");
        p.motion.clear(), p.action.clear(), p.attack.clear();
    }
    p.motion_b = p.motion.empty() ? std::vector<uint8_t>() : Read(dir / "battle" / "ziluan_motion_b.bin");
    if (!p.motion_b.empty() && p.motion_b.size() < 0x100) {
        LOGW("ziluan: battle\\ziluan_motion_b.bin not as expected, Cao Cao's victory kept");
        p.motion_b.clear();
    }
    p.swords = Read(dir / "battle" / "ziluan_weapons.bin");
    p.swords_tex = Read(dir / "battle" / "ziluan_weapons.xft");
    {
        bool ok = p.swords.size() >= 16 && R32Of(p.swords, 0) == kTiers && p.swords_tex.size() >= 0x100 &&
                  !std::memcmp(p.swords_tex.data(), "XFTX", 4);
        uint64_t end = ((kTiers + 4) / 4) * 16;
        for (uint32_t i = 0; ok && i < kTiers; i++) end += R32Of(p.swords, 4 + 4 * i);
        if (!ok || end > p.swords.size()) {
            if (!p.swords.empty()) LOGW("ziluan: battle\\ziluan_weapons.bin / .xft not as expected, Cao Cao's swords kept");
            p.swords.clear(), p.swords_tex.clear();
        }
    }
    p.pics = Read(dir / "portrait" / "ziluan_pics.bin");
    {
        bool ok = p.pics.size() == kTiers * kWeaponPicBytes && !p.swords.empty();
        for (uint32_t i = 0; ok && i < kTiers; i++) ok = !std::memcmp(p.pics.data() + i * kWeaponPicBytes, "TIM2", 4);
        if (!ok) {
            if (!p.pics.empty()) LOGW("ziluan: portrait\\ziluan_pics.bin not as expected, Cao Cao's weapon pictures kept");
            p.pics.clear();
        }
    }
    p.at_model = XlArchiveAppend(p.model);
    p.at_tex = XlArchiveAppend(p.tex);
    p.at_ini = XlArchiveAppend(p.ini);
    if (!p.motion.empty()) {
        p.at_motion = XlArchiveAppend(p.motion);
        p.at_action = XlArchiveAppend(p.action);
        p.at_attack = XlArchiveAppend(p.attack);
        if (!p.motion_b.empty()) p.at_motion_b = XlArchiveAppend(p.motion_b);
    }
    p.ready = true;
    LOGI("ziluan: pack loaded (model %zu, texture %zu, Game Over %s, name %s, voices %s, %zu texts to match, moves %s, swords %s, "
         "their pictures %s)",
         p.model.size(), p.tex.size(), p.gameover.empty() ? "Cao Cao's" : "own", p.names.empty() ? "Cao Cao's" : "own",
         voices.empty() ? "Cao Cao's" : voices.c_str(), p.matches.size(), p.motion.empty() ? "Cao Cao's" : "own",
         p.swords.empty() ? "Cao Cao's" : "own", p.pics.empty() ? "Cao Cao's" : "own");
}

// the Mods screen's switch (settings.toml mod_ziluan, on by default): off = no stop, nothing swapped
bool g_ziluan_on = true;
bool& ZiluanOn() { return g_ziluan_on; }
bool ZiluanInstalled() { return g_pack.ready; }
bool ZiluanReady() { return g_pack.ready && g_ziluan_on; }
const uint8_t* ZiluanArt() { return ZiluanReady() ? g_pack.art.data() : nullptr; }
const uint8_t* ZiluanFace() { return ZiluanReady() ? g_pack.face.data() : nullptr; }
// player 1 in the costume losing: the pack's Game Over picture (xl_costume_select.cpp, Dw3XlTacticsGameOver)
const uint8_t* ZiluanGameOver() { return ZiluanReady() && !g_pack.gameover.empty() ? g_pack.gameover.data() : nullptr; }

// media\name_us.tm2 (the file as read: its pixels from 0x40, 1024 wide, 4-bit, two names a cell in 2 bits each) about
// to be converted: his cell for the served language into spare cell 335 (empty in every language's picture)
void ZiluanNameCell(uint8_t* file, size_t size) {
    if (g_pack.names.empty() || size < 0x40 + 1024 * 640 / 2) return;
    const uint32_t pack = ServedPack();
    const uint32_t lang = pack < 3 ? 0 : pack == 3 ? 1 : SlotPack() == 1 ? 2 : 3;
    const uint8_t* src = g_pack.names.data() + size_t(lang) * kCellW * kCellH;
    const uint32_t c = kZiluanCell / 2, layer = kZiluanCell & 1;
    const uint32_t cx = (c % 8) * kCellW, cy = (c / 8) * kCellH;
    for (uint32_t y = 0; y < kCellH; y++)
        for (uint32_t x = 0; x < kCellW; x++) {
            const uint32_t px = cx + x, py = cy + y, shift = (px & 1) * 4 + layer * 2;
            uint8_t& b = file[0x40 + (py * 1024 + px) / 2];
            b = uint8_t((b & ~(3u << shift)) | ((src[y * kCellW + x] & 3u) << shift));
        }
}
// a name picture's number about to be drawn (0x7FC20's kind 0): Cao Cao's is Ziluan's cell in his costume's battle
uint32_t ZiluanNameNumber(uint32_t n) { return g_name_on && n == kCaoCaoName ? kZiluanCell : n; }
bool ZiluanNameActive() { return g_name_on; }
// ... the same for a unit's own name, in a mirror match too: only the unit that is him
uint32_t ZiluanUnitName(uint32_t unit, uint32_t n) {
    return g_on && n == kCaoCaoName && !g_pack.names.empty() && unit && G<uint8_t>(unit + 0x252) == kCaoCao &&
                   (!g_mirror || CostumeMirrorUnit(unit))
               ? kZiluanCell
               : n;
}

namespace {
// his name in and out: the name pictures' number (all languages) and the messages' (the English half of the name
// table: English, German and French; the Japanese half, which 日本語 and the slot packs draw from, keeps 曹操: the
// fonts lack 鸞)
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
                g_name_orig = R32(kNameTable + 4 * kCaoCaoName);
                W32(kNameTable + 4 * kCaoCaoName, g_name_guest);
            }
        }
        LOGI("ziluan: Cao Cao's name drawn as Ziluan's%s", g_name_orig ? ", his messages' name too" : "");
    } else if (!on) {
        if (g_name_orig && R32(kNameTable + 4 * kCaoCaoName) == g_name_guest) W32(kNameTable + 4 * kCaoCaoName, g_name_orig);
        g_name_orig = 0;
        g_name_on = false;
    }
}
}  // namespace

// his bank's entry in the player voice table (Cao Cao's: 0x205D60 + 16 * 0xB) in (mine) or the value it replaced back.
// Also around each pv.bns open (src/game/voices.cpp VoiceOpen): a slot pack's dub (中文 PS2 / RE, 한국어) writes its
// own table there (KoreanTable), over his entry: out before it (so the pack keeps the stock values), in after it.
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

void ZiluanPvTable(bool mine) { PvWrite(mine && !g_mirror); }
// a mirror match: player p's bank about to be read (0x1802F, src/game/wo2_nuwa.cpp Dw3Wo2MirrorVoice)
void ZiluanMirrorVoice(int p) {
    if (!g_on || !g_mirror || !g_pv_in) return;
    PvWrite(p == g_mirror_player);
    LOGI("ziluan: player %d's voices: %s", p + 1, p == g_mirror_player ? "his" : "Cao Cao's");
}

// the costume's files in (a battle's start, some present Cao Cao in costume 2) or the stock ones back (its end)
void ZiluanBattle(bool on) {
    if (!g_pack.ready || (on && !g_ziluan_on)) return;
    if (on && g_on) ZiluanBattle(false);   // a battle left without its end (soft reset): start clean
    if (on == g_on) return;
    if (on) {
        const uint32_t m1 = G<uint16_t>(kModelRow + 4), m2 = G<uint16_t>(kModelRow + 6),
                       t1 = G<uint16_t>(kModelRow + 8), t2 = G<uint16_t>(kModelRow + 0xA),
                       alt = G<uint16_t>(kModelRow + 0x1C), ini = G<uint16_t>(kModelRow + 0x20);
        LOGI("ziluan: model row: model %u / %u, texture %u / %u, alternate %u, skeleton %u", m1, m2, t1, t2, alt, ini);
        int zl = -1, other = -1;
        for (int p = 0; p < 2; p++) {
            uint32_t pl = kPlayers + kPlayerSize * p;
            if (!G<uint8_t>(pl + 0x64) || R32(pl + 0x58) != kCaoCao) continue;
            (G<uint8_t>(pl + 0x76) == 2 ? zl : other) = p;
        }
        g_mirror = (zl >= 0 && other >= 0) || CpuMirrorForced(kCaoCao);
        g_mirror_player = g_mirror ? zl : -1;
        g_sword_logs = 0;
        // his bank: a Chinese or Korean dub's takes, the original (Japanese) voice type's, else English
        {
            const uint32_t vt = VoiceType(), dub = VocalsDub();
            const int want = dub == 5 || dub == 6 ? 2 : dub == 4 ? 3 : vt == 0 || !VoiceTypeInstalled(vt) ? 1 : 0;
            int use = -1;
            for (int i : {want, want == 3 ? 1 : 0, 0, 1, 2, 3})
                if (use < 0 && !g_pack.voice[i].empty()) use = i;
            if (use >= 0) {
                const std::vector<uint8_t>& v = g_pack.voice[use];
                g_pv_bytes = v;
                g_pv_bytes.resize((v.size() + 0x50 + 2047) / 2048 * 2048);
                g_pv_mine[0] = uint32_t(kPvSector), g_pv_mine[1] = uint32_t(v.size());
                g_pv_in = true;
                ZiluanPvTable(true);   // (a mirror match: per player, ZiluanMirrorVoice)
                LOGI("ziluan: his voices (%s)", kVoiceDir[use]);
            }
        }
        const uint32_t bank = G<uint16_t>(kTypeRow + 6), act = G<uint16_t>(kTypeRow + 8), atk = G<uint16_t>(kTypeRow + 0xA);
        const bool mv = g_pack.at_motion != 0;
        if (mv) LOGI("ziluan: his moves (type row: bank %u, actions %u, attacks %u)", bank, act, atk);
        if (g_mirror) {
            // the second model slot only (its pass loads the model, texture and skeleton: 0x44670); his action table
            // and attack records with it; the bank for both (Cao Cao's attack clips stay at their numbers; his idle, run, guard,
            // jump fall / landing and Musou clips are Ziluan's for both)
            const uint32_t files[5] = {m1, m2 != m1 ? m2 : 0u, t1, mv ? act : 0u, mv ? atk : 0u};
            const uint32_t at[5] = {g_pack.at_model, g_pack.at_model, g_pack.at_tex, g_pack.at_action, g_pack.at_attack};
            const uint32_t size[5] = {uint32_t(g_pack.model.size()), uint32_t(g_pack.model.size()),
                                      uint32_t(g_pack.tex.size()), uint32_t(g_pack.action.size()),
                                      uint32_t(g_pack.attack.size())};
            CostumeMirrorStart(kCaoCao, zl, files, at, size, 5, &g_pack.ini);
            if (mv) CostumeMirrorMotions(bank, g_pack.at_motion, uint32_t(g_pack.motion.size()));
            LOGI("ziluan: mirror match, player %d wears Ziluan, player %d Cao Cao", zl + 1, other + 1);
            // only the Ziluan player is Cao Cao (the other Cao Cao the CPU's): the officer-defeated line is a player's, so
            // his; the stage lines stay Cao Cao's (the CPU's Cao Cao says them)
            g_line = g_stage = -1;
            if (other < 0 && zl >= 0) {
                const uint32_t d = VocalsDub();
                const int want = d == 5 || d == 6 ? 2 : d == 4 ? 3 : d == 1 ? 1 : 0;
                for (int i : {want, want == 3 ? 1 : 0, 0, 1, 2, 3})
                    if (g_line < 0 && !g_pack.line[i].empty()) g_line = i;
                if (g_line >= 0) LOGI("ziluan: his officer-defeated line (%s, clip %u), the player's", kVoiceDir[g_line], LineClip());
            }
            g_pending = 0, g_heard = -1;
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
            const Pack& p = g_pack;
            add(m1, p.at_model, p.model.size()), add(m2, p.at_model, p.model.size());
            add(t1, p.at_tex, p.tex.size()), add(t2, p.at_tex, p.tex.size()), add(alt, p.at_tex, p.tex.size());
            add(ini, p.at_ini, p.ini.size());
            if (mv) add(bank, p.at_motion, p.motion.size()), add(act, p.at_action, p.action.size()), add(atk, p.at_attack, p.attack.size());
            // his victory and mounting: the players' bank B (model row +0x12), not in a mirror match (the other Cao Cao's too)
            if (mv && p.at_motion_b) add(G<uint16_t>(kModelRow + 0x12), p.at_motion_b, p.motion_b.size());
            for (const Swap& s : g_swaps) {
                const uint32_t e = kFileTable + 16 * s.file;
                W32(e, s.at);
                W32(e + 4, (s.size + 2047) / 2048);
                W32(e + 8, s.size);
                DropCopy(s.file);
            }
            // his officer-defeated line and stage lines in the dub's language (Korean: Korean, else Japanese)
            {
                const uint32_t d = VocalsDub();
                const int want = d == 5 || d == 6 ? 2 : d == 4 ? 3 : d == 1 ? 1 : 0;
                g_line = g_stage = -1;
                for (int i : {want, want == 3 ? 1 : 0, 0, 1, 2, 3}) {
                    if (g_line < 0 && !g_pack.line[i].empty()) g_line = i;
                    if (g_stage < 0 && !g_pack.stage[i].empty()) g_stage = i;
                }
                if (g_line >= 0) LOGI("ziluan: his officer-defeated line (%s, clip %u)", kVoiceDir[g_line], LineClip());
                if (g_stage >= 0) LOGI("ziluan: his stage lines (%s)", kVoiceDir[g_stage]);
                g_pending = 0, g_heard = -1;
            }
            NameSwap(true);   // (a mirror match: both are Cao Cao by number, so the messages keep his name)
        }
    } else {
        for (const Swap& s : g_swaps) {
            for (int j = 0; j < 3; j++) W32(kFileTable + 16 * s.file + 4 * j, s.orig[j]);
            DropCopy(s.file);
        }
        g_swaps.clear();   // a mirror match's files: CostumeMirrorEnd (xl_costume_select.cpp's battle end)
        ZiluanPvTable(false);
        g_pv_in = false;
        {
            std::lock_guard<std::mutex> lock(g_fv1_lock);
            g_fv1_at = 0;
            g_fv1_bytes.clear();
        }
        g_line = g_stage = -1;
        g_pending = 0, g_heard = -1;
        g_mirror = false;
        NameSwap(false);
    }
    g_on = on;
    LOGI("ziluan: costume files %s", on ? "in" : "out");
}

// the battle's models loaded (Dw3XlTacticsSkeleton, 0x45F89): the costume's skeleton over the copy read for type 0xB
// list entry `entry` (whatever the file cache served); a mirror match: CostumeMirrorSkeleton
void ZiluanSkeleton(uint32_t entry, uint32_t ini) {
    if (!g_on || g_mirror || !ini) return;
    std::memcpy(::kernel::HostPtr(ini), g_pack.ini.data(), g_pack.ini.size());
    LOGI("ziluan: Cao Cao's skeleton read (list entry %u) -> the costume's own", entry);
}

// the archive read filter (src/game/xl_mode.cpp): his voice bank past pv.bns's end
// a clip's table entry being read (src/game/xl_extend.cpp ExtraClip; word 0 sector, 1 size): Cao Cao's
// officer-defeated line is his in his costume's battle
void StageLineHeard(int line);
bool ZiluanClip(uint32_t clip, uint32_t word, uint32_t& out) {
    if (!g_on) return false;
    if (g_line >= 0 && clip == LineClip()) {
        out = word ? uint32_t(g_pack.line[g_line].size()) : kLineSector;
        return true;
    }
    if (g_mirror || g_stage < 0) return false;
    const uint8_t table = R32(kJpVoices) == 1 ? 1 : 0;
    for (const Pack::Clip& c : g_pack.stage_clips[g_stage])
        if (c.clip == clip && c.table == table) {
            out = word ? c.size : kStageSector + c.off / 2048;
            if (!word) StageLineHeard(c.line);
            return true;
        }
    return false;
}
// voice_us.bns / voice_adpcm.bns reads (xl_mode.cpp Filter): the line at kLineSector
size_t ZiluanLineRead(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got) {
    if (!g_on || !(EndsWith(xbox, "\\VOICE_US.BNS") || EndsWith(xbox, "\\VOICE_ADPCM.BNS"))) return got;
    auto serve = [&](const std::vector<uint8_t>& l, uint64_t sector) {
        const uint64_t at = sector * 2048;
        uint64_t lo = std::max<uint64_t>(at, pos), hi = std::min<uint64_t>(at + l.size(), pos + want);
        if (lo >= hi) return;
        std::memcpy(buf + (lo - pos), l.data() + (lo - at), size_t(hi - lo));
        if (lo - pos <= got) got = std::max<size_t>(got, size_t(hi - pos));
    };
    if (g_line >= 0) serve(g_pack.line[g_line], kLineSector);
    if (g_stage >= 0) serve(g_pack.stage[g_stage], kStageSector);
    return got;
}

// ---- his text ----
// the text language served: 0 English, 1 日本語, 2 한국어, 3 中文, 4 Deutsch, 5 Français
int TextLang() {
    if (R32(kJpText) == 1) return SlotPackActive() ? (SlotPack() == 1 ? 2 : 3) : 1;
    const uint32_t p = ServedPack();
    return p == 1 ? 4 : p == 2 ? 5 : 0;
}
// Ziluan's line in guest memory (with a NUL past its own end), 0 if the pack has none for the language
uint32_t GuestText(uint32_t line, int lang) {
    if (lang < 0 || line >= kTextLines || g_pack.text[line][lang].empty()) return 0;
    uint32_t& g = g_text_guest[line][lang];
    if (!g) {
        const std::string& s = g_pack.text[line][lang];
        g = mem::AllocSystem(uint32_t(s.size() + 16) & ~15u, 16);
        if (g) {
            std::memcpy(::kernel::HostPtr(g), s.data(), s.size());
            static_cast<uint8_t*>(::kernel::HostPtr(g))[s.size()] = 0;
        }
    }
    return g;
}
// the text at a guest address as a paragraph has it: up to the first byte below 0x0A (its NUL or the lip data)
bool SameText(uint32_t at, const std::string& t) {
    if (!at || t.empty()) return false;
    const uint8_t* p = static_cast<const uint8_t*>(::kernel::HostPtr(at));
    for (size_t i = 0; i < t.size(); i++)
        if (p[i] != uint8_t(t[i])) return false;
    return p[t.size()] < 0x0A;
}
void ShowLine(uint32_t line, const char* why) {
    const uint32_t g = GuestText(line, TextLang());
    if (!g) return;
    W32(kShown, g);
    static int logged = 0;
    if (logged++ < 12) LOGI("ziluan: scene text -> his line %u (%s)", line, why);
}
bool Recent() { return g_heard >= 0 && std::chrono::steady_clock::now() - g_heard_at < std::chrono::seconds(4); }
// his clip asked for: the paragraph shown (before the voice, as the scenes run) gets his line if it is that line of
// Cao Cao's in any version, or a placeholder
void StageLineHeard(int line) {
    g_heard = line, g_heard_at = std::chrono::steady_clock::now();
    if (TextLang() < 0 || g_pack.matches.empty() || uint32_t(line) == kSpecialText) return;
    const uint32_t shown = R32(kShown);
    for (const Pack::Match& m : g_pack.matches)
        if ((m.line == line || m.line == kAnyLine) && SameText(shown, m.text)) {
            ShowLine(uint32_t(line), "with his voice");
            g_pending = 0;
            return;
        }
}

// a scene paragraph's text just set ([0x3C0568], 0x601A0): Cao Cao's line gets Ziluan's. A text only Cao Cao's block
// has in its file is his at once; one other characters share (or a placeholder) when his clip comes with it
void ZiluanSceneText(uint32_t text) {
    if (!g_on || g_mirror || g_stage < 0 || TextLang() < 0) return;
    for (const Pack::Match& m : g_pack.matches) {
        if (!SameText(text, m.text)) continue;
        if (m.alone && m.line != kAnyLine) return ShowLine(m.line, "his own text");
        if (Recent() && (m.line == kAnyLine || m.line == g_heard)) return ShowLine(uint32_t(g_heard), "his voice before it");
        g_pending = text;
        return;
    }
}
// a special line about to be sprintf'd into its message (0xC6211 / 0xC6254): Cao Cao's gets Ziluan's
bool ZiluanSpecialText(uint32_t text, uint32_t& out) {
    if (!g_on || g_mirror || g_stage < 0 || TextLang() < 0) return false;
    for (const Pack::Match& m : g_pack.matches) {
        if (m.line != kSpecialText && m.line != kAnyLine) continue;
        if (!SameText(text, m.text)) continue;
        if (m.line == kAnyLine && !(Recent() && uint32_t(g_heard) == kSpecialText)) continue;
        if (!(out = GuestText(kSpecialText, TextLang()))) return false;
        static int logged = 0;
        if (logged++ < 4) LOGI("ziluan: special line -> his (text language %d)", TextLang());
        return true;
    }
    return false;
}
// an officer's message (0xD6348 / 0xD6378): Cao Cao's (name number 11) officer-defeated line (line 18 of his class's
// lines, [0x597D00 + 4 * (25 * class + 18)]) gets Ziluan's
bool ZiluanOfficerText(uint32_t name, uint32_t text, uint32_t& out) {
    if (!g_on || (g_mirror && g_line < 0) || name != kCaoCaoName) return false;
    bool line18 = false;
    for (uint32_t c = 0; c < kOfficerClasses && !line18; c++)
        line18 = R32(kOfficerTexts + 4 * (kOfficerLines * c + kLineSlot)) == text;
    if (!line18) return false;
    const uint32_t g = GuestText(kOfficerText, TextLang());
    if (!g) return false;
    static int logged = 0;
    if (logged++ < 4) LOGI("ziluan: officer-defeated message -> his (text language %d)", TextLang());
    out = g;
    return true;
}

// a message about to go up in the message window (0xC7D50 / 0xC7BF0, its text the 5th argument), built by
// 0xD60E0 as "\x1bG<side><name>\x1bG7" + the line in quotes (English) or 「」 (Japanese slot): Cao Cao's
// officer-defeated line (line 18 of any officer slot's 25 in 0x597D00, 13 slots before 0x598248) gets Ziluan's
bool ZiluanMessage(uint32_t text, uint32_t& out) {
    if (!g_on || (g_mirror && g_line < 0) || !text || TextLang() < 0) return false;
    const char* p = static_cast<const char*>(::kernel::HostPtr(text));
    std::string m(p, strnlen(p, 480));
    const bool jp = R32(kJpText) == 1;
    const uint32_t name_at = R32((jp ? 0x237968u : kNameTable) + 4 * kCaoCaoName);
    if (!name_at || m.size() < 4 || m[0] != '\x1b' || m[1] != 'G') return false;
    const char* np = static_cast<const char*>(::kernel::HostPtr(name_at));
    const std::string head = m.substr(0, 3) + std::string(np, strnlen(np, 64)) + "\x1bG7";
    const std::string open = jp ? "\x81u" : " \"", close = jp ? "\x81v" : "\"";
    if (m.compare(0, head.size(), head) != 0) return false;
    std::string line = m.substr(head.size());
    if (line.size() < open.size() + close.size() || line.compare(0, open.size(), open) != 0 ||
        line.compare(line.size() - close.size(), close.size(), close) != 0) return false;
    line = line.substr(open.size(), line.size() - open.size() - close.size());
    bool line18 = false;
    for (uint32_t c = 0; c < 13 && !line18; c++) {
        const uint32_t t = R32(kOfficerTexts + 4 * (kOfficerLines * c + kLineSlot));
        if (t >= 0x10000 && t < 0x4000000) {
            const char* q = static_cast<const char*>(::kernel::HostPtr(t));
            line18 = line == std::string(q, strnlen(q, 256));
        }
    }
    if (!line18) return false;
    const uint32_t g = GuestText(kOfficerText, TextLang());
    if (!g) return false;
    const std::string want = head + open + static_cast<const char*>(::kernel::HostPtr(g)) + close;
    static uint32_t buf = 0;
    if (!buf) buf = mem::AllocSystem(512, 16);
    if (!buf || want.size() >= 512) return false;
    std::memcpy(::kernel::HostPtr(buf), want.c_str(), want.size() + 1);
    out = buf;
    static int logged = 0;
    if (logged++ < 4) LOGI("ziluan: officer-defeated message (window) -> his (text language %d)", TextLang());
    return true;
}

// sprintf (0x14F517, from lang_german.cpp's hook) with a message's format ("<name> \"<line>\"", 0x1D70D4..0x1D7104,
// the name and the line its %s arguments at [esp + 0xC] / [esp + 0x10]): Cao Cao's officer-defeated line, Ziluan's
void ZiluanSprintf(uint32_t esp) {
    if (!g_on || g_mirror || TextLang() < 0) return;
    const uint32_t f = R32(esp + 8);
    if (f != 0x1D70D4 && f != 0x1D70E4 && f != 0x1D70F4 && f != 0x1D7104) return;
    const uint32_t name = R32(esp + 0xC), text = R32(esp + 0x10);
    if (!name || !text) return;
    const bool jp = R32(kJpText) == 1;
    const uint32_t ours = R32((jp ? 0x237968u : kNameTable) + 4 * kCaoCaoName);
    auto str = [](uint32_t a, size_t n) {
        const char* q = static_cast<const char*>(::kernel::HostPtr(a));
        return std::string(q, strnlen(q, n));
    };
    if (name != ours && (!ours || str(name, 64) != str(ours, 64))) return;
    const std::string line = str(text, 256);
    bool line18 = false;
    // (the line from 0x597D00 + 4 * (25 * slot + line), the message's own numbering: the officer-defeated line its
    // line 6 there, seen in battle as entry 56, slot 2, though line 18 of the officer's text file)
    for (uint32_t k = 0; k < kOfficerClasses * kOfficerLines && !line18; k++)
        line18 = (k % kOfficerLines == 6 || k % kOfficerLines == kLineSlot) && R32(kOfficerTexts + 4 * k) == text;
    static int seen = 0;
    if (!line18) {
        int at = -1;   // (its place in 0x597D00's table, if there)
        for (uint32_t i = 0; i < kOfficerClasses * kOfficerLines && at < 0; i++)
            if (R32(kOfficerTexts + 4 * i) == text) at = int(i);
        if (seen++ < 12)
            LOGI("ziluan: his message, not the officer line: \"%s\" (from 0x%X, text entry %d)", line.c_str(), R32(esp), at);
        return;
    }
    const uint32_t g = GuestText(kOfficerText, TextLang());
    if (!g) return;
    W32(esp + 0x10, g);
    static int logged = 0;
    if (logged++ < 4) LOGI("ziluan: officer-defeated message -> his (sprintf, text language %d, from 0x%X)", TextLang(), R32(esp));
}

size_t ZiluanFilter(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got) {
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

// ---- his swords in battle: src/game/xl_weapon_meshes.cpp loads them whenever the pack has them (the game's weapon loader
// runs once, at the start) and asks ZiluanWeapon at each weapon mesh lookup
bool ZiluanSwords(const std::vector<uint8_t>*& pack, const std::vector<uint8_t>*& tex) {
    if (!g_pack.ready || g_pack.swords.empty()) return false;
    pack = &g_pack.swords, tex = &g_pack.swords_tex;
    return true;
}
namespace {
int TierOfId(uint32_t id) {
    for (uint32_t i = 0; i < kTiers; i++)
        if (kSwordIds[i] == id) return int(i);
    return -1;
}
int TierOfMesh(int mesh) {   // (61: the 3rd; the 4th is told apart by the weapon id)
    for (uint32_t i = 0; i < kTiers; i++)
        if (kSwordMeshes[i] == mesh) return int(i);
    return -1;
}
}  // namespace
// His C4 and C5 are Steel as his C6 is (X, 2026-12-21): the game gives Steel (troops die at once, an officer loses a quarter
// of his life) to a hit whose attack record has the weapon's element (+4 flag 0x40000: Cao Cao's and Ziluan's C6 rows) from
// a unit whose weapon has it ([unit + 0x280] 0x20000000: Cao Cao's 4th). These rows of his table (make_ziluan_moveset.py)
// count as having the flag: C4 161 and its second cut 216, C5 162 and 163 with his air slashes 217-222. Only for him
// (in a mirror match, the Ziluan player's unit).
constexpr uint32_t kSteel = 0x20000000;
bool ZiluanSteelRow(uint32_t unit) {
    if (!g_on || !g_pack.at_motion || !unit || G<uint8_t>(unit + 0x252) != kCaoCao || !(R32(unit + 0x280) & kSteel)) return false;
    if (g_mirror && !CostumeMirrorUnit(unit)) return false;
    const uint16_t row = G<uint16_t>(unit + 0x3C);
    return row == 161 || row == 216 || row == 162 || row == 163 || (row >= 217 && row <= 222);
}
// a weapon mesh about to be looked up (unit: the battle unit or an event actor's source unit, 0 an event command's; info the
// weapon's info record, 0 outside 0x45FE0): his sword's tier 0-4, -1 the game's mesh
int ZiluanWeapon(uint32_t unit, uint32_t info, int mesh) {
    (void)info;
    if (!g_on || g_pack.swords.empty() || (unit && G<uint8_t>(unit + 0x252) != kCaoCao)) return -1;
    const int by_mesh = TierOfMesh(mesh);
    int k = -1;
    if (unit) {
        k = by_mesh >= 0 ? TierOfId(G<uint8_t>(unit + 0x257)) : -1;
        if (k < 0) k = by_mesh;   // (an enemy Cao Cao with a weapon id of another's, holding his mesh)
    } else if (by_mesh >= 2) {    // no unit: his own meshes only (2 and 3 are other officers' swords too)
        k = by_mesh == 2 && G<uint8_t>(kEventWeapon) == kSwordIds[3] ? 3 : by_mesh;
    }
    if (k < 0) return -1;
    if (CpuModelWeapon(kCaoCao, unit) == 0) return -1;   // a CPU Cao Cao keeping the game's look by the Mods window's choice
    if (g_mirror && (!unit || !CostumeMirrorUnit(unit))) return -1;
    static const char* const kNames[kTiers] = {"Longsword", "General's Sword", "Commander's Sword", "Celestial Sword", "Lurking Luan"};
    if (g_sword_logs++ < 12) LOGI("ziluan: unit %08X mesh %d -> %s", unit, mesh, kNames[k]);
    return k;
}

// ---- his swords on the menus, as Kafka's katana (src/game/hutao.cpp's hooks at the pages' draws call these; its long-name
// packet draws "Commander's Sword", one letter past a page's 16)
namespace {
constexpr uint32_t kWeaponNames = 0x641C00;
const char* const kSwordNames[kTiers] = {"Longsword", "General's Sword", "Commander's Sword", "Celestial Sword", "Lurking Luan"};
uint32_t g_id_orig[kTiers] = {}, g_sword_str = 0, g_pics = 0;
bool g_names_his = false, g_grid_his = false;   // the page / the weapon grid being drawn is his

bool WearsHim(int p) {
    const uint32_t pl = kPlayers + kPlayerSize * uint32_t(p);
    return ZiluanReady() && !g_pack.swords.empty() && G<uint8_t>(pl + 0x64) && R32(pl + 0x58) == kCaoCao && G<uint8_t>(pl + 0x76) == 2;
}
// the page of player p (-1: nobody's, as the Database) is his; p not Cao Cao: any player who wears him
bool His(int p) {
    if (p < 0) return false;
    const uint32_t pl = kPlayers + kPlayerSize * uint32_t(p & 1);
    return G<uint8_t>(pl + 0x64) && R32(pl + 0x58) == kCaoCao ? WearsHim(p & 1) : WearsHim(0) || WearsHim(1);
}
}  // namespace
// a page of player p about to be drawn: the five names in the game's table
void ZiluanWeaponNames(int p) {
    g_names_his = His(p);
    if (!g_sword_str) {
        if (!g_names_his) return;
        g_sword_str = mem::AllocSystem(32 * kTiers, 16);
        if (!g_sword_str) return;
        for (uint32_t i = 0; i < kTiers; i++) {
            std::memcpy(::kernel::HostPtr(g_sword_str + 32 * i), kSwordNames[i], std::strlen(kSwordNames[i]) + 1);
            g_id_orig[i] = R32(kWeaponNames + 4 * kSwordIds[i]);
        }
        LOGI("ziluan: Cao Cao's swords named Ziluan's on his pages");
    }
    for (uint32_t i = 0; i < kTiers; i++) W32(kWeaponNames + 4 * kSwordIds[i], g_names_his ? g_sword_str + 32 * i : g_id_orig[i]);
}
void ZiluanWeaponGrid(int p) { g_grid_his = His(p); }
bool ZiluanLongName(uint32_t text) { return g_sword_str && text >= g_sword_str && text < g_sword_str + 32 * kTiers; }
// their pictures: entries after the Raiden Shogun's in the weapon picture tables (src/game/xl_weapons.cpp)
uint32_t ZiluanPictures() {
    if (!g_pack.ready || g_pack.pics.empty()) return 0;
    if (!g_pics) {
        g_pics = mem::AllocSystem(uint32_t(g_pack.pics.size()), 64);
        if (g_pics) std::memcpy(::kernel::HostPtr(g_pics), g_pack.pics.data(), g_pack.pics.size());
    }
    return g_pics ? kTiers : 0;
}
uint32_t ZiluanPictureFile(uint32_t k) { return g_pics + k % kTiers * kWeaponPicBytes; }
int ZiluanPictureHud(uint32_t id, int player) { return ZiluanPictures() && WearsHim(player) ? TierOfId(id) : -1; }
int ZiluanPictureShown(uint32_t id, uint32_t from) {   // (from: 0x89E00's return address)
    const int k = TierOfId(id);
    if (k < 0 || !ZiluanPictures()) return -1;
    bool his = false;
    if (from == 0x1E251 || from == 0x1E3FE || from == 0x1E5B9) his = His(EquipPagePlayer());   // the Weapon page
    else if (from == 0x2DC3C || from == 0x7D85A) his = g_names_his;                            // the panel, the box
    else if (from == 0x24531) his = g_grid_his;                                                // the weapon grid
    else if (from == 0x7DC3E) his = His(DropPicker());                                         // choose again
    return his ? k : -1;
}

// fv1.xwb being loaded (Dw3Wo2NuWaCpuBank, src/game/wo2_nuwa.cpp): every CPU Cao Cao of the battle wears the costume, so
// the lines there are Ziluan's, in the language chosen for the player bank. Not in a mirror match
void ZiluanCpuBank(X86Context& ctx) {
    if (!g_on || CpuCostumeKeepsVoice(kCaoCao) || !g_pv_in) return;
    std::lock_guard<std::mutex> lock(g_fv1_lock);
    const uint32_t per = CostumeCpuBank(ctx, kCaoCao, g_pv_bytes, g_fv1_at, g_fv1_bytes);
    if (per) LOGI("ziluan: the enemy Cao Caos' %u lines are Ziluan's", per);
}

}  // namespace dw3

namespace dw3 { void DongBaiSceneText(uint32_t caller); }   // src/game/dongbai.cpp
namespace dw3 { void GuinaifenSceneText(uint32_t caller); }   // src/game/guinaifen.cpp
namespace dw3 { void LingQiSceneText(uint32_t caller); }   // src/game/lingqi.cpp
// [[hook]] at 0x601A5: a scene paragraph's text just stored at [0x3C0568] (eax): Cao Cao's line gets Ziluan's, a quote Lu Ling Qi's
void Dw3ZiluanSceneText(X86Context& ctx, uint8_t* base) {
    (void)base;
    dw3::ZiluanSceneText(ctx.eax);
    dw3::LingQiSceneText(R32(ctx.ebp + 4));
    dw3::DongBaiSceneText(::kernel::R32(ctx.ebp + 4));   // a quote of Dong Zhuo's: Dong Bai's
    dw3::GuinaifenSceneText(::kernel::R32(ctx.ebp + 4));   // a quote of Ma Chao's: the one for his costume
}
// [[hook]] at 0xD6348: an officer's message in the Japanese slot's text: ecx its speaker's name number, eax the line
void Dw3ZiluanOfficerTextJp(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t t;
    if (dw3::ZiluanOfficerText(ctx.ecx, ctx.eax, t)) ctx.eax = t;
}
// [[hook]] at 0xD6378: ... in the English slot's text: eax its speaker's name number, edx the line
void Dw3ZiluanOfficerTextEn(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t t;
    if (dw3::ZiluanOfficerText(ctx.eax, ctx.edx, t)) ctx.edx = t;
}
// [[hook]] at 0x1517C, a hit's damage about to be worked out (attacker [ebp + 8]); on_true 0x15192, Steel's
bool Dw3ZiluanSteel(X86Context& ctx, uint8_t* base) {
    (void)base;
    return dw3::ZiluanSteelRow(::kernel::R32(ctx.ebp + 8));
}
// [[hook]] at 0x8B3C0, a charge attack's glow on the weapon ([esp + 0x10] the unit); on_true 0x8B41C, Steel's
bool Dw3ZiluanSteelGlow(X86Context& ctx, uint8_t* base) {
    (void)base;
    return dw3::ZiluanSteelRow(::kernel::R32(ctx.esp + 0x10));
}
// [[hook]] at 0xC6211 / 0xC6254: a special line's text (eax / edx) about to be sprintf'd into its message
void Dw3ZiluanSpecialTextJp(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t t;
    if (dw3::ZiluanSpecialText(ctx.eax, t)) ctx.eax = t;
}
void Dw3ZiluanSpecialTextEn(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t t;
    if (dw3::ZiluanSpecialText(ctx.edx, t)) ctx.edx = t;
}
// [[hook]] at 0xC7D50 / 0xC7BF0 (entry): a message window's text, the 5th argument
void Dw3ZiluanMessage(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t t;
    if (dw3::ZiluanMessage(::kernel::R32(ctx.esp + 0x14), t)) ::kernel::W32(ctx.esp + 0x14, t);
}
