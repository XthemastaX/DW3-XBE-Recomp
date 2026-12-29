// The Direct3D 12 backend on a thread of its own. The title's render thread records each call with what the console
// takes at call time (state changes, resource headers, indices, rects) and goes on; vertex, texture and surface memory
// are read when the draw runs, as the console's GPU reads them after the call returns. The XDK's fences, busy checks
// and locks wait for that.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <smmintrin.h>

#include <algorithm>
#include <bit>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "core/diag.h"
#include "core/log.h"
#include "gpu/backend.h"
#include "gpu/simple_dirty.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"

namespace gpu {

namespace {

// commands handed over at once, so the render thread keeps close behind and a wait is short
constexpr uint32_t kBatchCommands = 64;

// resource headers the render thread reads: common, data, lock, format, size
constexpr uint32_t kHeaderBytes = 20, kHeaderSlot = 32;
constexpr uint32_t kHeaderRing = 1u << 20;  // guest memory for header copies; a copy is renewed after half a ring

enum class WaitFor : uint8_t { ReadBack, Resource, Fence, Flush, Copy, Frame, Count };

enum class Op : uint8_t { State, Draw, Clear, Copy, Present, Sync, RecordLate, Flush, Gamma, ClearReport, GetReport };

struct Cmd {
    Op op;
    uint32_t a = 0, b = 0, c = 0, d = 0;
    float f = 0;
    uint32_t data = 0, size = 0;  // bytes in Batch::bytes
    int32_t vs = -1, ps = -1;     // index in Batch::vs / ps: the shader changed
    Surface s1, s2;
    uint32_t more = 0, parts = 0;  // a Draw followed by others with its state: their place in Batch::parts
};

// a draw after a Cmd's own, start and count, its indices in Batch::bytes
struct PartAt {
    uint32_t start, count, data;
};

struct Batch {
    uint64_t id = 0;
    std::vector<Cmd> cmds;
    std::vector<uint8_t> bytes;
    std::vector<PartAt> parts;
    std::vector<std::shared_ptr<VertexShader>> vs;
    std::vector<std::shared_ptr<PixelShader>> ps;
};

// the plain data in State, around its shader pointers and the resource headers (sent as copies); of the transforms only
// view, projection, texture and world are drawn with
struct Range {
    size_t off, len;
};
size_t At(const State& s, const void* p) { return size_t(static_cast<const uint8_t*>(p) - reinterpret_cast<const uint8_t*>(&s)); }
std::vector<Range> StateRanges() {
    static const State s;
    return {
        {At(s, &s.rs), At(s, &s.textures) - At(s, &s.rs)},  // simple goes by SendSimple
        {At(s, &s.index_buffer), At(s, &s.vs) - At(s, &s.index_buffer)},
        {At(s, &s.psc), At(s, &s.rt) - At(s, &s.psc)},  // vsc goes by SendVsc
        {At(s, &s.scissor_count), At(s, &s.transforms) - At(s, &s.scissor_count)},
        {At(s, &s.transforms[2]), 2 * sizeof(s.transforms[0])},
        {At(s, &s.transforms[16]), 4 * sizeof(s.transforms[0])},
        {At(s, &s.transforms[256]), sizeof(s.transforms[0])},
        {At(s, &s.material), sizeof(State) - At(s, &s.material)},
    };
}

// equal bytes, 16 at a time: most of the state is compared on every draw
bool Same(const uint8_t* a, const uint8_t* b, size_t n) {
    size_t i = 0;
    __m128i diff = _mm_setzero_si128();
    for (; i + 16 <= n; i += 16)
        diff = _mm_or_si128(diff, _mm_xor_si128(_mm_loadu_si128(reinterpret_cast<const __m128i*>(a + i)),
                                                _mm_loadu_si128(reinterpret_cast<const __m128i*>(b + i))));
    if (!_mm_testz_si128(diff, diff)) return false;
    return i == n || !std::memcmp(a + i, b + i, n - i);
}

using Clock = std::chrono::steady_clock;
uint64_t Ns(Clock::time_point t) { return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - t).count()); }

// High refresh rate: pictures between the title's own frames (120 Hz: one). Here each draw is matched with the last
// frame's; the GPU then blends from that one's registers (D3D12Backend::PresentSmooth). DW3's models all carry the
// camera in vertex registers c10..c13 and up to four bones' matrices in c30..c45 (three rows, then 0 0 0 1); what is
// drawn straight in screen space (HUD, names, life bars, some effects) stays with its frame.
//   models: the draw in the last frame of the same vertices, shader and texture; of several (the same soldier model) the
//   one whose first vertex was nearest. None, or a bone that took that vertex too far: as this frame has it.
//   camera: this frame's 1st, 2nd... with the last frame's 1st, 2nd... A cut (turned or moved too far): the whole frame
//   shown once as it is.
class Smoother {
public:
    static constexpr size_t kCam = 96 + 10, kBones = 96 + 30, kBoneRegs = 16, kView = 2;
    using Vec = std::array<float, 4>;

    bool cut() const { return cut_; }
    bool world() const { return !now_.cams.empty(); }

