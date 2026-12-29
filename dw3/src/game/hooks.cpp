// Hooks for default.xbe (Dynasty Warriors 3, USA). A strong definition replaces the recompiled function at that
// address; __imp__sub_X calls the original.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <thread>

#include "xdk/hle.h"

// Skippable company logos. The boot plays its movies with Play(movie, skippable, 0) (0x98B10): the Koei (0x85931) and
// Omega Force (0x85953) logos pass skippable 0 on a fresh start, the opening passes 1; a skipped movie returns 1 and
// the boot then jumps past the rest. [[hook]]s: before each logo's call its skippable argument ([esp + 4]) becomes 1,
// and after it (the test of its result, 0x85939 and 0x8595B) the result becomes 0, so a press skips only that movie
// and the next one still plays.
void Dw3LogoSkippable(X86Context& ctx, uint8_t* base) {
    (void)base;
    ::kernel::W32(ctx.esp + 4, 1);
}
void Dw3LogoNextMovie(X86Context& ctx, uint8_t* base) {
    (void)base;
    ctx.eax = 0;
}

// Victory pose. A won battle's loop (0x71552) polls the music player (0x276DB8, its status at +0x38 read under its
// lock) once per frame and starts the victory pose (0x70EF0) on the frame the status's bit 0x8000, "reading the next
// chunk from the disc", goes from set to clear while bit 0 stays set: the victory jingle's first read is done. The
// music thread sets the bit, unlocks, reads (0x82AB0) and clears it (0x83240). On the console the read takes frames;
// from a PC disk it is over between two polls, so the pose never started. While the battle loop polls (it does only
// after a win) the music thread waits once, up to a few frames, for the next poll before clearing the bit; later reads
// go straight on, so the jingle streams as before.
namespace {
constexpr int64_t kPolling = 250;  // ms: a gap this long between polls ends the battle loop's polling
std::atomic<uint32_t> g_music_polls{0};
std::atomic<int64_t> g_music_poll_ms{-1000000};
std::atomic<bool> g_music_waited{false};  // this polling has had its wait
int64_t NowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}
}  // namespace

void Dw3MusicPoll(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    int64_t now = NowMs();
    if (now - g_music_poll_ms.exchange(now) > kPolling) g_music_waited.store(false);
    g_music_polls.fetch_add(1);
}

void Dw3MusicReadDone(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    constexpr int64_t kWait = 80;        // ms: longest wait for the next poll
    constexpr uint32_t kFirst = 0x9000;  // bytes the player reads per chunk: the first chunk of a track
    // only the victory jingle's first chunk: the stage music still streams while it fades out first, and a read of it
    // would start the pose a second before the jingle (esi: the player, +0x18 the bytes of its track read so far)
    if (::kernel::R32(ctx.esi + 0x18) > kFirst) return;
    int64_t start = NowMs();
    if (start - g_music_poll_ms.load() > kPolling || g_music_waited.exchange(true)) return;
    uint32_t seen = g_music_polls.load();
    while (g_music_polls.load() == seen && NowMs() - start < kWait)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
}
