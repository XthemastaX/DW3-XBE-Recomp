// Lu Ling Qi's costume, for her father Lu Bu (his third extra stop, costume value 4) and for Lu Xun (his first, 2), from an
// add-on pack made from the user's own Dynasty Tactics 2 (model, pictures) and Dynasty Warriors 8 and 9 (voices) by
// tools\mods\dt2. Nothing of it ships with the port: with the pack absent the stop doesn't exist.
// - She has the host's weapons and moves: Lu Bu's halberds, or Lu Xun's twin swords. Her height: hips at 112 where Lu Bu's
//   motions write 133 (Lu Xun's 111); her hand is smaller, and nearer her than his (Dw3LingQiHips, Dw3LingQiReach*).
// - The women's retreat and death scenes (battle\lingqi_scenes.bin), as Hu Tao's (Dw3LingQiScene).
// - Voices in English, Japanese and Chinese, by the Vocals setting (voices\en, jp, zh): the combat bank, for a CPU's or bodyguard's
//   too, and the officer-defeated line with what that clip says in the text language shown (battle\lingqi_officer.bin).
// - The same for the host's seven quotes (voices\*\quote_*.wav, battle\lingqi_quotes.bin): his three on meeting a player, his three
//   retreats, his death. One the pack lacks stays his.
// - Beside another Lu Bu a battle has two model slots for him (the costume mirror, src/game/wo2_nuwa.cpp): she takes the
//   second one beside his normal outfit, the type's own beside his Tactics or DW2 outfit, which goes to the second then
//   (src/game/xl_costume_select.cpp). Name, voice and line are only the wearer's.
// - A host is an officer who can wear her: her rig is fitted to each, the pictures, name and voices are the same.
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
uint32_t& VoiceType();                                         // src/game/voices.cpp: 0 the original (Japanese) combat voices
bool VoiceTypeInstalled(uint32_t type);
uint32_t VocalsDub();                                          // ... 0 English, 1 Japanese, 2 German, 3 French, 4 Korean, 5-6 中文
void CostumeMirrorStart(uint32_t type, int player, const uint32_t* files, const uint32_t* at, const uint32_t* size,
                        int n, const std::vector<uint8_t>* ini);   // src/game/wo2_nuwa.cpp
bool CostumeMirrorUnit(uint32_t unit);
void CostumeMirrorEnd();
uint32_t CostumeCpuBank(X86Context& ctx, uint32_t officer, const std::vector<uint8_t>& voice, uint64_t& at,
                        std::vector<uint8_t>& bytes);
}

namespace {
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kFileTable = 0x22F740, kCacheFlags = 0x371330;
constexpr uint32_t kPlayers = 0x4117B8, kPlayerSize = 0x78;  // +0x58 character, +0x64 present, +0x76 costume
constexpr uint32_t kPicBytes = 0x1E800, kFaceBytes = 0x40 + 0x40 * 0x50 + 0x400, kGameOverBytes = 0x46800;
constexpr uint32_t kNameCell = 331, kNameTable = 0x237568, kNameTableJp = 0x237968;   // her name's spare cell of name_us.tm2 (332-335: the other packs')
constexpr uint32_t kCellW = 128, kCellH = 24, kNameCells = 4;   // latin, jp, kr, zh
constexpr uint32_t kLineFirst = 0x1F3A08, kOfficerTexts = 0x597D00;   // the officer-defeated line
constexpr uint32_t kVoices = 3, kTextLangs = 6;              // English, Japanese, Chinese; en, jp, kr, zh, de, fr
constexpr const char* kVoiceDir[kVoices] = {"en", "jp", "zh"};
// an officer's quotes: clip s16 [kQuoteFirst + 2 * officer] + kind (0x174C0), the scene's kind and officer
constexpr uint32_t kQuotes = 7, kQuoteFirst = 0x1F37D0, kSceneQuote = 0x3C0561, kSceneOfficer = 0x3C08F4, kShown = 0x3C0568;
constexpr uint32_t kQuoteStep = 0x100;                       // sectors from the officer-defeated line to a quote, and on
constexpr const char* kQuoteFile[kQuotes] = {"meet1", "meet2", "meet3", "retreat1", "retreat2", "retreat3", "death"};

struct Swap {
    uint32_t file, at, size, orig[3];
};
struct Host {
    const char *officer, *stem;    // the officer's name, her battle files' for him
    uint32_t c, nodes, ini_bytes;  // his officer / model type, his skeleton's nodes and file size
    uint8_t costume, palm;         // the costume value of the stop; the node whose place is the hand's length
    float hips, hand;              // his hips' height, his hand's length
    float reach;                   // the weapon's reach factor that makes up for her shorter arm
    uint32_t pv_sector, line_sector;   // past pv.bns, past voice_us.bns

    std::vector<uint8_t> model, tex, ini, fa;
    uint32_t at_model = 0, at_tex = 0, at_ini = 0, at_fa = 0;
    float hips_k = 1, hand_k = 1;   // hers of his
    bool ready = false, enabled = true;