    static bool World(const State& s) {
        if (!(s.vs_handle & 1) || !s.vs) return false;
        const auto& w = s.vsc[kCam + 3];
        return w[0] || w[1] || w[2];
    }

    // sets s.smooth_prev; true when it differs from the last draw's
    // n draws of the same state: any of them found in the last frame places them all (which draws come together changes
    // from frame to frame)
    bool Draw(State& s, uint32_t prim, const DrawPart* parts, uint32_t n, int mode) {
        const size_t c = Camera(s);
        Item it;
        it.bones = Bones(s);
        std::memcpy(&it.m, &s.vsc[kBones], sizeof(it.m));
        const uint64_t place = Mix(1469598103934665603ull, it.m.data(), size_t(it.bones) * 64);
        uint32_t match = kNone;
        bool away = false;
        for (uint32_t i = 0; i < n; i++) {
            const auto* indices = reinterpret_cast<const uint16_t*>(parts[i].indices);
            Part p;
            p.key = Key(s, prim, parts[i].start, parts[i].count, indices);
            p.item = uint32_t(now_.items.size());
            FirstVertex(s, parts[i].start, indices, p.v);
            Seen* seen = Once(Mix(place ^ p.key, p.v.data(), 12));   // null: the table is full, as if it were the first
            if (match == kNone) {
                if (!seen || !seen->searched) {
                    bool gone = false;
                    const uint32_t found = Find(it, p, gone);
                    if (seen) seen->match = found, seen->away = gone, seen->searched = true;
                    match = found, away |= gone;
                } else {
                    match = seen->match, away |= seen->away;
                }
            }
            if (!seen || !seen->listed) now_.parts.push_back(p);
            if (seen) seen->listed = true;
        }
        (match != kNone ? matched_ : away ? far_ : new_)++;
        now_.items.push_back(it);
        std::array<Vec, 4 + kBoneRegs> prev;
        std::memcpy(&prev[0], c < last_.cams.size() ? last_.cams[c].data() : &s.vsc[kCam], 4 * 16);
        std::memcpy(&prev[4], mode >= 2 && match != kNone ? last_.items[match].m.data() : &s.vsc[kBones], kBoneRegs * 16);
        const bool other = std::memcmp(&prev, &prev_, sizeof(prev)) != 0;
        if (other) prev_ = prev;
        s.smooth_prev = reinterpret_cast<const float(*)[4]>(prev_.data());
        return other;
    }

    // a fixed function draw among the world's: the last frame's view
    void DrawFixed(State& s) {
        if (now_.cams.empty()) return;
        const auto& v = s.transforms[kView];
        size_t i = 0;
        while (i < now_.views.size() && now_.views[i] != v) i++;
        if (i == now_.views.size()) now_.views.push_back(v);
        if (i >= last_.views.size()) return;
        for (size_t k = 0; k < 11; k++)
            if (std::abs(last_.views[i][k] - v[k]) > 0.35f) return;
        s.smooth_view = last_.views[i].data();
    }

    void EndFrame() {
        if (++frames_ % 3600 == 0) {
            LOGI("smooth: last frame %zu world draws; in 3600 frames %llu matched, %llu new, %llu too far, %u cuts", now_.items.size(),
                 (unsigned long long)matched_, (unsigned long long)new_, (unsigned long long)far_, cuts_);
            matched_ = new_ = far_ = 0;
            cuts_ = 0;
        }
        if (used_ * 2 > seen_.size()) seen_.assign(seen_.size() * 2, Seen{});
        used_ = 0;
        std::swap(last_, now_);
        now_.items.clear();
        now_.parts.clear();
        now_.cams.clear();
        now_.views.clear();
        cut_ = false;
        size_t want = std::bit_ceil(std::max<size_t>(last_.parts.size() * 2, 1024));
        heads_.assign(want, kNone);
        for (size_t i = last_.parts.size(); i-- > 0;) {
            uint32_t& h = heads_[last_.parts[i].key & (want - 1)];
            last_.parts[i].next = h;
            h = uint32_t(i);
        }
    }

    void Forget() {
        now_ = Frame{};
        last_ = Frame{};
        heads_.assign(1024, kNone);
        seen_.assign(seen_.size(), Seen{});
        cut_ = false;
    }

private:
    static constexpr uint32_t kNone = ~0u;
    static constexpr float kAlone = 160.0f;    // the furthest a part moves in a frame: a weapon's end
    static constexpr float kCrowd = 45.0f;     // the same where another of its kind could be meant
    static constexpr float kCutMove = 400.0f, kCutTurn = 0.94f;  // the camera: 20 degrees in a frame

    struct Item {   // the matrices of draws that share their state
        int bones = 1;
        std::array<Vec, kBoneRegs> m;
    };
    struct Part {   // each of those draws
        uint64_t key = 0;
        uint32_t next = kNone, item = 0;
        std::array<float, 3> v{};   // its first vertex
    };
    // a part at a place, the same in every player's view: looked for and listed once a frame. Several screens of a crowd
    // of the same soldier would otherwise hold each of them against each, once more for every pair of screens
    struct Seen {
        uint64_t id = 0, frame = ~0ull;
        uint32_t match = kNone;
        bool away = false, searched = false, listed = false;
    };
    using Mat = std::array<Vec, 4>;
    struct Frame {
        std::vector<Item> items;
        std::vector<Part> parts;
        std::vector<Mat> cams;
        std::vector<std::array<float, 16>> views;
    };

