// Dong Bai's costumes, his granddaughter for Dong Zhuo: two costume stops (values 2 and 3: her purple dress, her plaid
// one) from an add-on pack made from the user's own Dynasty Warriors 9 by tools\mods\dw9. Nothing of it ships with the
// port: with the pack absent the stops don't exist.
// - She has his sword and his moves. Her height: hips at 85 where his motions write 127; her hand is smaller, and nearer the
//   hilt than his (Dw3DongBaiHips). No reach factor: in his swings her sword's point gets as far out as his (median 1.00).
// - The women's retreat and death scenes (battle\dongbai_scenes.bin), as Hu Tao's (Dw3DongBaiScene).
// - Voices in English, Japanese and Chinese by the Vocals setting, any other vocals English (voices\en, jp, zh): the combat
//   bank, for a CPU's or bodyguard's too, and the officer-defeated line with what that clip says in the text language shown
//   (battle\dongbai_officer.bin). The same for Dong Zhuo's seven quotes (voices\*\quote_*.wav, battle\dongbai_quotes.bin):
//   his three on meeting a player, his three retreats, his death. One the pack lacks stays his.
// - Beside Dong Zhuo in his own outfit she takes the second model slot (the costume mirror, src/game/wo2_nuwa.cpp); with
//   both dresses worn in a battle player 1's is the type's and the other the second (as Hu Tao's two). Name, voice and line are
//   the wearers' only.
#include <algorithm>
#include <cctype>
#include <cmath>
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
#include "game/xl_bodyguards.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
uint32_t XlArchiveAppend(const std::vector<uint8_t>& data);   // src/game/xl_mode.cpp
uint32_t ServedPack();                                         // src/game/lang_german.cpp: 1 German, 2 French, 3 with 日本語, 4 a slot pack
uint32_t SlotPack();                                           // src/game/lang_korean.cpp: 1 Korean, 2-3 中文
bool SlotPackActive();
uint32_t VocalsDub();                                          // src/game/voices.cpp: 0 English, 1 Japanese, 2 German, 3 French, 4 Korean, 5-6 中文
void CostumeMirrorStart(uint32_t type, int player, const uint32_t* files, const uint32_t* at, const uint32_t* size,
                        int n, const std::vector<uint8_t>* ini);   // src/game/wo2_nuwa.cpp
bool CostumeMirrorUnit(uint32_t unit);
void CostumeMirrorEnd();
uint32_t CostumeCpuBank(X86Context& ctx, uint32_t officer, const std::vector<uint8_t>& voice, uint64_t& at,
                        std::vector<uint8_t>& bytes);
void DongBaiBattle(bool on, int look, int cpu);
}

