// XL's -CIRCUIT- celebrations: animation fixes for XL's scripts (notes/xl_celebrations.md, "Animation fixes").
// - Quaternion FCVD motions. XL's chunk converter (XL 0x63CA40) gives an FCVD chunk with a channel-0x21 track (one
//   rotation quaternion per bone, XL's new track mode 4) its own motion type 2, played by XL 0x63A270; the Xbox's
//   converter (0x10C840) has no channel 0x21 (its table 0x10CA5C drops it), keeps only the translation tracks and its
//   FCVD player (0x10A040) poses every bone with the model's rest rotation: a T-pose. XL-only shots use such chunks
//   for Dong Zhuo in cut 4 shot 29 (XL sector 0x15AE) and the scene's own character in cut 3 shot 20 part 3 (0x17AD).
// - Cast code 0x82 (XL 0x84) in group 7 (cut 8). The engine's cast loop replaces 0x82 with the same slot of group 0
//   (0xF4906); XL (0x5D9008) takes group 6's slot (cut 7) for group 7. Zhu Rong's variant 3 has cut 7 [36, random,
//   35] and cut 8 [36, 0x82, 35]: the Xbox copied group 0's empty slot 1 (160) and crashed loading cut 8.
#include <cmath>
#include <cstdint>

#include "core/log.h"
#include "game/xl_celebration.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace {

using ::kernel::R32;
using namespace dw3::xlc;

float F32(uint32_t a) { return ::kernel::G<float>(a); }
uint32_t U16(uint32_t a) { return ::kernel::G<uint16_t>(a); }
uint32_t U8(uint32_t a) { return ::kernel::G<uint8_t>(a); }

// a scalar FCVD track at `t` (16-byte header: byte 4 mode, byte 5 channel, word 6 bone; keys from +0x10, each
// {u16 dwords to the next, u16 frame, floats}) at `frame`, as the Xbox's 0x109AE0 for modes 0 (step) and 3 (quadratic:
// a + b f + c f^2 in the absolute frame); the key is the first whose frame + 1e-6 >= frame
float Track(uint32_t t, float frame) {
    uint32_t k = t + 0x10;
    for (int guard = 0; guard < 4096 && float(U16(k + 2)) + 1e-6f < frame; guard++) {
        uint32_t next = U16(k);
        if (!next) break;
        k += next * 4;
    }
    if (U8(t + 4) == 3) return F32(k + 4) + frame * (F32(k + 8) + frame * F32(k + 0xC));
    return F32(k + 4);
}

struct Quat {
    float x, y, z, w;
};

Quat Slerp(Quat a, Quat b, float s) {
    float c = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    if (c < 0.0f) {
        c = -c;
        b = {-b.x, -b.y, -b.z, -b.w};
    }
    float ka = 1.0f - s, kb = s;
    if (1.0f - c > 1e-5f) {
        float ang = std::acos(c), sn = std::sin(ang);
        ka = std::sin(ka * ang) / sn;
        kb = std::sin(kb * ang) / sn;
    }
    Quat q{a.x * ka + b.x * kb, a.y * ka + b.y * kb, a.z * ka + b.z * kb, a.w * ka + b.w * kb};
    float n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (n > 0.0f) q = {q.x / n, q.y / n, q.z / n, q.w / n};
    return q;
}

// XL's channel-0x21 track (mode 4): u32 key count at +8, u32 frames from +0x10, then (x, y, z, w) quaternions on the
// next 16-byte row; XL 0x63A3C0: the first key up to its frame, else slerp (XL 0x636650) between the keys around it
Quat QuatTrack(uint32_t t, float frame) {
    uint32_t n = R32(t + 8);
    if (!n || n > 0x10000) return {0, 0, 0, 1};
    uint32_t fr = t + 0x10, qs = fr + ((n + 3) / 4) * 16;
    auto key = [&](uint32_t i) { return Quat{F32(qs + 16 * i), F32(qs + 16 * i + 4), F32(qs + 16 * i + 8), F32(qs + 16 * i + 12)}; };
    if (frame <= float(R32(fr))) return key(0);
    for (uint32_t i = 1; i < n; i++) {
        float f1 = float(R32(fr + 4 * i));
        if (frame <= f1) {
            float f0 = float(R32(fr + 4 * i - 4));
            return Slerp(key(i - 1), key(i), f1 > f0 ? (frame - f0) / (f1 - f0) : 1.0f);
        }
    }
    return key(n - 1);   // past the last key (XL leaves the previous value): hold the last
}

}  // namespace

