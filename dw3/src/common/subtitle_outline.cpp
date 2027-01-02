// The movies' subtitles with Sharp text (F1): a smooth outline. The game draws a line in white over four black copies of
// it, 2 pixels to each corner (0x98EB0). Its own soft letters blend them into an outline; between sharp ones the four
// show, with notches where they part. With Sharp text each letter gets one outline instead, drawn from the letter's own
// shape (sharp_text.cpp), a picture of ours, and the game's four wait off the picture. Japanese, Korean and Chinese
// lines keep the game's four, as their letters stay the game's own.
#include <cstdint>
#include <cstring>
#include <memory>

#include "common/settings_ui.h"
#include "core/log.h"
#include "game/own_pictures.h"
#include "gpu/texture.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"

namespace dw3 {
bool MovieSubtitlesLatin();   // xl_ru_nan.cpp
std::shared_ptr<gpu::OverlayImage> SharpOutlines();   // sharp_text.cpp: null until they are drawn

namespace {
using ::kernel::CallGuest;
using ::kernel::G;
using ::kernel::R32;

constexpr uint32_t kBuffer = 0x5982A0, kLists = 0x456BC0, kPacket = 0xC8B60, kSend = 0xE7390;
// a line's list: five layers of 128 letters, the white one last
constexpr uint32_t kLetters = 128, kLetter = 0xD0, kLayer = kLetters * kLetter, kWhite = 0x10 + 4 * kLayer;
// a letter: the part of the sheet it may read (CLAMP), the sheet (TEX0), its corners' places in the sheet and on the
// screen, x and y in 1/16 pixels (upper left, upper right, lower left, lower right)
constexpr uint32_t kRegion = 0x40, kPicture = 0x60, kAlpha = 0x73, kSheet[4] = {0x78, 0x90, 0xA8, 0xC0}, kPlace[4] = {0x80, 0x98, 0xB0, 0xC8};
constexpr int kLayers[4][2] = {{-32, -32}, {32, 32}, {-32, 32}, {32, -32}};   // the game's four, in their order
constexpr int kAway = -1000 * 16;   // lines above the picture
constexpr uint32_t kFrame = 0x10 + kLayer;
constexpr int kEdge = 3;   // pixels more on each side than the letter's 16 x 24 (kOutlineMargin has room for them)

uint32_t Memory() {   // (low: the chain keeps 28 bits of an address)
    static bool tried = false;
    static uint32_t mem = 0;
    if (tried) return mem;
    tried = true;
    uint32_t at = 0, size = 2 * kFrame;
    if (mem::AllocateVirtual(at, size, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */) != 0 || !at || at + size > 0x10000000u) {
        LOGW("movie subtitles: no low memory (%08X), the game's outline stays", at);
        return 0;
    }
    return mem = at;
}

// the outlines' picture, a blank one to the game, with ours in its place on the card; false: none yet
bool Picture(uint32_t tex0[2]) {
    static const std::vector<uint8_t> blank = [] {
        const uint32_t image = kOutlineW * kOutlineH / 2, colours = 64, all = 0x30 + image + colours;
        std::vector<uint8_t> t(16 + all);
        const auto put = [&](size_t at, uint32_t v, size_t n) { std::memcpy(&t[at], &v, n); };
        std::memcpy(t.data(), "TIM2\x04\0\x01", 8);
        put(16, all, 4), put(20, colours, 4), put(24, image, 4), put(28, 0x30, 2), put(30, 16, 2);
        t[16 + 0x11] = 1, t[16 + 0x12] = 3, t[16 + 0x13] = 4;
        put(16 + 0x14, kOutlineW, 2), put(16 + 0x16, kOutlineH, 2);
        return t;
    }();
    static std::shared_ptr<gpu::OverlayImage> shown;
    const auto img = SharpOutlines();
    if (!img || !KeepPicture(OwnPicture::SubtitleOutline, 0, blank, tex0)) return false;
    if (img != shown) {
        const uint32_t data = PictureData(OwnPicture::SubtitleOutline);
        img->guest_sig = gpu::OverlaySig(data);
        gpu::SetOverlay(data, img);
        shown = img;
        LOGI("movie subtitles: outlines of their own, %u x %u", img->width, img->height);
    }
    return true;
}

// a letter of the font's sheet, not a space, its first cell (the letters past the line's end are spaces too)
bool Ink(uint32_t letter) { return G<uint16_t>(letter + kSheet[0]) >= 16 * 16 || G<uint16_t>(letter + kSheet[0] + 2) >= 24 * 16; }

// a letter of the game's layer k where it belongs, or off the picture
void Put(uint32_t letter, uint32_t white, const int by[2], bool away) {
    for (const uint32_t c : kPlace) {
        G<int16_t>(letter + c) = int16_t(G<int16_t>(white + c) + by[0]);
        G<int16_t>(letter + c + 2) = int16_t(away ? kAway : G<int16_t>(white + c + 2) + by[1]);
    }
}
}  // namespace
}  // namespace dw3

