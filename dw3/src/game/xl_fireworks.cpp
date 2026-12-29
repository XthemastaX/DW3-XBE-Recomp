// XL's fireworks: the -CIRCUIT- finale's night sky (cuts 9 / 10, XL shots 78 / 86, every variant 3 of XL's seven;
// notes/xl_celeb_cut9_10.md "Fireworks system", notes/xl_sprites.md). XL-only (main ELF 0x247040-0x247F00), redone
// here on the Xbox's own billboard sprites (manager 0x11D050 / 0x11D200 / 0x11D570):
// - XL's script per cut (cut 9 0x66CC70, cut 10 0x66CD90): enable, a light step (brightness), box emitters added and
//   removed by phase (cut 9: the module's camera phase; cut 10: the clip's done flag).
// - Emitters (XL 0x66CB90 / 0x66CBF0 / 0x66CD20): rate per second at a random point of a box; each burst is a random
//   type of the cut's list (XL's type table, SLUS 0x2CEB20: tint, size, height offset, life, 30 fps animation).
// - Each burst animates through its type's frames (tools/xl/make_fireworks.py: one texture pack per type, frames in
//   128-wide cells of a 4-bit atlas, palette = 2 * tint + half), drawn additively as XL does (GS ALPHA 0x68).
// - The light step: the live bursts' tints by their decaying brightness, at most 0.7 per channel, are the scene's
//   light-2 colour (ctx + 0x390), so the bursts light the cast.
// The packs come from xl\runan\oped.ovl at Xbox sector kPackSector + the type's offset.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <random>
#include <vector>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace {

using ::kernel::CallGuest;
using ::kernel::R32;

constexpr uint32_t kPackSector = 0x38000;   // tools/xl/make_celebrations.py FW_SECTOR
constexpr uint32_t kChunkLoader = 0x5A5328;
constexpr uint32_t kKeepAlive = 0x140F70;   // int cb(rec, dt) { return 1; }

struct DataType {   // tools/xl/make_fireworks.py's pack, per XL data type
    int frames, fw, fh;
    uint32_t sector, sectors;
    int textures;   // 1, or 2 for type 9 (frames 0-127 / 128-149)
    int tex_w[2], tex_h[2], tex_first[2], tex_frames[2];
};
// by XL data type 0..9 (3 / 4 are type 2 tinted, 5 unused)
constexpr DataType kData[10] = {
    {60, 128, 128, 0, 258, 1, {1024, 0}, {512, 0}, {0, 0}, {60, 0}},
    {60, 128, 128, 258, 258, 1, {1024, 0}, {512, 0}, {0, 0}, {60, 0}},
    {60, 128, 128, 516, 260, 1, {1024, 0}, {512, 0}, {0, 0}, {60, 0}},
    {},
    {},
    {},
    {60, 128, 256, 776, 514, 1, {1024, 0}, {1024, 0}, {0, 0}, {60, 0}},
    {60, 128, 128, 1290, 258, 1, {1024, 0}, {512, 0}, {0, 0}, {60, 0}},
    {120, 128, 128, 1548, 514, 1, {1024, 0}, {1024, 0}, {0, 0}, {120, 0}},
    {150, 128, 128, 2062, 643, 2, {1024, 1024}, {1024, 256}, {0, 128}, {128, 22}},
};

struct Type {   // XL's type table SLUS 0x2CEB20
    float r, g, b, sx, sy, off_y, life;
    int data, tint;
};
constexpr Type kTypes[10] = {
    {0.387f, 0.2f, 0.2f, 1000, 1000, 2000, 2, 0, 0},     {0.35f, 0.325f, 0.3f, 750, 750, 2000, 2, 1, 0},
    {0.1f, 0.1f, 0.387f, 1200, 1200, 2000, 2, 2, 0},     {0.1f, 0.387f, 0.1f, 1200, 1200, 2000, 2, 2, 1},
    {0.387f, 0.1f, 0.1f, 1200, 1200, 2000, 2, 2, 2},     {0.3f, 0.3f, 0.3f, 1000, 1000, 1500, 2, 5, 0},
    {0.312f, 0.325f, 0.338f, 1000, 2000, 1000, 2, 6, 0}, {0.319f, 0.225f, 0.319f, 700, 700, 1800, 2, 7, 0},
    {0.3f, 0.375f, 0.3f, 1000, 1000, 2200, 4, 8, 0},     {0.363f, 0.375f, 0.338f, 1000, 1000, 2000, 5, 9, 0},
};