    bool on = false, mirror = false, name_on = false, pv_in = false, pv_written = false;   // mirror: she is in the second model slot
    std::vector<Swap> swaps;
    uint32_t name_orig = 0, pv_orig[2] = {}, pv_mine[2] = {};
    int voice = -1, line = -1, quotes = -1;     // the languages of this battle, -1 none
    std::vector<uint8_t> pv_bytes;
    uint64_t cpu_at = 0;
    std::vector<uint8_t> cpu_bytes;

    uint32_t Row() const { return 0x21B140 + 0x120 * c; }   // u16: +4 / +6 model, +8 / +A texture, +14 face motion, +1C alternate, +20 .INI
    uint32_t PvTable() const { return 0x205D60 + 16 * c; }   // sector, size in pv.bns
};
Host g_host[] = {{"Lu Bu", "lingqi", 12, 78, 3440, 4, 70, 132.59f, 10.7f, 1.08f, 0xD000, 0x50000},
                 {"Lu Xun", "lingqi7", 7, 77, 3392, 2, 69, 110.59f, 8.9f, 1.05f, 0xF000, 0x60000}};
constexpr int kHosts = int(sizeof(g_host) / sizeof(g_host[0]));

struct Pack {   // the same whoever wears her
    std::vector<uint8_t> face, art, gameover, names, scenes, voice[kVoices], line[kVoices];
    std::vector<uint8_t> quote[kVoices][kQuotes];
    std::string name_text, text[kVoices][kTextLangs], quote_text[kVoices][kQuotes][kTextLangs];
} g_pack;
uint32_t g_name_guest = 0, g_text_guest[kVoices][kTextLangs] = {}, g_quote_guest[kVoices][kQuotes][kTextLangs] = {}, g_last_guest[kVoices][kTextLangs] = {};
std::mutex g_cpu_lock;   // fv1.xwb's clips past the file's end, from the loader hook to the battle's end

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
Host* HostOf(uint32_t c) {
    for (Host& h : g_host)
        if (h.c == c) return &h;
    return nullptr;
}
// player p is there as the host: 1 in her costume, 0 in another outfit, -1 not the host
int Worn(const Host& h, uint32_t p) {
    const uint32_t pl = kPlayers + kPlayerSize * p;
    if (!G<uint8_t>(pl + 0x64) || R32(pl + 0x58) != h.c) return -1;
    return G<uint8_t>(pl + 0x76) == h.costume;
}
bool Shared(const Host& h) { return h.mirror || dw3::CostumeMirrorType() == h.c; }   // the battle has two looks of the host
// a battle unit (or a cutscene's actor) that is her
bool IsHer(const Host& h, uint32_t unit) {
    if (!h.on || !unit || G<uint8_t>(unit + 0x252) != h.c) return false;
    return dw3::CostumeMirrorUnit(unit) == h.mirror;   // (no second slot: false)
}
// the officer-defeated line is a player's, found by the officer: hers unless a player is the host in another outfit, or
// the CPU's copies alone wear her beside other ones
bool LineHers(const Host& h) {
    if (!h.on || h.line < 0) return false;
    const int a = Worn(h, 0), b = Worn(h, 1);
    return a && b && (a > 0 || b > 0 || !Shared(h));
}
// the text language served: 0 English, 1 日本語, 2 한국어, 3 中文, 4 Deutsch, 5 Français
int TextLang() {
    if (R32(0x2469D0) == 1) return dw3::SlotPackActive() ? (dw3::SlotPack() == 1 ? 2 : 3) : 1;
    const uint32_t p = dw3::ServedPack();
    return p == 1 ? 4 : p == 2 ? 5 : 0;
}

void LoadPack(const std::filesystem::path& dir) {   // what is the same for every host, each part optional
    Pack& p = g_pack;
    p.gameover = Read(dir / "portrait" / "lingqi_gameover.bin");
    if (!Magic(p.gameover, "TIM2", kGameOverBytes)) p.gameover.clear();
    for (uint32_t v = 0; v < kVoices; v++) {
        const std::filesystem::path d = dir / "voices" / kVoiceDir[v];
        p.voice[v] = Read(d / "pv12_lingqi.wbnd"), p.line[v] = Read(d / "officer_line.wav");
        if (!p.voice[v].empty() && !Wbnd10(p.voice[v])) {
            LOGW("lingqi: voices\\%s\\pv12_lingqi.wbnd not a 10-entry WBND, not used", kVoiceDir[v]);
            p.voice[v].clear();
        }
        if (!p.line[v].empty() && (!Magic(p.line[v], "RIFF", 0x40) || p.line[v][0x14] != 0x69 || std::memcmp(p.line[v].data() + 0x28, "data", 4))) {
            LOGW("lingqi: voices\\%s\\officer_line.wav not an Xbox ADPCM clip, not used", kVoiceDir[v]);
            p.line[v].clear();
        }
        for (uint32_t q = 0; q < kQuotes; q++) {
            std::vector<uint8_t>& w = p.quote[v][q];
            w = Read(d / (std::string("quote_") + kQuoteFile[q] + ".wav"));
            if (w.empty() || (Magic(w, "RIFF", 0x40) && w[0x14] == 0x69 && !std::memcmp(w.data() + 0x28, "data", 4) && w.size() <= kQuoteStep * 2048)) continue;
            LOGW("lingqi: voices\\%s\\quote_%s.wav not an Xbox ADPCM clip, not used", kVoiceDir[v], kQuoteFile[q]);
            w.clear();
        }
    }
    // "LQQT", u32 voices, u32 quotes, u32 text languages, voices x quotes x languages x {u16 size, text}
    if (const std::vector<uint8_t> t = Read(dir / "battle" / "lingqi_quotes.bin"); !t.empty()) {
        bool ok = Magic(t, "LQQT", 16) && R32Of(t, 4) == kVoices && R32Of(t, 8) == kQuotes && R32Of(t, 12) == kTextLangs;
        size_t at = 16;
        for (uint32_t i = 0; ok && i < kVoices * kQuotes * kTextLangs; i++) {
            const size_t n = at + 2 <= t.size() ? t[at] | t[at + 1] << 8 : 0x10000;
            ok = n < 240 && at + 2 + n <= t.size();
            if (ok) p.quote_text[i / (kQuotes * kTextLangs)][i / kTextLangs % kQuotes][i % kTextLangs].assign(reinterpret_cast<const char*>(t.data()) + at + 2, n), at += 2 + n;
        }
        if (!ok) LOGW("lingqi: battle\\lingqi_quotes.bin not as expected, her quotes not used");
        for (auto& v : p.quote_text)
            for (auto& q : v)
                for (std::string& s : q)
                    if (!ok) s.clear();
    }
    for (uint32_t v = 0; v < kVoices; v++)   // a quote is heard only with its words
        for (uint32_t q = 0; q < kQuotes; q++)
            if (p.quote_text[v][q][0].empty()) p.quote[v][q].clear();
    // "HTSC", u32 clips, {u32 row, u32 bytes} each, the clips (make_hutao_scenes.py)
    p.scenes = Read(dir / "battle" / "lingqi_scenes.bin");
    size_t end = 8 + 8 * 2;
    for (uint32_t i = 0; i < 2; i++) end = ((end + 15) & ~size_t(15)) + R32Of(p.scenes, 12 + 8 * i);
    if (!Magic(p.scenes, "HTSC", 40) || R32Of(p.scenes, 4) != 2 || end != p.scenes.size()) {
        if (!p.scenes.empty()) LOGW("lingqi: battle\\lingqi_scenes.bin not as expected, not used");
        p.scenes.clear();
    }
    // "LQTX", u32 voices, u32 text languages, voices x languages x {u16 size, text}
    const std::vector<uint8_t> t = Read(dir / "battle" / "lingqi_officer.bin");
    bool ok = Magic(t, "LQTX", 12) && R32Of(t, 4) == kVoices && R32Of(t, 8) == kTextLangs;
    size_t at = 12;
    for (uint32_t i = 0; ok && i < kVoices * kTextLangs; i++) {
        const size_t n = at + 2 <= t.size() ? t[at] | t[at + 1] << 8 : 0x10000;
        ok = n < 120 && at + 2 + n <= t.size();
        if (ok) p.text[i / kTextLangs][i % kTextLangs].assign(reinterpret_cast<const char*>(t.data()) + at + 2, n), at += 2 + n;
    }
    if (!ok) {
        if (!t.empty()) LOGW("lingqi: battle\\lingqi_officer.bin not as expected, the officer line's text kept");
        for (auto& v : p.text)
            for (std::string& s : v) s.clear();
    }
    const std::vector<uint8_t> n = Read(dir / "portrait" / "lingqi_names.bin");
    const size_t cells = size_t(kNameCells) * kCellW * kCellH;
    if (Magic(n, "ZLNM", 17 + cells) && R32Of(n, 4) == kNameCells && R32Of(n, 8) == kCellW && R32Of(n, 12) == kCellH &&
        n.size() >= 17 + cells + n[16 + cells]) {
        p.names.assign(n.begin() + 16, n.begin() + 16 + cells);
        p.name_text.assign(reinterpret_cast<const char*>(n.data()) + 17 + cells, n[16 + cells]);
    } else if (!n.empty()) {
        LOGW("lingqi: portrait\\lingqi_names.bin not as expected, the officer's name kept");
    }
}
}  // namespace

