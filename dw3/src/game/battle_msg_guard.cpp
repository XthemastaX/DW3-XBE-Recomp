// Battle messages with no text: the message formatter 0xC6090 (buf, type, id, officer A, officer B) sprintf's the
// stage message bank's line id (pointers 0x587B78, filled by 0xC5C80 from the bank file whose count is the first
// dword of 0x587B70's buffer) for types 1 and 2 without checking the id. A stage event (type 1, queued from the
// stage's action table by 0xC6E60) naming a line past the bank's end hands sprintf a null format, an access violation.
// Here such a message is skipped (an empty line, logged once per id) instead.
#include <cstdint>

#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

void XlNoviceMessage(uint32_t lines, uint32_t id);   // src/game/xl_novice.cpp
namespace dw3 { void GuardChiBiMessage(uint32_t lines, uint32_t id); }   // src/game/guard_versus.cpp

namespace {
constexpr uint32_t kBank = 0x587B70, kLines = 0x587B78, kStage = 0x4117A5, kMode = 0x411928;
uint32_t g_logged[8];
int g_nlogged = 0;
}  // namespace

// [[hook]] at 0xC60A0, the formatter's type dispatch (ebp frame, esi pushed; on_true 0xC6277: return the type)
bool Dw3BattleMsgGuard(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t type = ctx.eax;
    if (type != 1 && type != 2) return false;
    uint32_t buf = ::kernel::R32(ctx.ebp + 8), id = ::kernel::R32(ctx.ebp + 0x10);
    uint32_t a = ::kernel::R32(ctx.ebp + 0x14), b = ::kernel::R32(ctx.ebp + 0x18);
    uint32_t bank = ::kernel::R32(kBank), count = bank ? ::kernel::R32(bank) : 0;
    uint32_t text = id < 0x1000 ? ::kernel::R32(kLines + 4 * id) : 0;
    if (id < count && text) {
        if (type == 1) XlNoviceMessage(kLines, id);   // Novice's "treasure chest"
        if (type == 1) dw3::GuardChiBiMessage(kLines, id);   // Chi Bi's "Defeat 20", for the four
        return false;
    }
    bool seen = false;
    for (int i = 0; i < g_nlogged; i++) seen |= g_logged[i] == id;
    if (!seen) {
        if (g_nlogged < 8) g_logged[g_nlogged++] = id;
        LOGW("battle message %u (type %u, officers 0x%X 0x%X) has no text: the bank has %u lines (stage %u, mode %u),"
             " skipped", id, type, a, b, count, ::kernel::G<uint8_t>(kStage), ::kernel::G<uint16_t>(kMode));
    }
    if (buf) ::kernel::G<uint8_t>(buf) = 0;
    return true;
}