struct Emitter {   // XL's 0x60-byte emitters: box axes, centre, rate per second
    float ex, ey, ez, cx, cy, cz, rate;
};
constexpr Emitter kEmitA = {3000, 500, 1000, 0, 0, -5433.85f, 10};
constexpr Emitter kEmitB = {1000, 500, 3000, -5818.7f, -1000, -924.941f, 10};
constexpr Emitter kEmitC = {400, 500, 3500, -6200, -1000, 500, 20};

enum Op { kEnable = 0, kEnd = 3, kAdd = 6, kRemove = 7, kLight = 11 };
struct Step {
    int phase;
    float time;
    int op;
    const Emitter* emitter;
    float bright;
};
// XL 0x66CC70 (cut 9) / 0x66CD90 (cut 10)
constexpr Step kScript9[] = {{0, 0, kEnable, nullptr, 0}, {0, 0, kLight, nullptr, 0.4f}, {0, 0, kAdd, &kEmitA, 0},
                             {0, 7.5f, kAdd, &kEmitB, 0},  {1, 0, kLight, nullptr, 0.8f}, {1, 0, kRemove, &kEmitA, 0},
                             {2, 0, kEnd, nullptr, 0}};
constexpr Step kScript10[] = {{0, 0, kEnable, nullptr, 0}, {0, 0, kLight, nullptr, 0.3f}, {0, 0, kAdd, &kEmitC, 0},
                              {1, 0, kEnd, nullptr, 0}};

struct Particle {
    bool live = false;
    int type = 0;
    float x = 0, y = 0, z = 0, age = 0, bright = 0;
};

struct Fireworks {
    bool on = false, enabled = false;
    uint32_t ctx = 0, mgr = 0;
    std::vector<int> types;
    uint32_t tex[10][2] = {};   // texture index per data type (and its second texture)
    const Step* script = nullptr;
    int steps = 0;
    std::vector<bool> ran;
    int phase = -1;
    float t = 0, bright = 0, carry = 0;
    std::vector<const Emitter*> emitters;
    Particle p[128];
};
Fireworks g_fw[2];   // cut 9, cut 10 (cut 10 sets up while cut 9 still plays)
std::mutex g_lock;
std::mt19937 g_rng{0x5EED};
// registering our packs: the texture manager keeps them where they loaded (a scene-heap chunk, as the engine's own
// packs on the Xbox: there 0xF7A50 finds that memory write-combined); a copy would need their size twice over and
// cut 10's set does not fit that twice in the scene heap
bool g_in_place = false;

float Rand01() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(g_rng); }

uint32_t This(X86Context& ctx, uint32_t fn, uint32_t self, std::initializer_list<uint32_t> args) {
    uint32_t ecx = ctx.ecx;
    ctx.ecx = self;
    uint32_t r = CallGuest(ctx, fn, args);
    ctx.ecx = ecx;
    return r;
}
float& F(uint32_t a) { return ::kernel::G<float>(a); }

// each pack, loaded once (its pristine bytes kept host-side) and served from a guest buffer of its own: the chunk
// loader's buffer is reused by the next load (registering a pack in place there left blank textures) and a copy into
// the scene heap does not fit (cut 10's set); the texture manager may rewrite what it registers, so the buffer is
// refreshed from the pristine bytes before every registration
struct Pack {
    std::vector<uint8_t> bytes;
    uint32_t guest = 0;
};
Pack g_packs[10];