namespace dw3 {

// image loaded (XlLoaded): <exe dir>\mods\lingqi, its battle files past the archive's end
void LingQiLoad() {
    const std::filesystem::path dir = app::ExeDir() / "mods" / "lingqi", b = dir / "battle";
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) return;   // no pack: no stop, no log noise
    g_pack.face = Read(dir / "portrait" / "lingqi_face.tim2"), g_pack.art = Read(dir / "portrait" / "lingqi_art.bin");
    if (!Magic(g_pack.face, "TIM2", kFaceBytes) || !Magic(g_pack.art, "TIM2", kPicBytes)) {
        LOGW("lingqi: %s incomplete (face or key art missing), no Lu Ling Qi costume", dir.string().c_str());
        return;
    }
    LoadPack(dir);
    for (Host& h : g_host) {
        const std::string s = h.stem;
        h.model = Read(b / (s + ".xkm")), h.tex = Read(b / (s + ".xft")), h.ini = Read(b / (s + ".ini")), h.fa = Read(b / (s + ".fa"));
        if (!Magic(h.model, "XKMD", 0x100) || !Magic(h.tex, "XFTX", 0x100) || h.ini.size() != h.ini_bytes) {
            LOGW("lingqi: battle\\%s.xkm, .xft or .ini missing or not as expected, no costume for %s", h.stem, h.officer);
            continue;
        }
        auto part = [&](uint32_t node, uint32_t axis, float his) {   // a node's place in her skeleton, of his
            float v;
            std::memcpy(&v, h.ini.data() + 4 + 8 * h.nodes + 36 * node + 24 + 4 * axis, 4);
            v = std::fabs(v / his);
            return v > 0.3f && v < 1.5f ? v : 1.0f;
        };
        h.hips_k = part(0, 1, h.hips), h.hand_k = part(h.palm, 0, h.hand);
        h.at_model = XlArchiveAppend(h.model), h.at_tex = XlArchiveAppend(h.tex), h.at_ini = XlArchiveAppend(h.ini);
        if (!h.fa.empty()) h.at_fa = XlArchiveAppend(h.fa);
        h.ready = true;
        const Pack& p = g_pack;
        auto langs = [](const std::vector<uint8_t> (&v)[kVoices]) {
            std::string l;
            for (uint32_t i = 0; i < kVoices; i++)
                if (!v[i].empty()) l += std::string(l.empty() ? "" : " + ") + kVoiceDir[i];
            return l.empty() ? std::string("none") : l;
        };
        LOGI("lingqi: pack loaded for %s (model %zu, texture %zu, hips %.3f and hand %.2f of his, Game Over %s, name %s, voices %s, officer line %s)",
             h.officer, h.model.size(), h.tex.size(), h.hips_k, h.hand_k, p.gameover.empty() ? "his" : "own", p.names.empty() ? "his" : "own",
             langs(p.voice).c_str(), langs(p.line).c_str());
    }
}

