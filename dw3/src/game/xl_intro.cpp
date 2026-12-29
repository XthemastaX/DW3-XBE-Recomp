// Longer stage introductions for XL stages (tools\xl\port_musou_battles.py). XL tells some introductions in more
// paragraphs than the Xbox scene it replaces has, and the Xbox's tables have none to spare, so the XL overlay adds
// paragraphs 205 on (the text bank's end) in new scenes 124 on, which Free Mode shows as a slot's second scene. On a
// real Xbox the port script's code does what these hooks do; here the hooks stand in for it (the data is the
// overlay's, so with XL mode off nothing changes: every slot's second scene is none and no paragraph is past 204).
//   - Free Mode's second scene (0x1FDEE, always none in stock): the slot's byte in the second-scene table (0x21A57E,
//     46 bytes of 0xFF in stock).
//   - English narration (0x17EDA): clip 4421 + p ends at p = 204, so from 205 on, empty clip 119 + p.
//   - Japanese narration (0x17EBE): from 205 on, the paragraph whose Japanese clip it replays (the overlay's map at
//     0xEBDBB, a byte per extra paragraph).
#include <cstdint>

#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace {

constexpr uint32_t kSecondScene = 0x21A57E, kSceneB = 0x2791AC;
// 205-208 the Musou-only battles, 209 Hu Lao Gate's coalition side, 210-212 its Nanman side (src/game/xl_variant.cpp)
constexpr uint32_t kFirstExtra = 205, kExtras = 8, kEnglishShift = 4421 - 119;
constexpr uint32_t kJapaneseMap = 0xEBDB1 + 10, kJapaneseMapped = 5;   // the map has room for 5 (real Xbox code)
constexpr uint32_t kJapaneseHuLao = 5;   // past it (Hu Lao Gate's): the Hu Lao Gate scene's first paragraph

}  // namespace

bool XlVariantActive();   // src/game/xl_variant.cpp
uint32_t XlVariantSecondScene();

// [[hook]] at 0x1FDEE, Free Mode's intro scenes, eax = the unit slot (on_true 0x1FDF8: the hook stores the second)
bool Dw3XlIntroSecond(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t slot = ctx.eax & 0xFF;
    uint32_t scene = slot < 46 ? ::kernel::G<uint8_t>(kSecondScene + slot) : 0xFF;
    // a variant runs as its base slot: its own second scene (Hu Lao Gate's Nanman side: 130, src/game/xl_extend.cpp)
    if (XlVariantActive()) scene = XlVariantSecondScene();
    ::kernel::W32(kSceneB, scene);
    return true;
}

// [[hook]] at 0x17EDA, the English narration clip of paragraph eax
void Dw3XlNarrationEnglish(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.eax >= kFirstExtra && ctx.eax < kFirstExtra + kExtras) ctx.eax -= kEnglishShift;
}

// [[hook]] at 0x17EBE, the Japanese narration clip of paragraph eax
void Dw3XlNarrationJapanese(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.eax >= kFirstExtra && ctx.eax < kFirstExtra + kExtras)
        ctx.eax = ctx.eax - kFirstExtra < kJapaneseMapped ? ::kernel::G<uint8_t>(kJapaneseMap + ctx.eax - kFirstExtra)
                                                          : kJapaneseHuLao;
}