    // where bone b puts the vertex v
    static std::array<float, 3> At(const Item& it, size_t b, const std::array<float, 3>& v) {
        std::array<float, 3> out;
        for (size_t r = 0; r < 3; r++) {
            const Vec& m = it.m[b * 4 + r];
            out[r] = m[0] * v[0] + m[1] * v[1] + m[2] * v[2] + m[3];
        }
        return out;
    }

    static void FirstVertex(const State& s, uint32_t start, const uint16_t* indices, std::array<float, 3>& v) {
        const auto& in = s.vs->inputs[0];
        if (in.stream < 0 || in.stream > 15 || in.type != 0x32) return;
        const auto& st = s.streams[size_t(in.stream)];
        if (!st.vb) return;
        const uint32_t n = indices ? indices[0] + s.base_vertex : start;
        const uint32_t at = mem::VirtualFromPhysical(kernel::R32(st.vb + 4)) + n * st.stride + in.offset;
        std::memcpy(v.data(), kernel::HostPtr(at), 12);
        for (float& f : v)
            if (!std::isfinite(f) || std::abs(f) > 1e6f) v = {};
    }

    // bones the shader reads: the highest register of c30..c45 any instruction names
    int Bones(const State& s) {
        int& n = bones_[s.vs->program.data()];
        if (!n) {
            n = 1;
            const auto& p = s.vs->program;
            for (size_t i = 0; i + 4 <= p.size(); i += 4) {
                const uint32_t c = (p[i + 1] >> 13) & 0xFF;
                if (c >= kBones && c < kBones + kBoneRegs) n = std::max(n, int((c - kBones) / 4) + 1);
            }
        }
        return n;
    }

    static uint64_t Key(const State& s, uint32_t prim, uint32_t start, uint32_t count, const uint16_t* indices) {
        uint64_t h = 1469598103934665603ull;
        auto add = [&](uint64_t v) { h = (h ^ v) * 0x9E3779B97F4A7C15ull; h ^= h >> 29; };
        add(s.vs_handle);
        add(uint64_t(prim) << 32 | count);
        add(uint64_t(start) << 32 | s.base_vertex);
        if (indices && count) add(uint64_t(indices[0]) << 16 | indices[count - 1]);
        add(s.streams[0].vb ? kernel::R32(s.streams[0].vb + 4) : 0);
        add(s.textures[0] ? kernel::R32(s.textures[0] + 4) : 0);
        return h;
    }

    static uint64_t Mix(uint64_t h, const void* at, size_t bytes) {
        for (size_t i = 0; i < bytes; i += 8) {
            uint64_t v = 0;
            std::memcpy(&v, static_cast<const uint8_t*>(at) + i, std::min<size_t>(8, bytes - i));
            h = (h ^ v) * 0x9E3779B97F4A7C15ull;
            h ^= h >> 29;
        }
        return h;
    }

    Seen* Once(uint64_t id) {
        const size_t mask = seen_.size() - 1;
        for (size_t i = id & mask, n = 0; n < 64; i = (i + 1) & mask, n++) {
            Seen& e = seen_[i];
            if (e.frame != frames_) {
                e = Seen{};
                e.id = id, e.frame = frames_;
                used_++;
                return &e;
            }
            if (e.id == id) return &e;
        }
        return nullptr;
    }

    static float Apart(const Item& a, const std::array<float, 3>& va, const Item& b, const std::array<float, 3>& vb,
                       float enough) {
        float most = 0;   // the furthest of the bones; past `enough` it doesn't matter how far
        enough *= enough * 1.001f;
        for (size_t i = 0; i < size_t(a.bones); i++) {
            const auto p = At(a, i, va), q = At(b, i, vb);
            const float x = p[0] - q[0], y = p[1] - q[1], z = p[2] - q[2];
            most = std::max(most, x * x + y * y + z * z);
            if (most > enough) break;
        }
        return std::sqrt(most);
    }

    // the last frame's item with this draw, kNone for none (away: there was one, too far away)
    uint32_t Find(const Item& it, const Part& p, bool& away) {
        uint32_t best = kNone, same = 0;
        float least = 1e30f;
        for (uint32_t i = heads_.empty() ? kNone : heads_[p.key & (heads_.size() - 1)]; i != kNone; i = last_.parts[i].next) {
            const Part& q = last_.parts[i];
            if (q.key != p.key) continue;
            const float d = Apart(it, p.v, last_.items[q.item], q.v, least);
            if (d != least) same++;   // the same one again in another player's view counts once
            if (d < least) least = d, best = q.item;
        }
        if (best == kNone) return kNone;
        if (least <= (same > 1 ? kCrowd : kAlone)) return best;
        away = true;
        return kNone;
    }

