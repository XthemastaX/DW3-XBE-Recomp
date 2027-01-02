// Sharp text (F1, settings.toml sharp_text): the letter font of the dialogue, messages and menu help, a sheet of 16 x 24
// cells (256 x 256, byte 0x20 on, the PAL letters from 0x80), drawn anew at the screen's own resolution. Each letter is
// Windows' Arial, close to the game's font, laid where the game's letter is (kPlace, fitted to the US sheet), so widths
// and lines stay as they are. A cell Arial does not match (the quotes, a language pack's own signs) has the game's own
// letter traced instead. The sheet is one colour, its edges in alpha; the text's colours are the vertices'.
// Japanese, Korean and Chinese come from another font (KANJI.TM2) and stay as they are.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>
#include <memory>
#include <mutex>
#include <string_view>
#include <utility>
#include <vector>

#include "app/app.h"
#include "common/settings_ui.h"
#include "core/log.h"
#include "game/own_pictures.h"
#include "gpu/texture.h"

#pragma comment(lib, "gdi32")
#pragma comment(lib, "user32")

namespace dw3 {

void SharpNamesApply(bool on);   // sharp_names.cpp

namespace {

constexpr int kSheet = 256, kW = 16, kH = 24, kFirst = 0x21, kAscii = 0x60 - 1;
constexpr float kEm = 23.3f, kBase = 20.4f;   // the letters' size and base line in a cell
// per letter from 0x21: width and height against Arial's own, and the shift right and down in the sheet's pixels
struct Place {
    float sx, dx, sy, dy;
};
constexpr Place kPlace[] = {
    {0.899f, -1.57f, 1.189f, 1.76f}, {1.091f, 0.00f, 0.705f, -7.28f}, {0.844f, 0.52f, 1.262f, 1.92f}, {0.787f, -0.38f, 1.055f, 0.02f},
    {0.582f, -0.69f, 1.090f, 0.33f}, {0.781f, -0.25f, 1.092f, 0.24f}, {0.733f, -0.53f, 0.835f, -5.00f}, {0.929f, -1.44f, 0.890f, -3.12f},
    {0.952f, -0.69f, 0.909f, -3.05f}, {0.970f, -0.62f, 0.958f, -2.57f}, {1.043f, -0.97f, 1.063f, -0.26f}, {1.073f, -1.72f, 1.069f, -0.88f},
    {0.818f, -11.47f, 1.010f, -4.44f}, {1.061f, -1.73f, 1.036f, -0.94f}, {1.129f, 0.07f, 0.957f, -0.36f}, {1.045f, -0.43f, 0.949f, -1.29f},
    {1.008f, -2.30f, 0.983f, -1.06f}, {1.124f, -0.61f, 0.960f, -1.08f}, {1.068f, -0.46f, 0.951f, -1.19f}, {1.028f, -0.36f, 0.986f, -1.03f},
    {1.036f, -1.05f, 0.976f, -1.11f}, {1.047f, -0.92f, 0.956f, -1.28f}, {1.085f, -0.49f, 0.998f, -0.76f}, {1.051f, -0.60f, 0.956f, -1.29f},
    {1.046f, -0.59f, 0.961f, -1.17f}, {1.044f, -2.19f, 1.028f, -0.95f}, {1.081f, -2.26f, 1.041f, -0.82f}, {1.049f, -1.25f, 1.026f, 0.22f},
    {1.075f, -1.29f, 1.018f, -0.51f}, {1.044f, -0.71f, 1.019f, 0.16f}, {0.983f, -1.22f, 0.983f, -0.03f}, {0.733f, -0.91f, 0.966f, -0.85f},
    {0.994f, 0.10f, 1.022f, 0.25f}, {1.092f, -1.89f, 1.012f, -0.03f}, {1.040f, -1.21f, 0.964f, -0.35f}, {1.008f, -1.79f, 1.011f, 0.06f},
    {1.023f, -1.34f, 1.004f, -0.02f}, {1.069f, -2.04f, 0.995f, -0.17f}, {1.035f, -1.35f, 0.962f, -0.38f}, {1.025f, -1.35f, 1.014f, 0.15f},
    {1.071f, -2.34f, 1.010f, 0.06f}, {1.100f, -0.30f, 0.996f, -0.22f}, {1.024f, -1.74f, 1.016f, 0.11f}, {1.071f, -1.33f, 1.010f, -0.00f},
    {0.960f, -1.41f, 1.015f, 0.14f}, {1.060f, -1.84f, 1.022f, 0.12f}, {0.947f, -1.15f, 0.973f, -0.25f}, {1.017f, -1.81f, 0.970f, -0.64f},
    {0.954f, -0.59f, 0.966f, -1.33f}, {1.062f, -1.89f, 1.003f, -0.05f}, {1.051f, -1.54f, 0.972f, -0.22f}, {1.051f, -0.19f, 1.010f, 0.12f},
    {1.023f, -1.84f, 0.990f, -0.32f}, {0.974f, 0.49f, 1.020f, 0.10f}, {0.755f, -0.13f, 1.016f, 0.18f}, {1.009f, -0.30f, 1.020f, 0.26f},
    {1.007f, 0.60f, 1.020f, 0.27f}, {1.032f, -0.35f, 1.004f, 0.02f}, {0.929f, -1.45f, 1.005f, -2.06f}, {1.184f, 1.08f, 1.014f, -1.28f},
    {0.913f, 0.80f, 1.005f, -2.06f}, {0.840f, -13.20f, 0.967f, -1.57f}, {0.866f, -15.92f, 0.917f, -4.54f}, {0.000f, 0.00f, 0.000f, 0.00f},
    {1.010f, -0.39f, 0.966f, -0.28f}, {1.048f, -1.07f, 0.981f, -0.19f}, {1.014f, -0.32f, 0.967f, -0.26f}, {1.047f, -0.37f, 0.976f, -0.23f},
    {1.029f, -0.86f, 0.966f, -0.14f}, {0.907f, 0.21f, 0.995f, -0.06f}, {1.009f, -0.57f, 0.867f, -1.62f}, {1.015f, -1.53f, 1.002f, 0.12f},
    {1.010f, -0.56f, 1.014f, 0.04f}, {0.968f, 0.62f, 0.913f, -1.43f}, {1.049f, -1.18f, 1.009f, 0.06f}, {1.013f, -0.47f, 1.011f, 0.06f},
    {0.923f, -1.10f, 0.999f, 0.09f}, {1.013f, -1.52f, 1.000f, 0.09f}, {1.006f, -0.23f, 0.964f, -0.29f}, {1.024f, -0.98f, 0.797f, -2.29f},
    {1.026f, -0.66f, 0.825f, -2.04f}, {1.031f, -1.55f, 0.997f, 0.12f}, {1.043f, -0.18f, 0.962f, -0.24f}, {1.016f, 0.58f, 0.998f, -0.17f},
    {1.013f, -0.97f, 1.002f, -0.19f}, {1.051f, 0.14f, 1.035f, 0.21f}, {0.908f, 0.23f, 1.027f, 0.04f}, {1.033f, 0.26f, 1.028f, 0.16f},
    {1.047f, -0.47f, 0.902f, -1.19f}, {0.984f, -0.32f, 1.026f, 0.13f}, {0.757f, -0.15f, 1.072f, -2.03f}, {0.924f, -1.40f, 1.094f, -1.78f},
    {0.790f, -0.28f, 1.068f, -2.05f}, {0.435f, 0.03f, 0.593f, 1.96f}, {0.000f, 0.00f, 0.000f, 0.00f}, {0.992f, 0.16f, 1.017f, 0.22f},
    {0.946f, -1.09f, 0.980f, -0.22f}, {1.023f, -1.81f, 0.987f, -0.33f}, {1.021f, -0.40f, 0.952f, -0.34f}, {1.021f, -0.27f, 0.939f, -0.38f},
    {1.018f, -1.01f, 0.958f, -0.25f}, {0.961f, -1.55f, 1.052f, -0.01f}, {1.045f, -1.31f, 0.932f, -0.73f}, {1.030f, -1.32f, 0.989f, -0.10f},
    {1.029f, -0.39f, 0.909f, -0.77f}, {1.017f, -0.50f, 0.955f, -0.33f}, {1.018f, -0.44f, 0.958f, -0.31f}, {1.028f, -0.83f, 0.971f, -0.12f},
    {1.030f, -0.88f, 0.963f, -0.15f}, {1.038f, -0.86f, 0.962f, -0.16f}, {1.043f, -0.98f, 0.945f, -0.23f}, {1.109f, 0.41f, 0.971f, -0.04f},
    {1.126f, 0.45f, 0.951f, -0.10f}, {1.013f, -0.29f, 0.956f, -0.32f}, {1.013f, -0.92f, 0.976f, -0.23f}, {1.015f, -1.00f, 0.973f, -0.24f},
    {0.543f, 0.09f, 1.019f, 0.10f}, {0.980f, -1.24f, 1.008f, -3.36f},
};
constexpr int kLetters = int(std::size(kPlace));
constexpr wchar_t kPal[] = L"\u00C4\u00D6\u00DC\u00E4\u00F6\u00FC\u00DF\u00C7\u00C9\u00E7\u00E0\u00E2\u00E8\u00E9\u00EA\u00EB\u00EE\u00EF\u00F4\u00FB\u00F9\u0153\u00B0";

// one Arial letter, large, as sums of its dots from the corner: any box's share of ink is four reads
class Letters {
public:
    Letters() {
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), N, -N, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        dc_ = CreateCompatibleDC(nullptr);
        bmp_ = CreateDIBSection(dc_, &bi, DIB_RGB_COLORS, &bits_, nullptr, 0);
        font_ = CreateFontW(-kBig, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                            NONANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Arial");
        if (!dc_ || !bmp_ || !font_) return;
        old_bmp_ = SelectObject(dc_, bmp_), old_font_ = SelectObject(dc_, font_);
        SetTextAlign(dc_, TA_BASELINE | TA_LEFT);
        SetTextColor(dc_, RGB(255, 255, 255));
        SetBkColor(dc_, 0);
        wchar_t face[LF_FACESIZE] = {};
        GetTextFaceW(dc_, LF_FACESIZE, face);
        ok_ = !_wcsicmp(face, L"Arial");
    }
    ~Letters() {
        if (old_font_) SelectObject(dc_, old_font_);
        if (old_bmp_) SelectObject(dc_, old_bmp_);
        if (font_) DeleteObject(font_);
        if (bmp_) DeleteObject(bmp_);
        if (dc_) DeleteDC(dc_);
    }
    Letters(const Letters&) = delete;
    Letters& operator=(const Letters&) = delete;

