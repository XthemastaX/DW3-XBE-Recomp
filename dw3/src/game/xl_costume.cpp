// Costumes (research side-session-notes xl_costume_select.md, xl_costume_models.md).
// - Cutscenes show the player's chosen costume, as XL (user, 2026-11-07): the Xbox's event actors (spawned by 0x5EED0)
//   take the officer's default texture slot from the character table (0x23877B, written at 0x5EFCA) and never read the
//   players' costume (P + 0x76), so an alternate colour never showed in an event scene. XL picks the costume per model
//   type at load, event actors included. Here an actor that is a present player's character in the alternate colour
//   gets that player's alternate texture slot (unit +0x253 = player + 1, as the player's own unit; the alternate
//   texture is loaded for every present player, 0x444E0).
// - The Dynasty Tactics outfits' battle files (user, 2026-11-07): while a present player wears costume 2 (picked on
//   the character select, src/game/xl_costume_select.cpp), Lu Bu's / Sun Shang Xiang's model, texture and alternate
//   texture files (linkdataUS 218 / 108 / 165, 220 / 109 / 166: the model table 0x21B140 + 0x120 * type, the same
//   files for 1P and 2P) are served from the converted Tactics files (xl/runan/ryofu_tactics.xkm / shoukou_tactics.xkm,
//   the scratchpad converter xkmd_convert.py; costume_tex.bin, tools/xl/make_costume_tex.py). Per type, as XL (its
//   rows 0x39 / 0x3A): every Lu Bu of that battle wears it, enemy ones too. The Tactics texture serves as the
//   alternate texture too, so the player's unit (+0x253 = player + 1) shows it. The skeleton file (.INI, RYOFU.INI
//   308 / SHOUKOU.INI 309, the row's +0x20) is the costume's own too: its hanging bones differ (Sun Shang Xiang's
//   back flap and hair, Lu Bu's helmet tassels). And the dangling bones' collision spheres (0x74940, every
//   animation update: 2 records of 0x20 bytes at 0x21B050 + 0x120 * model, keeping nodes 51 / 52 outside them):
//   Sun Shang Xiang's Tactics outfit has XL's own (XL row 58; y and z negated as the models), normal Sun Shang
//   Xiang's would push her back flap into her. Lu Bu's are XL's for both outfits.
// - Model converter test (env DW3_MODEL_TEST=lubu or ssx): the character's normal model served from the PS2 ->
//   XKMD converter's output (xl/runan/model_test, tools: scratchpad xkmd_convert.py) in place of the Xbox's own
//   (linkdataUS 218 / 220), past the archive's end as xl_bios.cpp does.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "game/cpu_costumes.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
uint32_t XlArchiveAppend(const std::vector<uint8_t>& data);   // src/game/xl_mode.cpp
void Wo2NuWaSkeleton(uint32_t entry, uint32_t ini);            // src/game/wo2_nuwa.cpp: Nu Wa's WO2 costume
void Wo2NuWaLoaded();
void ZiluanSkeleton(uint32_t entry, uint32_t ini);             // src/game/ziluan.cpp: Cao Cao's Ziluan costume
void HuTaoSkeleton(uint32_t entry, uint32_t ini);              // src/game/hutao.cpp: Zhao Yun's Hu Tao costume
void KafkaSkeleton(uint32_t entry, uint32_t ini);              // src/game/kafka.cpp: Zhen Ji's Kafka costume
void RaidenSkeleton(uint32_t entry, uint32_t ini);             // src/game/raiden.cpp: Guan Yu's Raiden Shogun costume
void LingQiSkeleton(uint32_t entry, uint32_t type, uint32_t ini);   // src/game/lingqi.cpp
void DongBaiSkeleton(uint32_t entry, uint32_t ini);   // src/game/dongbai.cpp
void GuinaifenSkeleton(uint32_t entry, uint32_t ini);   // src/game/guinaifen.cpp
bool LingQiStockFile(uint32_t c, bool face, uint32_t& file, uint32_t& at, uint32_t& size);
void Wo2NuWaActor(uint32_t unit, uint32_t player);
void CostumeMirrorStart(uint32_t type, int player, const uint32_t* files, const uint32_t* at, const uint32_t* size,
                        int n, const std::vector<uint8_t>* ini);   // src/game/wo2_nuwa.cpp