    // which of the frame's cameras this is; a new one is held against the last frame's for a cut
    size_t Camera(const State& s) {
        Mat m;
        std::memcpy(&m, &s.vsc[kCam], sizeof(m));
        for (size_t i = now_.cams.size(); i-- > 0;)
            if (!std::memcmp(&now_.cams[i], &m, sizeof(m))) return i;
        now_.cams.push_back(m);
        const size_t i = now_.cams.size() - 1;
        if (i < last_.cams.size()) {
            if (Cut(last_.cams[i], m)) cut_ = true, cuts_++;
        } else if (i == 0) {
            cut_ = true;
        }
        return i;
    }

    static bool Eye(const Mat& m, float e[3]) {   // where x, y and w are 0
        const auto &a = m[0], &b = m[1], &c = m[3];
        const float bc[3] = {b[1] * c[2] - b[2] * c[1], b[2] * c[0] - b[0] * c[2], b[0] * c[1] - b[1] * c[0]};
        const float ca[3] = {c[1] * a[2] - c[2] * a[1], c[2] * a[0] - c[0] * a[2], c[0] * a[1] - c[1] * a[0]};
        const float ab[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
        const float det = a[0] * bc[0] + a[1] * bc[1] + a[2] * bc[2];
        if (std::abs(det) < 1e-9f) return false;
        for (int i = 0; i < 3; i++) e[i] = -(a[3] * bc[i] + b[3] * ca[i] + c[3] * ab[i]) / det;
        return true;
    }

    static bool Cut(const Mat& p, const Mat& m) {
        const auto &a = p[3], &b = m[3];
        const float la = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]), lb = std::sqrt(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
        if (la < 1e-6f || lb < 1e-6f) return true;
        if ((a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) / (la * lb) < kCutTurn) return true;
        float x[3], y[3];
        if (!Eye(p, x) || !Eye(m, y)) return true;
        const float dx = x[0] - y[0], dy = x[1] - y[1], dz = x[2] - y[2];
        return dx * dx + dy * dy + dz * dz > kCutMove * kCutMove;
    }

    Frame now_, last_;
    std::vector<uint32_t> heads_;
    std::vector<Seen> seen_ = std::vector<Seen>(16384);
    size_t used_ = 0;
    std::array<Vec, 4 + kBoneRegs> prev_{};
    std::unordered_map<const void*, int> bones_;
    bool cut_ = false;
    uint32_t cuts_ = 0;
    uint64_t matched_ = 0, new_ = 0, far_ = 0, frames_ = 0;
};

class Threaded final : public Backend {
public:
    explicit Threaded(std::unique_ptr<Backend> inner) : inner_(std::move(inner)), ranges_(StateRanges()) {
        state_.vsc_serial = 1;
        ring_ = mem::AllocSystem(kHeaderRing, 64);
        cur_ = NewBatch();
        std::thread([this] { Run(); }).detach();
    }
    ~Threaded() override {
        {
            std::lock_guard lock(m_);
            stop_ = true;
        }
        cv_.notify_all();
        std::unique_lock lock(m_);
        // at exit the worker may be gone mid-batch: then the inner backend is left, not freed under it
        if (!done_cv_.wait_for(lock, std::chrono::milliseconds(500), [&] { return exited_; })) (void)inner_.release();
    }

    bool Init(uint32_t width, uint32_t height) override { return inner_->Init(width, height); }

    void Draw(const State& s, uint32_t prim, uint32_t start, uint32_t count, const uint8_t* indices) override {
        auto t = Clock::now();
        const size_t before = cur_->cmds.size();
        SendState(s);
        // nothing changed since the last draw: one more part of it. Not where the renderer looks at a draw by itself (a
        // screen quad: no depth test; a visibility test), and the resources are the last draw's, marked in this batch
        if (join_ && before && cur_->cmds.size() == before && s.rs[kRsZEnable] && !s.simple[kMCountEnable >> 2]) {
            Cmd& last = cur_->cmds.back();
            if (last.op == Op::Draw && last.a == prim && (prim == 5 || prim == 6) && (last.d != 0) == (indices != nullptr)) {
                PartAt p{start, count, indices ? Put(indices, size_t(count) * 2) : 0};
                if (!last.parts++) last.more = uint32_t(cur_->parts.size());
                cur_->parts.push_back(p);
                if (cur_->cmds.size() + cur_->parts.size() >= kBatchCommands) Submit();
                g_perf_capture_ns += Ns(t);
                return;
            }
        }
        Cmd c{Op::Draw};
        c.a = prim;
        c.b = start;
        c.c = count;
        if (indices) {
            c.d = 1;
            c.data = Put(indices, size_t(count) * 2);
        }
        cur_->cmds.push_back(c);
        for (uint32_t tex : s.textures) Use(tex);
        for (uint32_t pal : s.palettes) Use(pal);
        for (const auto& st : s.streams) Use(st.vb);
        Use(s.rt.header);
        Use(s.zs.header);
        Written(s.rt);
        if (cur_->cmds.size() + cur_->parts.size() >= kBatchCommands) Submit();
        g_perf_capture_ns += Ns(t);
    }

