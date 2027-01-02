// True 16:9 for Dynasty Warriors 3 (aspect "16:9-wide"), after KK2002's: a renderer extension that keeps 2D in its
// 4:3 shape in the middle of a 16:9 frame.
//
// 3D gets a wider camera from the game itself (src/game/taller_view.cpp: the battle camera's projection aspect times
// 4/3, its vertical view kept), so the frame is rendered squeezed and, shown at 16:9, stretched back. DW3's 2D (HUD,
// text, menus, movies) is screen space (XYZRHW): those vertices are squeezed toward the target's centre here. In a
// battle frame only the HUD is, the screen space quads at depth 0.0005 or less (State::rhw_max_z, set by the battle
// hooks): weapon trails are 3D the game projects itself with the wide camera, and full screen layers sit at depth 1.
// Untextured 2D (fades, the dialogue and subtitle bands) keeps vertices on the old 4:3 edges on the new ones, so it
// still spans the screen. Outside battles, fixed function 3D with the game's 4:3 projection (the blue stage picture
// before a battle) is squeezed too. Full width frame copies (the screen effects: the frame drawn through a texture)
// stay whole: in battles they fill the taller view; elsewhere (Opening Edit) a draw sampling a whole frame is one. With widescreen_hud_edges the battle HUD's side pieces go to the screen's edges (left ones
// left, right ones right, each keeping its shape; the SDK picks the side per draw, rhwz.z) and the middle (dialogue,
// banners) stays centred.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "app/app.h"
#include "common/settings_ui.h"
#include "gpu/ext.h"

namespace dw3 {

void SharpTextDecoded(const gpu::TextureDesc& d, const std::vector<uint8_t>& px, uint32_t pitch);   // sharp_text.cpp
bool KeySharpDecoded(const gpu::TextureDesc& d, const std::vector<uint8_t>& px, uint32_t pitch);   // src/game/key_sharp.cpp
int SharpNamesDecoded(const gpu::TextureDesc& d, const std::vector<uint8_t>& px, uint32_t pitch);   // sharp_names.cpp
bool HuTaoTexture(uint32_t data, uint32_t format, uint32_t w, uint32_t h);   // src/game/hutao.cpp
bool KafkaTexture(uint32_t data, uint32_t format, uint32_t w, uint32_t h);   // src/game/kafka.cpp
bool RaidenTexture(uint32_t data, uint32_t format, uint32_t w, uint32_t h);   // src/game/raiden.cpp
bool GuinaifenTexture(uint32_t data, uint32_t format, uint32_t w, uint32_t h);   // src/game/guinaifen.cpp

namespace {

uint32_t g_shadows = kShadowsNone;  // dynamic shadows (settings.toml)
uint32_t g_shadow_quality = kShadowsNormal;
// for trying looks: DW3_SHADOW="reach slant dark"
const gpu::ShadowLook g_look = [] {
    gpu::ShadowLook l;
    if (const char* e = std::getenv("DW3_SHADOW")) (void)std::sscanf(e, "%f %f %f", &l.reach, &l.slant, &l.dark);
    return l;
}();

constexpr float kSqueeze = 0.75f;  // (4/3) / (16/9)
bool g_hud_edges = false;  // the battle HUD at the screen's edges instead of 4:3 in the middle (settings.toml)

// Cel-shading, for the Hu Tao costume's draws alone (kToon in the texture's flags, the bits an extension owns). The game
// lights a character per vertex: ambient c24 + sun c21 x N.L + a rim light in blue only, so the green channel gives N.L
// back per pixel. It is cut into two steps with a crisp edge; her face (the sheet's lower right quarter) stays evenly lit.
// ext.x / ext.z carry the two colours' green (the widescreen code reads them only where ext.y < 1). kLine: the outline's
// draw, the same texture darkened.
constexpr uint8_t kToon = 1, kLine = 2;
constexpr int kAmbient = 96 + 24, kSun = 96 + 21;   // vertex registers
const char* const kToonHlsl = R"(if (ext.z > 0.01) {
    float n = (v0.g - ext.x) / ext.z, e = max(fwidth(n) * 0.75, 0.01);
    bool sheet = texsize[0].y > 900;
    float2 at = tc0.xy / (tc0.w ? tc0.w : 1);
    float lit = sheet && at.x > 0.5 && at.y > 0.5 ? 1 : smoothstep(0.14 - e, 0.14 + e, n);
    v0.rgb = saturate((v0.rgb + ext.z * (lerp(0.4, 0.64, lit) - n)) * lerp(float3(1.06, 0.95, 0.92), 1, lit));  // a warm shadow
}
)";
const char* const kLineHlsl = "t0.rgb *= float3(0.28, 0.2, 0.22);\n";

