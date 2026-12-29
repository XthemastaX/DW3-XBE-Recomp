#pragma once
#include <cstdint>
#include <memory>
#include <vector>

#include "gpu/state.h"

namespace gpu {

// What the renderer uploads a console texture format as
enum class Host : uint8_t { BGRA8, BC1, BC2, BC3, R32F, R16Unorm, None };

struct FormatInfo {
    const char* name;
    uint8_t bits;      // per texel, 4 or 8 bytes per block for the DXT formats
    bool swizzled;     // Morton order in memory
    bool compressed;   // 4x4 blocks
    bool depth;
    Host host;
};

const FormatInfo& Format(uint32_t xbox_format);

// a D3DPixelContainer decoded
struct TextureDesc {
    uint32_t data = 0;  // guest virtual address of level 0
    uint32_t format = 0;
    uint32_t width = 1, height = 1, depth = 1, levels = 1;
    uint32_t pitch = 0;  // linear formats only
    bool cube = false;
    bool linear = false;
};

bool Describe(uint32_t header, TextureDesc& out);
bool DescribeSurface(const Surface& s, TextureDesc& out);
uint32_t LevelSize(const TextureDesc& d, uint32_t level);
uint32_t LevelOffset(const TextureDesc& d, uint32_t level);
uint32_t FaceSize(const TextureDesc& d);  // cube face stride
uint32_t TotalSize(const TextureDesc& d);

// converts one level (one face) from guest memory into what Host describes, rows tightly packed
void DecodeLevel(const TextureDesc& d, uint32_t level, uint32_t face, const uint8_t* guest, const uint32_t* palette,
                 std::vector<uint8_t>& out, uint32_t& row_pitch);

uint32_t LinearColorFormat(uint32_t fmt);
uint32_t LinearDepthFormat(uint32_t fmt);
void SurfaceSize(const Surface& s, uint32_t& w, uint32_t& h);

// CopyRects done in guest memory, false when the formats do not allow it
bool CopySurfaceMemory(const Surface& src, const Surface& dst, uint32_t count, uint32_t rects, uint32_t points);

// the title locked a resource, the next bind re-uploads it
void MarkDirty(uint32_t resource);
uint64_t DirtyEpoch(uint32_t data_va);
// MarkDirty calls so far, any resource: unchanged since a look means every DirtyEpoch is as it was then
uint64_t DirtyMarks();

// Live overlays (KK2002 body damage, 27 Nov 2026): a game supplies a BGRA image drawn in place of one guest texture,
// by its level 0 address. It applies only while that texture still has the format, size and first bytes it had when
// the image was made (guest_sig: Hash of its first 256 bytes), so memory reused for another texture never shows it.
struct OverlayImage {
    uint32_t width = 0, height = 0;           // level 0
    std::vector<std::vector<uint8_t>> levels;  // BGRA rows tightly packed, level 0 first
    uint32_t format = 0, gw = 0, gh = 0;       // the guest texture's format and size
    uint64_t guest_sig = 0;
    bool cells = false;   // a finer sheet of letters: a quad samples its cell to the very edge, not to the console's outer pixel centres
    uint8_t flags = 0;    // only over the texture's copies with all these flags (Extension::Decoded's, one a palette)
    // levels is one level holding only this part of the image, all that is ever drawn of it; no size: the whole image
    uint32_t part_x = 0, part_y = 0, part_w = 0, part_h = 0;
};
// any thread; null removes the overlay. copy: a texture drawn with a few palettes has an overlay for each, 0 to 3, the one
// Extension::Decoded gave in its flags' top two bits
void SetOverlay(uint32_t data_va, std::shared_ptr<const OverlayImage> img, uint8_t copy = 0);
// the overlay for data_va and its version (bumped by every SetOverlay), null without one
std::shared_ptr<const OverlayImage> GetOverlay(uint32_t data_va, uint64_t& version, uint8_t copy = 0);
bool AnyOverlay();
uint64_t OverlaySig(uint32_t data_va);  // the guest_sig of the bytes there now

// vertex declarations and pixel shader constant routing, both follow the XDK's definitions
void ParseDeclaration(VertexShader& vs);
// SetPixelShaderConstant: the stages of the current shader mapped to these registers take the values
void ApplyPixelConstants(State& s, uint32_t first, uint32_t count);
uint32_t PackColor(const std::array<float, 4>& c);

}  // namespace gpu