// loads (the first time) and registers the packs of `data` (XL data types) into the scene's texture manager
void LoadPacks(X86Context& ctx, Fireworks& fw, const std::vector<int>& data) {
    static uint32_t slot = mem::AllocSystem(16, 16);
    std::vector<int> missing;
    for (int d : data)
        if (g_packs[d].bytes.empty()) missing.push_back(d);
    if (!missing.empty()) {
        This(ctx, 0x10E350, kChunkLoader, {});
        for (int d : missing) This(ctx, 0x108770, kChunkLoader, {kPackSector + kData[d].sector, kData[d].sectors, 1});
        while (!This(ctx, 0x10E400, kChunkLoader, {})) {}
        for (size_t i = 0; i < missing.size(); i++) {
            do {
                This(ctx, 0x108980, kChunkLoader, {});
            } while (!This(ctx, 0x1088D0, kChunkLoader, {uint32_t(i), slot}));
            uint32_t p = R32(slot), n = R32(slot + 4);
            Pack& pk = g_packs[missing[i]];
            pk.bytes.assign(static_cast<uint8_t*>(::kernel::HostPtr(p)), static_cast<uint8_t*>(::kernel::HostPtr(p)) + n);
            // contiguous memory, as the game's own textures (the renderer reads textures from there)
            pk.guest = mem::AllocContiguous((n + 0xFFF) & ~0xFFFu, 0, 0xFFFFFFFF, 0x1000);
            LOGI("xl fireworks: pack %d loaded (%u bytes) at %08X", missing[i], n, pk.guest);
        }
    }
    for (size_t i = 0; i < data.size(); i++) {
        int d = data[i];
        Pack& pk = g_packs[d];
        if (!pk.guest) continue;
        std::memcpy(::kernel::HostPtr(pk.guest), pk.bytes.data(), pk.bytes.size());
        ::kernel::G<uint32_t>(slot) = pk.guest;
        ::kernel::G<uint32_t>(slot + 4) = uint32_t(pk.bytes.size());
        uint32_t first = ::kernel::G<uint16_t>(fw.ctx + 0x454);
        g_in_place = true;
        CallGuest(ctx, 0xF7AD0, {fw.ctx + 0x444, slot});
        g_in_place = false;
        uint32_t now = ::kernel::G<uint16_t>(fw.ctx + 0x454);
        fw.tex[d][0] = first;
        fw.tex[d][1] = first + 1;
        if (now - first != uint32_t(kData[d].textures))
            LOGW("xl fireworks: pack %d registered %u textures (want %d)", d, now - first, kData[d].textures);
    }
}

void Spawn(X86Context& ctx, Fireworks& fw, const Emitter& e) {
    int slot = -1;
    for (int i = 0; i < 128 && slot < 0; i++)
        if (!fw.p[i].live) slot = i;
    if (slot < 0 || fw.types.empty()) return;
    Particle& p = fw.p[slot];
    p.type = fw.types[size_t(g_rng() % fw.types.size())];
    const Type& t = kTypes[p.type];
    // XL's emitters are in the PS2's world axes; the Xbox's has y and z negated (as the model converters do)
    p.x = e.cx + e.ex * (2 * Rand01() - 1);
    p.y = -((p.type == 6 ? e.cy : e.cy + e.ey * (2 * Rand01() - 1)) - t.off_y);
    p.z = -(e.cz + e.ez * (2 * Rand01() - 1));
    p.age = 0;
    p.bright = fw.bright;
    static uint32_t pos = mem::AllocSystem(16, 16);
    F(pos) = p.x, F(pos + 4) = p.y, F(pos + 8) = p.z, F(pos + 12) = 1.0f;
    uint32_t rec = CallGuest(ctx, 0x11D200, {fw.mgr, kKeepAlive, uint32_t(slot), pos});
    if (!rec) return;
    p.live = true;
    ::kernel::G<uint8_t>(rec + 0x67) = 0;
}

void RunScript(Fireworks& fw) {
    for (int i = 0; i < fw.steps; i++) {
        const Step& s = fw.script[i];
        if (fw.ran[size_t(i)] || s.phase != fw.phase || s.time > fw.t) continue;
        fw.ran[size_t(i)] = true;
        switch (s.op) {
            case kEnable: fw.enabled = true; break;
            case kEnd:
                fw.enabled = false;
                fw.emitters.clear();
                break;
            case kAdd: fw.emitters.push_back(s.emitter); break;
            case kRemove: std::erase(fw.emitters, s.emitter); break;
            case kLight: fw.bright = s.bright; break;
        }
    }
}

