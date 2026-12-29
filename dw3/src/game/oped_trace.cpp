// Endings (and the other "Opening Edit" engine runs) traced: on PC a Musou ending, and an ending started from Options >
// Gallery > Endings, returns at once (the officers' celebration with -CIRCUIT- never shows). Every exit the engine has
// is logged here so the next run names the one taken.
//
// The engine: 0xA16C0 (Musou, after the staff roll 0xC21E0) and 0xA1AB0 (Gallery) take 16 MB from the main heap and
// 13 MB from the second heap (0x423858), set up the ending (0x91D80 / 0x91EA0) and run 0xF4EE0. Its loop (0xF4C30)
// opens D:\MEDIA\oped.bns (0x108670), makes scene 0 at once and each next one on a worker thread (0x1067F0, the scene's
// init, vtable[0]) while the current one runs (vtable[1]). It stops when: a set-up step fails (0xF4C76 / 0xF4C9B /
// 0xF4CB0 / 0xF4CC5), scene 0 cannot be made (0xF4D12), the worker flag "a scene's init failed" (0x5A5318, read by
// 0x1068B0 at 0xF4D22) is set, a scene's run returns 0 (0xF4DB8), or the skip button callback (0x9AF10, A / Start)
// fires in the frame function (0x106060 sets 0x5A5300 / 0x5A5304).
//
// Cause found (dw3_087.log, scene 10's init crashed copying into a null block): the 13 MB block is the engine's
// write-combined memory (0x158540: MmAllocateContiguousMemoryEx with PAGE_READWRITE | PAGE_WRITECOMBINE). Its copy
// step (0xF7A50) registers a resource that is already there in place when MmQueryAddressProtect says write-combined,
// and the runtime answered PAGE_READWRITE for everything, so each such resource was copied a second time into the same
// 6.5 MB half and the last ending scene ran out. Fixed in the runtime (kernel/xboxkrnl.cpp keeps each contiguous
// block's protection).
//
// 0x5A5318 is cleared only by a worker as it starts, and checked before this run's first worker: a failure left from an
// earlier run ends every later one at once. It is cleared at the engine's start (0xF4EE0), and logged when it was set.
#include <atomic>
#include <cstdint>

#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

void HeapGuardDump(const char* why);   // src/game/heap_guard.cpp

namespace {

constexpr uint32_t kInitFailed = 0x5A5318, kSceneIndex = 0x5A4768;
std::atomic<bool> g_skip_logged{false};

}  // namespace

// [[hook]] at 0xF4EE0, the engine's entry: a stale "a scene's init failed" goes
void Dw3OpEdStart(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_skip_logged = false;
    uint32_t stale = ::kernel::R32(kInitFailed);
    uint32_t from = ::kernel::R32(ctx.esp);  // the caller's return address names the run
    const char* what = from == 0xA175C   ? "Musou ending (0xA16C0)"
                       : from == 0xA1B48 ? "Gallery ending (0xA1AB0)"
                       : from == 0xA1293 ? "opening, edit version (0xA1200 run)"
                       : from == 0xA14F9 || from == 0xA152C ? "opening (0xA14C0: Options' Opening or the attract demo)"
                                                             : "other";
    LOGI("oped: start: %s, from %08X, play list %u%s", what, from, ::kernel::R32(ctx.esp + 0x18),
         stale ? ", a failed init left from before cleared" : "");
    ::kernel::W32(kInitFailed, 0);
}

// [[hook]] at 0xA16D2 / 0xA1AC5 (edi: the 16 MB block) and 0xA16F4 / 0xA1AE8 (esi: the 13 MB block)
void Dw3OpEdMain(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!ctx.edi) LOGW("oped: 16 MB from the main heap failed, the ending is skipped");
}
void Dw3OpEdSecond(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!ctx.esi) {
        LOGW("oped: 13 MB from the second heap (0x423858) failed, the ending is skipped");
        HeapGuardDump("oped");
    }
}

// [[hook]] at 0xA175C / 0xA1B48: the engine's result (eax)
void Dw3OpEdResult(X86Context& ctx, uint8_t* base) {
    (void)base;
    LOGI("oped: over, result %d, last scene %u", int32_t(ctx.eax), ::kernel::R32(kSceneIndex));
}

// [[hook]] at 0xF4C76, 0xF4C9B, 0xF4CB0, 0xF4CC5: a set-up step's result (eax, 0 failed)
void Dw3OpEdSetupFile(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!ctx.eax) LOGW("oped: set-up failed: oped.bns or its read list (0x108670)");
}
void Dw3OpEdSetupEngine(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!ctx.eax) LOGW("oped: set-up failed: the engine (0x106230)");
}
void Dw3OpEdSetupViews(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!ctx.eax) LOGW("oped: set-up failed: its views (0x109760)");
}
void Dw3OpEdSetupBuffer(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!ctx.eax) LOGW("oped: set-up failed: its 128 KB buffer (0x1068C0)");
}

// [[hook]] at 0xF4D12: scene 0 (ebp, 0: its init failed)
void Dw3OpEdFirst(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!ctx.ebp) LOGW("oped: scene 0's init failed");
}

// [[hook]] at 0xF4D27: the workers' "a scene's init failed" (eax)
void Dw3OpEdInitFlag(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.eax) LOGW("oped: a scene's init failed on the worker, the run ends before scene %u", ::kernel::R32(kSceneIndex));
}

// [[hook]] at 0x106852, the worker: the scene's init (object in edi, vtable at [edi]) returned 0
void Dw3OpEdWorkerFail(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t vt = ::kernel::R32(ctx.edi);
    LOGW("oped: worker: init %08X (scene object %08X, vtable %08X) returned 0", ::kernel::R32(vt), ctx.edi, vt);
}

// [[hook]] at 0xF4DB8: the scene's run result (eax, 0 ends the run)
void Dw3OpEdRun(X86Context& ctx, uint8_t* base) {
    (void)base;
    LOGI("oped: scene %u ran, result %u", ::kernel::R32(kSceneIndex), ctx.eax);
}

// [[hook]] at 0x106092 / 0x10609A: the skip callback answered (A / Start, or a pad plugged in on the attract demo)
void Dw3OpEdSkip(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    if (!g_skip_logged.exchange(true)) LOGI("oped: skip asked (A / Start pressed) in scene %u", ::kernel::R32(kSceneIndex));
}