    bool Load(wchar_t ch) {
        if (!ok_) return false;
        const RECT all{0, 0, N, N};
        ExtTextOutW(dc_, kX, kY, ETO_OPAQUE, &all, &ch, 1, nullptr);
        GdiFlush();
        const auto* px = static_cast<const uint32_t*>(bits_);
        for (int y = 0; y < N; y++) {
            uint32_t row = 0;
            for (int x = 0; x < N; x++) {
                row += (px[y * N + x] & 0xFF) > 127;
                sums_[size_t((y + 1) * (N + 1) + x + 1)] = sums_[size_t(y * (N + 1) + x + 1)] + row;
            }
        }
        return true;
    }
    // the cell with k x k dots a pixel, 0 to 1 each
    void Draw(const Place& p, int k, std::vector<float>& out) const {
        const float qx = kBig / kEm / p.sx, qy = kBig / kEm / p.sy;
        const int w = kW * k, h = kH * k;
        out.resize(size_t(w * h));
        std::vector<float> above(size_t(w + 1)), below(size_t(w + 1));
        auto line = [&](int y, std::vector<float>& to) {
            const float sy = float(kY) + (float(y) / float(k) - kBase - p.dy) * qy;
            for (int x = 0; x <= w; x++) to[size_t(x)] = At(float(kX) + (float(x) / float(k) - p.dx) * qx, sy);
        };
        line(0, above);
        const float area = qx * qy / float(k * k);
        for (int y = 0; y < h; y++) {
            line(y + 1, below);
            for (int x = 0; x < w; x++)
                out[size_t(y * w + x)] =
                    std::clamp((below[size_t(x + 1)] - below[size_t(x)] - above[size_t(x + 1)] + above[size_t(x)]) / area, 0.0f, 1.0f);
            std::swap(above, below);
        }
    }

private:
    static constexpr int kBig = 256, N = 460, kX = 60, kY = 300;
    float At(float x, float y) const {
        x = std::clamp(x, 0.0f, float(N) - 0.01f), y = std::clamp(y, 0.0f, float(N) - 0.01f);
        const int ix = int(x), iy = int(y);
        const float fx = x - float(ix), fy = y - float(iy);
        const uint32_t* s = &sums_[size_t(iy * (N + 1) + ix)];
        // the differences first: the sums are too large for a float's last digits
        const float dx = float(s[1] - s[0]), dy = float(s[N + 1] - s[0]), dxy = float(int32_t(s[N + 2] - s[N + 1] - s[1] + s[0]));
        return float(s[0]) + dx * fx + dy * fy + dxy * fx * fy;
    }
    HDC dc_ = nullptr;
    HBITMAP bmp_ = nullptr;
    HFONT font_ = nullptr;
    HGDIOBJ old_bmp_ = nullptr, old_font_ = nullptr;
    void* bits_ = nullptr;
    bool ok_ = false;
    std::vector<uint32_t> sums_ = std::vector<uint32_t>(size_t((N + 1) * (N + 1)));
};

// the game's own letter at k times its size: a cubic through its edges' alpha, cut at half
void Trace(const float* cell, int k, std::vector<float>& out) {
    auto at = [&](int x, int y) { return x < 0 || y < 0 || x >= kW || y >= kH ? 0.0f : cell[y * kW + x]; };
    auto weights = [](float f, float* w) {   // Catmull-Rom
        w[0] = f * (-0.5f + f * (1 - 0.5f * f)), w[1] = 1 + f * f * (-2.5f + 1.5f * f);
        w[2] = f * (0.5f + f * (2 - 1.5f * f)), w[3] = f * f * (-0.5f + 0.5f * f);
    };
    out.resize(size_t(kW * k * kH * k));
    for (int y = 0; y < kH * k; y++)
        for (int x = 0; x < kW * k; x++) {
            const float sx = (float(x) + 0.5f) / float(k) - 0.5f, sy = (float(y) + 0.5f) / float(k) - 0.5f;
            const int ix = int(std::floor(sx)), iy = int(std::floor(sy));
            float wx[4], wy[4], v = 0;
            weights(sx - float(ix), wx), weights(sy - float(iy), wy);
            for (int j = 0; j < 4; j++)
                for (int i = 0; i < 4; i++) v += at(ix + i - 1, iy + j - 1) * wx[i] * wy[j];
            out[size_t(y * kW * k + x)] = std::clamp((v - 0.45f) * float(k) * 0.45f + 0.5f, 0.0f, 1.0f);
        }
}

struct Source {
    uint32_t data = 0, format = 0;
    uint64_t sig = 0;
    uint32_t colour = 0;   // BGR
    std::vector<uint8_t> alpha;
    size_t shape = 0;      // alpha's hash
};

// a letter of the sheet: Windows' (1), or the game's own to be traced (2); 0: nothing in the cell. Draw: k x k dots a pixel
struct Cells {
    Letters letters;
    std::vector<float> cell = std::vector<float>(size_t(kW * kH)), small;
    int Read(const Source& s, int n) {
        const int cx = n % (kSheet / kW) * kW, cy = n / (kSheet / kW) * kH, letter = n + 0x20 - kFirst;
        float ink = 0;
        for (int y = 0; y < kH; y++)
            for (int x = 0; x < kW; x++) {
                const float a = float(s.alpha[size_t((cy + y) * kSheet + cx + x)]) / 255.0f;
                cell[size_t(y * kW + x)] = a, ink += a * a;
            }
        if (ink < 0.01f) return 0;
        if (letter >= 0 && letter < kLetters && kPlace[letter].sx > 0) {
            const wchar_t ch = letter + kFirst < 0x80 ? wchar_t(letter + kFirst) : kPal[letter + kFirst - 0x80];
            if (letters.Load(ch)) {
                letters.Draw(kPlace[letter], 1, small);
                float off = 0;
                for (size_t i = 0; i < small.size(); i++) off += (small[i] - cell[i]) * (small[i] - cell[i]);
                if (off < ink * 0.23f) return 1;
            }
        }
        return 2;
    }
    int Draw(const Source& s, int n, int k, std::vector<float>& big) {
        const int got = Read(s, n);
        if (got == 1) letters.Draw(kPlace[n + 0x20 - kFirst], k, big);
        else if (got) Trace(cell.data(), k, big);
        return got;
    }
};

// whether a sheet is the letter font, most of its letters being Arial's: scenes have other pictures of its size in one
// colour. Each shape looked at once
std::mutex g_seen_lock;
std::vector<std::pair<size_t, bool>> g_seen;
const bool* Seen(size_t shape) {   // (g_seen_lock held)
    for (const auto& [was, font] : g_seen)
        if (was == shape) return &font;
    return nullptr;
}
bool NotTheFont(const Source& s) {
    std::lock_guard lock(g_seen_lock);
    const bool* font = Seen(s.shape);
    return font && !*font;
}
bool IsFont(const Source& s) {
    {
        std::lock_guard lock(g_seen_lock);
        if (const bool* font = Seen(s.shape)) return *font;
    }
    Cells cells;
    int matched = 0;
    for (int n = 0; n < kAscii + 1 && matched < 50; n++) matched += cells.Read(s, n) == 1;
    std::lock_guard lock(g_seen_lock);
    if (!Seen(s.shape)) g_seen.emplace_back(s.shape, matched >= 50);
    return matched >= 50;
}

// the sheet drawn anew; null when it is not the letter font
std::shared_ptr<gpu::OverlayImage> Make(const Source& s, int k) {
    if (!IsFont(s)) return nullptr;
    Cells cells;
    const int side = kSheet * k;
    auto img = std::make_shared<gpu::OverlayImage>();
    img->width = img->height = uint32_t(side);
    img->format = s.format, img->gw = img->gh = kSheet, img->guest_sig = s.sig, img->cells = true;
    auto& px = img->levels.emplace_back(size_t(side) * side * 4);
    for (size_t i = 0; i < px.size(); i += 4) px[i] = uint8_t(s.colour), px[i + 1] = uint8_t(s.colour >> 8), px[i + 2] = uint8_t(s.colour >> 16);
    int matched = 0, traced = 0;
    std::vector<float> big;
    for (int n = 0; n < (kSheet / kH) * (kSheet / kW); n++) {
        const int cx = n % (kSheet / kW) * kW, cy = n / (kSheet / kW) * kH;
        const int got = cells.Draw(s, n, k, big);
        if (!got) continue;
        if (got == 1) matched += n + 0x20 - kFirst < kAscii;
        else traced++;
        for (int y = 0; y < kH * k; y++)
            for (int x = 0; x < kW * k; x++)
                px[(size_t(cy * k + y) * side + size_t(cx * k + x)) * 4 + 3] = uint8_t(big[size_t(y * kW * k + x)] * 255.0f + 0.5f);
    }
    LOGI("sharp text: the letter font at %d times its size, %d of its letters in Arial, %d signs traced", k, matched, traced);
    return img;
}

// The letters' outlines, for the movies' subtitles (subtitle_outline.cpp): every dot as dark as its distance from the
// letter has it, so the edge is round and even. The letters kFine times finer than the picture, a dot's distance to the
// nearest of their dots: down each column first, then across the columns in reach. Null when it is not the letter font
std::shared_ptr<gpu::OverlayImage> MakeOutlines(const Source& s, int k) {
    if (!IsFont(s)) return nullptr;
    constexpr int kFine = 4, kCells = (kSheet / kH) * (kSheet / kW);
    constexpr float kRadius = 2.3f, kFar = 1e6f;
    static_assert(kCells <= int(kOutlineCells));
    Cells cells;
    const int K = k * kFine, w = int(kOutlineCellW) * k, h = int(kOutlineCellH) * k, W = w * kFine, margin = int(kOutlineMargin) * K;
    const int reach = int((kRadius + 1) * float(K));
    auto img = std::make_shared<gpu::OverlayImage>();
    img->width = kOutlineW * uint32_t(k), img->height = kOutlineH * uint32_t(k);
    img->format = 0x0B, img->gw = kOutlineW, img->gh = kOutlineH, img->cells = true;
    auto& px = img->levels.emplace_back(size_t(img->width) * img->height * 4);
    std::vector<float> big, down(size_t(W) * h);
    std::vector<int> column;
    for (int n = 0; n < kCells; n++) {
        if (!cells.Draw(s, n, K, big)) continue;
        std::fill(down.begin(), down.end(), kFar);
        for (int x = 0; x < kW * K; x++) {
            column.clear();
            for (int y = 0; y < kH * K; y++)
                if (big[size_t(y * kW * K + x)] >= 0.5f) column.push_back(y + margin);
            if (column.empty()) continue;
            size_t next = 0;
            for (int y = 0; y < h; y++) {
                const float mid = (float(y) + 0.5f) * kFine - 0.5f;
                while (next < column.size() && float(column[next]) < mid) next++;
                float d = kFar;
                if (next < column.size()) d = float(column[next]) - mid;
                if (next) d = std::min(d, mid - float(column[next - 1]));
                down[size_t(y) * W + size_t(x + margin)] = d * d;
            }
        }
        uint8_t* out = &px[(size_t(n / int(kOutlineAcross) * h) * img->width + size_t(n % int(kOutlineAcross) * w)) * 4];
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                const float mid = (float(x) + 0.5f) * kFine - 0.5f;
                const float* row = &down[size_t(y) * W];
                float best = kFar;
                for (int i = std::max(0, int(mid) - reach), end = std::min(W, int(mid) + reach + 2); i < end; i++) {
                    const float dx = float(i) - mid;
                    best = std::min(best, row[i] + dx * dx);
                }
                const float d = (std::sqrt(best) - 0.5f) / float(K);   // (to the edge of that dot, in the sheet's pixels)
                out[(size_t(y) * img->width + size_t(x)) * 4 + 3] = uint8_t(std::clamp((kRadius - d) * float(k) + 0.5f, 0.0f, 1.0f) * 255.0f + 0.5f);
            }
    }
    return img;
}

// dots of a sheet for a pixel of the console's 480 lines: as many as the picture is drawn with, more would shimmer
int Dots() { return std::clamp((GetSystemMetrics(SM_CYSCREEN) * int(app::Get().render_percent) / 100 + 479) / 480, 2, 8); }

bool g_on = false;
std::mutex g_lock;
std::vector<Source> g_sheets;        // each place the font was seen at
std::vector<uint32_t> g_shown;       // ... and where a new sheet is drawn
std::future<void> g_work;
// the last sheet drawn and what it was drawn from (g_work's, or read once that is over): the game loads the same font
// again with each scene
struct Made {
    int k = 0;
    uint32_t colour = 0;
    std::vector<uint8_t> alpha;
    std::shared_ptr<const gpu::OverlayImage> img;
} g_made;

bool Again(const Source& s) {
    if (!g_made.img || g_made.k != Dots() || g_made.colour != s.colour || g_made.alpha != s.alpha) return false;
    if (g_made.img->guest_sig != s.sig) {
        auto img = std::make_shared<gpu::OverlayImage>(*g_made.img);
        img->guest_sig = s.sig;
        g_made.img = std::move(img);
    }
    gpu::SetOverlay(s.data, g_made.img);
    return true;
}

// (g_lock held) the sheets made, or taken away, as the option says
void Refresh() {
    if (g_work.valid()) g_work.wait();   // (it takes no lock)
    for (uint32_t va : g_shown) gpu::SetOverlay(va, nullptr);
    g_shown.clear();
    if (!g_on || g_sheets.empty()) return;
    std::vector<Source> fresh;
    for (const Source& s : g_sheets) {
        if (NotTheFont(s)) continue;
        g_shown.push_back(s.data);
        if (!Again(s)) fresh.push_back(s);
    }
    if (fresh.empty()) return;
    g_work = std::async(std::launch::async, [sheets = std::move(fresh)] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        const int k = Dots();
        for (const Source& s : sheets)
            if (auto img = Make(s, k)) {
                g_made = {k, s.colour, s.alpha, img};
                gpu::SetOverlay(s.data, std::move(img));
            }
    });
}