// [[hook]] at 0x98E3D, a movie's subtitle line (ecx, this frame's list) about to be added to the frame's chain
void Dw3SubtitleOutline(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace dw3;
    const uint32_t line = ctx.ecx;
    if (!line || !MovieSubtitlesLatin() || R32(line) != 0x11000000) return;
    uint32_t tex0[2] = {};
    const uint32_t mem = SharpText() && Picture(tex0) ? Memory() : 0;
    if (!mem) {   // as the game has it, if it was switched off in the middle of a line
        for (uint32_t k = 0; k < 4; k++)
            for (uint32_t i = 0; i < kLetters; i++) {
                const uint32_t own = line + 0x10 + k * kLayer + i * kLetter;
                if (G<int16_t>(own + kPlace[0] + 2) == kAway) Put(own, line + kWhite + i * kLetter, kLayers[k], false);
            }
        return;
    }
    const uint32_t frame = R32(kBuffer) & 1, list = mem + frame * kFrame;
    uint32_t at = list + 0x10;
    for (uint32_t i = 0; i < kLetters; i++) {
        const uint32_t white = line + kWhite + i * kLetter, own = line + 0x10 + i * kLetter;
        if (!Ink(white)) continue;
        for (uint32_t k = 0; k < 4; k++) Put(own + k * kLayer, white, kLayers[k], true);
        if (!G<uint8_t>(own + kAlpha)) continue;
        // the game's black letter, its picture and its cell there ours, and a little larger
        const uint32_t u = G<uint16_t>(white + kSheet[0]), v = G<uint16_t>(white + kSheet[0] + 2);
        const uint32_t cu = u / (16 * 16), cv = v / (24 * 16), n = cv * 16 + cu;
        if (n >= kOutlineCells) continue;
        const uint32_t x = n % kOutlineAcross * kOutlineCellW, y = n / kOutlineAcross * kOutlineCellH;
        std::memcpy(::kernel::HostPtr(at), ::kernel::HostPtr(own), kLetter);
        const uint64_t region = 2 | 2 << 2 | uint64_t(x) << 4 | uint64_t(x + kOutlineCellW - 1) << 14 | uint64_t(y) << 24 | uint64_t(y + kOutlineCellH - 1) << 34;
        G<uint32_t>(at + kRegion) = uint32_t(region), G<uint32_t>(at + kRegion + 4) = uint32_t(region >> 32);
        G<uint32_t>(at + kPicture) = tex0[0], G<uint32_t>(at + kPicture + 4) = tex0[1];
        for (uint32_t c = 0; c < 4; c++) {
            const int dx = (c & 1 ? kEdge : -kEdge) * 16, dy = (c & 2 ? kEdge : -kEdge) * 16;
            G<uint16_t>(at + kSheet[c]) = uint16_t(G<uint16_t>(white + kSheet[c]) - cu * 256 + (x + kOutlineMargin) * 16 + dx);
            G<uint16_t>(at + kSheet[c] + 2) = uint16_t(G<uint16_t>(white + kSheet[c] + 2) - cv * 384 + (y + kOutlineMargin) * 16 + dy);
            G<int16_t>(at + kPlace[c]) = int16_t(G<int16_t>(white + kPlace[c]) + dx);
            G<int16_t>(at + kPlace[c] + 2) = int16_t(G<int16_t>(white + kPlace[c] + 2) + dy);
        }
        at += kLetter;
    }
    const uint32_t quads = (at - list - 0x10) / 16;
    if (!quads) return;
    const X86Context saved = ctx;
    CallGuest(ctx, kPacket, {list, quads});
    CallGuest(ctx, kSend, {kLists + frame * 32, list, quads + 1, 0, 0, 0});
    ctx = saved;
}