    void Clear(const State& s, uint32_t count, const uint8_t* rects, uint32_t flags, uint32_t color, float z, uint32_t stencil) override {
        auto t = Clock::now();
        SendState(s);
        Cmd c{Op::Clear};
        c.a = count;
        c.b = flags;
        c.c = color;
        c.d = stencil;
        c.f = z;
        if (count && rects) {
            c.data = Put(rects, size_t(count) * 16);
            c.size = count * 16;
        }
        cur_->cmds.push_back(c);
        Use(s.rt.header);
        Use(s.zs.header);
        if (flags & kClearTarget) Written(s.rt);
        g_perf_capture_ns += Ns(t);
    }

    // rects and points are taken now; the copy itself, CPU or GPU, runs in order like the console's
    void Copy(const Surface& src, const Surface& dst, uint32_t count, uint32_t src_rects, uint32_t dst_points) override {
        auto t = Clock::now();
        Cmd c{Op::Copy};
        c.a = count;
        c.b = count && src_rects ? Scratch(kernel::HostPtr(src_rects), count * 16) : 0;
        c.c = count && dst_points ? Scratch(kernel::HostPtr(dst_points), count * 8) : 0;
        c.s1 = src;
        c.s1.header = Header(src.header);
        c.s2 = dst;
        c.s2.header = Header(dst.header);
        cur_->cmds.push_back(c);
        Use(src.header);
        Use(dst.header);
        Written(dst);
        g_perf_capture_ns += Ns(t);
    }

    void Present(const Surface& front) override {
        auto t = Clock::now();
        Cmd c{Op::Present};
        c.s1 = front;
        c.s1.header = Header(front.header);
        cur_->cmds.push_back(c);
        Use(front.header);
        uint64_t id = Submit();
        g_perf_capture_ns += Ns(t);
        // the title records one frame while the one before it draws, on the GPU too: a GPU bound frame rate then paces
        // the game like a frame rate cap, and the frame times the game measures match the frames shown
        Wait(last_present_, WaitFor::Frame, nullptr);
        if (presents_) inner_->WaitGpuFrame(presents_ - 1);
        presents_++;
        last_present_ = id;
    }

    void SkipPresent() override {
        const uint64_t id = Submit();
        Wait(last_present_, WaitFor::Frame, nullptr);
        last_present_ = id;
    }

    void Sync(uint32_t data, uint32_t) override { ReadBack(data, false); }

    void SyncLate(uint32_t data) override {
        if (!inner_->DeliverLate(data)) {
            if (diag::Perf()) LOG_FIRST(16, "render thread: no finished copy of %08X for a NOOVERWRITE lock, reading it back now", data);
            written_.insert(data);
            ReadBack(data, true);
        }
        Cmd c{Op::RecordLate};
        c.a = data;
        cur_->cmds.push_back(c);
    }

    void Flush() override {
        cur_->cmds.push_back(Cmd{Op::Flush});
        Wait(Submit(), WaitFor::Flush, "flush");
    }

    void SetGamma(const uint8_t* ramp) override {
        Cmd c{Op::Gamma};
        c.data = Put(ramp, 768);
        cur_->cmds.push_back(c);
    }

    void ClearReport() override { cur_->cmds.push_back(Cmd{Op::ClearReport}); }
    void GetReport(uint32_t report) override {
        Cmd c{Op::GetReport};
        c.a = report;
        cur_->cmds.push_back(c);
    }

    uint32_t Fence() override { return uint32_t(cur_->id); }
    bool FencePending(uint32_t fence) override { return fence > done_.load(); }
    void WaitFence(uint32_t fence) override { Wait(fence, WaitFor::Fence, "fence"); }
    bool Busy(uint32_t resource) override {
        auto it = last_use_.find(resource);
        return it != last_use_.end() && it->second > done_.load();
    }
    void WaitResource(uint32_t resource) override {
        auto it = last_use_.find(resource);
        if (it != last_use_.end()) Wait(it->second, WaitFor::Resource, "resource");
    }

private:
    Batch* NewBatch() {
        Batch* b;
        {
            std::lock_guard lock(m_);
            if (free_.empty()) {
                b = new Batch;
            } else {
                b = free_.back();
                free_.pop_back();
            }
        }
        b->id = ++next_id_;
        return b;
    }

    uint32_t Put(const void* p, size_t n) {
        size_t at = (cur_->bytes.size() + 3) & ~size_t(3);
        cur_->bytes.resize(at + n);
        std::memcpy(cur_->bytes.data() + at, p, n);
        return uint32_t(at);
    }

    void ReadBack(uint32_t data, bool late) {
        // only surfaces the GPU wrote since the last read-back hold anything newer than guest memory
        if (!written_.erase(data)) return;
        (late ? g_perf_sync_late : g_perf_sync_block)++;
        if (diag::Perf() && logged_.insert(uint64_t(data) << 1 | (late ? 1 : 0)).second)
            LOGI("render thread: read-back of %08X for %s", data, late ? "a NOOVERWRITE lock without a finished copy" : "a lock / BlockOnResource");
        Cmd c{Op::Sync};
        c.a = data;
        cur_->cmds.push_back(c);
        Wait(Submit(), WaitFor::ReadBack, "read-back");
    }