// one frame: script, spawns, ageing, the sprites' fields, the light step
void Update(X86Context& ctx, Fireworks& fw, int phase) {
    const float dt = 1.0f / 60.0f;
    if (phase != fw.phase) {
        fw.phase = phase;
        fw.t = 0;
    }
    RunScript(fw);
    fw.t += dt;
    for (const Emitter* e : fw.emitters) {
        float n = e->rate * dt + fw.carry;
        int k = int(n);
        fw.carry = n - float(k);
        for (int i = 0; i < k; i++) Spawn(ctx, fw, *e);
    }
    float lr = 0, lg = 0, lb = 0;
    uint32_t prev = 0, s = R32(fw.mgr + 8);
    while (s) {
        uint32_t next = R32(s + 0x58);
        Particle& p = fw.p[R32(s + 0x60) & 127];
        const Type& t = kTypes[p.type];
        p.age += dt;
        p.bright -= 6.0f * p.bright * dt;
        if (!p.live || p.age >= t.life) {   // unlinked as 0x11D150 does
            p.live = false;
            if (prev) ::kernel::G<uint32_t>(prev + 0x58) = next;
            else ::kernel::G<uint32_t>(fw.mgr + 8) = next;
            ::kernel::G<uint32_t>(s + 0x58) = R32(fw.mgr + 0xC);
            ::kernel::G<uint32_t>(fw.mgr + 0xC) = s;
            ::kernel::G<uint8_t>(s + 0x66) = 0;
            ::kernel::G<uint32_t>(fw.mgr + 0x14) -= 1;
            s = next;
            continue;
        }
        const DataType& d = kData[t.data];
        int frame = std::min(int(p.age * 30.0f), d.frames - 1);
        int tex = (d.textures > 1 && frame >= d.tex_first[1]) ? 1 : 0;
        int i = frame - d.tex_first[tex];
        int cells = (d.tex_frames[tex] + 1) / 2;
        int cell = i % cells, half = i / cells;
        float tw = float(d.tex_w[tex]), th = float(d.tex_h[tex]);
        float u0 = float((cell % 8) * d.fw) / tw, v0 = float((cell / 8) * d.fh) / th;
        float du = float(d.fw) / tw, dv = float(d.fh) / th, in_u = 0.5f / tw, in_v = 0.5f / th;
        F(s + 0x38) = p.x, F(s + 0x3C) = p.y, F(s + 0x40) = p.z, F(s + 0x44) = 1.0f;
        ::kernel::G<uint32_t>(s + 0x00) = 0xFF808080;
        F(s + 0x04) = u0 + in_u, F(s + 0x08) = v0 + in_v, F(s + 0x0C) = u0 + du - in_u, F(s + 0x10) = v0 + dv - in_v;
        F(s + 0x14) = t.sx, F(s + 0x18) = t.sy;
        ::kernel::G<uint8_t>(s + 0x64) = uint8_t(fw.tex[t.data][tex]);
        ::kernel::G<uint8_t>(s + 0x65) = uint8_t(2 * t.tint + half);
        ::kernel::G<uint8_t>(s + 0x67) = 0;
        lr += t.r * p.bright, lg += t.g * p.bright, lb += t.b * p.bright;
        prev = s;
        s = next;
    }
    static int frames = 0;
    if (++frames % 60 == 0) {   // diagnostics: where the bursts are against the camera
        uint32_t first = R32(fw.mgr + 8);
        LOGI("xl fireworks: phase %d t %.1f on %d emitters %zu sprites %u; first (%.0f %.0f %.0f) tex %u pal %u; "
             "eye (%.0f %.0f %.0f) target (%.0f %.0f %.0f)",
             fw.phase, fw.t, fw.enabled, fw.emitters.size(), R32(fw.mgr + 0x14), first ? F(first + 0x38) : 0.0f,
             first ? F(first + 0x3C) : 0.0f, first ? F(first + 0x40) : 0.0f,
             first ? ::kernel::G<uint8_t>(first + 0x64) : 0u, first ? ::kernel::G<uint8_t>(first + 0x65) : 0u,
             F(fw.ctx), F(fw.ctx + 4), F(fw.ctx + 8), F(fw.ctx + 0x10), F(fw.ctx + 0x14), F(fw.ctx + 0x18));
    }
    if (fw.enabled) {   // light 2's colour (XL 0x247410)
        F(fw.ctx + 0x390) = std::min(lr, 0.7f);
        F(fw.ctx + 0x394) = std::min(lg, 0.7f);
        F(fw.ctx + 0x398) = std::min(lb, 0.7f);
    }
}

void Draw(X86Context& ctx, Fireworks& fw) {
    if (!fw.enabled || !R32(fw.mgr + 0x14)) return;
    static int draws = 0;
    if (++draws % 120 == 1) LOGI("xl fireworks: drawing %u sprites", R32(fw.mgr + 0x14));
    uint32_t c = fw.ctx;
    CallGuest(ctx, 0x105B10, {1});
    CallGuest(ctx, 0x105B90, {2});   // ONE / ONE: XL's additive GS ALPHA 0x68
    CallGuest(ctx, 0x105AF0, {0});
    CallGuest(ctx, 0x108FF0, {c, 0});
    CallGuest(ctx, 0x11CFD0, {c});
    CallGuest(ctx, 0x11D570, {c + 0x448, c, fw.mgr});
    CallGuest(ctx, 0x108FF0, {c, 1});
    CallGuest(ctx, 0x105AF0, {1});
    CallGuest(ctx, 0x105B10, {0});
    CallGuest(ctx, 0x105B90, {0});
}

}  // namespace

