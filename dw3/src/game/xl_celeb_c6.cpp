// XL's -CIRCUIT- celebrations: XL's changes to cut 9's shared shots 73 / 74 / 75 (Xbox 55 / 56 / 57) for XL's scripts
// (notes/xl_celeb_cut6.md; Diao Chan, scene 0x20, plays 74 in variant 1 and 75 in variant 2, kingdom 3).
// - Shot 74 (Xbox 56): XL's set-up (XL 0x6022BC) takes group 8's first item only under kingdom 3, else its first
//   three; the Xbox takes five (0x118AAF). The Xbox's kingdom stages hold the seats slots 1-4 sit on; kingdom 3's night
//   field (background 0xE) has none, so XL shows the dancer alone there.
// - Shots 73-75 (XL 0x601B28): under kingdom 3 XL moves eye and target 20 units along the camera's y axis after the
//   per-frame camera (0x635B10(scene, 0, 20)). The cameras are made for characters posed 20 units up (pose mode 1,
//   kingdoms 0-2); kingdom 3 poses them at 0, and the shift keeps the framing. XL's world is the Xbox's with y negated
//   (XL 0x5E1490 mode 1 gives y = -(Xbox 0x10BCF0's)), so XL's +20 along its camera y (world +y, hint (0, 1, 0)) is
//   20 units DOWN on the Xbox: -20 along the Xbox view's column 1 (camera up). The Xbox lacks it: the Qiaos sit 20
//   units low in a narrow close-up (heads at the bottom edge). (The dropped cut-1 hook 0x11274B added +20: the wrong
//   sign, hence the camera "far above the Qiaos".)
#include <cstdint>

#include "core/log.h"
#include "game/xl_celebration.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace {

using ::kernel::R32;
using namespace dw3::xlc;

constexpr uint32_t kKey9 = 0x5A45A0, kGroup8 = 0x5A46E8;
constexpr uint32_t kBuildView = 0x10DF80, kUpHint = 0x26B0EC;   // view s+0x40 and view*proj s+0xC0 from eye/target/roll

void Put(uint32_t a, uint32_t v) { ::kernel::G<uint32_t>(a) = v; }

// XL 0x635B10(scene, 0, 20) in Xbox terms: eye and target 20 units down along the camera's up (view column 1)
void CameraDown20(X86Context& ctx, uint32_t sc) {
    auto F = [](uint32_t a) -> float& { return ::kernel::G<float>(a); };
    const float up[3] = {F(sc + 0x44), F(sc + 0x54), F(sc + 0x64)};
    for (uint32_t i = 0; i < 3; i++) {
        F(sc + 4 * i) -= 20.0f * up[i];
        F(sc + 0x10 + 4 * i) -= 20.0f * up[i];
    }
    ::kernel::CallGuest(ctx, kBuildView, {sc, kUpHint});
}

}  // namespace

// [[hook]] at 0x118AAF (cut 9 set-up: shot 56's item case; esi = this, ebp = 1, items 0xA0 and flags 0 already),
// on_true 0x118B7E: XL 74's cast, group 8's first item under kingdom 3, else its first three; flag slot 0, one phase
bool Dw3XlC9Shot74Items(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!XlScript() || R32(kKey9) != 56) return false;
    uint32_t self = ctx.esi, n = R32(kKingdomAddr) == 3 ? 1 : 3;
    for (uint32_t k = 0; k < n; k++) Put(self + 0x1C + 4 * k, R32(kGroup8 + 4 * k));
    Put(self + 0x14, n);
    Put(self + 0x18, 1);
    Put(self + 0x1D4C, 1);
    LOGI("xl celebration: cut 9 shot 56 as XL's 74: %u of group 8 (kingdom %u)", n, R32(kKingdomAddr));
    return true;
}

// [[hook]] at 0x118520 (cut 9 frame, just after the camera 0x10D410; ebx = this, its 3 args still pushed): XL's
// kingdom-3 camera shift for shots 73-75 (XL 0x601B28)
void Dw3XlC9CameraShift(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t key = R32(kKey9);
    if (!XlScript() || R32(kKingdomAddr) != 3 || key < 55 || key > 57) return;
    CameraDown20(ctx, R32(ctx.ebx + 4));
}

// [[hook]] at 0x11274B (cut 1 frame, after the camera 0x10D410; esi = this): the same shift, which XL does in every
// cut-1 shot under kingdom 3 (XL 0x5F33B0). Replaces the dropped Dw3XlC1CameraLift (wrong sign); optional, see
// notes/xl_celeb_c6_hooks.toml.
void Dw3XlC1CameraShift(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!XlScript() || R32(kKingdomAddr) != 3) return;
    CameraDown20(ctx, R32(ctx.esi + 4));
}
