// The keyboard and mouse button pictures at the screen's own resolution. The HUD atlas keeps its 24-pixel ones
// (button_icons.cpp writes them); the renderer shows a finer picture over them. The atlas is one texture drawn with a
// palette for each of its pictures, uploaded once for each: only the uploads whose button row reads as the keys, so only
// those with the keys' palette, have the finer picture (their flag), and the rest of the HUD is never touched.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cstring>
#include <future>
#include <memory>
#include <mutex>
#include <vector>

#include "core/log.h"
#include "game/key_icons.h"
#include "gpu/texture.h"

namespace dw3 {

namespace {

constexpr uint32_t kAtlasW = 1024, kAtlasH = 256, kRowX = 376, kRowY = 232, kRowW = kKeyCells * kKeyCell;
constexpr uint8_t kKeysFlag = 1;
constexpr size_t kKept = 6;

bool Same(const input::KeyLayout& a, const input::KeyLayout& b) { return std::memcmp(&a, &b, sizeof(a)) == 0; }

struct Row {   // a button row the game was given
    input::KeyLayout keys;
    uint8_t px[kKeyCell][kRowW];
};
struct Made {
    input::KeyLayout keys;
    std::shared_ptr<const gpu::OverlayImage> img;
};
struct Atlas {
    uint32_t data = 0, format = 0;
    uint64_t sig = 0;
    uint8_t full = 255;   // the alpha of an opaque pixel
};

std::mutex g_lock;
std::vector<Row> g_rows;
std::vector<Made> g_made;
input::KeyLayout g_now{};
bool g_any = false, g_busy = false;
Atlas g_atlas;
std::future<void> g_work;

const Made* Find(const input::KeyLayout& keys) {
    for (const Made& m : g_made)
        if (Same(m.keys, keys)) return &m;
    return nullptr;
}

// (g_lock held) the finer picture of the keys now shown over the atlas, none until it is drawn
void Show() {
    if (!g_atlas.data) return;
    const Made* m = Find(g_now);
    if (!m) return gpu::SetOverlay(g_atlas.data, nullptr);
    auto img = std::make_shared<gpu::OverlayImage>(*m->img);
    img->format = g_atlas.format, img->guest_sig = g_atlas.sig;
    gpu::SetOverlay(g_atlas.data, std::move(img));
}

// (g_lock held) the keys shown now, then the menus' and the battle's: ready before the pause screen asks for them
bool Next(input::KeyLayout& keys) {
    for (const input::KeyLayout& k : {g_now, input::CurrentKeys(true), input::CurrentKeys(false)})
        if (!Find(k)) return keys = k, true;
    return false;
}

void Work() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    // a dot for each of the screen's, more would shimmer: the console's picture is 480 lines
    const int k = std::clamp((GetSystemMetrics(SM_CYSCREEN) + 479) / 480, 2, 8);
    for (;;) {
        input::KeyLayout keys;
        uint8_t full;
        {
            std::lock_guard lock(g_lock);
            if (!Next(keys)) {
                g_busy = false;
                return;
            }
            full = g_atlas.full;
        }
        auto img = std::make_shared<gpu::OverlayImage>();
        const uint32_t s = uint32_t(k);
        img->width = kAtlasW * s, img->height = kAtlasH * s, img->gw = kAtlasW, img->gh = kAtlasH;
        img->part_x = kRowX * s, img->part_y = kRowY * s, img->part_w = kRowW * s, img->part_h = kKeyCell * s;
        img->cells = true, img->flags = kKeysFlag;
        DrawKeyCellsSharp(keys, k, full, img->levels.emplace_back());
        std::lock_guard lock(g_lock);
        if (g_made.size() >= kKept) g_made.erase(g_made.begin());
        g_made.push_back({keys, std::move(img)});
        LOGI("button icons: the keys drawn sharp, %d times their size", k);
        if (Same(keys, g_now)) Show();
    }
}

void Start() {   // (g_lock held)
    input::KeyLayout keys;
    if (g_busy || !g_atlas.data || !Next(keys)) return;
    g_busy = true;
    g_work = std::async(std::launch::async, Work);   // (the last one is past its own lock: over)
}

// the decoded atlas's button row is this one in the keys' palette
bool Reads(const Row& r, const std::vector<uint8_t>& px, uint32_t pitch, uint8_t& full) {
    uint8_t pal[16][4];
    KeyPalette(pal);
    full = 0;
    for (uint32_t y = 0; y < uint32_t(kKeyCell); y++)
        for (uint32_t x = 0; x < kRowW; x++) {
            const uint8_t *p = &px[size_t(pitch) * (kRowY + y) + (kRowX + x) * 4], i = r.px[y][x];
            if (!i) {
                if (p[3]) return false;
                continue;
            }
            for (int c = 0; c < 3; c++)
                if (std::abs(int(p[c]) - int(pal[i][c])) > 2) return false;
            if (!p[3]) return false;
            full = std::max(full, p[3]);
        }
    return full != 0;
}

}  // namespace

void KeyRowPut(const input::KeyLayout& keys, const uint8_t (&px)[kKeyCell][kKeyCells * kKeyCell]) {
    std::lock_guard lock(g_lock);
    const bool known = std::any_of(g_rows.begin(), g_rows.end(), [&](const Row& r) { return Same(r.keys, keys); });
    if (!known) {
        if (g_rows.size() >= kKept) g_rows.erase(g_rows.begin());
        Row& r = g_rows.emplace_back();
        r.keys = keys;
        std::memcpy(r.px, px, sizeof(px));
    }
    if (g_any && Same(g_now, keys)) return;
    g_now = keys;
    g_any = true;
    Show();
    Start();
}

// a texture's pixels (BGRA) on their way to the graphics card, the render thread's: true for the atlas in the keys' palette
bool KeySharpDecoded(const gpu::TextureDesc& d, const std::vector<uint8_t>& px, uint32_t pitch) {
    if (d.width != kAtlasW || d.height != kAtlasH || pitch != kAtlasW * 4 || px.size() < size_t(pitch) * kAtlasH) return false;
    std::lock_guard lock(g_lock);
    uint8_t full = 0;
    if (std::none_of(g_rows.begin(), g_rows.end(), [&](const Row& r) { return Reads(r, px, pitch, full); })) return false;
    const uint64_t sig = gpu::OverlaySig(d.data);
    if (g_atlas.data != d.data || g_atlas.format != d.format || g_atlas.sig != sig) {
        LOGI("button icons: the HUD atlas at %08X (format %02X, alpha %u) shows the keys", d.data, d.format, full);
        if (g_atlas.data && g_atlas.data != d.data) gpu::SetOverlay(g_atlas.data, nullptr);
        g_atlas = {d.data, d.format, sig, full};
        Show();
        Start();
    }
    return true;
}

}  // namespace dw3
