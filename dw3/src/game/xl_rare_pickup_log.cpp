// Diagnostics for XL's rare items picked up at once (Guan Du, XL 65: the crate's E5 "picked up" 0.15 s after it
// spawned, no "Get Item" over the player, the player not at the box; dw3_204). Log only, nothing changed.
// [[hook]] at 0x797F0, an item's pickup (code [esp + 4] with the holder's flag << 16, unit [esp + 8]; return [esp]):
// for XL's rare codes 0xDD-0xEB, who called (0x7A252 = the players' pickup scan 0x7A1D0; 0x6B76A / 0x6B78F the
// near-death items; 0xDABC1.. the units' +0x250 items), the unit and its distance to each ground drop of that code
// (drops at 0x3F1EF0, 0x120 each, 20: +0x100 kind, +0x104 holder (0 = on the ground), +0x108 age, +0x10A life,
// +0x10C code, +0xF0 position), and the players' units (0x5428B8 + 0x60 p, + 0x24) and their distances.
#include <cmath>
#include <cstdint>

#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace {
float Dist(uint32_t a, uint32_t b) {   // two x, y, z float triples
    float dx = ::kernel::G<float>(a) - ::kernel::G<float>(b), dy = ::kernel::G<float>(a + 4) - ::kernel::G<float>(b + 4),
          dz = ::kernel::G<float>(a + 8) - ::kernel::G<float>(b + 8);
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}
}  // namespace

void Dw3XlRarePickupLog(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t arg = ::kernel::R32(ctx.esp + 4), code = arg & 0xFFFF;
    if (code < 0xDD || code > 0xEB) return;
    uint32_t caller = ::kernel::R32(ctx.esp), unit = ::kernel::R32(ctx.esp + 8);
    LOGI("rare pickup: code %02X (flag %u) by unit %08X, called from %08X%s", code, arg >> 16, unit, caller,
         caller == 0x7A252 ? " (the players' pickup scan)" : "");
    for (uint32_t p = 0; p < 2; p++) {
        uint32_t rec = 0x5428B8 + p * 0x60, u = ::kernel::R32(rec + 0x24), arg2 = ::kernel::R32(rec + 0x20);
        if (!u) continue;
        LOGI("rare pickup:   player %u unit %08X (+0x20 %08X)%s at (%.0f, %.0f, %.0f)", p + 1, u, arg2,
             (u == unit || arg2 == unit) ? " (the picker)" : "", ::kernel::G<float>(u + 0x160),
             ::kernel::G<float>(u + 0x164), ::kernel::G<float>(u + 0x168));
        for (uint32_t i = 0; i < 20; i++) {
            uint32_t d = 0x3F1EF0 + i * 0x120;
            if (::kernel::R32(d + 0x100) && ::kernel::G<uint16_t>(d + 0x10C) == code)
                LOGI("rare pickup:     %.0f from drop %u", Dist(u + 0x160, d + 0xF0), i);
        }
    }
    for (uint32_t i = 0; i < 20; i++) {
        uint32_t d = 0x3F1EF0 + i * 0x120;
        if (!::kernel::R32(d + 0x100) || ::kernel::G<uint16_t>(d + 0x10C) != code) continue;
        LOGI("rare pickup:   drop %u at (%.0f, %.0f, %.0f) holder %08X age %d life %d glow %u", i,
             ::kernel::G<float>(d + 0xF0), ::kernel::G<float>(d + 0xF4), ::kernel::G<float>(d + 0xF8),
             ::kernel::R32(d + 0x104), ::kernel::G<int16_t>(d + 0x108), ::kernel::G<int16_t>(d + 0x10A),
             ::kernel::G<uint8_t>(d + 0x10E));
    }
}

// Voice clips played (0x17E20(clip): the action queue's voices at 0xC717B, esi = the queue entry; the scene scripts'
// at 0x5FF5B / 0x60F74), logged in XTREME with the caller and, for the queue, the action (type +0x14, params +0..+0xC)
// and the dialogue / event bases of the map: to find which action plays a wrong clip (Chang Ban XL 69: Zhang He's
// "no glory" line heard as his death quote). Capped at 600 lines.
namespace dw3 {
bool XlXtreme();   // src/game/xl_mode.cpp
}
void Dw3XlVoiceLog(X86Context& ctx, uint8_t* base) {
    (void)base;
    static int lines = 0;
    if (!dw3::XlXtreme() || lines >= 600) return;
    uint32_t caller = ::kernel::R32(ctx.esp), clip = ::kernel::R32(ctx.esp + 4);
    if (clip == ::kernel::R32(0x2184F4)) return;   // the same clip again: not played
    lines++;
    uint32_t map = ::kernel::G<uint8_t>(0x4117A5);
    if (caller == 0xC7180) {
        uint32_t a = ctx.esi;   // the queue's head entry, except on the officer-line path (0xC7089: esi = officer)
        if (a < 0x587100 || a >= 0x587700) a = 0x587100;
        LOGI("voice: clip %u from action %u (%u, %u, %u, %u), map %u (event base %d, dialogue base %d)", clip,
             ::kernel::R32(a + 0x14), ::kernel::R32(a), ::kernel::R32(a + 4), ::kernel::R32(a + 8),
             ::kernel::R32(a + 0xC), map, ::kernel::G<int16_t>(0x1F39D8 + 2 * map),
             ::kernel::G<int16_t>(0x1F3C0C + 2 * map));
    } else {
        LOGI("voice: clip %u from %08X (a scene script), map %u", clip, caller, map);
    }
}