namespace {
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kDong = 17, kNodes = 78, kIniBytes = 3440;   // his officer and model type, his skeleton's nodes and file size
constexpr float kHisHips = 127.0f, kWomenHips = 111.0f;         // ... hips; those the women's scene motions are written for
constexpr float kGrip = 0.4f;   // the hilt's way from her hand's middle, of his (tools\mods\dw9\preview_sword.py)
constexpr uint32_t kFileTable = 0x22F740, kCacheFlags = 0x371330;
constexpr uint32_t kRow = 0x21B140 + 0x120 * kDong;       // u16: +4 / +6 model, +8 / +A texture, +14 face motion, +1C alternate, +20 .INI
constexpr uint32_t kPvTable = 0x205D60 + 16 * kDong;      // sector, size in pv.bns
constexpr uint32_t kPvSector = 0xE000, kLineSector = 0x58000;   // past pv.bns, past voice_us.bns (Lu Ling Qi's 0xD000, 0x50000)
constexpr uint32_t kPlayers = 0x4117B8, kPlayerSize = 0x78;     // +0x58 character, +0x64 present, +0x76 costume
constexpr uint32_t kPicBytes = 0x1E800, kFaceBytes = 0x40 + 0x40 * 0x50 + 0x400, kGameOverBytes = 0x46800;
constexpr uint32_t kNameCell = 330, kNameTable = 0x237568, kNameTableJp = 0x237968;   // her name's spare cell of name_us.tm2 (331-335: the other packs')
constexpr uint32_t kCellW = 128, kCellH = 24, kNameCells = 4;   // latin, jp, kr, zh
constexpr uint32_t kLineFirst = 0x1F3A08, kOfficerTexts = 0x597D00;   // the officer-defeated line
constexpr uint32_t kVoices = 3, kTextLangs = 6;              // English, Japanese, Chinese; en, jp, kr, zh, de, fr
constexpr const char* kVoiceDir[kVoices] = {"en", "jp", "zh"};
// an officer's quotes: clip s16 [kQuoteFirst + 2 * officer] + kind (0x174C0), the scene's kind, officer and text shown
constexpr uint32_t kQuotes = 7, kQuoteFirst = 0x1F37D0, kSceneQuote = 0x3C0561, kSceneOfficer = 0x3C08F4, kShown = 0x3C0568;
constexpr uint32_t kQuoteStep = 0x100;   // sectors from the officer-defeated line to a quote, and on (Lu Ling Qi's too)
constexpr const char* kQuoteFile[kQuotes] = {"meet1", "meet2", "meet3", "retreat1", "retreat2", "retreat3", "death"};
constexpr const char* kLookName[2] = {"purple", "plaid"};

struct Look {
    std::vector<uint8_t> model, tex, ini, fa, face, art, gameover;
    uint32_t at_model = 0, at_tex = 0, at_ini = 0, at_fa = 0;
    float hips = 0;   // her hips' height
    bool ready = false;
};
struct Pack {
    Look look[2];
    std::vector<uint8_t> names, scenes, voice[kVoices], line[kVoices], quote[kVoices][kQuotes];
    std::string name_text, text[kVoices][kTextLangs], quote_text[kVoices][kQuotes][kTextLangs];
} g_pack;
struct Swap {
    uint32_t file, at, size, orig[3];
};
bool g_enabled = true;   // settings.toml mod_dongbai

// this battle's
bool g_on = false;
int g_look = 0;           // the dress in the type's slot, or (g_mirror) in the second one
bool g_mirror = false;    // the type's slot is Dong Zhuo's, hers the second
bool g_both = false;      // the other dress is in the second slot: everyone of the type is her
bool g_name_on = false, g_pv_in = false, g_pv_written = false;
std::vector<Swap> g_swaps;
uint32_t g_name_orig = 0, g_pv_orig[2] = {}, g_pv_mine[2] = {};
int g_voice = -1, g_line = -1, g_quotes = -1;   // the languages, -1 none
std::vector<uint8_t> g_pv_bytes, g_cpu_bytes;
uint64_t g_cpu_at = 0;
std::mutex g_cpu_lock;   // fv1.xwb's clips past the file's end, from the loader hook to the battle's end
uint32_t g_name_guest = 0, g_text_guest[kVoices][kTextLangs] = {};
uint32_t g_quote_guest[kVoices][kQuotes][kTextLangs] = {}, g_last_guest[kVoices][kTextLangs] = {};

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
int LookOf(uint32_t costume) { return costume == 2 || costume == 3 ? int(costume - 2) : -1; }
// player p is there as Dong Zhuo: 0 / 1 in that dress of hers, -1 in his own outfit, -2 not Dong Zhuo
int Worn(uint32_t p) {
    const uint32_t pl = kPlayers + kPlayerSize * p;
    if (!G<uint8_t>(pl + 0x64) || R32(pl + 0x58) != kDong) return -2;
    const int k = LookOf(G<uint8_t>(pl + 0x76));
    return k >= 0 && !g_pack.look[k].ready ? -1 : k;
}
// a battle unit (or a cutscene's actor) that is her: 0 / 1 the dress, -1 not
int Hers(uint32_t unit) {
    if (!g_on || !unit || G<uint8_t>(unit + 0x252) != kDong) return -1;
    const bool second = dw3::CostumeMirrorUnit(unit);   // (no second slot: false)
    if (g_mirror) return second ? g_look : -1;
    return g_both && second ? 1 - g_look : g_look;
}
// the officer-defeated line is a player's, found by the officer: hers unless a player is Dong Zhuo in his own outfit, or
// the CPU's copies alone wear her beside other ones
bool LineHers() {
    if (!g_on || g_line < 0) return false;
    const int a = Worn(0), b = Worn(1);
    return a != -1 && b != -1 && (a >= 0 || b >= 0 || !g_mirror);
}
// the scenes' Dong Zhuo (30 actors, +0x294 in use): 1 her, 0 himself, -1 none there
int SceneActor() {
    for (uint32_t i = 0; i < 30; i++)
        if (const uint32_t a = 0x3C0990 + 0x2A0 * i; G<uint8_t>(a + 0x294) && G<uint8_t>(a + 0x252) == kDong) return Hers(a) >= 0;
    return -1;
}
// quote q of Dong Zhuo's is hers now: a scene's, or a Warrior bodyguard's last words (src/game/xl_warrior.cpp)
bool QuoteHers(uint32_t q) {
    if (!g_on || g_quotes < 0 || g_pack.quote[g_quotes][q].empty()) return false;
    if (!g_mirror) return true;
    if (const int a = SceneActor(); a >= 0) return a == 1;
    return dw3::xlbg::WarriorMode() && G<uint8_t>(kPlayers + 0x74) == 1 && G<uint8_t>(kPlayers + 0x75) == kDong && LookOf(dw3::WarriorCostume(0)) == g_look;
}
// the text language served: 0 English, 1 日本語, 2 한국어, 3 中文, 4 Deutsch, 5 Français
int TextLang() {
    if (R32(0x2469D0) == 1) return dw3::SlotPackActive() ? (dw3::SlotPack() == 1 ? 2 : 3) : 1;
    const uint32_t p = dw3::ServedPack();
    return p == 1 ? 4 : p == 2 ? 5 : 0;
}

void LoadShared(const std::filesystem::path& dir) {   // what both dresses share, each part optional
    Pack& p = g_pack;
    for (uint32_t v = 0; v < kVoices; v++) {
        const std::filesystem::path d = dir / "voices" / kVoiceDir[v];
        p.voice[v] = Read(d / "pv17_dongbai.wbnd"), p.line[v] = Read(d / "officer_line.wav");
        if (!p.voice[v].empty() && !Wbnd10(p.voice[v])) {
            LOGW("dongbai: voices\\%s\\pv17_dongbai.wbnd not a 10-entry WBND, not used", kVoiceDir[v]);
            p.voice[v].clear();
        }
        if (!p.line[v].empty() && (!Magic(p.line[v], "RIFF", 0x40) || p.line[v][0x14] != 0x69 || std::memcmp(p.line[v].data() + 0x28, "data", 4))) {
            LOGW("dongbai: voices\\%s\\officer_line.wav not an Xbox ADPCM clip, not used", kVoiceDir[v]);
            p.line[v].clear();
        }
        for (uint32_t q = 0; q < kQuotes; q++) {
            std::vector<uint8_t>& w = p.quote[v][q];
            w = Read(d / (std::string("quote_") + kQuoteFile[q] + ".wav"));
            if (w.empty() || (Magic(w, "RIFF", 0x40) && w[0x14] == 0x69 && !std::memcmp(w.data() + 0x28, "data", 4) && w.size() <= kQuoteStep * 2048)) continue;
            LOGW("dongbai: voices\\%s\\quote_%s.wav not an Xbox ADPCM clip, not used", kVoiceDir[v], kQuoteFile[q]);
            w.clear();
        }
    }
    // "LQQT", u32 voices, u32 quotes, u32 text languages, voices x quotes x languages x {u16 size, text}
    {
        const std::vector<uint8_t> t = Read(dir / "battle" / "dongbai_quotes.bin");
        bool ok = Magic(t, "LQQT", 16) && R32Of(t, 4) == kVoices && R32Of(t, 8) == kQuotes && R32Of(t, 12) == kTextLangs;
        size_t at = 16;
        for (uint32_t i = 0; ok && i < kVoices * kQuotes * kTextLangs; i++) {
            const size_t n = at + 2 <= t.size() ? t[at] | t[at + 1] << 8 : 0x10000;
            ok = n < 240 && at + 2 + n <= t.size();
            if (ok) p.quote_text[i / (kQuotes * kTextLangs)][i / kTextLangs % kQuotes][i % kTextLangs].assign(reinterpret_cast<const char*>(t.data()) + at + 2, n), at += 2 + n;
        }
        if (!ok && !t.empty()) LOGW("dongbai: battle\\dongbai_quotes.bin not as expected, her quotes not used");
        for (uint32_t v = 0; v < kVoices; v++)   // a quote is heard only with its words
            for (uint32_t q = 0; q < kQuotes; q++)
                if (!ok || p.quote_text[v][q][0].empty()) p.quote[v][q].clear();
    }
    // "HTSC", u32 clips, {u32 row, u32 bytes} each, the clips (make_hutao_scenes.py)
    p.scenes = Read(dir / "battle" / "dongbai_scenes.bin");
    size_t end = 8 + 8 * 2;
    for (uint32_t i = 0; i < 2; i++) end = ((end + 15) & ~size_t(15)) + R32Of(p.scenes, 12 + 8 * i);
    if (!Magic(p.scenes, "HTSC", 40) || R32Of(p.scenes, 4) != 2 || end != p.scenes.size()) {
        if (!p.scenes.empty()) LOGW("dongbai: battle\\dongbai_scenes.bin not as expected, not used");
        p.scenes.clear();
    }
    // "LQTX", u32 voices, u32 text languages, voices x languages x {u16 size, text}
    const std::vector<uint8_t> t = Read(dir / "battle" / "dongbai_officer.bin");
    bool ok = Magic(t, "LQTX", 12) && R32Of(t, 4) == kVoices && R32Of(t, 8) == kTextLangs;
    size_t at = 12;
    for (uint32_t i = 0; ok && i < kVoices * kTextLangs; i++) {
        const size_t n = at + 2 <= t.size() ? t[at] | t[at + 1] << 8 : 0x10000;
        ok = n < 120 && at + 2 + n <= t.size();
        if (ok) p.text[i / kTextLangs][i % kTextLangs].assign(reinterpret_cast<const char*>(t.data()) + at + 2, n), at += 2 + n;
    }
    if (!ok) {
        if (!t.empty()) LOGW("dongbai: battle\\dongbai_officer.bin not as expected, the officer line's text kept");
        for (auto& v : p.text)
            for (std::string& s : v) s.clear();
    }
    const std::vector<uint8_t> n = Read(dir / "portrait" / "dongbai_names.bin");
    const size_t cells = size_t(kNameCells) * kCellW * kCellH;
    if (Magic(n, "ZLNM", 17 + cells) && R32Of(n, 4) == kNameCells && R32Of(n, 8) == kCellW && R32Of(n, 12) == kCellH &&
        n.size() >= 17 + cells + n[16 + cells]) {
        p.names.assign(n.begin() + 16, n.begin() + 16 + cells);
        p.name_text.assign(reinterpret_cast<const char*>(n.data()) + 17 + cells, n[16 + cells]);
    } else if (!n.empty()) {
        LOGW("dongbai: portrait\\dongbai_names.bin not as expected, the officer's name kept");
    }
}
}  // namespace