// the Mods screen's switch per host (settings.toml mod_lingqi, on by default): off = no stop, nothing swapped
bool& LingQiOn(int h) { return g_host[h].enabled; }
bool LingQiInstalled(int h) { return h >= 0 && h < kHosts && g_host[h].ready; }
bool LingQiReady(int h) { return LingQiInstalled(h) && g_host[h].enabled; }
const uint8_t* LingQiArt(int h) { return LingQiReady(h) ? g_pack.art.data() : nullptr; }
const uint8_t* LingQiFace(int h) { return LingQiReady(h) ? g_pack.face.data() : nullptr; }
const uint8_t* LingQiGameOver(int h) { return LingQiReady(h) && !g_pack.gameover.empty() ? g_pack.gameover.data() : nullptr; }

// media\name_us.tm2 about to be converted: her cell for the served language into spare cell 331 (as HuTaoNameCell)
void LingQiNameCell(uint8_t* file, size_t size) {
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
bool LingQiNameActive() {
    for (const Host& h : g_host)
        if (h.name_on) return true;
    return false;
}
uint32_t LingQiNameNumber(uint32_t n) {
    const Host* h = HostOf(n);
    return h && h->name_on ? kNameCell : n;
}
uint32_t LingQiUnitName(uint32_t unit, uint32_t n) {
    const Host* h = HostOf(n);
    return h && !g_pack.names.empty() && IsHer(*h, unit) ? kNameCell : n;
}

namespace {
void NameSwap(Host& h, bool on) {   // the name pictures (all languages) and the messages' name (the English table)
    if (on && !g_pack.names.empty()) {
        h.name_on = true;
        const uint32_t at = kNameTable + 4 * h.c;
        if (!h.name_orig && ServedPack() < 3 && GuestString(g_name_guest, g_pack.name_text)) h.name_orig = R32(at), W32(at, g_name_guest);
    } else if (!on) {
        if (h.name_orig && R32(kNameTable + 4 * h.c) == g_name_guest) W32(kNameTable + 4 * h.c, h.name_orig);
        h.name_orig = 0;
        h.name_on = false;
    }
}
// her bank's entry in the player voice table in (mine) or the value it replaced back
void PvWrite(Host& h, bool mine) {
    const uint32_t t = h.PvTable();
    if (mine && h.pv_in && !h.pv_written) {
        h.pv_orig[0] = R32(t), h.pv_orig[1] = R32(t + 4);
        W32(t, h.pv_mine[0]), W32(t + 4, h.pv_mine[1]);
        h.pv_written = true;
    } else if (!mine && h.pv_written) {
        if (R32(t) == h.pv_mine[0] && R32(t + 4) == h.pv_mine[1]) W32(t, h.pv_orig[0]), W32(t + 4, h.pv_orig[1]);
        h.pv_written = false;
    }
}
}  // namespace
void LingQiPvTable(bool mine) {   // around each pv.bns open (src/game/voices.cpp)
    for (Host& h : g_host) PvWrite(h, mine && h.on && !Shared(h));
}
// player p's bank about to be read (0x1802F, src/game/wo2_nuwa.cpp Dw3Wo2MirrorVoice), its officer c: hers for who wears her
void LingQiMirrorVoice(uint32_t c, int p) {
    if (Host* h = HostOf(c); h && h->on && h->pv_in) PvWrite(*h, Worn(*h, uint32_t(p)) == 1);
}

// host h's files in (a battle's start, somebody present wears her) or the stock ones back (its end). Beside a player who
// is the host in his normal outfit, or a CPU's look (CpuMirrorForce): in the second model slot, unless `type`: the
// type's own slot, his other outfit goes to the second one then
void LingQiBattle(int which, bool on, bool type) {
    Host& h = g_host[which];
    if (!h.ready || (on && !h.enabled)) return;
    if (on && h.on) LingQiBattle(which, false, false);   // a battle left without its end (soft reset): start clean
    if (on == h.on) return;
    if (on) {
        const uint32_t row = h.Row(), m1 = G<uint16_t>(row + 4), m2 = G<uint16_t>(row + 6), t1 = G<uint16_t>(row + 8),
                       t2 = G<uint16_t>(row + 0xA), alt = G<uint16_t>(row + 0x1C), ini = G<uint16_t>(row + 0x20),
                       fa = h.at_fa ? G<uint16_t>(row + 0x14) : 0u;
        LOGI("lingqi: %s's model row: model %u / %u, texture %u / %u, alternate %u, skeleton %u, face %u", h.officer, m1, m2, t1, t2, alt, ini, fa);
        int mine = -1, other = -1;
        for (uint32_t p = 0; p < 2; p++)
            if (const int w = Worn(h, p); w >= 0) (w ? mine : other) = int(p);
        h.mirror = !type && ((mine >= 0 && other >= 0) || CpuMirrorForced(h.c));
        const uint32_t n[4] = {uint32_t(h.model.size()), uint32_t(h.tex.size()), uint32_t(h.ini.size()), uint32_t(h.fa.size())};
        if (h.mirror) {
            const uint32_t files[5] = {m1, m2 != m1 ? m2 : 0u, t1, ini, fa};
            const uint32_t at[5] = {h.at_model, h.at_model, h.at_tex, h.at_ini, h.at_fa}, size[5] = {n[0], n[0], n[1], n[2], n[3]};
            CostumeMirrorStart(h.c, mine, files, at, size, 5, &h.ini);
        } else {
            h.swaps.clear();
            auto add = [&](uint32_t file, uint32_t at, uint32_t size) {
                if (!file || file >= 0x1000 || !at) return;
                for (const Swap& s : h.swaps)
                    if (s.file == file) return;
                Swap s{file, at, size, {}};
                for (int j = 0; j < 3; j++) s.orig[j] = R32(kFileTable + 16 * file + 4 * j);
                h.swaps.push_back(s);
            };
            add(m1, h.at_model, n[0]), add(m2, h.at_model, n[0]);
            add(t1, h.at_tex, n[1]), add(t2, h.at_tex, n[1]), add(alt, h.at_tex, n[1]);
            add(ini, h.at_ini, n[2]);
            add(fa, h.at_fa, n[3]);
            for (const Swap& s : h.swaps) {
                const uint32_t e = kFileTable + 16 * s.file;
                W32(e, s.at), W32(e + 4, (s.size + 2047) / 2048), W32(e + 8, s.size);
                DropCopy(s.file);
            }
        }
        // the languages: Chinese with a Chinese dub; Japanese with the original combat voices or the Korean dub, which has none of
        // hers; else English. One the pack lacks: Japanese for Chinese, else any it has
        const uint32_t vt = VoiceType(), dub = VocalsDub();
        auto pick = [](const std::vector<uint8_t> (&v)[kVoices], int want) {
            for (int i : {want, want == 2 ? 1 : 0, 1, 0, 2})
                if (!v[i].empty()) return i;
            return -1;
        };
        h.voice = pick(g_pack.voice, dub >= 5 ? 2 : dub == 4 || vt == 0 || !VoiceTypeInstalled(vt) ? 1 : 0);
        h.line = pick(g_pack.line, dub >= 5 ? 2 : dub == 1 || dub == 4 ? 1 : 0);
        h.quotes = h.line;   // (one language: a quote it lacks is his)
        h.on = true;
        if (h.voice >= 0) {
            const std::vector<uint8_t>& v = g_pack.voice[h.voice];
            h.pv_bytes = v;   // (whole sectors: the loader reads 0x50 past its size)
            h.pv_bytes.resize((v.size() + 0x50 + 2047) / 2048 * 2048);
            h.pv_mine[0] = h.pv_sector, h.pv_mine[1] = uint32_t(v.size());
            h.pv_in = true;
            PvWrite(h, !Shared(h));
        }
        if (!Shared(h)) NameSwap(h, true);
        LOGI("lingqi: in %s, player %d wears her, player %d is another %s; voices %s, officer line %s", h.mirror ? "the second model slot" : "the type's slot",
             mine + 1, other + 1, h.officer, h.voice < 0 ? "his" : kVoiceDir[h.voice], h.line < 0 ? "his" : kVoiceDir[h.line]);
    } else {
        if (CostumeMirrorType() == h.c) CostumeMirrorEnd();   // first: its files, still in or not, went over these
        for (const Swap& s : h.swaps) {
            for (int j = 0; j < 3; j++) W32(kFileTable + 16 * s.file + 4 * j, s.orig[j]);
            DropCopy(s.file);
        }
        h.swaps.clear();
        PvWrite(h, false);
        h.pv_in = false;
        h.voice = h.line = h.quotes = -1;
        {
            std::lock_guard<std::mutex> lock(g_cpu_lock);
            h.cpu_at = 0;
            h.cpu_bytes.clear();
        }
        h.mirror = false;
        NameSwap(h, false);
        h.on = false;
        LOGI("lingqi: %s's own files back", h.officer);
    }
}
// another outfit of the host went into the second model slot after hers: his name and voice are for him then
void LingQiShared(int which) {
    Host& h = g_host[which];
    if (!h.on || !Shared(h)) return;
    NameSwap(h, false);
    PvWrite(h, false);
}
// officer c's own skeleton (or face motion) file while hers is in his type's slot: for his other outfit in the second one
bool LingQiStockFile(uint32_t c, bool face, uint32_t& file, uint32_t& at, uint32_t& size) {
    const Host* h = HostOf(c);
    if (!h || !h->on || h->mirror) return false;
    const uint32_t want = G<uint16_t>(h->Row() + (face ? 0x14 : 0x20));
    for (const Swap& s : h->swaps)
        if (s.file == want) return file = want, at = s.orig[0], size = s.orig[2], true;
    return false;
}

// the battle's models loaded (Dw3XlTacticsSkeleton, 0x45F89): her skeleton over the copy read for the host's list entry
void LingQiSkeleton(uint32_t entry, uint32_t type, uint32_t ini) {
    const Host* h = HostOf(type);
    if (!h || !h->on || h->mirror || !ini || entry == CostumeMirrorEntry()) return;
    std::memcpy(::kernel::HostPtr(ini), h->ini.data(), h->ini.size());
    LOGI("lingqi: %s's skeleton read (list entry %u) -> the costume's own", h->officer, entry);
}

// ---- her quotes ----
namespace {
bool SceneHers(const Host& h, bool& scene) {   // the scene's host is her; scene: there is an actor of his now
    scene = false;
    for (uint32_t i = 0; i < 30; i++)          // (the scenes' 30 actors, +0x294 in use)
        if (const uint32_t a = 0x3C0990 + 0x2A0 * i; G<uint8_t>(a + 0x294) && G<uint8_t>(a + 0x252) == h.c) return scene = true, IsHer(h, a);
    return false;
}
// quote q of the host is hers now: a scene's, or a Warrior bodyguard's last words (src/game/xl_warrior.cpp)
bool QuoteHers(const Host& h, uint32_t q) {
    if (!h.on || h.quotes < 0 || g_pack.quote[h.quotes][q].empty()) return false;
    if (!Shared(h)) return true;
    bool scene = false;
    const bool hers = SceneHers(h, scene);
    return scene ? hers : xlbg::WarriorMode() && G<uint8_t>(kPlayers + 0x74) == 1 && G<uint8_t>(kPlayers + 0x75) == h.c && WarriorCostume(0) == h.costume;
}
uint32_t QuoteText(const Host& h, uint32_t q) {
    const int lang = TextLang();
    const std::string& s = g_pack.quote_text[h.quotes][q][lang];
    return GuestString(g_quote_guest[h.quotes][q][lang], s.empty() ? g_pack.quote_text[h.quotes][q][0] : s);
}
}  // namespace
// a scene paragraph's text just set (0x601A5, after ziluan.cpp's); caller: where 0x60140 returns to, 0x6028C for a quote.
// (The lips go by the text the game has, which it keeps in hand)
void LingQiSceneText(uint32_t caller) {
    const uint32_t q = G<uint8_t>(kSceneQuote);
    const Host* h = HostOf(G<uint8_t>(kSceneOfficer));
    if (caller != 0x6028C || q >= kQuotes || !h || !QuoteHers(*h, q)) return;
    if (const uint32_t g = QuoteText(*h, q)) W32(kShown, g);
    LOGI("lingqi: scene quote %s: hers (%s voice, text language %d)", kQuoteFile[q], kVoiceDir[h->quotes], TextLang());
}
// a Warrior bodyguard's last words with officer c's death quote (a message: no newline): hers, or 0
uint32_t LingQiLastWords(uint32_t c) {
    const Host* h = HostOf(c);
    if (!h || !QuoteHers(*h, kQuotes - 1)) return 0;
    const int lang = TextLang();
    std::string s = g_pack.quote_text[h->quotes][kQuotes - 1][lang];
    if (s.empty()) s = g_pack.quote_text[h->quotes][kQuotes - 1][0];
    while (!s.empty() && s.back() == 10) s.pop_back();
    return GuestString(g_last_guest[h->quotes][lang], s);
}

// the officer-defeated line and the quotes: a clip's table entry (src/game/xl_extend.cpp), the sectors, the message
bool LingQiClip(uint32_t clip, uint32_t word, uint32_t& out) {
    for (const Host& h : g_host) {
        const uint32_t q = clip - uint32_t(int32_t(G<int16_t>(kQuoteFirst + 2 * h.c)));
        if (h.on && q < kQuotes && QuoteHers(h, q)) {
            out = word ? uint32_t(g_pack.quote[h.quotes][q].size()) : h.line_sector + kQuoteStep * (1 + q);
            return true;
        }
        if (!h.on || clip != uint32_t(int32_t(G<int16_t>(kLineFirst + 2 * h.c)) + 18 + 0xB46) || !LineHers(h)) continue;
        out = word ? uint32_t(g_pack.line[h.line].size()) : h.line_sector;
        return true;
    }
    return false;
}
size_t LingQiLineRead(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got) {
    if (!EndsWith(xbox, "\\VOICE_US.BNS") && !EndsWith(xbox, "\\VOICE_ADPCM.BNS")) return got;
    for (const Host& h : g_host) {
        if (h.on && h.line >= 0) got = Serve(uint64_t(h.line_sector) * 2048, g_pack.line[h.line], pos, buf, want, got);
        for (uint32_t q = 0; h.on && h.quotes >= 0 && q < kQuotes; q++)
            got = Serve(uint64_t(h.line_sector + kQuoteStep * (1 + q)) * 2048, g_pack.quote[h.quotes][q], pos, buf, want, got);
    }
    return got;
}
// sprintf (0x14F517) with a message's format ("<name> \"<line>\"", as KafkaSprintf): the words of the clip that is heard
void LingQiSprintf(uint32_t esp) {
    for (const Host& h : g_host) {
        if (!LineHers(h)) continue;
        const uint32_t f = R32(esp + 8);
        if (f != 0x1D70D4 && f != 0x1D70E4 && f != 0x1D70F4 && f != 0x1D7104) return;
        const uint32_t name = R32(esp + 0xC), text = R32(esp + 0x10), ours = R32((R32(0x2469D0) == 1 ? kNameTableJp : kNameTable) + 4 * h.c);
        if (!name || !text || !ours) return;
        if (name != ours && std::strncmp(static_cast<const char*>(::kernel::HostPtr(name)),
                                         static_cast<const char*>(::kernel::HostPtr(ours)), 64))
            continue;
        bool line = false;
        for (uint32_t k = 0; k < 80 * 25 && !line; k++)
            line = (k % 25 == 6 || k % 25 == 18) && R32(kOfficerTexts + 4 * k) == text;
        if (!line) return;
        const int lang = TextLang();
        const uint32_t g = GuestString(g_text_guest[h.line][lang], g_pack.text[h.line][lang]);
        if (!g) return;
        W32(esp + 0x10, g);
        if (R32(0x2469D0) != 1 && GuestString(g_name_guest, g_pack.name_text)) W32(esp + 0xC, g_name_guest);   // (beside another of him too)
        static int told = 0;
        if (told++ < 4) LOGI("lingqi: officer-defeated message: hers (%s voice, text language %d)", kVoiceDir[h.line], lang);
        return;
    }
}

// the archive read filter (src/game/xl_mode.cpp): her voice bank past pv.bns's end, her CPU clips past fv1.xwb's
size_t LingQiFilter(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got) {
    for (const Host& h : g_host) {
        if (!h.on || !h.pv_in) continue;
        if (EndsWith(xbox, "\\PV.BNS")) got = Serve(uint64_t(h.pv_sector) * 2048, h.pv_bytes, pos, buf, want, got);
        if (EndsWith(xbox, h.c < 20 ? "\\FV1.XWB" : "\\FV2.XWB")) {
            std::lock_guard<std::mutex> lock(g_cpu_lock);
            if (h.cpu_at) got = Serve(h.cpu_at, h.cpu_bytes, pos, buf, want, got);
        }
    }
    return got;
}
// fv1.xwb being loaded (Dw3Wo2NuWaCpuBank): the host's CPU lines are hers; a unit that isn't her says his (CpuVoiceShout)
void LingQiCpuBank(X86Context& ctx) {
    for (Host& h : g_host) {
        if (!h.on || h.voice < 0) continue;
        std::lock_guard<std::mutex> lock(g_cpu_lock);
        if (const uint32_t per = CostumeCpuBank(ctx, h.c, g_pack.voice[h.voice], h.cpu_at, h.cpu_bytes))
            LOGI("lingqi: %s's %u CPU lines are hers", h.officer, per);
    }
}
// whose lines a unit has from that bank: 1 hers, 0 the officer's own, -1 no Lu Ling Qi in this battle for this officer
int LingQiShout(uint32_t unit) {
    const Host* h = unit ? HostOf(G<uint8_t>(unit + 0x252)) : nullptr;
    return h && h->on && h->voice >= 0 ? int(IsHer(*h, unit)) : -1;
}
}  // namespace dw3