// A menu's piece (kMenuTall's mark), smoothed: the see-through parts of the menus' sheets are white, which the filter
// mixes into the edge beside them, a pale rim round every bar and box. Each of the four texels counts by its alpha here
// instead. The four are read at the corner they share, so the hardware picks the same ones; shrunk pieces stay as they are.
constexpr uint8_t kClean = kLine;   // kLine without kToon
const char* const kCleanHlsl = R"({
    float2 size; tex0.GetDimensions(size.x, size.y);
    float2 at = clampuv(tc0.xy + texsize[0].zw, uvclamp[0]) * size - 0.5, base = floor(at), f = at - base;
    float2 across = fwidth(tc0.xy) * size, corner = (base + 1) / size;
    if (max(across.x, across.y) <= 1) {
        float4 w = float4((1 - f.x) * f.y, f.x * f.y, f.x * (1 - f.y), (1 - f.x) * (1 - f.y)) * tex0.GatherAlpha(smp0, corner);
        float sum = dot(w, 1);
        if (sum > 1e-4) t0.rgb = float3(dot(w, tex0.GatherRed(smp0, corner)), dot(w, tex0.GatherGreen(smp0, corner)), dot(w, tex0.GatherBlue(smp0, corner))) / sum;
    }
}
)";

struct WideHooks : gpu::ShaderHooks {
    std::string Fetched(const gpu::TexInfo& t, int stage) const override {
        if (!stage && (t.flags & (kToon | kLine)) == kClean) return kCleanHlsl;
        if (stage || !(t.flags & kToon)) return {};
        return std::string(kToonHlsl) + (t.flags & kLine ? kLineHlsl : "");
    }
    // ext.y < 1: squeeze screen space x toward the target's centre by ext.y, for vertices at depth ext.z or less (in
    // the depth units p.z holds); ext.x 1: an untextured draw, whose vertices on the old edges go to the new ones.
    // rhwz.z 3: a full width frame copy, never squeezed; the SDK stretches its lines to the taller view and its texture
    // lines (texel units, a linear texture) go the same way, in 4:3 too. rhwz.z 4: a name or life bar over a character,
    // where the game's own (wide) projection put it: squeezed toward its left edge (rhwz.w; a name and its bar start
    // together), so it keeps its shape. rhwz.z 10 + a: a menu piece squeezed toward console x a (with the HUD at the
    // edges), so a panel off the 4:3 middle can sit in the 16:9 screen's middle (src/game/taller_view.cpp)
    // ext.w: 1 the HUD or menu at the edges, + 2 a menu's piece from the console's 448 lines to the whole 480 (in any shape)
    std::string VertexOut() const override {
        return "    bool edges = fmod(ext.w, 2) > 0.5;\n"
               "    if (ext.w > 1.5) p.y *= 480.0 / 448.0;\n"
               "    if (rhwz.z > 9.5) { if (ext.y < 1 && p.z <= ext.z) { float a = edges ? (rhwz.z - 10) * surf.x / 640 : surf.x * 0.5; p.x = a + (p.x - a) * ext.y; } }\n"
               "    else if (rhwz.z > 3.5) { if (ext.y < 1) p.x = rhwz.w + (p.x - rhwz.w) * ext.y; }\n"
               "    else if (rhwz.z > 2.5) oT0.y = oT0.y * (1 + rhwz.w) + rhwz.y;\n"
               "    else if (ext.y != 1 && p.z <= ext.z) {\n"
               "        float c = surf.x * 0.5, o = p.x;\n"
               "        float a = edges && rhwz.z > 0.5 ? (rhwz.z > 1.5 ? surf.x : 0) : c;\n"
               "        p.x = a + (p.x - a) * ext.y;\n"
               "        if (ext.x > 0.5 && (abs(o + 0.25) <= 0.75 || abs(o - surf.x + 0.25) <= 0.75)) p.x = o;\n"
               "    }\n";
    }
    // fixed function 3D with the game's 4:3 projection (flat_ below): squeezed toward the centre the same way
    std::string FixedVertexOut() const override {
        return "        if (ext.y < 1) p.x = surf.x * 0.5 + (p.x - surf.x * 0.5) * ext.y;\n";
    }
};

