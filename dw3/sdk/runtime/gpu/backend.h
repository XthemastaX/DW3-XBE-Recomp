#pragma once
#include <atomic>
#include <cstdint>
#include <memory>

#include "gpu/state.h"

namespace gpu {

// D3DCLEAR flags as the XDK defines them
enum : uint32_t {
    kClearTarget = 0xF0,  // ARGB channels
    kClearZ = 0x01,
    kClearStencil = 0x02,
};

// one of several draws that share all their state
struct DrawPart {
    uint32_t start = 0, count = 0;
    const uint8_t* indices = nullptr;
};

class Backend {
public:
    virtual ~Backend() = default;
    // the title's back buffer size, the output window may differ
    virtual bool Init(uint32_t width, uint32_t height) = 0;
    // rects: count D3DRECTs (4 x int32), null for the whole viewport
    virtual void Clear(const State& s, uint32_t count, const uint8_t* rects, uint32_t flags, uint32_t color, float z,
                       uint32_t stencil) = 0;
    // indices: the title's 16 bit indices, null for non indexed draws, then start is the first vertex
    virtual void Draw(const State& s, uint32_t prim, uint32_t start, uint32_t count, const uint8_t* indices) = 0;
    // draws in a row with nothing changed between them, all indexed or none: the same picture as Draw for each
    virtual void DrawParts(const State& s, uint32_t prim, const DrawPart* parts, uint32_t n) {
        for (uint32_t i = 0; i < n; i++) Draw(s, prim, parts[i].start, parts[i].count, parts[i].indices);
    }
    virtual void Copy(const Surface& src, const Surface& dst, uint32_t count, uint32_t src_rects_va,
                      uint32_t dst_points_va) = 0;
    virtual void Present(const Surface& front) = 0;
    // a frame the title drew nothing of: what is on the window stays, the title waits as Present makes it wait
    virtual void SkipPresent() {}
    // high refresh rate: the frame about to be presented can be shown extra more times, blended from the last (0: once)
    virtual void SmoothFrame(double /*pictures a frame*/, bool /*still*/) {}   // still: a cut or no world, the frame as it is each time
    // the CPU is about to touch this resource's memory: write GPU results back first
    virtual void Sync(uint32_t data_va, uint32_t size) = 0;
    // a lock that does not wait for the GPU (NOOVERWRITE): a result a frame or two old is what the console gives too
    virtual void SyncLate(uint32_t data_va) = 0;
    // SyncLate in two for the render thread: DeliverLate (any thread) writes the newest finished copy to guest memory,
    // false when there is none recent; RecordLate (in order with the draws) starts a copy for a later lock
    virtual bool DeliverLate(uint32_t) { return false; }
    virtual void RecordLate(uint32_t) {}
    virtual void Flush() = 0;
    virtual void SetGamma(const uint8_t* ramp /*3 x 256*/) = 0;
    // visibility tests: draws count passing pixels while simple[kMCountEnable / 4] is set, ClearReport zeroes the
    // count, GetReport writes it to a 16 byte report once the GPU is past those draws; without them it stays pending
    virtual void ClearReport() {}
    virtual void GetReport(uint32_t /*report*/) {}

    // the XDK's fences and busy checks against the render thread; a backend that draws at once is never behind
    virtual uint32_t Fence() { return ++fence_; }
    virtual bool FencePending(uint32_t) { return false; }
    virtual void WaitFence(uint32_t) {}
    virtual bool Busy(uint32_t /*resource*/) { return false; }
    virtual void WaitResource(uint32_t /*resource*/) {}
    // until the GPU has drawn present number n, counted from 0; any thread
    virtual void WaitGpuFrame(uint64_t /*n*/) {}

private:
    uint32_t fence_ = 0;
};

std::unique_ptr<Backend> CreateBackend();
// the same backend driven from a thread of its own: calls return once recorded
std::unique_ptr<Backend> CreateThreadedBackend(std::unique_ptr<Backend> inner);

// perf diagnostic: the title's thread recording for the render thread, and waiting on it
inline std::atomic<uint64_t> g_perf_capture_ns{0}, g_perf_wait_ns{0}, g_perf_waits{0};
inline std::atomic<uint64_t> g_perf_wait_kind_ns[6];  // read-back, resource, fence, flush, copy, next frame
inline std::atomic<uint64_t> g_perf_sync_late{0}, g_perf_sync_block{0};  // read-backs the title waited for, by cause
inline std::atomic<uint64_t> g_perf_pace_ns{0};  // the title sleeping to the frame rate cap (app::Pace)
inline std::atomic<uint64_t> g_perf_render_idle_ns{0};  // the render thread waiting for the title's commands

// draws in a row with the same state reach the backend as one DrawParts, set up once: a title that draws its models as
// many short strips has three in four of them. For titles that ask for it (set before the first draw)
inline bool g_join_draws = false;
// a title's choice, set before the first draw: compiled shaders are kept in shaders.cache beside the exe, so that each
// is compiled once and not in every session (25 ms and more, on the frame that first draws with it)
inline bool g_keep_shaders = false;

// a high refresh rate: pictures drawn between the title's own frames, blended from the last one's camera and models.
// g_smooth 0 off, 1 the camera only, 2 the models too; g_smooth_ready: the title may use it (set before the window
// opens: its vertex shaders then carry the blending; for titles whose camera is c10..c13 and bones c30..c45)
inline bool g_smooth_ready = false;
inline std::atomic<int> g_smooth{0};
inline std::atomic<uint32_t> g_smooth_hz{0};    // the screen's refresh rate (app::Pace)
inline std::atomic<uint64_t> g_smooth_find_ns{0}, g_smooth_join_ns{0};
inline std::atomic<uint64_t> g_shown{0};        // pictures given to the screen so far, those between included

// F3: save the next frame, every draw and target, under diag::CaptureDir
inline std::atomic<bool> g_capture{false};

}  // namespace gpu