// the outlines last drawn, and those being drawn (g_lock, but for the work itself)
size_t g_outlined = 0, g_outlining = 0;   // the shape of the font they are of
int g_outlined_k = 0, g_outlining_k = 0;
std::future<std::shared_ptr<gpu::OverlayImage>> g_outline_work;
std::shared_ptr<gpu::OverlayImage> g_outlines;

// (g_lock held) the work done since taken over, and begun for the font there now if it is another. The outlines there are
// stay until then: a scene's other picture never takes them away
void RefreshOutlines() {
    if (g_outline_work.valid()) {
        if (g_outline_work.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        if (auto img = g_outline_work.get()) g_outlines = std::move(img), g_outlined = g_outlining, g_outlined_k = g_outlining_k;
    }
    if (!g_on) return;
    const auto it = std::find_if(g_sheets.rbegin(), g_sheets.rend(), [](const Source& o) { return !NotTheFont(o); });
    if (it == g_sheets.rend()) return;
    const int k = Dots();
    if (g_outlines && g_outlined_k == k && g_outlined == it->shape) return;
    g_outlining = it->shape, g_outlining_k = k;
    g_outline_work = std::async(std::launch::async, [s = *it, k] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        const ULONGLONG from = GetTickCount64();
        auto img = MakeOutlines(s, k);
        if (img) LOGI("sharp text: the letters' outlines at %d times their size, %llu ms", k, GetTickCount64() - from);
        else LOGI("sharp text: a picture of the letter font's size that is not the font, left alone");
        return img;
    });
}

}  // namespace

