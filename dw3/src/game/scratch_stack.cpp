// The engine's scratch stack (0x109840 module): 0x1098F0(size) pushes a block and returns it, 0x109920() pops the last
// one, on one global stack (top 0x5A5A9C, depth 0x5A5AA0, at least 48 KB from 0x109840) with no lock. The console's one
// CPU ran one thread at a time; here the game's threads run on several cores at once, and after the attract demo the
// main thread and the opening scene's worker (started at 0x1067F0) could push and pop at the same moment, tangle the
// stack and both crash. The first thread to use it (the main thread) keeps the game's stack; any other thread gets a
// private one of its own, with the same push and pop.
#include <atomic>
#include <cstdint>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace {

constexpr uint32_t kPrivateSize = 1u << 20;  // per other thread; the game's own is 48 KB or what it asks

std::atomic<void*> g_owner{nullptr};  // the thread on the game's stack

struct Private {
    uint32_t top = 0, depth = 0;
};
thread_local Private t_stack;

// true: this call is another thread's, on its private stack
bool Other() {
    void* me = ::kernel::Current();
    void* expected = nullptr;
    if (g_owner.compare_exchange_strong(expected, me)) return false;
    if (expected == me) return false;
    if (!t_stack.top) {
        t_stack.top = (mem::AllocSystem(kPrivateSize, 16) + 15u) & ~15u;
        LOGI("scratch stack: a private one for another thread at %08X", t_stack.top);
    }
    return t_stack.top != 0;
}

}  // namespace

// [[hook]] at 0x1098F0, the scratch push (size at [esp + 4], returns the block): another thread's runs on its own stack
// (on_true "ret")
bool Dw3ScratchPush(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Other()) return false;
    uint32_t size = ::kernel::R32(ctx.esp + 4);
    uint32_t block = t_stack.top;
    uint32_t next = block + (((size + 0x13u) >> 4) << 4) + 0x10u;
    ::kernel::W32(next - 4, block);  // the link back, as the game's push keeps it
    t_stack.top = next;
    t_stack.depth++;
    ctx.eax = block;
    return true;
}

// [[hook]] at 0x109920, the scratch pop (returns the top it leaves): the same for another thread
bool Dw3ScratchPop(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Other()) return false;
    uint32_t top = t_stack.top;
    t_stack.top = ::kernel::R32(top - 4);
    t_stack.depth--;
    ctx.eax = top;
    return true;
}
