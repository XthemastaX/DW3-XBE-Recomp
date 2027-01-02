// Room past the end of fixed tables, for XL stages (XL mode on). The Xbox's tables hold exactly the stock entries with
// other data right after them; a real Xbox would need them moved (later).
// - Voice clips: the clip table (English VA 0x205FF0, Japanese 0x1F3C40; {sector, size, 0, 0} per clip, 4626 clips)
//   is read at 0x19C08 / 0x19C38 for the clip at 0x2184F4, with no bounds check. Clips from 4626 on come from the
//   overlay's voice_extra.bin (u32 first clip, u32 count, then {u32 sector, u32 size} each; the sounds are appended to
//   voice_us.bns, which the overlay carries), for both languages (XL has English only). An XL stage's event and
//   dialogue bases (VA 0x1F39D8 / 0x1F3C0C, per map) point there (tools\xl\port_musou_battles.py).
// - Introduction scenes: the scene tables (paragraph count VA 0x21A178, overview picture 0x21A1F8) have 128 scenes and
//   all are used. A scene's first paragraph is the sum of the earlier scenes' counts (0x1FE48), so scene 128 starts
//   right after the last paragraph; scenes from 128 on take their count and picture from kScenes.
#include <cstdint>
#include <cstring>
#include <fstream>
#include <unordered_map>
#include <vector>

#include "app/app.h"
#include "common/settings_ui.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"
namespace dw3 {
bool XlXtreme();   // src/game/xl_mode.cpp: XL content on and XTREME (XL's stages)
bool KoreanClip(uint32_t clip, uint32_t word, uint32_t& out);   // src/game/lang_korean.cpp: the Korean pack's voices
bool KoreanNarration(uint32_t para, bool xtreme, uint32_t& sector, uint32_t& size);
bool GermanClip(uint32_t clip, uint32_t word, uint32_t& out);   // src/game/lang_german.cpp: the German pack's voices
bool GermanNarration(uint32_t para, bool xl, uint32_t& sector, uint32_t& size);
bool ZiluanClip(uint32_t clip, uint32_t word, uint32_t& out);   // src/game/ziluan.cpp: his officer-defeated line
bool HuTaoClip(uint32_t clip, uint32_t word, uint32_t& out);   // src/game/hutao.cpp: hers
bool KafkaClip(uint32_t clip, uint32_t word, uint32_t& out);   // src/game/kafka.cpp: hers
bool RaidenClip(uint32_t clip, uint32_t word, uint32_t& out);  // src/game/raiden.cpp: hers
bool LingQiClip(uint32_t clip, uint32_t word, uint32_t& out);   // src/game/lingqi.cpp
bool DongBaiClip(uint32_t clip, uint32_t word, uint32_t& out);   // src/game/dongbai.cpp
bool GuinaifenClip(uint32_t clip, uint32_t word, uint32_t& out);   // src/game/guinaifen.cpp
}