    // bytes the render thread reads through a guest address, in the header ring
    uint32_t Scratch(const void* p, uint32_t n) {
        uint32_t size = (n + kHeaderSlot - 1) & ~(kHeaderSlot - 1);
        if (ring_pos_ % kHeaderRing + size > kHeaderRing) ring_pos_ += kHeaderRing - ring_pos_ % kHeaderRing;
        uint32_t at = ring_ + uint32_t(ring_pos_ % kHeaderRing);
        ring_pos_ += size;
        std::memcpy(kernel::HostPtr(at), p, n);
        return at;
    }

    // A header as it is now. The console's push buffer takes a texture's format and address, and a surface's or vertex
    // buffer's address, when they are set; the title points the same header elsewhere before the GPU gets there.
    uint32_t Header(uint32_t header) {
        if (!header || !ring_) return header;
        // vertex buffer, index buffer and palette headers are 12 bytes: reading 20 can run off the end of the heap
        const uint32_t type = kernel::R32(header) & 0x70000;  // 0 vertex, 0x10000 index, 0x30000 palette
        uint8_t now[kHeaderBytes] = {};
        std::memcpy(now, kernel::HostPtr(header), type < 0x20000 || type == 0x30000 ? 12 : kHeaderBytes);
        Recent<HeaderCopy>& r = recent_headers_[(header >> 3) & 63];
        HeaderCopy& c = r.key == header ? *r.value : headers_[header];
        r = {header, &c};
        if (c.made && !std::memcmp(c.bytes, now, kHeaderBytes) && ring_pos_ - c.made < kHeaderRing / 2) return c.at;
        c.at = Scratch(now, kHeaderBytes);
        c.made = ring_pos_;
        std::memcpy(c.bytes, now, kHeaderBytes);
        return c.at;
    }

    // a field of the render thread's State, when it differs from what was sent
    void Delta(const void* field, const void* value, size_t n) {
        uint8_t* sent = reinterpret_cast<uint8_t*>(&sent_) + At(sent_, field);
        if (Same(sent, static_cast<const uint8_t*>(value), n)) return;
        std::memcpy(sent, value, n);
        uint32_t head[2] = {uint32_t(At(sent_, field)), uint32_t(n)};
        size_t at = cur_->bytes.size();
        cur_->bytes.resize(at + 8 + n);
        std::memcpy(cur_->bytes.data() + at, head, 8);
        std::memcpy(cur_->bytes.data() + at + 8, value, n);
    }

    void DeltaRange(const Range& r, const uint8_t* now) {
        // most of the state is as sent: one compare of the whole range first
        if (Same(reinterpret_cast<const uint8_t*>(&sent_) + r.off, now + r.off, r.len)) return;
        for (size_t off = r.off, end = r.off + r.len; off < end; off += 64)
            Delta(reinterpret_cast<const uint8_t*>(&sent_) + off, now + off, std::min<size_t>(64, end - off));
    }

    // simple whole, or only the pieces the title marked when its Direct3D layer marks every write
    void SendSimple(const State& s) {
        static_assert(sizeof(State::simple) == sizeof(g_simple_dirty) * 8 * kSimplePiece * sizeof(uint32_t));
        if (!g_simple_tracked) {
            DeltaRange({At(s, &s.simple), sizeof(s.simple)}, reinterpret_cast<const uint8_t*>(&s));
            return;
        }
        for (size_t w = 0; w < g_simple_dirty.size(); w++) {
            for (uint64_t bits = g_simple_dirty[w]; bits; bits &= bits - 1) {
                size_t first = (w * 64 + size_t(std::countr_zero(bits))) * kSimplePiece;
                Delta(&sent_.simple[first], &s.simple[first], kSimplePiece * sizeof(uint32_t));
            }
            g_simple_dirty[w] = 0;
        }
    }

    // vsc whole, or only the pieces the Direct3D layer marked when the game says nothing else writes them
    void SendVsc(const State& s) {
        static_assert(sizeof(State::vsc) <= 64 * kVscPiece * 16);
        if (!g_vsc_tracked) {
            DeltaRange({At(s, &s.vsc), sizeof(s.vsc)}, reinterpret_cast<const uint8_t*>(&s));
            return;
        }
        for (uint64_t bits = g_vsc_dirty; bits; bits &= bits - 1) {
            size_t first = size_t(std::countr_zero(bits)) * kVscPiece;
            if (first >= s.vsc.size()) break;
            Delta(&sent_.vsc[first], &s.vsc[first], std::min<size_t>(kVscPiece, s.vsc.size() - first) * 16);
        }
        g_vsc_dirty = 0;
    }