bool& SharpText() { return g_on; }
void SharpTextApply() {
    SharpNamesApply(g_on);
    std::lock_guard lock(g_lock);
    Refresh();
    RefreshOutlines();
}
// the letters' outlines (subtitle_outline.cpp), null while there are none
std::shared_ptr<gpu::OverlayImage> SharpOutlines() {
    std::lock_guard lock(g_lock);
    RefreshOutlines();
    return g_outlines;
}

// a texture's pixels (BGRA) on their way to the graphics card, the render thread's: the font's sheet kept, and drawn
// anew when the option is on. The font is one colour with its edges in alpha
void SharpTextDecoded(const gpu::TextureDesc& d, const std::vector<uint8_t>& px, uint32_t pitch) {
    constexpr uint32_t kP8 = 0x0B;
    if (d.format != kP8 || d.width != kSheet || d.height != kSheet || pitch != kSheet * 4 || px.size() < size_t(pitch) * kSheet) return;
    Source s;
    s.data = d.data, s.format = d.format;
    s.alpha.resize(kSheet * kSheet);
    bool font = true, any = false;
    for (size_t i = 0; i < s.alpha.size() && font; i++) {
        const uint8_t* p = &px[i * 4];
        s.alpha[i] = p[3];
        if (!p[3]) continue;
        const uint32_t c = uint32_t(p[0] | p[1] << 8 | p[2] << 16);
        if (!any) s.colour = c, any = true;
        else font = c == s.colour;
    }
    font = font && any;
    std::lock_guard lock(g_lock);
    auto it = std::find_if(g_sheets.begin(), g_sheets.end(), [&](const Source& o) { return o.data == d.data; });
    if (!font && it == g_sheets.end()) return;
    if (font) {
        s.sig = gpu::OverlaySig(d.data);
        s.shape = std::hash<std::string_view>{}({reinterpret_cast<const char*>(s.alpha.data()), s.alpha.size()});
        if (it != g_sheets.end() && it->alpha == s.alpha && it->colour == s.colour && it->sig == s.sig) return;
        if (it != g_sheets.end()) *it = std::move(s);
        else g_sheets.push_back(std::move(s));
    } else {
        g_sheets.erase(it);   // another texture in the font's place
    }
    Refresh();
    RefreshOutlines();
}

}  // namespace dw3