// [[hook]] at 0x10A040 (the FCVD player, cdecl (model bone data, motion, frame), ecx = the instance's bone matrices,
// stride 0x50), on_true 0x10A0B6 (its ret): a chunk with quaternion tracks (XL's motion type 2) is posed here as XL
// 0x63A270 does: per bone M = scale (tracks 0-2 or the model's +4) x rotation (the quaternion, D3DX layout and matrix
// as the Xbox's FCVQ player 0x10AD30 / 0xF3B13 use, the data XL's FCVQ and this share) with translation (tracks 6-8 or
// the model's +0x1C)
bool Dw3XlFcvdQuat(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!XlScript()) return false;
    uint32_t defs = R32(ctx.esp + 4), mot = R32(ctx.esp + 8);
    float frame = F32(ctx.esp + 0xC);
    uint32_t chunk = mot ? R32(mot) : 0, bones = mot ? U16(mot + 0xC) : 0;
    if (!chunk || !bones || bones > 128) return false;
    uint32_t quat[128] = {}, tracks = U16(chunk + 0xE);
    bool any = false;
    for (uint32_t j = 0; j < tracks; j++) {   // the converter (0x10C840) made the offsets pointers
        uint32_t t = R32(chunk + 0x10 + 4 * j);
        if (!t || U8(t + 5) != 0x21) continue;
        uint32_t b = U16(t + 6);
        if (b < bones) quat[b] = t, any = true;
    }
    if (!any) return false;
    static uint32_t s_logged = 0;
    if (s_logged != chunk) {
        s_logged = chunk;
        LOGI("xl celebration: quaternion FCVD motion %08X, %u bones, %u frames", chunk, bones, U16(mot + 0xE));
    }
    if (float(int(U16(mot + 0xE)) - 1) < frame) return true;   // past its end: 0x10A040 leaves the pose as it was
    uint32_t per = R32(mot + 4), out = ctx.ecx;
    for (uint32_t i = 0; i < bones; i++) {
        uint32_t d = defs + 0x28 * i, tb = per ? per + 0x28 * i : 0;
        auto chan = [&](uint32_t off, uint32_t def) {
            uint32_t t = tb ? R32(tb + off) : 0;
            return t ? Track(t, frame) : F32(d + def);
        };
        float sc[3] = {chan(0x18, 4), chan(0x1C, 8), chan(0x20, 0xC)};
        float tr[3] = {chan(0xC, 0x1C), chan(0x10, 0x20), chan(0x14, 0x24)};
        Quat q = quat[i] ? QuatTrack(quat[i], frame) : Quat{0, 0, 0, 1};
        float m[16] = {1 - 2 * (q.y * q.y + q.z * q.z), 2 * (q.x * q.y + q.z * q.w), 2 * (q.x * q.z - q.y * q.w), 0,
                       2 * (q.x * q.y - q.z * q.w), 1 - 2 * (q.x * q.x + q.z * q.z), 2 * (q.y * q.z + q.x * q.w), 0,
                       2 * (q.x * q.z + q.y * q.w), 2 * (q.y * q.z - q.x * q.w), 1 - 2 * (q.x * q.x + q.y * q.y), 0,
                       tr[0], tr[1], tr[2], 1};
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 3; c++) m[4 * r + c] *= sc[r];
        for (int k = 0; k < 16; k++) ::kernel::G<float>(out + 0x50 * i + 4 * k) = m[k];
    }
    return true;
}

// [[hook]] at 0xF4906 (the engine's cast loop, `mov eax,[ebx]; mov [ecx],eax` for a 0x82 slot: ecx = the slot, ebx =
// group 0's slot, esi = the group), on_true 0xF490A: XL 0x5D9018 takes group 6's slot for group 7 (cut 8)
bool Dw3XlCastCopy(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!XlScript() || ctx.esi != 7) return false;
    uint32_t v = R32(ctx.ecx - 0x28);
    ::kernel::G<uint32_t>(ctx.ecx) = v;
    ctx.eax = v;
    LOGI("xl celebration: cut 8 slot %u takes cut 7's %u (cast code 0x82)", (ctx.ecx - 0x5A45A8 - 7 * 0x28) / 4, v);
    return true;
}