namespace dw3 {

// image loaded (XlLoaded): <exe dir>\mods\dongbai, its battle files past the archive's end
void DongBaiLoad() {
    const std::filesystem::path dir = app::ExeDir() / "mods" / "dongbai", b = dir / "battle", q = dir / "portrait";
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) return;   // no pack: no stops, no log noise
    for (int k = 0; k < 2; k++) {
        Look& l = g_pack.look[k];
        const std::string s = kLookName[k];
        l.model = Read(b / (s + ".xkm")), l.tex = Read(b / (s + ".xft")), l.ini = Read(b / (s + ".ini")), l.fa = Read(b / (s + ".fa"));
        l.face = Read(q / (s + "_face.tim2")), l.art = Read(q / (s + "_art.bin")), l.gameover = Read(q / (s + "_gameover.bin"));
        if (!Magic(l.gameover, "TIM2", kGameOverBytes)) l.gameover.clear();
        if (!Magic(l.model, "XKMD", 0x100) || !Magic(l.tex, "XFTX", 0x100) || l.ini.size() != kIniBytes || !Magic(l.face, "TIM2", kFaceBytes) ||
            !Magic(l.art, "TIM2", kPicBytes)) {
            LOGW("dongbai: %s: a file of the %s dress missing or not as expected, not used", dir.string().c_str(), kLookName[k]);
            continue;
        }
        std::memcpy(&l.hips, l.ini.data() + 4 + 8 * kNodes + 24 + 4, 4);   // node 0's place, y
        l.hips = std::fabs(l.hips);
        if (!(l.hips > 40 && l.hips < 200)) l.hips = kHisHips;
        l.at_model = XlArchiveAppend(l.model), l.at_tex = XlArchiveAppend(l.tex), l.at_ini = XlArchiveAppend(l.ini);
        if (!l.fa.empty()) l.at_fa = XlArchiveAppend(l.fa);
        l.ready = true;
    }
    if (!g_pack.look[0].ready && !g_pack.look[1].ready) return;
    LoadShared(dir);
    const Pack& p = g_pack;
    uint32_t quotes = 0;
    for (const auto& v : p.quote)
        for (const std::vector<uint8_t>& w : v) quotes += !w.empty();
    auto langs = [](const std::vector<uint8_t> (&v)[kVoices]) {
        std::string l;
        for (uint32_t i = 0; i < kVoices; i++)
            if (!v[i].empty()) l += std::string(l.empty() ? "" : " + ") + kVoiceDir[i];
        return l.empty() ? std::string("none") : l;
    };
    LOGI("dongbai: pack loaded (%s%s, hips %.1f / %.1f, name %s, voices %s, officer line %s, quotes %u of %u, scenes %s)", p.look[0].ready ? "purple" : "no purple",
         p.look[1].ready ? " + plaid" : "", p.look[0].hips, p.look[1].hips, p.names.empty() ? "his" : "own", langs(p.voice).c_str(),
         langs(p.line).c_str(), quotes, kVoices * kQuotes, p.scenes.empty() ? "none" : "own");
}