void CostumeMirrorSkeleton(uint32_t entry, uint32_t type, uint32_t ini);
bool CostumeMirrorUnit(uint32_t unit);
}

namespace {
using ::kernel::G;
using ::kernel::R32;

constexpr uint32_t kPlayers = 0x4117B8, kPlayerSize = 0x78;   // +0x58 character, +0x64 present, +0x76 costume
}  // namespace

// [[hook]] at 0x5EFEB in an event actor's setup (0x5EED0; esi the unit, [ebp + 8] its officer, +0x253 its default
// texture slot just set): a present player's character in the alternate colour wears it here too
void Dw3XlCostumeEventActor(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t officer = R32(ctx.ebp + 8);
    if (officer >= 0x29) return;   // the playable characters only
    // the other officer of a generic scene (0x61456; met, retreating or dead: kind [0x3C08F0] 0 / 1 / 2, the player's is made
    // at 0x5F129): the CPU's copy of a player's officer, in its own look (src/game/cpu_costumes.cpp)
    const bool cpu = R32(ctx.ebp + 4) == 0x6145B && dw3::CpuSceneOfficer(officer);
    dw3::CostumeActorNew(ctx.esi, cpu);
    if (cpu) {
        const int look = dw3::CpuLook(officer);
        G<uint8_t>(ctx.esi + 0x253) = 0;
        for (uint32_t p = 0; p < 2 && look == dw3::kCpuAlternate; p++)
            if (G<uint8_t>(kPlayers + p * kPlayerSize + 0x64) && R32(kPlayers + p * kPlayerSize + 0x58) == officer)
                G<uint8_t>(ctx.esi + 0x253) = uint8_t(p + 1);
        if (const int colour = officer == 0x28 ? dw3::Wo2NuWaColour(-1, false) : -1; colour >= 0) G<uint8_t>(ctx.esi + 0x253) = uint8_t(colour);
        LOGI("cpu costumes: the scene's officer %u is the CPU's", officer);
        return;
    }
    for (uint32_t p = 0; p < 2; p++) {
        uint32_t pl = kPlayers + p * kPlayerSize;
        if (!G<uint8_t>(pl + 0x64) || R32(pl + 0x58) != officer || !G<uint8_t>(pl + 0x76)) continue;
        const int colour = officer == 0x28 ? dw3::Wo2NuWaColour(int(p), false) : -1;   // her WO2 costume's two colours
        G<uint8_t>(ctx.esi + 0x253) = uint8_t(colour >= 0 ? colour : p + 1);
        dw3::Wo2NuWaActor(ctx.esi, p);   // a mirror match's WO2 player: the second Nu Wa slot
        return;
    }
}

