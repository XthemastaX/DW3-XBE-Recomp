// Lu Bu's Dynasty Warriors 2 costume: a fourth costume stop for Lu Bu (officer / model type 0xC), after his Tactics
// stop, from an add-on pack the user builds from their own DW2 (PS2) disc (tools\mods\dw2\build_pack.py
// <exe dir>\mods\dw2_lubu). Nothing of DW2 ships with the port: with the pack absent the stop doesn't exist. Research:
// side-session-notes dw2_lubu_import.md.
// - The select stop (costume value 3), the key art and the face go through the costume code of
//   src/game/xl_costume_select.cpp (its k = 3); this file loads the pack and swaps the battle files.
// - The model is on DW3 Lu Bu's own skeleton (DW2 Lu Bu has the same body rig), so his skeleton (.INI 308), collision
//   spheres stay stock. Motions: with the pack's battle\lubu_dw2_motion.bin (DW3 Lu Bu's bank 565 with DW2's basic
//   moves in slots 0-23: idle, turns, walk, run, hit reactions) served for his type's motion bank while the costume is
//   on. With battle\lubu_dw2_action.bin too (DW3's action table 566 with rows pointed at DW2's clips appended to that
//   bank: N1-N4, C1-C4, the jump-type attacks, the player block (Musou), the horse rows), his DW2 attacks; DW3's
//   N5 / N6 / C5 / C6 stay DW3's. battle\lubu_dw2_attack.bin: DW3's attack records (567) with DW2's hit frames for
//   those rows (reach, damage, hit effects stay DW3's). Without the files, DW3's motions.
// - Battle files, while a present player wears costume 3 as Lu Bu: per type, as the Tactics costumes (every Lu Bu of
//   the battle wears it, enemy ones too): the model row 0x21B140 + 0x120 * 0xC names them (stock: model 218, texture
//   108, alternate texture 165); all of the textures get the DW2 sheet (it has no second colour). Lu Bu vs Lu Bu with
//   one in costume 3 and the other in the normal outfit / alternate colour: the DW2 files for a second model slot only
//   (the costume mirror of src/game/wo2_nuwa.cpp). A battle with both the Tactics and the DW2 Lu Bu (players, or the
//   Tactics enemy) shows DW2 for every Lu Bu: the two share the type's files (xl_costume_select.cpp drops Tactics then).
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "game/cpu_costumes.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace dw3 {
uint32_t XlArchiveAppend(const std::vector<uint8_t>& data);   // src/game/xl_mode.cpp
void CostumeMirrorStart(uint32_t type, int player, const uint32_t* files, const uint32_t* at, const uint32_t* size,
                        int n, const std::vector<uint8_t>* ini);   // src/game/wo2_nuwa.cpp
bool XlTacticsStockSkeleton(uint32_t& file, uint32_t& at, uint32_t& size);   // src/game/xl_costume.cpp
bool LingQiStockFile(uint32_t c, bool face, uint32_t& file, uint32_t& at, uint32_t& size);   // src/game/lingqi.cpp
}

namespace {
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kLuBu = 0xC;
constexpr uint8_t kCostumeDw2 = 3;
constexpr uint32_t kFileTable = 0x22F740, kCacheFlags = 0x371330;
constexpr uint32_t kModelRow = 0x21B140 + 0x120 * kLuBu;   // u16: +4 / +6 model, +8 / +A texture, +1C alternate
constexpr uint32_t kTypeRow = 0x23C6B8 + 16 * kLuBu;       // unit type table: u16 +6 motion bank (565), +8 action table (566), +A attack records (567)
constexpr uint32_t kPlayers = 0x4117B8, kPlayerSize = 0x78;  // +0x58 character, +0x64 present, +0x76 costume
constexpr uint32_t kPicBytes = 0x1E800, kFaceBytes = 0x40 + 0x40 * 0x50 + 0x400;
constexpr uint32_t kGameOverBytes = 0x46800;   // a Game Over picture: linkdataUS 5's 0x8D-sector chunk (TIM2 640 x 448)

struct Pack {
    std::vector<uint8_t> model, tex, face, art, motion, action, attack;   // motion / action / attack: optional (DW2's moves)
    std::vector<uint8_t> gameover;                                        // optional: his own Game Over picture
    uint32_t at_model = 0, at_tex = 0, at_motion = 0, at_action = 0, at_attack = 0;   // past the archive's end
    bool ready = false;
} g_pack;

struct Swap {
    uint32_t file, at, size, orig[3];
};
std::vector<Swap> g_swaps;
bool g_on = false;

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
}  // namespace

