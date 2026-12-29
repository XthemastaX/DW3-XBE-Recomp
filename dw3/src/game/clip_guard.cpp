// The battle load's linking of an action table's rows to their motion clips (0x44330: per row its clip's number +4 in a
// motion bank {count, sizes[count], clips}, the clip found by adding up the sizes before it).
// A battle can load an officer's model, with its own action table, without the motion bank of its unit type (the type isn't
// in the type list 0x3748D8; 0x45210 then answers the first entry), so the rows are linked into another type's bank. Every
// stock table's numbers fit every stock bank (186 clips); a costume pack's longer table (Hu Tao's moves: up to clip 210)
// runs past the bank's sizes there, adds up clip data and crashes. Such a row gets clip 0 instead: nobody plays it.
#include <cstdint>

#include "core/log.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

// [[hook]] at 0x443C1 (before the sizes are added up): edi the clip's number, edx the bank's sizes (its count before them)
void Dw3ClipGuard(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t count = ::kernel::R32(ctx.edx - 4);
    if (int32_t(ctx.edi) <= 0 || ctx.edi < count) return;
    static int told = 0;
    if (told++ < 8)
        LOGW("clip guard: an action row's clip %u is not in its motion bank at %08X (%u clips): clip 0", ctx.edi, ctx.edx - 4, count);
    ctx.edi = 0;
}
