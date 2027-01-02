// Whoever a person plays is heard like a player (X, 26 Dec 2026). A character shouts through 0x69590(unit, code): a player's
// own voice bank is kind 8 (15 the second player's), everybody else's the CPU's: 5 officers and troops without a voice of
// their own, 9 / 10 the famous officers. That is also what a person hears who plays an NPC with the CPU's voice (mods.cpp),
// or a bodyguard with a controller (guard_players.cpp).
//
// 0x19D40 gives a player's voice a set level: 6 dB down, 2 for the special attack and the Musou, 7 for all in stereo. A
// CPU's goes by its distance from the picture (0x18110): in a two player battle 20 dB down at best. A battle for one leaves
// it to DirectSound, from where the character stands: a bodyguard with a screen of its own is far from the one listener.
// And the CPU's voices share a few buffers (4 a famous bank, 8 the others'): with none free (0x177C0) a shout is left out.
//
// So for the length of such a shout: the player's level, or, in a battle for one, from where the player stands; and with no buffer
// free the CPU's oldest line is stopped for it. The CPU's own characters are as they were in a battle for one; in split screen
// they are as loud as there, as every sound is (SplitSoundLevel, battle_sound.cpp).
#include <cstdint>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool GuardSteered(uint32_t unit);   // guard_players.cpp: a controller plays it
void CpuVoiceShout(uint32_t unit);  // wo2_nuwa.cpp: the stock lines for a unit in the stock outfit, beside the CPU's in a costume
void CpuVoiceShoutEnd();
int32_t SplitSoundLevel(uint32_t kind, uint32_t sound, uint32_t pos);   // battle_sound.cpp
}

namespace {
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kSound = 0x274840, kStereo = kSound + 0x2570;
constexpr uint32_t kSlots = kSound + 0x2498, kSlotSize = 0x18;   // by bank: its buffers; +0 the buffer, +0xC, +0x10 its state (0 free)
constexpr uint32_t kBufferCount = 0x16D80, kStop = 0x17790;

bool g_speaks = false, g_strong = false;   // now, inside 0x69590
struct Line {
    uint32_t slot = 0, order = 0;
    bool played = false;
} g_lines[32];                             // who had the buffers of the CPU's voices last
uint32_t g_order = 0;
int g_logged = 0, g_freed = 0;

Line& LineOf(uint32_t slot) {
    Line* old = &g_lines[0];
    for (Line& l : g_lines) {
        if (l.slot == slot) return l;
        if (l.order < old->order) old = &l;
    }
    *old = {slot, 0, false};
    return *old;
}
}  // namespace

namespace dw3 {
bool PlayedVoice() { return g_speaks; }
bool PlayedLine(uint32_t slot) {
    for (const Line& l : g_lines)
        if (l.slot == slot) return l.played;
    return false;
}
}

// [[hook]] at 0x695DD, a shout's bank chosen (eax the kind, esi the unit, [ebp + 0xC] the code: 3 the special attack, 8 the
// Musou, 9 the True Musou, as 0x16FDD)
void Dw3PlayedVoice(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t kind = ctx.eax, code = R32(ctx.ebp + 0xC);
    g_speaks = (kind == 5 || kind == 9 || kind == 10) && (!G<uint8_t>(ctx.esi + 0x242) || dw3::GuardSteered(ctx.esi));
    g_strong = code == 3 || code == 8 || code == 9;
    if (kind == 9 || kind == 10) dw3::CpuVoiceShout(ctx.esi);
    if (g_speaks && g_logged < 8) {
        g_logged++;
        LOGI("played voice: %08X (kind %u, code %u) as loud as a player", ctx.esi, kind, code);
    }
}
// [[hook]] at 0x695EF, it is on its way
void Dw3PlayedVoiceEnd(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    g_speaks = false;
    dw3::CpuVoiceShoutEnd();
}

// [[hook]] at 0x19D85, the buffer for a sound (edi, 0 none free; ebp the bank, ebx the sound object)
void Dw3PlayedVoiceBuffer(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t bank = ctx.ebp;
    if (bank != 5 && bank != 9 && bank != 10) return;
    if (!ctx.edi && g_speaks) {
        const X86Context saved = ctx;
        ctx.ecx = ctx.ebx;
        const uint32_t n = ::kernel::CallGuest(ctx, kBufferCount, {bank}), first = R32(kSlots + bank * 4);
        uint32_t take = 0, order = ~0u;
        for (uint32_t i = 0; first && i < n && i < 16; i++) {
            const Line& l = LineOf(first + i * kSlotSize);
            if (!l.played && l.order < order) take = l.slot, order = l.order;
        }
        if (take) {   // as 0x18B4C stops one
            ::kernel::CallGuest(ctx, kStop, {R32(take), 0, 0, 0});
            W32(take + 0xC, 0xFFFFFFFFu), W32(take + 0x10, 0);
        }
        ctx = saved;
        ctx.edi = take;
        if (take && ++g_freed <= 6) LOGI("played voice: bank %u was full, a CPU's line stopped for it (%d)", bank, g_freed);
    }
    if (ctx.edi) {
        Line& l = LineOf(ctx.edi);
        l.order = ++g_order, l.played = g_speaks;
    }
}

// [[hook]] at 0x19E2C, where a positioned sound comes from (a battle for one): the player's place (on_true 0x19E70), as his steps
bool Dw3PlayedVoicePlace(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    return g_speaks && R32(0x5428DC);
}

// [[hook]] at 0x19F1D in split screen, how loud a sound is by its distance (eax, hundredths of a dB, -10000 too far; [esp + 0x2C]
// the sound, + 0x30 its kind, + 0x34 its place): a player's level (0x19F41), any other as in a battle for one
void Dw3PlayedVoiceLevel(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_speaks) {
        ctx.eax = uint32_t(R32(kStereo) ? -700 : g_strong ? -199 : -599);
        return;
    }
    const uint32_t kind = R32(ctx.esp + 0x30);
    if (int32_t(ctx.eax) <= -10000 || !kind || kind == 12) return;   // (menu sounds)
    const int32_t was = int32_t(ctx.eax), now = dw3::SplitSoundLevel(kind, R32(ctx.esp + 0x2C), R32(ctx.esp + 0x34));
    ctx.eax = uint32_t(now);
    static int logs[16] = {};
    if (logs[kind & 15]++ < 3)
        LOGI("split screen sound: kind %u at %.1f dB (the game's own %.1f)", kind, now / 100.0, was / 100.0);
}