class Widescreen : public gpu::Extension {
public:
    const gpu::ShaderHooks* Shaders() const override { return &hooks_; }
    void Reset(gpu::Context& c) override { c.GuestSize(gw_, gh_); }
    // the per-draw hooks only read the draw's state and write ext: no commands, no vertex registers
    bool KeepsBindings() const override { return true; }
    bool UsesVertexConstants() const override { return false; }
    void BeginDraw(const gpu::State& s) override {
        textured_ = s.textures[0] != 0;
        toon_ = false;
        ambient_ = s.vsc[kAmbient][1];
        sun_ = s.vsc[kSun][1];
        solid_ = s.vsc[kAmbient][3] > 0.99f;   // not faded out by a near camera
        casts_ = s.vsc[kAmbient][3] > 0.5f;    // fading in or out: a shadow for the more solid half
        pre_ = false;
        copy_ = false;
        // a battle frame's HUD sits at depth 0.001 or less (taller_view.cpp Hud), a menu's 2D (the preparation screen,
        // the pause menu; MenuHud) at 0.009 or less: both may go to the screen's edges, only the battle's is the HUD
        battle_ = s.rhw_max_z > 0 && s.rhw_max_z < 0.005f;
        menu_ = s.rhw_max_z >= 0.005f;
        hud_depth_ = s.rhw_max_z * s.zscale;  // p.z of a screen space vertex is its z times zscale
        // outside battles, fixed function 3D whose projection was not widened (the blue stage picture before a battle:
        // a mesh with the game's 4:3 projection) is squeezed like the 2D; the widened cameras give about 16:9
        const auto& proj = s.transforms[3];  // D3DTS_PROJECTION (State keeps the PC numbering)
        zoom_ = s.rhw_zoom_x;
        // a menu's piece laid over what is there by its alpha, smoothed: clean edges (kCleanHlsl)
        constexpr uint32_t kSrcAlpha = 0x302, kLinear = 2;
        clean_ = !battle_ && std::abs(zoom_) == kMenuTall && !(s.vs_handle & 1) && s.simple[gpu::kMBlendEnable >> 2] &&
                 s.simple[gpu::kMSrcBlend >> 2] == kSrcAlpha && s.tss[0][gpu::kTssMagFilter] == kLinear;
        flat_ = !battle_ && !(s.vs_handle & 1) && proj[0] != 0 && std::abs(proj[5] / proj[0]) < 1.6f;
    }
    // outside battles, a draw sampling a whole frame the game drew (a target the size of its back buffer) is a frame copy,
    // the 3D picture itself, so it is not squeezed: Opening Edit's motion blur (a screen space quad) and its finisher
    // swirl (a fixed function mesh with a 4:3 projection)
    void Sampled(const gpu::TextureDesc& d, const gpu::Target* t, uint8_t, gpu::TexInfo& info) override {
        if (!t && (HuTaoTexture(d.data, d.format, d.width, d.height) || KafkaTexture(d.data, d.format, d.width, d.height) ||
                   RaidenTexture(d.data, d.format, d.width, d.height) || GuinaifenTexture(d.data, d.format, d.width, d.height)))
            info.flags |= kToon, toon_ = true;
        else if (!t && clean_ && !info.rect)
            info.flags |= kClean;
        if (t && !t->depth && t->gw == gw_ && t->gh == gh_) copy_ = true;
    }
    bool Bound(gpu::Context&, const gpu::State&, gpu::Target*, gpu::Target*, bool pretransformed) override {
        pre_ = pretransformed;
        return false;
    }
    void Decoded(const gpu::TextureDesc& d, const gpu::FormatInfo&, uint32_t, uint32_t level, const std::vector<uint8_t>& px, uint32_t pitch,
                 uint8_t& flags) override {
        if (level) return;
        SharpTextDecoded(d, px, pitch);
        flags = uint8_t(KeySharpDecoded(d, px, pitch) ? flags | 1 : flags & ~1);   // (kKeysFlag)
        flags = uint8_t((flags & 0x3F) | SharpNamesDecoded(d, px, pitch) << 6);    // (the overlay's copy)
    }
    void Constants(float (*vsc)[4], float* ext, const gpu::Target* rt, uint32_t) override {
        (void)vsc;
        ext[0] = 0;
        ext[1] = 1;
        ext[2] = 0;
        ext[3] = 0;
        if (toon_) {
            ext[0] = ambient_;
            ext[2] = sun_;
            return;
        }
        // a menu's piece over the whole height, 7% wider too when above 0 (src/game/taller_view.cpp Dw3MenuPiece)
        const bool marked = !battle_ && std::abs(zoom_) == kMenuTall;
        const bool tall = marked && pre_ && !copy_ && rt && rt->gw == gw_ && rt->gh == gh_;
        if (tall) ext[3] = 2;
        if (zoom_ != 1 && !marked && pre_ && rt && rt->gw == gw_ && rt->gh == gh_) {   // four screens' displays, in any shape
            ext[1] = zoom_;
            ext[2] = hud_depth_;
            ext[3] = 1;
            return;
        }
        if (app::Get().aspect != 3 || !(pre_ || flat_) || !rt || rt->gw != gw_ || rt->gh != gh_) return;
        if (!battle_ && copy_) return;
        ext[0] = textured_ ? 0.0f : 1.0f;
        ext[1] = tall && zoom_ > 0 ? kSqueeze * kMenuTall : kSqueeze;
        ext[2] = battle_ ? hud_depth_ : 3.0e38f;
        ext[3] = ((battle_ || menu_) && g_hud_edges ? 1.0f : 0.0f) + (tall ? 2.0f : 0.0f);
    }

