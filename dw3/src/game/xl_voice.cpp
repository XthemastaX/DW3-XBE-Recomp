// Cutscene voices in XL stages (XL mode on). The voice player (object 0x274840, its buffer at +0x2508) has one buffer
// and one data area: a request (0x17E20) makes its state machine (0x19B90) read the next line over the data area
// (case 3, 0x19BE1) and set it as the buffer's data (case 5, 0x19CC8); the cutscene then plays it with
// PlayEx(FROMSTART) at its time (0x188ED). XL's event scripts, timed for the PS2's voice streaming, ask for the next
// line while the last still plays, so the last was cut short when the next was read over it (Zhu Rong's "Hey Meng!"
// in Wu Territory's opening). Here the read waits until the line playing has run its length; the cutscene's PlayEx
// waits for the line to be ready, so it starts once the last ends. A stop (StopEx) ends the wait at once.
#include <chrono>
#include <cstdint>

#include "common/settings_ui.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"
namespace dw3 {
bool XlXtreme();   // src/game/xl_mode.cpp: XL content on and XTREME (XL's stages)
}

namespace {

constexpr uint32_t kVoiceBuffer = 0x274840 + 0x2508;  // the voice player's DirectSound buffer
constexpr uint32_t kPlayBytes = 0x276F78;            // the line's sound bytes (after its 0x30 byte header)

using Clock = std::chrono::steady_clock;
Clock::time_point g_until{};  // when the line playing ends

bool VoiceCall(const X86Context& ctx) {
    return ::kernel::R32(ctx.esp) == ::kernel::R32(kVoiceBuffer);
}

}  // namespace

// [[hook]] at 0x188ED (and 0x17784, 0x191CE), before a buffer's PlayEx ([esp] = the buffer): the voice line starts; Xbox ADPCM, 22050 Hz,
// 64 samples in 36 bytes
void Dw3XlVoicePlay(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!VoiceCall(ctx)) return;
    double ms = double(::kernel::R32(kPlayBytes)) / 36.0 * 64.0 / 22.05;
    g_until = Clock::now() + std::chrono::milliseconds(int64_t(ms));
}

// [[hook]] before a buffer's StopEx ([esp] = the buffer: 0x177A4, 0x18C1E, 0x18C94, 0x18CE4, 0x19189, 0x19255,
// 0x1938E): the voice line stopped
void Dw3XlVoiceStop(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (VoiceCall(ctx)) g_until = {};
}

// [[hook]] at 0x19BE1, the voice player's read of the next line (on_true 0x19BD0: not yet, the state stays): waits
// while the line playing has time left
bool Dw3XlVoiceWait(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    return dw3::XlXtreme() && Clock::now() < g_until;
}