namespace dw3 {

// image loaded (XlLoaded): <exe dir>\mods\dw2_lubu, its battle files past the archive's end
void Dw2LuBuLoad() {
    std::filesystem::path dir = app::ExeDir() / "mods" / "dw2_lubu";
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) return;   // no pack: no stop, no log noise
    Pack& p = g_pack;
    p.model = Read(dir / "battle" / "lubu_dw2.xkm");
    p.tex = Read(dir / "battle" / "lubu_dw2.xft");
    p.face = Read(dir / "portrait" / "dw2_lubu_face.tim2");
    p.art = Read(dir / "portrait" / "dw2_lubu_art.bin");
    p.motion = Read(dir / "battle" / "lubu_dw2_motion.bin");
    p.action = Read(dir / "battle" / "lubu_dw2_action.bin");   // the action table pointing rows at DW2's clips
    p.attack = Read(dir / "battle" / "lubu_dw2_attack.bin");   // the attack records with DW2's hit frames   // tools\mods\dw2\make_dw2_motions.py
    p.gameover = Read(dir / "portrait" / "dw2_lubu_gameover.bin");   // tools\mods\dw2\make_dw2_portraits.py --gameover
    auto tim2 = [](const std::vector<uint8_t>& d, size_t n) { return d.size() >= n && !std::memcmp(d.data(), "TIM2", 4); };
    if (!tim2(p.gameover, kGameOverBytes)) p.gameover.clear();   // none: DW3 Lu Bu's own
    if (p.model.size() < 0x100 || std::memcmp(p.model.data(), "XKMD", 4) || p.tex.size() < 0x100 ||
        std::memcmp(p.tex.data(), "XFTX", 4) || !tim2(p.face, kFaceBytes) || !tim2(p.art, kPicBytes)) {
        LOGW("dw2 lu bu: %s incomplete (model, texture, face or key art missing), no DW2 costume", dir.string().c_str());
        return;
    }
    p.at_model = XlArchiveAppend(p.model);
    p.at_tex = XlArchiveAppend(p.tex);
    if (p.motion.size() >= 0x100) p.at_motion = XlArchiveAppend(p.motion);
    else p.motion.clear();
    if (!p.motion.empty() && p.action.size() == 0x1000) p.at_action = XlArchiveAppend(p.action);   // 256 rows
    else p.action.clear();
    if (!p.action.empty() && p.attack.size() >= 0x20 && p.attack.size() % 0x20 == 0) p.at_attack = XlArchiveAppend(p.attack);
    else p.attack.clear();
    p.ready = true;
    LOGI("dw2 lu bu: pack loaded (model %zu, texture %zu, motions %s, Game Over %s)", p.model.size(), p.tex.size(),
         p.motion.empty() ? "DW3's" : p.action.empty() ? "DW2's basic moves" : "DW2's basic moves and attacks",
         p.gameover.empty() ? "DW3's" : "own");
}

// the Mods screen's switch (settings.toml mod_dw2_lubu, on by default): off = no stop, nothing swapped
bool g_dw2_lubu_on = true;
bool& Dw2LuBuOn() { return g_dw2_lubu_on; }
bool Dw2LuBuInstalled() { return g_pack.ready; }
bool Dw2LuBuReady() { return g_pack.ready && g_dw2_lubu_on; }
const uint8_t* Dw2LuBuArt() { return Dw2LuBuReady() ? g_pack.art.data() : nullptr; }
const uint8_t* Dw2LuBuFace() { return Dw2LuBuReady() ? g_pack.face.data() : nullptr; }
// player 1 in the costume losing: the pack's Game Over picture (src/game/xl_costume_select.cpp, Dw3XlTacticsGameOver)
const uint8_t* Dw2LuBuGameOver() { return Dw2LuBuReady() && !g_pack.gameover.empty() ? g_pack.gameover.data() : nullptr; }

