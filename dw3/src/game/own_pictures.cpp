// The port's own battle pictures (the combo display, the score screen's COMBO label, the Beast Harness star, the gauge
// lightning), kept outside the game's picture table.
//
// The game's converter (0xD8B50) puts a picture in a table of 192 (0x5A0D00: + 0 its size, + 8 how many, + 0x10 the
// entries) with its pixels in the contiguous heap (0x423858). With the table full or the heap short it makes none and
// tells nobody (0xECA70 returns 0, 0xD85C0 does not look), and a picture's place or palette id used again by another
// screen (the pause's pages) drops it. A sprite whose picture the look-up does not find is drawn all the same, without
// one (0xEB174 -> 0xEB20B): a white see-through rectangle. That is what the combo's grade was at times (the user 29 Dec
// 2026; and 4 Dec, after a pause).
//
// So these are made here, as the converter makes them (0xD91B0 the pixels: 8 bits, swizzled; 0xD9380 the colours), in
// contiguous memory of our own, once. The look-ups (0xEB9B0 a picture by its place, 0xEBA00 a palette by its) try 32
// slots before the table (+ 0x30 and + 0x230: place, entry, users, 16 bytes each), where the game puts the pictures it
// uploads itself. A slot with a user is never given to another picture (0xEBFC0 / 0xEC0C0), and the table's clean-ups
// (0xEBC70, 0xEBD60) do not touch the slots. The places are ones the game has no picture at: its render copies are at
// 1-32 (0xEC280), its pictures from 3520, its palettes from 15168.
#include "game/own_pictures.h"

#include <cstring>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"