    // what changed since the last command, in 64 byte pieces
    void SendState(const State& s) {
        const uint8_t* now = reinterpret_cast<const uint8_t*>(&s);
        Cmd c{Op::State};
        size_t first = cur_->bytes.size();
        SendSimple(s);
        SendVsc(s);
        for (const Range& r : ranges_) DeltaRange(r, now);
        std::array<uint32_t, 4> textures;
        for (size_t i = 0; i < 4; i++) textures[i] = Header(s.textures[i]);
        Delta(&sent_.textures, &textures, sizeof(textures));
        std::array<uint32_t, 4> palettes;
        for (size_t i = 0; i < 4; i++) palettes[i] = Header(s.palettes[i]);
        Delta(&sent_.palettes, &palettes, sizeof(palettes));
        auto streams = s.streams;
        for (auto& st : streams) st.vb = Header(st.vb);
        Delta(&sent_.streams, &streams, sizeof(streams));
        Surface rt = s.rt, zs = s.zs;
        rt.header = Header(rt.header);
        zs.header = Header(zs.header);
        Delta(&sent_.rt, &rt, sizeof(rt));
        Delta(&sent_.zs, &zs, sizeof(zs));
        if (s.vs.get() != sent_.vs.get()) {
            sent_.vs = s.vs;
            c.vs = int32_t(cur_->vs.size());
            cur_->vs.push_back(s.vs);
        }
        if (s.ps.get() != sent_.ps.get()) {
            sent_.ps = s.ps;
            c.ps = int32_t(cur_->ps.size());
            cur_->ps.push_back(s.ps);
        }
        if (cur_->bytes.size() == first && c.vs < 0 && c.ps < 0) return;
        c.data = uint32_t(first);
        c.size = uint32_t(cur_->bytes.size() - first);
        cur_->cmds.push_back(c);
    }

    // resources by guest header: the batch that last read them
    void Use(uint32_t header) {
        if (!header) return;
        Recent<uint64_t>& r = recent_uses_[(header >> 3) & 63];
        if (r.key != header) r = {header, &last_use_[header]};
        *r.value = cur_->id;
    }
    void Written(const Surface& s) {
        if (s.header) written_.insert(mem::VirtualFromPhysical(s.data));
    }

    uint64_t Submit() {
        uint64_t id = cur_->id;
        {
            std::lock_guard lock(m_);
            queue_.push_back(cur_);
        }
        cv_.notify_one();
        cur_ = NewBatch();
        return id;
    }

    void Wait(uint64_t id, WaitFor kind, const char* why) {
        if (!id || done_.load() >= id) return;
        if (id >= cur_->id) id = Submit();
        auto t = Clock::now();
        {
            std::unique_lock lock(m_);
            done_cv_.wait(lock, [&] { return done_.load() >= id; });
        }
        uint64_t ns = Ns(t);
        g_perf_wait_ns += ns;
        g_perf_wait_kind_ns[size_t(kind)] += ns;
        if (why) {
            g_perf_waits++;
            if (diag::Perf()) LOG_FIRST(32, "render thread: the title waited %.2f ms for a %s", ns / 1e6, why);
        }
    }