namespace {

constexpr uint32_t kClip = 0x2184F4, kStockClips = 4626;
constexpr uint32_t kSceneList = 0x2791A8, kStockScenes = 128;

struct Scene {
    uint8_t count, picture;
};

// scenes from 128 on (paragraph count, overview picture): the overlay's scenes_extra.bin (u32 first scene 128, u32
// count, then two bytes each; tools\xl\port_musou_battles.py): 128 Hu Lao Gate's coalition side (paragraph 209), 129-130
// its Nanman side (210-212), then the further XL stages' scenes
const std::vector<Scene>& Scenes() {
    static std::vector<Scene> s = [] {
        std::vector<Scene> r;
        std::ifstream f(app::ExeDir() / "xl" / "runan" / "scenes_extra.bin", std::ios::binary);
        uint32_t first = 0, n = 0;
        if (f.read(reinterpret_cast<char*>(&first), 4) && f.read(reinterpret_cast<char*>(&n), 4) && first == 128) {
            r.resize(n);
            f.read(reinterpret_cast<char*>(r.data()), std::streamsize(n) * 2);
            if (!f) r.clear();
        }
        return r;
    }();
    return s;
}

struct Clips {
    uint32_t first = 0;
    std::vector<uint32_t> entries;   // sector, size
};

Clips ReadClips(const char* name) {
    Clips r;
    std::ifstream f(app::ExeDir() / "xl" / "runan" / name, std::ios::binary);
    uint32_t n = 0;
    if (f.read(reinterpret_cast<char*>(&r.first), 4) && f.read(reinterpret_cast<char*>(&n), 4)) {
        r.entries.resize(size_t(n) * 2);
        f.read(reinterpret_cast<char*>(r.entries.data()), std::streamsize(n) * 8);
        if (!f) r.entries.clear();
    }
    return r;
}

const Clips& Extra() {
    static Clips c = ReadClips("voice_extra.bin");
    return c;
}

// the narration of intro paragraphs past the extra ones the clip table holds (213 on): {sector, size} each
const Clips& Narration() {
    static Clips c = ReadClips("narration_extra.bin");
    return c;
}

// Japanese vocals (the Xbox's Options > Vocals, dword 0x2469CC = 1: voice_adpcm.bns and the Japanese clip table):
// XL's lines in Japanese from the overlay's voice_jp.bin (tools/xl/port_japanese.py, from the player's XL disc; the
// sounds past voice_adpcm.bns's end, voice_adpcm.ovl): "XLJV", u32 n, {clip, sector, size} * n, u32 m,
// {paragraph, sector, size} * m. Clips: the extra ones (4626 on) and the stock ones the XL install repointed (Ru Nan's
// events and dialogue); paragraphs: the narration of XL's paragraphs (205 on). Without the file, Japanese plays the
// English sectors' place in voice_adpcm.bns (as before).
constexpr uint32_t kLanguage = 0x2469CC;   // 1 Japanese

struct Japanese {
    std::unordered_map<uint32_t, std::pair<uint32_t, uint32_t>> clips, paras;
};

const Japanese& Jp() {
    static Japanese j = [] {
        Japanese r;
        std::ifstream f(app::ExeDir() / "xl" / "runan" / "voice_jp.bin", std::ios::binary);
        char magic[4];
        if (!f.read(magic, 4) || std::memcmp(magic, "XLJV", 4)) return r;
        for (auto* m : {&r.clips, &r.paras}) {
            uint32_t n = 0;
            if (!f.read(reinterpret_cast<char*>(&n), 4)) break;
            for (uint32_t i = 0; i < n; i++) {
                uint32_t e[3];
                if (!f.read(reinterpret_cast<char*>(e), 12)) break;
                (*m)[e[0]] = {e[1], e[2]};
            }
        }
        return r;
    }();
    return j;
}

bool JapaneseOn() { return ::kernel::R32(kLanguage) == 1; }

// the extra clip's entry (word 0 sector, 1 size), or false
bool ExtraClip(uint32_t word, uint32_t& out) {
    // Ziluan's officer-defeated line (Cao Cao in his costume), whatever the dub
    if (dw3::ZiluanClip(::kernel::R32(kClip), word, out)) return true;
    if (dw3::HuTaoClip(::kernel::R32(kClip), word, out)) return true;   // Hu Tao's (Zhao Yun in her costume)
    if (dw3::KafkaClip(::kernel::R32(kClip), word, out)) return true;   // Kafka's (Zhen Ji in her costume)
    if (dw3::RaidenClip(::kernel::R32(kClip), word, out)) return true;  // the Raiden Shogun's (Guan Yu in her costume)
    if (dw3::LingQiClip(::kernel::R32(kClip), word, out)) return true;  // Lu Ling Qi's (Lu Bu in her costume)
    if (dw3::DongBaiClip(::kernel::R32(kClip), word, out)) return true;  // Dong Bai's (Dong Zhuo in her costume)
    if (dw3::GuinaifenClip(::kernel::R32(kClip), word, out)) return true;  // the Ma Chao costume's
    // the Korean pack (Korean active, Vocals: Japanese): any clip with a Korean recording, in any mode
    if (dw3::KoreanClip(::kernel::R32(kClip), word, out)) return true;
    // the German pack (German active, Vocals: English): any clip with a German recording, in any mode
    if (dw3::GermanClip(::kernel::R32(kClip), word, out)) return true;
    if (!dw3::XlXtreme()) return false;
    uint32_t id = ::kernel::R32(kClip);
    if (JapaneseOn()) {
        const auto& m = Jp().clips;
        if (auto it = m.find(id); it != m.end()) {
            out = word ? it->second.second : it->second.first;
            return true;
        }
    }
    const Clips& c = Extra();
    if (id < kStockClips || id < c.first || id - c.first >= c.entries.size() / 2) return false;
    out = c.entries[(id - c.first) * 2 + word];
    return true;
}

const Scene* ExtraScene(uint32_t scene) {
    const auto& s = Scenes();
    if (!dw3::XlXtreme() || scene < kStockScenes || scene - kStockScenes >= s.size()) return nullptr;
    return &s[scene - kStockScenes];
}

}  // namespace