    // Dynamic shadows: in battles the characters (the models with normals: vertices of 36, 40 and 48 bytes) and the stage's
    // objects (24 or 32 bytes, set in place by a world matrix, c30; the ground's vertices are in the world already) cast.
    // The round discs under the characters (0xB0103411's 16 byte vertices, untextured, no depth written) are what the
    // characters' replace. A cutscene's room (Ma Chao's tent at Tong Gate) is an object alone, far above the stage: with no
    // ground in the view, scenery casts nothing. The discs, the effects and the HUD come after everything solid.
    gpu::ShadowRole Shadow(const gpu::State& s) const override {
        // DW3_SHADOW_AB: none, characters and all by turns of 8 seconds, to compare speeds
        static const bool ab = std::getenv("DW3_SHADOW_AB") != nullptr;
        if (ab) {
            constexpr Shadows turns[] = {kShadowsNone, kShadowsCharacters, kShadowsAll};
            g_shadows = turns[std::chrono::steady_clock::now().time_since_epoch() / std::chrono::seconds(8) % 3];
        }
        if (!g_shadows || !battle_) return gpu::kShadowNone;
        if (!(s.vs_handle & 1)) {
            water_ = 0;
            return gpu::kShadowUnder;
        }
        if (!s.rs[gpu::kRsZEnable]) return gpu::kShadowNone;
        const uint32_t stride = s.streams[0].stride;
        const bool writes = s.simple[gpu::kMZWriteEnable >> 2] != 0;
        if (stride == 16 && !writes && !s.textures[0]) return g_shadows & kShadowsCharacters ? gpu::kShadowApply : gpu::kShadowUnder;
        const bool stage = stride == 24 || stride == 32;
        // Chi Bi's river: drawn after the characters, each piece without depth and then once more with it, and c30 still
        // the last model's: neither an object nor the ground
        if (!writes) {
            if (stage) water_ = s.textures[0];
            return gpu::kShadowNone;
        }
        if (stage && water_ && s.textures[0] == water_) return gpu::kShadowNone;
        const auto* w = &s.vsc[126];
        const bool placed = w[0][3] != 0 || w[1][3] != 0 || w[2][3] != 0;
        if (stage && !placed) return gpu::kShadowGround;
        if (!casts_) return gpu::kShadowNone;
        if (stride == 36 || stride == 40 || stride == 48) return g_shadows & kShadowsCharacters ? gpu::kShadowCaster : gpu::kShadowNone;
        if (stage && g_shadows & kShadowsObjects) return gpu::kShadowCutout;
        return gpu::kShadowNone;
    }
    // The stage's sun shines down (-0.19 -0.96 -0.19). At Chi Bi in flames the game lights everything by the fires in its
    // place, a light that jumps about from one moment to the next and mostly comes from below: the shadows swung round or
    // were gone. They keep the sun's direction.
    void ShadowSun(float (&sun)[4]) const override {
        if (sun[1] <= -0.5f) std::memcpy(sun_dir_, sun, sizeof(sun_dir_));
        else std::memcpy(sun, sun_dir_, sizeof(sun_dir_));
    }
    gpu::ShadowLook ShadowSettings() const override {
        gpu::ShadowLook l = g_look;
        l.size = 2048u << std::min<uint32_t>(g_shadow_quality, kShadowsHigh);
        return l;
    }

    uint8_t Outline() const override { return toon_ && solid_ ? kLine : 0; }

private:
    WideHooks hooks_;
    uint32_t gw_ = 640, gh_ = 480;
    bool textured_ = false, pre_ = false, battle_ = false, menu_ = false, flat_ = false, copy_ = false;
    bool toon_ = false, clean_ = false, solid_ = false, casts_ = false;
    float ambient_ = 0, sun_ = 0;
    float hud_depth_ = 0, zoom_ = 1;
    mutable float sun_dir_[4] = {-0.19245f, -0.96225f, -0.19245f, 0};
    mutable uint32_t water_ = 0;   // its texture
};

}  // namespace

void InstallWidescreen() { gpu::SetExtension(std::make_unique<Widescreen>()); }
uint32_t& DynamicShadows() { return g_shadows; }
uint32_t& ShadowQuality() { return g_shadow_quality; }
bool& HudEdges() { return g_hud_edges; }

}  // namespace dw3