// Her height and hands. [[hook]] at 0x74C79, a node's local matrix (ebp) just made from its motion, for every battle unit
// and cutscene actor (edi; +0xB8 its unit, +0xBC its nodes, +0xC8 its place; esi the node):
// - node 0's height, which his motions write for his hips, is made hers, but not on a horse, where node 0 hangs from the
//   saddle and not from her place in the world (0x4638C), as Dw3RaidenHips; nor in the retreat and death scenes, whose
//   motions (the stage's event bank, set 0x27, rows 0x55-0x59) are one for every officer, written for hips at about 119
// - the grips (32, 33) lie in his palm, 3 units from the hand's middle: in hers, that much nearer. A motion that takes the
//   weapon far off the hand keeps its way, and along the shaft (y) nothing changes
void Dw3LingQiHips(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t actor = ctx.edi, node = ctx.esi;
    for (const Host& h : g_host) {
        if (!h.on || G<uint8_t>(actor + 0xD2) != 0) continue;
        const uint32_t nodes = R32(R32(actor + 0xBC) + 8), i = (node - nodes) / 0xA0;
        if ((i != 0 && i != 32 && i != 33) || node != nodes + 0xA0 * i || !IsHer(h, R32(actor + 0xB8))) continue;
        if (i) {
            float &x = G<float>(ctx.ebp + 0x30), &z = G<float>(ctx.ebp + 0x38);
            const float r = std::sqrt(x * x + z * z), k = 1 - (1 - h.hand_k) * (r > 6 ? 6 / r : 1);
            x *= k, z *= k;
            return;
        }
        if (R32(node + 0x98) != R32(actor + 0xC8) + 0x40) return;
        const uint32_t unit = R32(actor + 0xB8), row = G<uint16_t>(unit + 0x3C);
        if (G<uint8_t>(unit + 0x19E) == 0x27 && row >= 0x55 && row <= 0x59) return;
        G<float>(ctx.ebp + 0x34) *= h.hips_k;
        static bool told = false;
        if (!told) told = true, LOGI("lingqi: her own height, hips at %.3f of his", h.hips_k);
        return;
    }
}