namespace dw3 {
namespace {
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kTable = 0x5A0D00, kPictureSlots = kTable + 0x30, kPaletteSlots = kTable + 0x230;
constexpr uint32_t kSlots = 32, kSlotSize = 16;
constexpr uint32_t kPlace = 100, kPalettePlace = 100;   // + the picture's number
constexpr uint32_t kPaletteBytes = 1024, kHeaderBytes = 64;   // the texture's header, + 32 the palette's

struct Kept {
    uint32_t block = 0, block_size = 0;   // pixels, colours, headers
    uint32_t pixels = 0;                  // their size
    std::vector<uint8_t> made_of;         // the file it was made from
} g_kept[uint32_t(OwnPicture::Count)];

uint32_t Log2(uint32_t n) {   // the power of two that holds n, as 0xD8160 (1024 at most)
    uint32_t k = 0;
    while (k < 10 && (1u << k) < n) k++;
    return k;
}

// a pixel's place in a swizzled picture: x and y bits taken in turn, the longer side's rest on top
uint32_t Swizzled(uint32_t x, uint32_t y, uint32_t lw, uint32_t lh) {
    uint32_t at = 0, bit = 0;
    for (uint32_t k = 0; k < lw || k < lh; k++) {
        if (k < lw) at |= (x >> k & 1) << bit++;
        if (k < lh) at |= (y >> k & 1) << bit++;
    }
    return at;
}

// the entry in the slots: its own slot, else one nobody uses
bool Put(uint32_t slots, uint32_t place, uint32_t entry) {
    uint32_t free_slot = 0;
    for (uint32_t i = 0; i < kSlots; i++) {
        const uint32_t s = slots + i * kSlotSize;
        if (R32(s) == place) {
            W32(s + 4, entry), W32(s + 8, 1);
            return true;
        }
        if (!free_slot && !R32(s + 8)) free_slot = s;
    }
    if (!free_slot) return false;
    W32(free_slot, place), W32(free_slot + 4, entry), W32(free_slot + 8, 1);
    return true;
}
}  // namespace

bool KeepPicture(OwnPicture which, uint32_t index, const std::vector<uint8_t>& tim2, uint32_t tex0[2]) {
    const uint32_t n = uint32_t(which) + index;
    if (n >= uint32_t(OwnPicture::Count) || tim2.size() < 0x40 || std::memcmp(tim2.data(), "TIM2", 4) != 0) return false;
    // the file's header 16 bytes, the picture's: + 0 total, clut, image sizes (u32), + C its own size, + 12 the colours'
    // type (3: 32 bits), + 13 the pixels' (4: 4 bits), + 14 width, height; then the pixels, then the colours
    const uint8_t* h = tim2.data() + 16;
    uint32_t image = 0;
    uint16_t header = 0, w = 0, ht = 0;
    std::memcpy(&image, h + 8, 4);
    std::memcpy(&header, h + 0xC, 2), std::memcpy(&w, h + 0x14, 2), std::memcpy(&ht, h + 0x16, 2);
    const size_t at = 16 + (header & ~15u), colours = at + (image & ~15u);
    if (h[0x13] != 4 || (h[0x12] & 0x3F) != 3 || !w || !ht || w > 1024 || ht > 1024 || w & 1 ||
        at + size_t(w) * ht / 2 > colours || colours + 64 > tim2.size())
        return false;
    const uint32_t lw = Log2(w), lh = Log2(ht);

    Kept& k = g_kept[n];
    if (!k.block || k.made_of != tim2) {
        const uint32_t pixels = 1u << (lw + lh), size = pixels + kPaletteBytes + kHeaderBytes;
        if (size > k.block_size) {   // (an older, smaller block is left: a language's picture of another size)
            const uint32_t block = mem::AllocContiguous(size, 0, 0xFFFFFFFF, 0x1000);
            if (!block) return false;
            k.block = block, k.block_size = size;
        }
        k.pixels = pixels;
        k.made_of = tim2;
        uint8_t* out = static_cast<uint8_t*>(::kernel::HostPtr(k.block));
        std::memset(out, 0, k.block_size);
        for (uint32_t y = 0; y < ht; y++)
            for (uint32_t x = 0; x < w; x++) {
                const uint8_t two = tim2[at + (size_t(y) * w + x) / 2];
                out[Swizzled(x, y, lw, lh)] = x & 1 ? two >> 4 : two & 15;
            }
        for (uint32_t c = 0; c < 16; c++) {   // R G B A, the alpha 0-128
            const uint8_t* p = tim2.data() + colours + c * 4;
            const uint32_t argb = uint32_t(p[3] * 0x1FE0000u & 0xFF000000u) | uint32_t(p[0]) << 16 | uint32_t(p[1]) << 8 | p[2];
            std::memcpy(out + pixels + c * 4, &argb, 4);
        }
        const uint32_t tex = k.block + pixels + kPaletteBytes, pal = tex + 32;
        W32(tex, 0x40001), W32(tex + 4, k.block & 0x7FFFFFFF);
        W32(tex + 12, 0x10B29 | lw << 20 | lh << 24);   // D3DFMT_P8, one level
        W32(pal, 0x30001), W32(pal + 4, (k.block + pixels) & 0x7FFFFFFF);
        LOGI("own pictures: %u kept at %08X (%u x %u); the game's table holds %u of %u", n, k.block, w, ht,
             R32(kTable + 8), R32(kTable));
    }
    const uint32_t tex = k.block + k.pixels + kPaletteBytes;
    if (!Put(kPictureSlots, kPlace + n, tex) || !Put(kPaletteSlots, kPalettePlace + n, tex + 32)) return false;
    // the register as 0xD8B50 gives it (place, width in 64s, 4 bits, sizes, the palette's place), the palette loaded (2);
    // its sizes are the PS2's: as wide as high or twice as wide (0xD81B0), whichever holds the picture first
    uint32_t s = 2;
    while ((8u << (s + 1) / 2) < w || (8u << s / 2) < ht) s++;
    const uint32_t rw = 3 + (s + 1) / 2, rh = 3 + s / 2;
    tex0[0] = (kPlace + n) | uint32_t((w + 63) / 64) << 14 | 0x14u << 20 | rw << 26 | rh << 30;
    tex0[1] = rh >> 2 | 1u << 2 | (kPalettePlace + n) << 5 | 2u << 29;
    return true;
}

uint32_t PictureData(OwnPicture which) {
    const Kept& k = g_kept[uint32_t(which)];
    return k.block ? mem::VirtualFromPhysical(k.block & 0x7FFFFFFF) : 0;
}
}  // namespace dw3