// [[hook]] at 0x17EE9, an intro page's narration clip: edi = its sector, ebx = its size (the page's paragraph is the
// list entry at 0x2183A0 + 4 * [esp + 0x1C]); paragraphs from narration_extra.bin's first on take theirs from it
void Dw3XlNarrationExtra(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t p = ::kernel::R32(0x2183A0 + 4 * ::kernel::R32(ctx.esp + 0x1C));
    // the Korean pack's narration (Korean active, Vocals: Japanese), in any mode
    if (uint32_t s, z; dw3::KoreanNarration(p, dw3::XlXtreme(), s, z)) {
        ctx.edi = s;
        ctx.ebx = z;
        return;
    }
    // the German pack's (German active, Vocals: English): XL's narration with XTREME, else the base game's paragraphs
    // (with XTREME those XL keeps)
    if (uint32_t s, z; (dw3::XlXtreme() && dw3::GermanNarration(p, true, s, z)) ||
                       ((!dw3::XlXtreme() || Narration().entries.empty() || p < Narration().first) &&
                        dw3::GermanNarration(p, false, s, z))) {
        ctx.edi = s;
        ctx.ebx = z;
        return;
    }
    if (!dw3::XlXtreme()) return;
    if (JapaneseOn()) {
        const auto& m = Jp().paras;
        if (auto it = m.find(p); it != m.end()) {
            ctx.edi = it->second.first;
            ctx.ebx = it->second.second;
            return;
        }
    }
    const Clips& c = Narration();
    if (c.entries.empty() || p < c.first || p - c.first >= c.entries.size() / 2) return;
    ctx.edi = c.entries[(p - c.first) * 2];
    ctx.ebx = c.entries[(p - c.first) * 2 + 1];
}

// [[hook]] at 0x19C0E, eax = the clip's sector
void Dw3XlClipSector(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t v;
    if (ExtraClip(0, v)) ctx.eax = v;
}


// [[hook]] at 0x19C3E, ecx = the clip's size
void Dw3XlClipSize(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t v;
    if (ExtraClip(1, v)) ctx.ecx = v;
}

// [[hook]] at 0x1FE44, ebx = the paragraph count of the scene in eax
void Dw3XlSceneCount(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (const Scene* s = ExtraScene(ctx.eax)) ctx.ebx = s->count;
}

// [[hook]] at 0x1FE67, ebp = the count of an earlier scene (eax) while summing a later scene's first paragraph
void Dw3XlSceneSum(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (const Scene* s = ExtraScene(ctx.eax)) ctx.ebp = s->count;
}

// [[hook]] at 0x8CC07, [esp] = the size of the game's main heap (0x423880, 0x1780000 = 24.5 MB), made at start. Event
// motion banks are allocated from it at their size (0x637BA); XL's are larger than any stock one (Hu Lao Gate's
// coalition side 1.15 MB against the Xbox's largest 1.10 MB, the Nanman Campaign's 1.5 MB), and a failed allocation
// reads the bank to address 0 (a crash). The heap gets 8 MB more; the console's 64 MB has room (the game uses about
// 29 MB), and nothing else changes with it.
void Dw3MainHeapSize(X86Context& ctx, uint8_t* base) {
    (void)base;
    constexpr uint32_t kStock = 0x1780000, kMore = 0x800000;
    if (::kernel::R32(ctx.esp) == kStock) ::kernel::W32(ctx.esp, kStock + kMore);
}

// [[hook]] at 0x8CC16, [esp] = the size of the game's second, contiguous heap (0x423858, 0x11C0000 = 17.75 MB: textures,
// models), made at start. A Musou ending's celebration (-CIRCUIT-) takes one 13 MB block from it (src/game/oped_trace.cpp);
// after a course the heap's leftovers (about 5 MB in blocks across it) left 11.7 MB as its largest gap, and the
// celebration was skipped (11-10, Zhang Jiao's ending; every story the same). The heap gets 8 MB more, as the main one
// (above); every mode, as every story's ending needs it. 12 MB more since 4 Dec: after LANGUAGE switches the pack's
// pictures (the texture pool, 0xECA70) left 13.2 MB as the largest gap, 100 KB short (dw3_381.log, 한국어)
void Dw3SecondHeapSize(X86Context& ctx, uint8_t* base) {
    (void)base;
    constexpr uint32_t kStock = 0x11C0000, kMore = 0xC00000;
    if (::kernel::R32(ctx.esp) == kStock) ::kernel::W32(ctx.esp, kStock + kMore);
}

// the overview picture of the scene the intro shows (ebx: 4 * its place in the list at 0x2791A8), for
// Dw3XlOverviewPicture (src/game/xl_ru_nan.cpp, hook at 0x1FFF8, eax = the picture)
bool XlScenePicture(uint32_t list_offset, uint32_t& picture) {
    if (const Scene* s = ExtraScene(::kernel::R32(kSceneList + list_offset))) {
        picture = s->picture;
        return true;
    }
    return false;
}