// Her retreat and death scenes (the generic ones: kind [0x3C08F0] 1 / 2, officer [0x3C08F4]): the women's motions (0x57 /
// 0x59) and retreat camera (0x12), as the game's tables give every woman, for the host's number while the actor is her. The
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
            LOGI("lingqi: scene motion %02X lent to the stage's bank", row);
            return true;
        }
        at += R32Of(s, 12 + 8 * k);
    }
    return false;
}
// the scene's host is her: with two looks of him in the battle, by the scene's actor (30 at 0x3C0990, +0x294 in use)
bool SceneHers(const Host& h) {
    if (!h.on) return false;
    if (!Shared(h)) return true;
    for (uint32_t i = 0; i < 30; i++)
        if (const uint32_t a = 0x3C0990 + 0x2A0 * i; G<uint8_t>(a + 0x294) && G<uint8_t>(a + 0x252) == h.c) return IsHer(h, a);
    return false;
}
}  // namespace
// [[hook]] at 0x615F0 (the scene's motion) and 0x61F10 (its camera), before they read the tables
void Dw3LingQiScene(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    static uint8_t his[3];
    static uint32_t in = ~0u;   // the officer whose table entries are the women's now
    if (in != ~0u) G<uint8_t>(0x220100 + in) = his[0], G<uint8_t>(0x220134 + in) = his[1], G<uint8_t>(0x2202E4 + in) = his[2], in = ~0u;
    const uint8_t kind = G<uint8_t>(0x3C08F0);
    const Host* h = HostOf(G<uint8_t>(0x3C08F4));
    if (!h || (kind != 1 && kind != 2) || !SceneHers(*h)) return;
    if (!SceneMotion(kind == 1 ? 0x57 : 0x59)) {
        LOGW("lingqi: no women's %s motion here, %s's kept", kind == 1 ? "retreat" : "death", h->officer);
        return;
    }
    uint8_t &retreat = G<uint8_t>(0x220100 + h->c), &death = G<uint8_t>(0x220134 + h->c), &camera = G<uint8_t>(0x2202E4 + h->c);
    his[0] = retreat, his[1] = death, his[2] = camera, in = h->c;
    if (kind == 1) {
        retreat = 0x57;
        const uint32_t tracks = R32(0x3C0908);
        if (tracks && R32(tracks) > 0x12) camera = 0x12;
    } else {
        death = 0x59;
    }
    LOGI("lingqi: the women's %s scene", kind == 1 ? "retreat" : "death");
}

// Her reach: the hit boxes and the swing trail hang from her hand. [[hook]]s at 0x16058, 0x16235, 0x857C8, as Dw3RaidenReach*
static void Stretch(uint32_t unit, uint32_t at) {
    for (const Host& h : g_host)
        if (IsHer(h, unit)) G<float>(at) *= h.reach;
}
void Dw3LingQiReachThings(X86Context& ctx, uint8_t* base) { (void)base; Stretch(ctx.edi, ctx.ebp - 0x14); }
void Dw3LingQiReachUnits(X86Context& ctx, uint8_t* base) { (void)base; Stretch(ctx.ecx, ctx.esp + 0x10); }
void Dw3LingQiReachTrail(X86Context& ctx, uint8_t* base) { (void)base; Stretch(ctx.eax, ctx.ebp - 0x10); }
