#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

// Everything the title handed to the XDK Direct3D API, as the API defines it. The renderer translates
// this to D3D12; nothing here models the console's GPU.
namespace gpu {

// D3DRS indices of XDK 4831 and 5849, which number them alike, taken from their own tables
enum : uint32_t {
    kRsDeferredFirst = 92,
    kRsFogEnable = 92,
    kRsFogTableMode = 93,
    kRsFogStart = 94,
    kRsFogEnd = 95,
    kRsFogDensity = 96,
    kRsRangeFogEnable = 97,
    kRsWrap0 = 98,
    kRsLighting = 102,
    kRsSpecularEnable = 103,
    kRsLocalViewer = 104,
    kRsColorVertex = 105,
    kRsSpecularMaterialSource = 110,
    kRsDiffuseMaterialSource = 111,
    kRsAmbientMaterialSource = 112,
    kRsEmissiveMaterialSource = 113,
    kRsAmbient = 115,
    kRsPointSize = 116,
    kRsPointSizeMin = 117,
    kRsPointSpriteEnable = 118,
    kRsPointScaleEnable = 119,
    kRsPointScaleA = 120,
    kRsPointScaleB = 121,
    kRsPointScaleC = 122,
    kRsPointSizeMax = 123,
    kRsPresentationInterval = 127,
    kRsComplexFirst = 136,
    kRsPsTextureModes = 136,
    kRsVertexBlend = 137,
    kRsFogColor = 138,
    kRsFillMode = 139,
    kRsBackFillMode = 140,
    kRsTwoSidedLighting = 141,
    kRsNormalizeNormals = 142,
    kRsZEnable = 143,
    kRsStencilEnable = 144,
    kRsStencilFail = 145,
    kRsFrontFace = 146,
    kRsCullMode = 147,
    kRsTextureFactor = 148,
    kRsZBias = 149,
    kRsLogicOp = 150,
    kRsEdgeAntiAlias = 151,
    kRsMultiSampleAntiAlias = 152,
    kRsMultiSampleMask = 153,
    kRsMultiSampleMode = 154,
    kRsMultiSampleRenderTargetMode = 155,
    kRsShadowFunc = 156,
    kRsLineWidth = 157,
    kRsSampleAlpha = 158,
    kRsDxt1NoiseEnable = 159,
    kRsYuvEnable = 160,
    kRsOcclusionCullEnable = 161,
    kRsStencilCullEnable = 162,
    kRsRopZCmpAlwaysRead = 163,
    kRsRopZRead = 164,
    kRsDoNotCullUncompressed = 165,
    kRsMax = 166,
};

// Simple render states reach the API as (method, value) pairs; the method is the key the XDK's own
// D3DSIMPLERENDERSTATEENCODE table assigns to each state.
enum : uint32_t {
    kMAlphaTestEnable = 0x300,
    kMBlendEnable = 0x304,
    kMDitherEnable = 0x310,
    kMAlphaFunc = 0x33C,
    kMAlphaRef = 0x340,
    kMSrcBlend = 0x344,
    kMDestBlend = 0x348,
    kMBlendColor = 0x34C,
    kMBlendOp = 0x350,
    kMZFunc = 0x354,
    kMColorWriteEnable = 0x358,
    kMZWriteEnable = 0x35C,
    kMStencilWriteMask = 0x360,
    kMStencilFunc = 0x364,
    kMStencilRef = 0x368,
    kMStencilMask = 0x36C,
    kMStencilZFail = 0x374,
    kMStencilPass = 0x378,
    kMShadeMode = 0x37C,
    kMSolidOffsetEnable = 0x338,
    kMSlopeScale = 0x384,
    kMDepthOffset = 0x388,
    kMPsAlphaInputs = 0x260,     // 8
    kMPsFinalAbcd = 0x288,
    kMPsFinalEfgh = 0x28C,
    kMPsConstant0 = 0xA60,       // 8
    kMPsConstant1 = 0xA80,       // 8
    kMPsAlphaOutputs = 0xAA0,    // 8
    kMPsRgbInputs = 0xAC0,       // 8
    kMPsCompareMode = 0x17F8,
    kMPsFinalConstant0 = 0x1E20,
    kMPsFinalConstant1 = 0x1E24,
    kMPsRgbOutputs = 0x1E40,     // 8
    kMPsCombinerCount = 0x1E60,
    kMPsDotMapping = 0x1E74,
    kMPsInputTexture = 0x1E78,
    kMDepthClipControl = 0x1D78,
    // visibility tests, sent as raw commands rather than render states
    kMClearReport = 0x17C8,
    kMCountEnable = 0x17CC,
    kMGetReport = 0x17D0,
};

// texture stage state indices
enum : uint32_t {
    kTssAddressU = 0, kTssAddressV, kTssAddressW, kTssMagFilter, kTssMinFilter, kTssMipFilter, kTssMipLodBias,
    kTssMaxMipLevel, kTssMaxAnisotropy, kTssColorKeyOp, kTssColorSign, kTssAlphaKill, kTssColorOp, kTssColorArg0,
    kTssColorArg1, kTssColorArg2, kTssAlphaOp, kTssAlphaArg0, kTssAlphaArg1, kTssAlphaArg2, kTssResultArg,
    kTssTextureTransformFlags, kTssBumpEnvMat00, kTssBumpEnvMat01, kTssBumpEnvMat11, kTssBumpEnvMat10,
    kTssBumpEnvLScale, kTssBumpEnvLOffset, kTssTexCoordIndex, kTssBorderColor, kTssColorKeyColor, kTssCount = 32
};

struct VertexShader {
    uint32_t handle = 0;       // guest handle, record address | 1
    std::vector<uint32_t> decl;
    std::vector<uint32_t> program;  // 4 dwords per instruction
    uint32_t program_type = 0;      // 0x2078 vertex, 0x7378 state, 0x7778 read/write
    uint64_t hash = 0;
    int texcoord_shift = -1;  // TexcoordShift of the program, made with the hash
    // stream layout parsed from the declaration: register -> stream, offset, type
    struct Input {
        int stream = -1;
        uint32_t offset = 0;
        uint32_t type = 0;  // D3DVSDT
    };
    std::array<Input, 16> inputs{};
    std::array<uint32_t, 16> stream_stride{};  // bytes consumed per stream by the declaration
    std::vector<std::pair<uint32_t, std::array<float, 4>>> constants;  // D3DVSD_CONST tokens
};

struct PixelShader {
    uint32_t handle = 0;
    uint32_t def[0xF0 / 4] = {};  // D3DPIXELSHADERDEF
};

struct Viewport {
    uint32_t x = 0, y = 0, w = 640, h = 480;
    float min_z = 0, max_z = 1;
};

struct Surface {
    uint32_t header = 0;  // guest D3DSurface
    uint32_t data = 0, format = 0, size = 0;
};

struct State {
    std::array<uint32_t, 0x800> simple{};  // simple render states indexed by method / 4
    std::array<uint32_t, kRsMax> rs{};     // deferred and complex render states by D3DRS
    std::array<std::array<uint32_t, kTssCount>, 4> tss{};
    std::array<uint32_t, 4> textures{};    // guest D3DBaseTexture pointers
    std::array<uint32_t, 4> palettes{};    // guest D3DPalette pointers, the colours of the stage's P8 texture
    struct Stream {
        uint32_t vb = 0;  // guest D3DVertexBuffer
        uint32_t stride = 0;
    };
    std::array<Stream, 16> streams{};
    uint32_t index_buffer = 0, index_data = 0, base_vertex = 0;
    uint32_t vs_handle = 0;  // programmable when bit 0 set, otherwise an FVF
    std::shared_ptr<VertexShader> vs;
    std::shared_ptr<PixelShader> ps;
    // the render thread's count of vsc changes, so a draw knows its registers are the last draw's without comparing
    // them; 0 where nothing counts them (then they are compared). Not sent: it sits outside the copied ranges
    uint64_t vsc_serial = 0;
    // the same for everything but vsc, textures, palettes, streams and base_vertex
    uint64_t env_serial = 0;
    std::array<std::array<float, 4>, 192> vsc{};  // hardware order: D3D register + 96
    std::array<std::array<float, 4>, 16> psc{};
    Viewport viewport;
    Surface rt, zs;
    uint32_t scissor_count = 0;
    std::array<uint32_t, 4 * 8> scissors{};
    // fixed function
    std::array<std::array<float, 16>, 512> transforms{};  // by D3DTRANSFORMSTATETYPE
    std::array<float, 17> material{};
    std::array<std::array<uint32_t, 26>, 8> lights{};  // D3DLIGHT8
    uint32_t light_enable = 0;                         // bit per light
    float ss_offset_x = 0, ss_offset_y = 0;
    // a game's own: screen space (XYZRHW) draws at depth rhw_max_z or less whose middle lies below line rhw_pivot_y
    // move down whole by rhw_shift pixels, so a HUD panel moves together (HudShift: Dynasty Warriors 3's HUD, at depth
    // 0.0005, toward a taller battle view's lower edge)
    float rhw_pivot_y = 0, rhw_shift = 0, rhw_max_z = -1;
    float rhw_shift_above = 0;  // the same for the draws whose middle is at or above the line
    // a split screen's lower half: draws whose middle is at rhw_split_y or below use their own line and shifts
    float rhw_split_y = 1e30f, rhw_pivot2_y = 0, rhw_shift2 = 0, rhw_shift2_above = 0;
    // the HUD's side for an extension that anchors it (HudShift's side: 1 left, 2 right, 0 centred): a draw whose
    // middle lies in one of these boxes (x0, y0, x1, y1, side, min width, max height; the title's screen coordinates)
    // takes its side, the first box that fits; min width (0: any) keeps a box to pieces at least that wide, max height
    // (0: any) to pieces at most that tall; the rest stay centred. A negative max height makes the box a block: every
    // piece in it moves down as one, by the shift of the box's own middle line, none stretched (a minimap: its picture
    // and the dots on it). Below -1 it is also the title's picture's height, negative: a tall piece of the block from the
    // picture's top line, or to its last one, keeps to the screen's edge (0, rhw_copy_to) and stretches (a banner and what is laid over
    // the picture above and below it)
    // an eighth value, when above 0, keeps a box to pieces drawn nearer than that depth (z below it): a box over the
    // screen's middle for a pop-up drawn at depth 0 above a menu drawn deeper
    std::array<std::array<float, 8>, 16> rhw_sides{};
    uint32_t rhw_side_count = 0;
    // a full width screen space quad from line rhw_copy_lo to rhw_copy_hi (a frame copied through a texture, the
    // console's view) stretches, position and texture lines alike, to rhw_copy_to lines (side 3: an extension leaves it
    // whole); off while rhw_copy_hi is 0
    float rhw_copy_lo = 0, rhw_copy_hi = 0, rhw_copy_to = 0;
    // screen space draws of at most this many vertices below the HUD's depth and not full screen (names and life bars
    // over characters, placed by the title's own projection) are marked side 4 with their left x as the stretch, so
    // an extension can keep their shape where they stand (their left edge: a name and its bar start together); off at 0
    uint32_t rhw_tag_vertices = 0;
    // the boxes and shifts also for draws whose vertices were converted on the CPU (a menu's quad lists); off, only
    // draws read straight from the title's buffers
    bool rhw_converted = false;
    // the HUD (the draws HudShift moves) sized for a smaller picture: its lines, counted from rhw_zoom_from, times
    // rhw_zoom_y from the picture's top or, below rhw_pivot_y, from its bottom (the title's lines end 240 further down),
    // and its x times rhw_zoom_x from the picture's side (an extension does that); 1: as it is
    float rhw_zoom_x = 1, rhw_zoom_y = 1, rhw_zoom_from = 0;
    // a title's whole picture drawn smaller: everything into the part of the target from (out_x, out_y), out_scale as
    // wide and tall as it is (0 to 1; four players' screens in one)
    float out_x = 0, out_y = 0, out_scale = 1;
    // high refresh rate, render thread only: the last frame's registers of this draw, c10..c13 then c30..c45 (null: this
    // frame's), and its view
    const float (*smooth_prev)[4] = nullptr;
    const float* smooth_view = nullptr;
    float zscale = 16777215.0f;  // depth buffer units per 1.0
};

}  // namespace gpu
