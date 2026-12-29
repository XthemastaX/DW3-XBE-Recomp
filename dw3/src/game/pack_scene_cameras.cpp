// The generic event scenes' file (0x62440: 1319 + 0..3 by Subtitles [0x2469D0] and Vocals [0x2469CC]; its top list +4
// the scripts, +8 the camera tracks [0x3C0908], +0xC the second tracks [0x3C090C], every list's entries offsets from
// the list, made pointers in place by 0x62440 after the load) in the Japanese slot's packs (the Korean, Chinese (PS2)
// and Chinese (RE) packs' base.ovl / base_tab.bin, src/game/xl_mode.cpp): their 1319 and 1322 begin every camera
// track with a two-byte letter (88 70 / 88 63) where the Xbox's files have the one byte 0x51, so each track is a byte
// longer, its offset odd, and the scene camera (0x62BA0: 0x62140 reads the track at fixed places) read one byte off:
// eye and target both the scene's anchor, the view empty, an officer meeting or defeat only the sky and the subtitles
// (dw3_427.log, 4 Dec 2026: with Vocals on the Chinese (RE) dub, file 1322). Repaired as the file comes in, before the
// game makes its offsets pointers: each such track starts a byte later, its first byte the Xbox's 0x51, the track then
// byte for byte the stock file's.
#include <cstdint>

#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

// [[hook]] at 0x62496, after 0x32F50 loaded the scene file (eax its buffer, the offsets not yet pointers)
void Dw3PackSceneCameras(X86Context& ctx, uint8_t* base) {
    (void)base;
    using ::kernel::G;
    using ::kernel::R32;
    uint32_t f = ctx.eax;
    if (!f || R32(f) < 2) return;
    uint32_t list = f + R32(f + 8), n = R32(list), fixed = 0;
    if (n > 256) return;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t off = R32(list + 4 + i * 4), t = list + off;
        // a lead byte, its trail byte, the rest of the stock word (00 00 00), then the stock's second word 8
        if (G<uint8_t>(t) < 0x80 || G<uint8_t>(t + 2) || G<uint8_t>(t + 3) || G<uint8_t>(t + 4) || R32(t + 5) != 8)
            continue;
        ::kernel::W32(list + 4 + i * 4, off + 1);
        G<uint8_t>(t + 1) = 0x51;
        fixed++;
    }
    static uint32_t logged = 0;
    if (fixed && logged++ < 4)
        LOGI("pack scenes: %u of the scene file's %u camera tracks began with a two-byte letter; moved a byte on (the "
             "Xbox's 0x51)", fixed, n);
}
