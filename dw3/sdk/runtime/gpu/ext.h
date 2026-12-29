#pragma once
// A game's additions to the D3D12 renderer: hooks at fixed points of the console path, none of which run without one
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d12.h>
#include <wrl/client.h>

#include <cstdint>
#include <memory>
#include <vector>

#include "gpu/shaders.h"
#include "gpu/state.h"
#include "gpu/texture.h"

namespace gpu {

// a console surface the renderer draws into
struct Target {
    Microsoft::WRL::ComPtr<ID3D12Resource> res;
    bool depth = false;
    uint32_t gw = 0, gh = 0, w = 0, h = 0;
    uint32_t view = 0;
    D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_COMMON;
    uint32_t data = 0, bytes = 0;
    uint64_t epoch = 0, sig = 0;  // last lock seen, guest memory as last matched
    uint64_t marks = 0;           // DirtyMarks when the lock was last looked up
    bool drawn = false;           // the GPU wrote it since the last readback
    std::vector<uint8_t> read;    // what Sync left in guest memory
    Microsoft::WRL::ComPtr<ID3D12Resource> fb;  // copy read by draws that sample the target they render to
    D3D12_RESOURCE_STATES fb_state = D3D12_RESOURCE_STATE_COPY_DEST;
    DXGI_FORMAT fmt = DXGI_FORMAT_B8G8R8A8_UNORM;
    float range = 1;         // colour held divided by it until the extension resolves the target
    uint64_t tag = ~0ull;    // the extension's
};

// what the renderer lends an extension, on the render thread
class Context {
public:
    virtual ID3D12Device* Device() = 0;
    virtual ID3D12GraphicsCommandList* List() = 0;
    virtual void Transition(ID3D12Resource* r, D3D12_RESOURCE_STATES& cur, D3D12_RESOURCE_STATES want) = 0;
    virtual void Release(Microsoft::WRL::ComPtr<ID3D12Resource> r) = 0;  // once the GPU is past this frame
    virtual D3D12_CPU_DESCRIPTOR_HANDLE View(const Target& t) = 0;       // a colour target's RTV
    virtual void Unbind() = 0;                                           // the next draw binds its targets again
    virtual ID3D12Resource* Feedback(Target& t) = 0;                     // a copy of t to read while drawing to it
    // src over the bound viewport; taps per axis, colour times mul
    virtual void Blit(ID3D12Resource* src, DXGI_FORMAT fmt, const float uvrect[4], bool gamma, bool alpha, uint32_t taps, float mul,
                      DXGI_FORMAT rtv) = 0;
    // a full screen pass: hlsl holds vs and entry, src is t0 to t2, p is b1, blend >= 0 blends by that factor
    virtual void Pass(const char* hlsl, const char* entry, DXGI_FORMAT rtv, D3D12_CPU_DESCRIPTOR_HANDLE rh, uint32_t w, uint32_t h,
                      ID3D12Resource* const src[3], const DXGI_FORMAT fmt[3], const float p[8], float blend) = 0;
    virtual void Capture(Target& t, const char* tag, float mul) = 0;  // F3: saves t as NNNN_tag_data
    virtual float Scale() const = 0;                                  // render scale
    virtual void GuestSize(uint32_t& w, uint32_t& h) const = 0;       // the title's back buffer
    virtual uint64_t Presents() const = 0;
};

// dynamic shadows' look (Extension::ShadowSettings), lengths in the title's units
struct ShadowLook {
    float reach = 2000;   // half the width of the ground covered, ahead of the camera
    float slant = 0.6f;   // a shadow's length to its caster's height, at least: a high sun is brought down to it
    float dark = 0.5f;    // 0 none, 1 black
    uint32_t size = 4096;   // the depth map's side in texels: finer edges, more work
};
enum ShadowRole {
    kShadowNone,
    kShadowCaster,
    kShadowCutout,  // scenery: a caster whose texture has holes (leaves, fences). Casts only in a view with ground
    kShadowGround,  // the ground under it. A view with none is a room's inside: its roof would shade everything
    kShadowApply,   // the title's own shadow: replaced
    kShadowUnder    // drawn after everything that casts: the shadows go under it, and it stays
};

class Extension {
public:
    virtual ~Extension() = default;
    virtual const ShaderHooks* Shaders() const { return nullptr; }
    // settings at init and each present; true remakes every target
    virtual bool Settings() { return false; }
    // after Init, and after the targets were dropped for a remake
    virtual void Reset(Context&) {}
    // true when no per-draw hook (Bound, Constants) records commands: the renderer keeps the draw's pipeline, root
    // constants, tables, viewport and blend factor bound across them instead of setting them all again every draw
    virtual bool KeepsBindings() const { return false; }
    // false when Constants neither reads nor edits the vertex registers (it gets vsc null): a draw with the last
    // draw's registers then reuses their upload instead of getting a copy of its own
    virtual bool UsesVertexConstants() const { return true; }
    // a surface looked up as a target: false leaves it unbound, key picks another copy of it
    virtual bool TargetKey(const Surface&, bool /*depth*/, uint64_t& /*key*/) { return true; }
    // a new target: scale from the render scale, fmt of a colour target
    virtual void MakeTarget(const Surface&, bool /*depth*/, uint32_t /*gw*/, uint32_t /*gh*/, float& /*scale*/, DXGI_FORMAT& /*fmt*/) {}
    virtual void BeginDraw(const State&) {}
    virtual void EndDraw() {}
    // targets bound for a draw; true binds them again
    virtual bool Bound(Context&, const State&, Target* /*rt*/, Target* /*ds*/, bool /*pretransformed*/) { return false; }
    // stage samples surface data: key picks the copy, k its texels per render scale texel, box allows the spread taps
    virtual void Sample(uint32_t /*data*/, bool /*depth*/, int /*stage*/, uint64_t& /*key*/, float& /*k*/, bool& /*box*/) {}
    // bound: the target, or a texture with the flags Decoded gave it
    virtual void Sampled(const TextureDesc&, const Target*, uint8_t /*flags*/, TexInfo&) {}
    // a guest texture bound at stage, before Sampled: its name, the hash texture dumps and packs know its bytes by
    virtual void SampledName(int /*stage*/, uint64_t /*name*/) {}
    // a texture level decoded for upload
    virtual void Decoded(const TextureDesc&, const FormatInfo&, uint32_t /*face*/, uint32_t /*level*/, const std::vector<uint8_t>& /*px*/,
                         uint32_t /*pitch*/, uint8_t& /*flags*/) {}
    // a draw's constants: the vertex registers as uploaded, DrawConstants::ext; src_blend 1 without blending
    virtual void Constants(float (*/*vsc*/)[4], float* /*ext*/, const Target* /*rt*/, uint32_t /*src_blend*/) {}
    // after a model's draw: flags to add to stage 0's TexInfo for a second draw of it grown behind itself, an outline
    // (OutlineHlsl); 0 none
    virtual uint8_t Outline() const { return 0; }
    // dynamic shadows, of what stands before the camera of registers 106-109 lit from 114: a draw that casts one, or one
    // that comes after everything that casts
    virtual ShadowRole Shadow(const State&) const { return kShadowNone; }
    virtual void ShadowSun(float (&/*direction*/)[4]) const {}   // the light a view's shadows fall from, as its models have it
    virtual ShadowLook ShadowSettings() const { return {}; }
    // a target with range other than 1 is read, copied or presented
    virtual void Resolve(Context&, Target&) {}
};

inline std::unique_ptr<Extension> g_extension;

// before the backend is made
inline void SetExtension(std::unique_ptr<Extension> e) {
    g_extension = std::move(e);
    g_shader_hooks = g_extension ? g_extension->Shaders() : nullptr;
}

}  // namespace gpu