// ---- the model converter test, the Tactics files ----
namespace {
constexpr uint32_t kFileTable = 0x22F740, kCacheFlags = 0x371330;
struct Override {
    uint32_t file, start, size;
};
std::vector<Override> g_over;

// the Tactics outfits: per k (0 Lu Bu, 1 Sun Shang Xiang) the files served while on, and their own entries saved
struct Tactics {
    uint32_t files[4];                  // model, texture, alternate texture, skeleton (.INI, the model row's +0x20)
    const char* model;
    const char* ini;                    // the costume's own skeleton (scratchpad make_ini.py: XL's node block)
    uint32_t xl_tex;                    // the texture's XL file in costume_tex.bin
    uint32_t at[4] = {}, size[4] = {};  // per file: the served data past the archive's end
    uint32_t orig[4][3] = {};           // each file's entry (sector, sectors, size) before
    std::vector<uint8_t> ini_data;      // the skeleton, also laid over the battle's loaded copy (Dw3XlTacticsSkeleton)
    bool on = false;
} g_tactics[2] = {{{218, 108, 165, 308}, "ryofu_tactics.xkm", "ryofu_tactics.ini", 2127},
                  {{220, 109, 166, 309}, "shoukou_tactics.xkm", "shoukou_tactics.ini", 2128}};

std::vector<uint8_t> ReadRunan(const char* name) {
    std::ifstream f(app::ExeDir() / "xl" / "runan" / name, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

void DropCopy(uint32_t file, bool flags) {
    if (flags) G<uint8_t>(kCacheFlags + file) = 0;
    std::filesystem::path z = ::kernel::ResolvePath("Z:\\", 0);
    if (z.empty()) return;
    char nm[16];
    std::snprintf(nm, sizeof(nm), "DATA%04u", file);
    std::error_code ec;
    std::filesystem::remove(z / nm, ec);
}
}  // namespace

namespace dw3 {
// image loaded (XlLoaded): the test's converted model past the archive's end
void XlCostumeLoad() {
    // the Tactics outfits' converted model and texture
    std::vector<uint8_t> tex = ReadRunan("costume_tex.bin");
    for (Tactics& tk : g_tactics) {
        std::vector<uint8_t> m = ReadRunan(tk.model), ini = ReadRunan(tk.ini);
        const uint8_t* xftx = nullptr;
        uint32_t xftx_size = 0;
        if (tex.size() > 16 && !std::memcmp(tex.data(), "XLCT", 4)) {   // count, {XL file, size}, then the files
            uint32_t n, at = 0;
            std::memcpy(&n, tex.data() + 4, 4);
            at = (8 + 8 * n + 2047) & ~2047u;
            for (uint32_t i = 0; i < n && 8 + 8 * i + 8 <= tex.size(); i++) {
                uint32_t f, z;
                std::memcpy(&f, tex.data() + 8 + 8 * i, 4);
                std::memcpy(&z, tex.data() + 12 + 8 * i, 4);
                if (f == tk.xl_tex && at + z <= tex.size()) xftx = tex.data() + at, xftx_size = z;
                at += (z + 2047) & ~2047u;
            }
        }
        if (m.size() < 0x100 || !xftx || ini.size() < 0x100) {
            LOGW("xl costume: %s, its texture or its skeleton missing, no Tactics outfit", tk.model);
            continue;
        }
        tk.at[0] = XlArchiveAppend(m), tk.size[0] = uint32_t(m.size());
        tk.at[1] = tk.at[2] = XlArchiveAppend(std::vector<uint8_t>(xftx, xftx + xftx_size));
        tk.size[1] = tk.size[2] = xftx_size;
        tk.at[3] = XlArchiveAppend(ini), tk.size[3] = uint32_t(ini.size());
        tk.ini_data = ini;
    }
    const char* t = std::getenv("DW3_MODEL_TEST");
    if (!t) return;
    struct {
        const char* key;
        uint32_t file;
        const char* name;
    } const tests[] = {{"lubu", 218, "ryofu_conv.xkm"}, {"ssx", 220, "shoukou_conv.xkm"}};
    for (const auto& k : tests) {
        if (std::strcmp(t, k.key) != 0) continue;
        std::ifstream f(app::ExeDir() / "xl" / "runan" / "model_test" / k.name, std::ios::binary);
        std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (d.size() < 0x100) {
            LOGW("model test: %s missing", k.name);
            continue;
        }
        g_over.push_back({k.file, XlArchiveAppend(d), uint32_t(d.size())});
        DropCopy(k.file, false);
        LOGI("model test: linkdataUS %u is the converter's %s (%zu bytes)", k.file, k.name, d.size());
    }
}

// the file table entries at the converted models (after the image load and every XL mode switch)
void XlCostumeSync() {
    for (const Override& o : g_over) {
        uint32_t e = kFileTable + 16 * o.file;
        if (R32(e) == o.start && R32(e + 8) == o.size) continue;
        ::kernel::W32(e, o.start);
        ::kernel::W32(e + 4, (o.size + 2047) / 2048);
        ::kernel::W32(e + 8, o.size);
        DropCopy(o.file, true);
    }
}
}  // namespace dw3

namespace {
// Sun Shang Xiang's two dangling-bone spheres (model 0xD: 0x21B050 + 0x120 * 0xD), stock and the Tactics outfit's
constexpr uint32_t kSsxSpheres = 0x21BEF0;
constexpr float kSsxSpheresStock[16] = {0, -12, 0, 1, 60, 12, 8, 10, 0, 12, 0, 1, 40, 12, 8, 12};
constexpr float kSsxSpheresTactics[16] = {20, -18, 0, 1, 70, 18, 4, 10, 0, -20, 0, 1, 80, 20, 4, 8};
void SsxSpheres(bool tactics) {
    float* at = &G<float>(kSsxSpheres);
    const float* want = tactics ? kSsxSpheresTactics : kSsxSpheresStock;
    const float* from = tactics ? kSsxSpheresStock : kSsxSpheresTactics;
    if (std::memcmp(at, from, sizeof(kSsxSpheresStock)) != 0) {
        LOGW("xl costume: Sun Shang Xiang's spheres not as expected, left alone");
        return;
    }
    std::memcpy(at, want, sizeof(kSsxSpheresStock));
}
// a mirror match's Tactics Sun Shang Xiang: her own copy of the model row with the Tactics spheres (guest memory, made
// once), the stock row staying for the normal outfit
uint32_t g_ssx_row = 0;
uint32_t SsxTacticsRow() {
    if (g_ssx_row) return g_ssx_row;
    uint32_t r = mem::AllocSystem(0x120, 16);
    if (!r) return 0;
    std::memcpy(::kernel::HostPtr(r), ::kernel::HostPtr(0x21B050 + 0x120 * 0xD), 0x120);
    std::memcpy(::kernel::HostPtr(r), kSsxSpheresTactics, sizeof(kSsxSpheresTactics));
    return g_ssx_row = r;
}
}  // namespace

// [[hook]] at 0x7497F in the dangling bones' sphere pass (0x74940, every animation update; eax the unit, esi its type's
// model row 0x21B050 + 0x120 * type: 2 sphere records of 0x20 at its start): in a mirror match the Tactics Sun Shang
// Xiang's unit and cutscene actor use the Tactics spheres, the normal one keeps the stock row
void Dw3XlMirrorSpheres(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.esi != 0x21B050 + 0x120 * 0xD || !dw3::CostumeMirrorUnit(ctx.eax)) return;
    if (uint32_t r = SsxTacticsRow()) ctx.esi = r;
}

namespace dw3 {
bool XlTacticsInstalled(int k) { return k >= 0 && k < 2 && g_tactics[k].at[0]; }
// the Tactics outfit k's files in place of the character's own (on) or the own back (off): at a battle's start / end
void XlTacticsFiles(int k, bool on) {
    if (k < 0 || k > 1) return;
    Tactics& tk = g_tactics[k];
    if (tk.on == on || !tk.at[0]) return;
    for (int i = 0; i < 4; i++) {
        uint32_t e = kFileTable + 16 * tk.files[i];
        if (on) {
            for (int j = 0; j < 3; j++) tk.orig[i][j] = R32(e + 4 * j);
            ::kernel::W32(e, tk.at[i]);
            ::kernel::W32(e + 4, (tk.size[i] + 2047) / 2048);
            ::kernel::W32(e + 8, tk.size[i]);
        } else {
            for (int j = 0; j < 3; j++) ::kernel::W32(e + 4 * j, tk.orig[i][j]);
        }
        DropCopy(tk.files[i], true);
    }
    if (k == 1) SsxSpheres(on);
    tk.on = on;
    LOGI("xl costume: %s's Tactics files %s", k ? "Sun Shang Xiang" : "Lu Bu", on ? "in" : "out");
}
}  // namespace dw3

namespace dw3 {
// a mirror match (both players Lu Bu / Sun Shang Xiang, one in costume 2): the Tactics model, texture and skeleton for
// a second model slot only, the costume's player's (src/game/wo2_nuwa.cpp); the alternate texture and the type's row
// stay stock (Sun Shang Xiang's Tactics spheres: per unit, Dw3XlMirrorSpheres). False: no Tactics files
bool XlTacticsMirror(int k, int player) {
    if (k < 0 || k > 1 || !g_tactics[k].at[0]) return false;
    Tactics& tk = g_tactics[k];
    uint32_t files[4] = {tk.files[0], tk.files[1], tk.files[3], 0};
    uint32_t at[4] = {tk.at[0], tk.at[1], tk.at[3], 0}, size[4] = {tk.size[0], tk.size[1], tk.size[3], 0};
    if (!k) LingQiStockFile(0xC, true, files[3], at[3], size[3]);   // (beside Lu Ling Qi: his own face motion)
    CostumeMirrorStart(k ? 0xD : 0xC, player, files, at, size, 4, &tk.ini_data);
    return true;
}
// Lu Bu's own skeleton file while his Tactics files are in: for a DW2 Lu Bu in the second model slot beside him
bool XlTacticsStockSkeleton(uint32_t& file, uint32_t& at, uint32_t& size) {
    const Tactics& tk = g_tactics[0];
    if (!tk.on) return false;
    file = tk.files[3], at = tk.orig[3][0], size = tk.orig[3][2];
    return true;
}
}  // namespace dw3

// [[hook]] at 0x45F89, the battle's models loaded (0x44670(0x3946F0): per list entry i, its type byte, 0x39 ends it;
// model slot 0x3AF770 + 0x90 * i, +0x8C the skeleton (.INI) read for it, which units are built from at spawn,
// 0x45900): a Tactics outfit's own skeleton over the copy read, whatever the file cache served
void Dw3XlTacticsSkeleton(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    for (uint32_t i = 0; i < 0x40; i++) {
        uint8_t type = G<uint8_t>(0x3946F0 + i);
        if (type == 0x39) break;
        if (type == 0x28) dw3::Wo2NuWaSkeleton(i, R32(0x3AF770 + 0x90 * i + 0x8C));
        if (type == 0xB) dw3::ZiluanSkeleton(i, R32(0x3AF770 + 0x90 * i + 0x8C));
        if (type == 0) dw3::HuTaoSkeleton(i, R32(0x3AF770 + 0x90 * i + 0x8C));
        if (type == 30) dw3::KafkaSkeleton(i, R32(0x3AF770 + 0x90 * i + 0x8C));
        if (type == 1) dw3::RaidenSkeleton(i, R32(0x3AF770 + 0x90 * i + 0x8C));
        dw3::LingQiSkeleton(i, type, R32(0x3AF770 + 0x90 * i + 0x8C));
        if (type == 17) dw3::DongBaiSkeleton(i, R32(0x3AF770 + 0x90 * i + 0x8C));
        if (type == 19) dw3::GuinaifenSkeleton(i, R32(0x3AF770 + 0x90 * i + 0x8C));
        dw3::CostumeMirrorSkeleton(i, type, R32(0x3AF770 + 0x90 * i + 0x8C));   // a mirror match's second slot
        int k = type == 0xC ? 0 : type == 0xD ? 1 : -1;
        if (k < 0 || !g_tactics[k].on || g_tactics[k].ini_data.empty()) continue;
        if (i == dw3::CostumeMirrorEntry()) continue;   // the DW2 Lu Bu beside the Tactics one: his own skeleton
        uint32_t ini = R32(0x3AF770 + 0x90 * i + 0x8C);
        if (!ini) continue;
        const uint32_t n52 = ini + 0x274 + 52 * 36;   // node 52's record (the back flap / a tassel)
        LOGI("xl costume: type %X skeleton read: node 52 at (%.2f %.2f %.2f) -> the Tactics one", type,
             G<float>(n52 + 24), G<float>(n52 + 28), G<float>(n52 + 32));
        std::memcpy(::kernel::HostPtr(ini), g_tactics[k].ini_data.data(), g_tactics[k].ini_data.size());
    }
    dw3::Wo2NuWaLoaded();   // a mirror match: the stock files back for everything else
}