// the DW2 files in (a battle's start, some present Lu Bu in costume 3) or the stock ones back (its end)
void Dw2LuBuBattle(bool on) {
    if (!g_pack.ready || (on && !g_dw2_lubu_on)) return;
    if (on && g_on) Dw2LuBuBattle(false);   // a battle left without its end (soft reset): start clean
    if (on == g_on) return;
    if (on) {
        const uint32_t m1 = G<uint16_t>(kModelRow + 4), m2 = G<uint16_t>(kModelRow + 6),
                       t1 = G<uint16_t>(kModelRow + 8), t2 = G<uint16_t>(kModelRow + 0xA),
                       alt = G<uint16_t>(kModelRow + 0x1C);
        // his motion bank (unit type 0xC's, 565): the pack's copy of it with DW2's moves, only while the costume is on
        const uint32_t mot = g_pack.motion.empty() ? 0u : G<uint16_t>(kTypeRow + 6);
        const uint32_t act = g_pack.action.empty() ? 0u : G<uint16_t>(kTypeRow + 8);   // also the model row's +0xC
        const uint32_t atk = g_pack.attack.empty() ? 0u : G<uint16_t>(kTypeRow + 0xA);  // also the model row's +0xE
        LOGI("dw2 lu bu: model row: model %u / %u, texture %u / %u, alternate %u, motions %u, actions %u, attacks %u", m1,
             m2, t1, t2, alt, mot, act, atk);
        // Lu Bu vs Lu Bu, exactly one in costume 3, the other in the normal outfit or its alternate colour: a mirror match
        int dw2 = -1, other = -1;
        for (int p = 0; p < 2; p++) {
            uint32_t pl = kPlayers + kPlayerSize * p;
            if (!G<uint8_t>(pl + 0x64) || R32(pl + 0x58) != kLuBu) continue;
            uint8_t c = G<uint8_t>(pl + 0x76);
            if (c == kCostumeDw2) dw2 = p;
            else if (c < 2) other = p;
        }
        if ((dw2 >= 0 && other >= 0) || CpuMirrorForced(kLuBu)) {
            // the second model slot only (its pass loads the model, texture and motions: 0x44670)
            // model and texture only: the type's motion bank and action table are loaded and resolved together per
            // type (0x44BA0 -> 0x44330), not in the slot passes the mirror swaps for; the costume's action table with
            // DW3's 186-clip bank would point rows past its end. So both Lu Bus move as DW3's in a mirror match.
            uint32_t files[5] = {m1, m2 != m1 ? m2 : 0u, t1, 0, 0};
            uint32_t at[5] = {g_pack.at_model, g_pack.at_model, g_pack.at_tex, 0, 0};
            uint32_t size[5] = {uint32_t(g_pack.model.size()), uint32_t(g_pack.model.size()),
                                uint32_t(g_pack.tex.size()), 0, 0};
            XlTacticsStockSkeleton(files[3], at[3], size[3]);   // (beside the Tactics Lu Bu only)
            LingQiStockFile(kLuBu, false, files[3], at[3], size[3]);   // (beside Lu Ling Qi: his skeleton and face motion)
            LingQiStockFile(kLuBu, true, files[4], at[4], size[4]);
            CostumeMirrorStart(kLuBu, dw2, files, at, size, 5, nullptr);   // his skeleton is the stock one
            LOGI("dw2 lu bu: mirror match, player %d wears DW2, player %d DW3", dw2 + 1, other + 1);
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
            if (CpuModelMoves(kLuBu, dw2 >= 0, true)) {
                add(mot, p.at_motion, p.motion.size());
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
        }
    } else {
        for (const Swap& s : g_swaps) {
            for (int j = 0; j < 3; j++) W32(kFileTable + 16 * s.file + 4 * j, s.orig[j]);
            DropCopy(s.file);
        }
        g_swaps.clear();   // a mirror match's files: CostumeMirrorEnd (xl_costume_select.cpp's battle end)
    }
    g_on = on;
    LOGI("dw2 lu bu: DW2 files %s", on ? "in" : "out");
}

// the DW2 files are the type's (a player's or the bodyguard's): the stock model and texture (or the alternate one) for the
// CPU's copies in the second model slot. This way round the player keeps the DW2 moves; they are the type's, so the
// CPU's Lu Bu has them too
bool Dw2LuBuStockSlot(bool alternate) {
    if (!g_on || g_swaps.empty()) return false;
    const uint32_t m1 = G<uint16_t>(kModelRow + 4), m2 = G<uint16_t>(kModelRow + 6), t1 = G<uint16_t>(kModelRow + 8),
                   alt = G<uint16_t>(kModelRow + 0x1C);
    auto own = [](uint32_t file) -> const Swap* {
        for (const Swap& s : g_swaps)
            if (s.file == file) return &s;
        return nullptr;
    };
    const Swap *a = own(m1), *b = own(m2), *t = own(alternate ? alt : t1);
    if (!a || !b || !t) return false;
    const uint32_t files[3] = {m1, m2 != m1 ? m2 : 0u, t1};
    const uint32_t at[3] = {a->orig[0], b->orig[0], t->orig[0]}, size[3] = {a->orig[2], b->orig[2], t->orig[2]};
    CostumeMirrorStart(kLuBu, -1, files, at, size, 3, nullptr);
    LOGI("dw2 lu bu: the CPU's Lu Bu in DW3's %s", alternate ? "alternate colour" : "outfit");
    return true;
}

}  // namespace dw3