namespace dw3 {

bool XlShot78();   // src/game/xl_celebration.cpp
bool XlShot86();

// a cut's setup end (src/game/xl_celebration.cpp): cut 9 passes its module's manager (+0x1D78), cut 10 none
void XlFireworksStart(X86Context& ctx, int cut, uint32_t scene_ctx, uint32_t mgr) {
    std::lock_guard<std::mutex> lock(g_lock);
    Fireworks& fw = g_fw[cut == 9 ? 0 : 1];
    fw = Fireworks{};
    fw.ctx = scene_ctx;
    if (!mgr) {
        static uint32_t own = mem::AllocSystem(0x18, 16);
        mgr = own;
    }
    fw.mgr = mgr;
    uint32_t heap = kChunkLoader + R32(kChunkLoader + 0xDC) * 0x28 + 0x14;
    CallGuest(ctx, 0x11D050, {heap, mgr, 0x100});
    std::vector<int> data;
    if (cut == 9) {   // XL's cut-1 preload: {0 or 1, 2, 3, 4, 7}
        int r = (g_rng() & 1) ? 0 : 1;
        fw.types = {r, 2, 3, 4, 7};
        data = {r, 2, 7};
        fw.script = kScript9;
        fw.steps = int(std::size(kScript9));
    } else {   // {0, 1, 2, 3, 4, 7, 6, 8 or 9}
        int b = ((g_rng() >> 1) & 1) ? 9 : 8;
        fw.types = {0, 1, 2, 3, 4, 7, 6, b};
        data = {0, 1, 2, 6, 7, b};
        fw.script = kScript10;
        fw.steps = int(std::size(kScript10));
    }
    fw.ran.assign(size_t(fw.steps), false);
    LoadPacks(ctx, fw, data);
    fw.on = true;
    LOGI("xl fireworks: cut %d, %zu types, first texture %u", cut, fw.types.size(), fw.tex[data[0]][0]);
}

// another XL pack (cut 8 shot 71, src/game/xl_celebration.cpp) registered in place by the next 0xF7AD0
void XlPackInPlace(bool on) {
    g_in_place = on;
}

void XlFireworksStop() {
    std::lock_guard<std::mutex> lock(g_lock);
    g_fw[0].on = g_fw[1].on = false;
}

}  // namespace dw3

// [[hook]] at 0x11854D (cut 9 frame, after the camera; ebx = this, esi = camera phase): update, light step
void Dw3XlFw9Update(X86Context& ctx, uint8_t* base) {
    (void)base;
    std::lock_guard<std::mutex> lock(g_lock);
    if (dw3::XlShot78() && g_fw[0].on) Update(ctx, g_fw[0], int(ctx.esi));
}

// [[hook]] at 0x11891F (cut 9 frame, after its own sprites): the bursts
void Dw3XlFw9Draw(X86Context& ctx, uint8_t* base) {
    (void)base;
    std::lock_guard<std::mutex> lock(g_lock);
    if (dw3::XlShot78() && g_fw[0].on) Draw(ctx, g_fw[0]);
}

// [[hook]] at 0x11ACD3 (cut 10 frame, after the camera; [esp+0x3C] = the clip's done flag): update, light step
void Dw3XlFw10Update(X86Context& ctx, uint8_t* base) {
    (void)base;
    std::lock_guard<std::mutex> lock(g_lock);
    if (dw3::XlShot86() && g_fw[1].on) Update(ctx, g_fw[1], R32(ctx.esp + 0x3C) ? 1 : 0);
}

// [[hook]] at 0x11AFB3 (cut 10 frame, after the 3D draws; [esp+0x30] = done): the bursts while the clip runs
void Dw3XlFw10Draw(X86Context& ctx, uint8_t* base) {
    (void)base;
    std::lock_guard<std::mutex> lock(g_lock);
    if (dw3::XlShot86() && g_fw[1].on && !R32(ctx.esp + 0x30)) Draw(ctx, g_fw[1]);
}

// [[hook]] at 0xF7A6C (texture-pack registration: write-combined?), on_true 0xF7A72 (register in place): our packs
bool Dw3XlFwPackInPlace(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    return g_in_place;
}