// the Mods screen's switch (settings.toml mod_dongbai, on by default): off = no stops, nothing swapped
bool& DongBaiOn() { return g_enabled; }
bool DongBaiInstalled(int k) { return (k == 0 || k == 1) && g_pack.look[k].ready; }
bool DongBaiAnyInstalled() { return DongBaiInstalled(0) || DongBaiInstalled(1); }
bool DongBaiReady(int k) { return DongBaiInstalled(k) && g_enabled; }
const uint8_t* DongBaiArt(int k) { return DongBaiReady(k) ? g_pack.look[k].art.data() : nullptr; }
const uint8_t* DongBaiFace(int k) { return DongBaiReady(k) ? g_pack.look[k].face.data() : nullptr; }
const uint8_t* DongBaiGameOver(int k) { return DongBaiReady(k) && !g_pack.look[k].gameover.empty() ? g_pack.look[k].gameover.data() : nullptr; }

// media\name_us.tm2 about to be converted: her cell for the served language into spare cell 330 (as HuTaoNameCell)
void DongBaiNameCell(uint8_t* file, size_t size) {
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
bool DongBaiNameActive() { return g_name_on; }
uint32_t DongBaiNameNumber(uint32_t n) { return g_name_on && n == kDong ? kNameCell : n; }
uint32_t DongBaiUnitName(uint32_t unit, uint32_t n) { return n == kDong && !g_pack.names.empty() && Hers(unit) >= 0 ? kNameCell : n; }

namespace {
void NameSwap(bool on) {   // the name pictures (all languages) and the messages' name (the English table)
    if (on && !g_pack.names.empty()) {
        g_name_on = true;
        const uint32_t at = kNameTable + 4 * kDong;
        if (!g_name_orig && ServedPack() < 3 && GuestString(g_name_guest, g_pack.name_text)) g_name_orig = R32(at), W32(at, g_name_guest);
    } else if (!on) {
        if (g_name_orig && R32(kNameTable + 4 * kDong) == g_name_guest) W32(kNameTable + 4 * kDong, g_name_orig);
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
void DongBaiPvTable(bool mine) { PvWrite(mine && g_on && !g_mirror); }   // around each pv.bns open (src/game/voices.cpp)
// player p's bank about to be read (0x1802F, src/game/wo2_nuwa.cpp Dw3Wo2MirrorVoice), its officer c: hers for who wears her
void DongBaiMirrorVoice(uint32_t c, int p) {
    if (c == kDong && g_on && g_pv_in) PvWrite(Worn(uint32_t(p)) >= 0);
}

// her files in (a battle's start, somebody present wears her) or the stock ones back (its end). look: the dress when no
// player wears one; cpu: the dress of the CPU's copies beside a player in the other (-1: none), as HuTaoBattle
void DongBaiBattle(bool on, int look, int cpu) {
    if (on && (!g_enabled || !DongBaiAnyInstalled())) return;
    if (on && g_on) DongBaiBattle(false, 0, -1);   // a battle left without its end (soft reset): start clean
    if (on == g_on) return;
    if (on) {
        const uint32_t m1 = G<uint16_t>(kRow + 4), m2 = G<uint16_t>(kRow + 6), t1 = G<uint16_t>(kRow + 8), t2 = G<uint16_t>(kRow + 0xA),
                       alt = G<uint16_t>(kRow + 0x1C), ini = G<uint16_t>(kRow + 0x20), fa = G<uint16_t>(kRow + 0x14);
        LOGI("dongbai: Dong Zhuo's model row: model %u / %u, texture %u / %u, alternate %u, skeleton %u, face %u", m1, m2, t1, t2, alt, ini, fa);
        int mine = -1, other = -1;
        const int worn[2] = {Worn(0), Worn(1)};
        for (int p = 0; p < 2; p++)
            if (worn[p] != -2) (worn[p] >= 0 ? mine : other) = p;
        g_look = mine >= 0 ? worn[mine] : look == 1 ? 1 : 0;
        if (!g_pack.look[g_look].ready) g_look = 1 - g_look;
        // both dresses: player 1's is the type's, the other in the second slot for player 2, or for the player's own officer
        // as bodyguard, or for the CPU's copies
        const bool players = worn[0] >= 0 && worn[1] >= 0 && worn[0] != worn[1];
        if (players) g_look = worn[0];
        bool guard = false;
        if (!players && mine >= 0 && worn[1 - mine] == -2 && CpuCostumeWarrior(kDong)) {
            const uint32_t pl = kPlayers + kPlayerSize * uint32_t(mine);
            const int his = G<uint8_t>(pl + 0x74) == 1 && G<uint8_t>(pl + 0x75) == kDong ? LookOf(WarriorCostume(uint32_t(mine))) : -1;
            guard = his >= 0 && his != g_look;
        }
        g_both = (players || guard || (cpu >= 0 && cpu != g_look)) && g_pack.look[1 - g_look].ready;
        g_mirror = !g_both && ((mine >= 0 && other >= 0) || CpuMirrorForced(kDong));
        const Look& l = g_pack.look[g_look];
        auto second = [&](const Look& o, int player) {
            const uint32_t n[4] = {uint32_t(o.model.size()), uint32_t(o.tex.size()), uint32_t(o.ini.size()), uint32_t(o.fa.size())};
            const uint32_t files[5] = {m1, m2 != m1 ? m2 : 0u, t1, ini, o.at_fa ? fa : 0u};
            const uint32_t at[5] = {o.at_model, o.at_model, o.at_tex, o.at_ini, o.at_fa}, size[5] = {n[0], n[0], n[1], n[2], n[3]};
            CostumeMirrorStart(kDong, player, files, at, size, 5, &o.ini);
        };
        g_swaps.clear();
        if (g_mirror) {
            second(l, mine);
        } else {
            auto add = [&](uint32_t file, uint32_t at, size_t size) {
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
            add(fa, l.at_fa, l.fa.size());
            for (const Swap& s : g_swaps) {
                const uint32_t e = kFileTable + 16 * s.file;
                W32(e, s.at), W32(e + 4, (s.size + 2047) / 2048), W32(e + 8, s.size);
                DropCopy(s.file);
            }
            // (after the files above: what the second slot's pass puts back is the type's dress)
            if (g_both) second(g_pack.look[1 - g_look], players ? 1 : -1);
        }
        // the language: Chinese with a Chinese dub, Japanese with the Japanese one, else English; one the pack lacks: any it has
        const uint32_t dub = VocalsDub();
        const int want = dub >= 5 ? 2 : dub == 1 ? 1 : 0;
        auto pick = [&](const std::vector<uint8_t> (&v)[kVoices]) {
            for (int i : {want, 0, 1, 2})
                if (!v[i].empty()) return i;
            return -1;
        };
        g_voice = pick(g_pack.voice), g_line = pick(g_pack.line);
        g_quotes = g_line;   // (one language: a quote it lacks is his)
        g_on = true;
        if (g_voice >= 0) {
            const std::vector<uint8_t>& v = g_pack.voice[g_voice];
            g_pv_bytes = v;   // (whole sectors: the loader reads 0x50 past its size)
            g_pv_bytes.resize((v.size() + 0x50 + 2047) / 2048 * 2048);
            g_pv_mine[0] = kPvSector, g_pv_mine[1] = uint32_t(v.size());
            g_pv_in = true;
            PvWrite(!g_mirror);
        }
        if (!g_mirror) NameSwap(true);
        LOGI("dongbai: the %s dress in %s%s, player %d wears her, player %d is Dong Zhuo; voices %s, officer line %s", kLookName[g_look],
             g_mirror ? "the second model slot" : "the type's slot", g_both ? ", the other in the second" : "", mine + 1, other + 1,
             g_voice < 0 ? "his" : kVoiceDir[g_voice], g_line < 0 ? "his" : kVoiceDir[g_line]);
    } else {
        if (CostumeMirrorType() == kDong) CostumeMirrorEnd();   // first: its files, still in or not, went over these
        for (const Swap& s : g_swaps) {
            for (int j = 0; j < 3; j++) W32(kFileTable + 16 * s.file + 4 * j, s.orig[j]);
            DropCopy(s.file);
        }
        g_swaps.clear();
        PvWrite(false);
        g_pv_in = false;
        g_voice = g_line = g_quotes = -1;
        {
            std::lock_guard<std::mutex> lock(g_cpu_lock);
            g_cpu_at = 0;
            g_cpu_bytes.clear();
        }
        g_mirror = g_both = false;
        NameSwap(false);
        g_on = false;
        LOGI("dongbai: Dong Zhuo's own files back");
    }
}

// the battle's models loaded (Dw3XlTacticsSkeleton, 0x45F89): her skeleton over the copy read for the type's list entry
// (the second slot's: CostumeMirrorSkeleton)
void DongBaiSkeleton(uint32_t entry, uint32_t ini) {
    if (!g_on || g_mirror || !ini || entry == CostumeMirrorEntry()) return;
    const std::vector<uint8_t>& d = g_pack.look[g_look].ini;
    std::memcpy(::kernel::HostPtr(ini), d.data(), d.size());
    LOGI("dongbai: Dong Zhuo's skeleton read (list entry %u) -> the costume's own", entry);
}

// ---- her quotes ----
// a scene paragraph's text just set (0x601A5, src/game/ziluan.cpp); caller: where 0x60140 returns to, 0x6028C for a quote.
// (The lips go by the text the game has, which it keeps in hand)
void DongBaiSceneText(uint32_t caller) {
    const uint32_t q = G<uint8_t>(kSceneQuote);
    if (caller != 0x6028C || q >= kQuotes || G<uint8_t>(kSceneOfficer) != kDong || !QuoteHers(q)) return;
    const int lang = TextLang();
    const std::string& s = g_pack.quote_text[g_quotes][q][lang];
    if (const uint32_t g = GuestString(g_quote_guest[g_quotes][q][lang], s.empty() ? g_pack.quote_text[g_quotes][q][0] : s)) W32(kShown, g);
    LOGI("dongbai: scene quote %s: hers (%s voice, text language %d)", kQuoteFile[q], kVoiceDir[g_quotes], lang);
}
// a Warrior bodyguard's last words with officer c's death quote (a message: no newline): hers, or 0
uint32_t DongBaiLastWords(uint32_t c) {
    if (c != kDong || !QuoteHers(kQuotes - 1)) return 0;
    const int lang = TextLang();
    std::string s = g_pack.quote_text[g_quotes][kQuotes - 1][lang];
    if (s.empty()) s = g_pack.quote_text[g_quotes][kQuotes - 1][0];
    while (!s.empty() && s.back() == '\n') s.pop_back();
    return GuestString(g_last_guest[g_quotes][lang], s);
}

// the officer-defeated line and the quotes: a clip's table entry (src/game/xl_extend.cpp), the sectors, the message
bool DongBaiClip(uint32_t clip, uint32_t word, uint32_t& out) {
    const uint32_t q = clip - uint32_t(int32_t(G<int16_t>(kQuoteFirst + 2 * kDong)));
    if (g_on && q < kQuotes && QuoteHers(q)) {
        out = word ? uint32_t(g_pack.quote[g_quotes][q].size()) : kLineSector + kQuoteStep * (1 + q);
        return true;
    }
    if (!g_on || clip != uint32_t(int32_t(G<int16_t>(kLineFirst + 2 * kDong)) + 18 + 0xB46) || !LineHers()) return false;
    out = word ? uint32_t(g_pack.line[g_line].size()) : kLineSector;
    return true;
}
size_t DongBaiLineRead(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got) {
    if (!g_on || (!EndsWith(xbox, "\\VOICE_US.BNS") && !EndsWith(xbox, "\\VOICE_ADPCM.BNS"))) return got;
    if (g_line >= 0) got = Serve(uint64_t(kLineSector) * 2048, g_pack.line[g_line], pos, buf, want, got);
    for (uint32_t q = 0; g_quotes >= 0 && q < kQuotes; q++)
        got = Serve(uint64_t(kLineSector + kQuoteStep * (1 + q)) * 2048, g_pack.quote[g_quotes][q], pos, buf, want, got);
    return got;
}
// sprintf (0x14F517) with a message's format ("<name> \"<line>\"", as KafkaSprintf): the words of the clip that is heard
void DongBaiSprintf(uint32_t esp) {
    if (!LineHers()) return;
    const uint32_t f = R32(esp + 8);
    if (f != 0x1D70D4 && f != 0x1D70E4 && f != 0x1D70F4 && f != 0x1D7104) return;
    const uint32_t name = R32(esp + 0xC), text = R32(esp + 0x10), ours = R32((R32(0x2469D0) == 1 ? kNameTableJp : kNameTable) + 4 * kDong);
    if (!name || !text || !ours) return;
    if (name != ours && std::strncmp(static_cast<const char*>(::kernel::HostPtr(name)), static_cast<const char*>(::kernel::HostPtr(ours)), 64)) return;
    bool line = false;
    for (uint32_t k = 0; k < 80 * 25 && !line; k++) line = (k % 25 == 6 || k % 25 == 18) && R32(kOfficerTexts + 4 * k) == text;
    if (!line) return;
    const int lang = TextLang();
    const uint32_t g = GuestString(g_text_guest[g_line][lang], g_pack.text[g_line][lang]);
    if (!g) return;
    W32(esp + 0x10, g);
    if (R32(0x2469D0) != 1 && GuestString(g_name_guest, g_pack.name_text)) W32(esp + 0xC, g_name_guest);   // (beside a Dong Zhuo too)
    static int told = 0;
    if (told++ < 4) LOGI("dongbai: officer-defeated message: hers (%s voice, text language %d)", kVoiceDir[g_line], lang);
}

// the archive read filter (src/game/xl_mode.cpp): her voice bank past pv.bns's end, her CPU clips past fv1.xwb's
size_t DongBaiFilter(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got) {
    if (!g_on || !g_pv_in) return got;
    if (EndsWith(xbox, "\\PV.BNS")) return Serve(uint64_t(kPvSector) * 2048, g_pv_bytes, pos, buf, want, got);
    if (EndsWith(xbox, "\\FV1.XWB")) {
        std::lock_guard<std::mutex> lock(g_cpu_lock);
        if (g_cpu_at) return Serve(g_cpu_at, g_cpu_bytes, pos, buf, want, got);
    }
    return got;
}
// fv1.xwb being loaded (Dw3Wo2NuWaCpuBank): Dong Zhuo's CPU lines are hers; a unit that isn't her says his (CpuVoiceShout)
void DongBaiCpuBank(X86Context& ctx) {
    if (!g_on || g_voice < 0) return;
    std::lock_guard<std::mutex> lock(g_cpu_lock);
    if (const uint32_t per = CostumeCpuBank(ctx, kDong, g_pack.voice[g_voice], g_cpu_at, g_cpu_bytes)) LOGI("dongbai: Dong Zhuo's %u CPU lines are hers", per);
}
// whose lines a unit has from that bank: 1 hers, 0 his own, -1 not Dong Zhuo, or no Dong Bai in this battle
int DongBaiShout(uint32_t unit) {
    if (!g_on || g_voice < 0 || !unit || G<uint8_t>(unit + 0x252) != kDong) return -1;
    return Hers(unit) >= 0;
}
}  // namespace dw3

// Her height and hands. [[hook]] at 0x74C79, a node's local matrix (ebp) just made from its motion, for every battle unit
// and cutscene actor (edi; +0xB8 its unit, +0xBC its nodes, +0xC8 its place; esi the node), as Dw3LingQiHips:
// - node 0's height, which his motions write for his hips, is made hers, but not on a horse, where node 0 hangs from the
//   saddle and not from her place in the world (0x4638C). The retreat and death scenes' motions (the stage's event bank, set
//   0x27, rows 0x55-0x59) are one for every woman, written for hips at 111: hers of that
// - the grips (32, 33) lie in his palm, 3 units from the hand's middle: in hers, that much nearer. A motion that takes the
//   weapon far off the hand keeps its way, and along the hilt (y) nothing changes
void Dw3DongBaiHips(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_on) return;
    const uint32_t actor = ctx.edi, node = ctx.esi;
    if (G<uint8_t>(actor + 0xD2) != 0) return;
    const uint32_t nodes = R32(R32(actor + 0xBC) + 8), i = (node - nodes) / 0xA0;
    if ((i != 0 && i != 32 && i != 33) || node != nodes + 0xA0 * i) return;
    const uint32_t unit = R32(actor + 0xB8);
    const int k = Hers(unit);
    if (k < 0) return;
    if (i) {
        float &x = G<float>(ctx.ebp + 0x30), &z = G<float>(ctx.ebp + 0x38);
        const float r = std::sqrt(x * x + z * z), s = 1 - (1 - kGrip) * (r > 6 ? 6 / r : 1);
        x *= s, z *= s;
        return;
    }
    if (R32(node + 0x98) != R32(actor + 0xC8) + 0x40) return;
    const uint32_t row = G<uint16_t>(unit + 0x3C);
    const bool scene = G<uint8_t>(unit + 0x19E) == 0x27 && row >= 0x55 && row <= 0x59;
    G<float>(ctx.ebp + 0x34) *= g_pack.look[k].hips / (scene ? kWomenHips : kHisHips);
    static bool told = false;
    if (!told) told = true, LOGI("dongbai: her own height, hips at %.1f for his %.1f", g_pack.look[k].hips, kHisHips);
}

// Her retreat and death scenes (the generic ones: kind [0x3C08F0] 1 / 2, officer [0x3C08F4]): the women's motions (0x57 /
// 0x59) and retreat camera (0x12), as the game's tables give every woman, for Dong Zhuo's number while the actor is her. The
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
            LOGI("dongbai: scene motion %02X lent to the stage's bank", row);
            return true;
        }
        at += R32Of(s, 12 + 8 * k);
    }
    return false;
}
// the scene's Dong Zhuo is her: with him in his own outfit in the battle too, by the scene's actor
bool SceneHers() { return g_on && (!g_mirror || SceneActor() == 1); }
}  // namespace
// [[hook]] at 0x615F0 (the scene's motion) and 0x61F10 (its camera), before they read the tables
void Dw3DongBaiScene(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    static uint8_t his[3];
    static bool in = false;   // his table entries are the women's now
    uint8_t &retreat = G<uint8_t>(0x220100 + kDong), &death = G<uint8_t>(0x220134 + kDong), &camera = G<uint8_t>(0x2202E4 + kDong);
    if (in) retreat = his[0], death = his[1], camera = his[2], in = false;
    const uint8_t kind = G<uint8_t>(0x3C08F0);
    if (G<uint8_t>(0x3C08F4) != kDong || (kind != 1 && kind != 2) || !SceneHers()) return;
    if (!SceneMotion(kind == 1 ? 0x57 : 0x59)) {
        LOGW("dongbai: no women's %s motion here, Dong Zhuo's kept", kind == 1 ? "retreat" : "death");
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
    LOGI("dongbai: the women's %s scene", kind == 1 ? "retreat" : "death");
}