    void Run() {
        using SetDescription = HRESULT(WINAPI*)(HANDLE, PCWSTR);
        if (auto set = reinterpret_cast<SetDescription>(
                reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetThreadDescription"))))
            set(GetCurrentThread(), L"render");
        for (;;) {
            Batch* b;
            {
                std::unique_lock lock(m_);
                if (diag::Perf() && !stop_ && queue_.empty()) {
                    auto t = Clock::now();
                    cv_.wait(lock, [&] { return stop_ || !queue_.empty(); });
                    g_perf_render_idle_ns += Ns(t);
                }
                cv_.wait(lock, [&] { return stop_ || !queue_.empty(); });
                if (queue_.empty()) break;
                b = queue_.front();
                queue_.pop_front();
            }
            for (const Cmd& c : b->cmds) Execute(*b, c);
            uint64_t id = b->id;
            b->cmds.clear();
            b->bytes.clear();
            b->parts.clear();
            b->vs.clear();
            b->ps.clear();
            {
                std::lock_guard lock(m_);
                free_.push_back(b);
                done_.store(id);
            }
            done_cv_.notify_all();
        }
        std::lock_guard lock(m_);
        exited_ = true;
        done_cv_.notify_all();
    }

    // pictures for each of the title's frames: the screen's rate over 60 (144 Hz: 2.4), 0 for none between
    static double Rate() {
        const uint32_t hz = g_smooth_hz;
        if (!g_smooth_ready || !g_smooth || hz < 70) return 0;
        const double r = hz / 60.0, whole = std::round(r);
        return std::min(std::abs(r - whole) < 0.03 ? whole : r, 8.0);   // (a 119.88 Hz screen reads as 119)
    }

    void Show(const Surface& s) {
        inner_->SmoothFrame(rate_, !smoother_.world() || smoother_.cut());
        inner_->Present(s);
        if (rate_ > 0) smoother_.EndFrame();
        const double rate = Rate();
        if (rate > 0 && !(rate_ > 0)) smoother_.Forget();
        rate_ = rate;
        mode_ = g_smooth;
    }

    void Execute(const Batch& b, const Cmd& c) {
        const uint8_t* data = b.bytes.data() + c.data;
        switch (c.op) {
            case Op::State: {
                uint8_t* s = reinterpret_cast<uint8_t*>(&state_);
                const size_t vsc_lo = At(state_, &state_.vsc), vsc_hi = vsc_lo + sizeof(State::vsc);
                // from textures to vs_handle: what changes from draw to draw, and vs_handle
                const size_t each_lo = At(state_, &state_.textures), each_hi = At(state_, &state_.vs);
                const uint32_t handle = state_.vs_handle;
                bool vsc = false, env = c.vs >= 0 || c.ps >= 0;
                for (const uint8_t* p = data; p < data + c.size;) {
                    uint32_t head[2];
                    std::memcpy(head, p, 8);
                    std::memcpy(s + head[0], p + 8, head[1]);
                    const bool regs = head[0] < vsc_hi && head[0] + head[1] > vsc_lo;
                    vsc |= regs;
                    env |= !regs && !(head[0] >= each_lo && head[0] + head[1] <= each_hi);
                    p += 8 + head[1];
                }
                if (vsc) state_.vsc_serial = ++serial_;
                if (env || state_.vs_handle != handle || !state_.env_serial) state_.env_serial = ++serial_;
                if (c.vs >= 0) state_.vs = b.vs[size_t(c.vs)];
                if (c.ps >= 0) state_.ps = b.ps[size_t(c.ps)];
                break;
            }
            case Op::Draw:
                parts_.assign(1, {c.b, c.c, c.d ? data : nullptr});
                for (uint32_t i = 0; i < c.parts; i++) {
                    const PartAt& p = b.parts[c.more + i];
                    parts_.push_back({p.start, p.count, c.d ? b.bytes.data() + p.data : nullptr});
                }
                state_.smooth_prev = nullptr;
                state_.smooth_view = nullptr;
                if (rate_ > 0) {
                    if (Smoother::World(state_)) {
                        const bool timed = (++timed_ & 15) == 0;
                        const auto from = timed ? Clock::now() : Clock::time_point{};
                        // the same registers with another last frame need an upload of their own
                        if (smoother_.Draw(state_, c.a, parts_.data(), uint32_t(parts_.size()), mode_))
                            state_.vsc_serial = ++serial_;
                        if (timed) g_smooth_find_ns += Ns(from) * 16;
                    } else if (!(state_.vs_handle & 1) && (state_.vs_handle & 0xE) == 2) {
                        smoother_.DrawFixed(state_);
                    }
                }
                if (c.parts) {
                    inner_->DrawParts(state_, c.a, parts_.data(), uint32_t(parts_.size()));
                    break;
                }
                inner_->Draw(state_, c.a, c.b, c.c, c.d ? data : nullptr);
                break;
            case Op::Clear: inner_->Clear(state_, c.a, c.size ? data : nullptr, c.b, c.c, c.f, c.d); break;
            case Op::Copy: inner_->Copy(c.s1, c.s2, c.a, c.b, c.c); break;
            case Op::Present: Show(c.s1); break;
            case Op::Sync: inner_->Sync(c.a, 0); break;
            case Op::RecordLate: inner_->RecordLate(c.a); break;
            case Op::Flush: inner_->Flush(); break;
            case Op::Gamma: inner_->SetGamma(data); break;
            case Op::ClearReport: inner_->ClearReport(); break;
            case Op::GetReport: inner_->GetReport(c.a); break;
        }
    }

    std::unique_ptr<Backend> inner_;
    std::vector<Range> ranges_;

    // the title's thread
    struct HeaderCopy {
        uint32_t at = 0;
        uint64_t made = 0;  // ring_pos_ after it was written
        uint8_t bytes[kHeaderBytes];
    };
    std::unordered_map<uint32_t, HeaderCopy> headers_;
    // the last few lookups, in front of the maps (their elements stay put)
    template <typename T>
    struct Recent {
        uint32_t key = 0;
        T* value = nullptr;
    };
    std::array<Recent<HeaderCopy>, 64> recent_headers_{};
    std::array<Recent<uint64_t>, 64> recent_uses_{};
    uint32_t ring_ = 0;
    uint64_t ring_pos_ = 0;
    Batch* cur_ = nullptr;
    const bool join_ = g_join_draws && !std::getenv("XBE_NO_JOIN");
    State sent_;  // the state as the render thread will have it
    std::unordered_map<uint32_t, uint64_t> last_use_;
    std::unordered_set<uint32_t> written_;  // surfaces drawn since their last read-back, by data address
    std::unordered_set<uint64_t> logged_;   // perf diagnostic: read-backs named once, by address and kind
    uint64_t next_id_ = 0, last_present_ = 0;
    uint64_t presents_ = 0;

    // the render thread
    State state_;
    std::vector<DrawPart> parts_;
    uint64_t serial_ = 1;
    Smoother smoother_;
    uint32_t timed_ = 0;
    double rate_ = 0;              // pictures for each of the title's frames, 0 when only its own are shown
    int mode_ = 0;

    std::mutex m_;
    std::condition_variable cv_, done_cv_;
    std::deque<Batch*> queue_;
    std::vector<Batch*> free_;
    std::atomic<uint64_t> done_{0};
    bool stop_ = false, exited_ = false;
};

}  // namespace

std::unique_ptr<Backend> CreateThreadedBackend(std::unique_ptr<Backend> inner) { return std::make_unique<Threaded>(std::move(inner)); }

}  // namespace gpu
