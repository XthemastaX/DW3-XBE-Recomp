// Sharp text's names (F1, settings.toml sharp_text): the battle's names and ranks (the plates, the labels over the units,
// the target's lines, Unit Info) written from their strings at the screen's own resolution. The game keeps them drawn in one
// picture, media\name_us.tm2 (1024 x 512 once converted): 128 x 24 cells, 8 a row, two names a cell in 2 bits each, told
// apart by the palette. Here each palette's copy of it has a finer picture: a name's words are Windows' Arial, at the size
// and place its own picture has them, so everything the game does with the picture (the plates' slant, colours, sizes)
// stays. The strings are the game's name table's (0x237568) and the costumes' names. One a cell does not show (a few
// differ, a language pack's do) is looked for among the others; a cell no string fits has its own letters traced.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "common/settings_ui.h"
#include "core/log.h"
#include "gpu/texture.h"
#include "kernel/kernel.h"

#pragma comment(lib, "gdi32")

namespace dw3 {

namespace {

constexpr int kSheetW = 1024, kSheetH = 512, kW = 128, kH = 24, kAcross = kSheetW / kW, kDown = kSheetH / kH;
constexpr int kNameRows = 16;   // (the rows under them: Unit Info's side headers, not in cells, and the added names')
constexpr uint32_t kTable = 0x237568, kNames = 256;
constexpr const wchar_t* kAdded[] = {L"Guinaifen", L"Dong Bai", L"Lu Ling Qi", L"Raiden Shogun", L"Kafka", L"Hu Tao", L"Ziluan"};   // (cells 329 to 335)
constexpr float kFits = 0.35f;   // the most a string's letters may be off its picture, against the picture's ink

using Cell = std::array<float, size_t(kW) * kH>;

// a word in Arial, large, as sums of its dots from the corner: any box's share of ink is four reads
class Word {
public:
    Word() {
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), kDibW, -kDibH, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        dc_ = CreateCompatibleDC(nullptr);
        bmp_ = CreateDIBSection(dc_, &bi, DIB_RGB_COLORS, &bits_, nullptr, 0);
        font_ = CreateFontW(-kBig, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                            NONANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Arial");
        if (!dc_ || !bmp_ || !font_) return;
        old_bmp_ = SelectObject(dc_, bmp_), old_font_ = SelectObject(dc_, font_);
        SetTextAlign(dc_, TA_BASELINE | TA_LEFT);
        SetTextColor(dc_, RGB(255, 255, 255));
        SetBkMode(dc_, TRANSPARENT);
        wchar_t face[LF_FACESIZE] = {};
        GetTextFaceW(dc_, LF_FACESIZE, face);
        ok_ = !_wcsicmp(face, L"Arial");
        kern_.resize(GetKerningPairsW(dc_, 0, nullptr));
        if (!kern_.empty()) kern_.resize(GetKerningPairsW(dc_, DWORD(kern_.size()), kern_.data()));
    }
    ~Word() {
        if (old_font_) SelectObject(dc_, old_font_);
        if (old_bmp_) SelectObject(dc_, old_bmp_);
        if (font_) DeleteObject(font_);
        if (bmp_) DeleteObject(bmp_);
        if (dc_) DeleteDC(dc_);
    }
    Word(const Word&) = delete;
    Word& operator=(const Word&) = delete;

    bool ok() const { return ok_; }
    // near_by: hundredths of an em the second letter comes nearer (the game's Y and T let it under their arms)
    bool Load(const std::wstring& s, int near_by) {
        if (!ok_ || s.empty() || s.size() > 24) return false;
        INT dx[24];
        int wide = 0;
        for (size_t i = 0; i < s.size(); i++) {
            INT w = 0;
            GetCharWidth32W(dc_, s[i], s[i], &w);
            if (i + 1 < s.size())
                for (const KERNINGPAIR& p : kern_)
                    if (p.wFirst == s[i] && p.wSecond == s[i + 1]) {
                        w += p.iKernAmount;
                        break;
                    }
            if (!i) w -= near_by * kBig / 100;
            dx[i] = w, wide += w;
        }
        const int n = std::min(wide + 2 * kX, kDibW);
        auto* px = static_cast<uint32_t*>(bits_);
        GdiFlush();
        for (int y = 0; y < kDibH; y++) std::fill_n(px + size_t(y) * kDibW, n, 0u);
        ExtTextOutW(dc_, kX, kY, 0, nullptr, s.c_str(), UINT(s.size()), dx);
        GdiFlush();
        left_ = n, right_ = 0;
        for (int y = 0; y < kDibH; y++)
            for (int x = 0; x < n; x++)
                if (px[size_t(y) * kDibW + x] & 0xFF) left_ = std::min(left_, x), right_ = std::max(right_, x + 1);
        if (right_ <= left_) return false;
        w_ = right_ - left_ + 1;
        sums_.assign(size_t(w_ + 1) * (kDibH + 1), 0);
        for (int y = 0; y < kDibH; y++) {
            uint32_t row = 0;
            for (int x = 0; x < w_; x++) {
                row += x + left_ < right_ && (px[size_t(y) * kDibW + x + left_] & 0xFF) > 127;
                sums_[size_t(y + 1) * (w_ + 1) + x + 1] = sums_[size_t(y) * (w_ + 1) + x + 1] + row;
            }
        }
        return true;
    }
    int width() const { return right_ - left_; }   // its ink, at kBig an em
    // columns [from, to) of a cell with k x k dots a pixel, the word's ink from x0 to x1, em high, on base
    void Draw(float x0, float x1, float em, float base, int k, int from, int to, std::vector<float>& out) {
        const float qx = float(width()) / (x1 - x0), qy = float(kBig) / em;
        const int w = (to - from) * k, h = kH * k;
        out.resize(size_t(w) * h);
        above_.resize(size_t(w + 1)), below_.resize(size_t(w + 1));
        auto line = [&](int y, std::vector<float>& to_line) {
            const float sy = std::clamp(float(kY) + (float(y) / float(k) - base) * qy, 0.0f, float(kDibH) - 0.01f);
            const int iy = int(sy);
            const float fy = sy - float(iy);
            const uint32_t *s0 = &sums_[size_t(iy) * (w_ + 1)], *s1 = s0 + w_ + 1;
            for (int x = 0; x <= w; x++) {
                const float sx = std::clamp((float(from) + float(x) / float(k) - x0) * qx, 0.0f, float(w_) - 0.01f);
                const int ix = int(sx);
                const float fx = sx - float(ix);
                const uint32_t a = s0[ix], b = s0[ix + 1], c = s1[ix], d = s1[ix + 1];
                // the differences first: the sums are too large for a float's last digits
                to_line[size_t(x)] = float(a) + float(b - a) * fx + float(c - a) * fy + float(int32_t(d - c - b + a)) * fx * fy;
            }
        };
        line(0, above_);
        const float area = qx * qy / float(k * k);
        for (int y = 0; y < h; y++) {
            line(y + 1, below_);
            for (int x = 0; x < w; x++)
                out[size_t(y) * w + x] = std::clamp(
                    (below_[size_t(x + 1)] - below_[size_t(x)] - above_[size_t(x + 1)] + above_[size_t(x)]) / area, 0.0f, 1.0f);
            std::swap(above_, below_);
        }
    }
    static constexpr int kBig = 256;

private:
    static constexpr int kDibW = 2600, kDibH = 400, kX = 60, kY = 300;
    HDC dc_ = nullptr;
    HBITMAP bmp_ = nullptr;
    HFONT font_ = nullptr;
    HGDIOBJ old_bmp_ = nullptr, old_font_ = nullptr;
    void* bits_ = nullptr;
    bool ok_ = false;
    std::vector<KERNINGPAIR> kern_;
    int left_ = 0, right_ = 0, w_ = 0;
    std::vector<uint32_t> sums_;
    std::vector<float> above_, below_;
};

struct Placed {   // a word where the picture has it
    std::wstring text;
    int near_by = 0;
    float x0 = 0, x1 = 0;
};
struct Fit {
    float off = 9;   // against the picture's ink
    float em = 0, base = 0;
    std::vector<Placed> words;
};

std::vector<std::wstring> Words(const std::wstring& s) {
    std::vector<std::wstring> out;
    for (size_t at = 0; at < s.size();) {
        const size_t end = std::min(s.find(L' ', at), s.size());
        if (end > at) out.push_back(s.substr(at, end - at));
        at = end + 1;
    }
    return out;
}

// where a cell's n words are: its columns of ink parted at the n - 1 widest gaps
bool Boxes(const Cell& c, size_t n, std::vector<std::pair<int, int>>& out) {
    std::vector<std::pair<int, int>> runs;
    for (int x = 0; x < kW; x++) {
        bool on = false;
        for (int y = 0; y < kH && !on; y++) on = c[size_t(y) * kW + x] > 0.2f;
        if (!on) continue;
        if (!runs.empty() && runs.back().second == x) runs.back().second = x + 1;
        else runs.push_back({x, x + 1});
    }
    if (!n || runs.size() < n) return false;
    std::vector<size_t> cuts;
    for (size_t i = 0; i + 1 < runs.size(); i++) cuts.push_back(i);
    std::stable_sort(cuts.begin(), cuts.end(),
                     [&](size_t a, size_t b) { return runs[a + 1].first - runs[a].second > runs[b + 1].first - runs[b].second; });
    cuts.resize(n - 1);
    std::sort(cuts.begin(), cuts.end());
    out.clear();
    size_t at = 0;
    for (size_t cut : cuts) out.push_back({runs[at].first, runs[cut].second}), at = cut + 1;
    out.push_back({runs[at].first, runs.back().second});
    return true;
}

// a string laid over a cell's picture: one letter size and base line, each word's ends moved until its letters are on it
Fit FitString(Word& word, const Cell& c, const std::wstring& s, bool quick) {
    static constexpr float kEms[] = {18.0f, 17.5f, 18.5f, 17.0f, 19.0f}, kBases[] = {19.0f, 18.75f};
    const size_t sizes = quick ? 1 : std::size(kEms) * std::size(kBases);
    Fit best;
    const std::vector<std::wstring> words = Words(s);
    std::vector<std::pair<int, int>> boxes;
    if (!Boxes(c, words.size(), boxes)) return best;
    float ink = 0;
    for (float a : c) ink += a * a;
    std::vector<float> total(sizes, 0.0f), small;
    std::vector<std::vector<Placed>> placed(sizes);
    for (size_t i = 0; i < words.size(); i++) {
        const auto [l, r] = boxes[i];
        const int from = std::max(l - 2, 0), to = std::min(r + 2, kW);
        const bool arms = words[i].size() > 1 && wcschr(L"YTWFPV", words[i][0]);
        std::vector<float> off(sizes, 1e9f);
        std::vector<Placed> at(sizes);
        for (int near_by = 0; near_by <= (arms ? 16 : 0); near_by += 4) {
            if (!word.Load(words[i], near_by)) return best;
            const float size = float(r - l) * Word::kBig / float(word.width());
            if (size < 13.0f || size > 23.0f) continue;   // (another word)
            for (size_t z = 0; z < sizes; z++) {
                const float em = kEms[z / std::size(kBases)], base = kBases[z % std::size(kBases)];
                auto error = [&](float a, float b) {
                    word.Draw(float(l) + a, float(r) + b, em, base, 1, from, to, small);
                    float e = 0;
                    for (int y = 0; y < kH; y++)
                        for (int x = from; x < to; x++) {
                            // (a neighbour's ink in the margin isn't this word's)
                            const float want = x >= l && x < r ? c[size_t(y) * kW + x] : 0.0f;
                            const float d = small[size_t(y) * (to - from) + (x - from)] - want;
                            e += d * d;
                        }
                    return e;
                };
                float a = 0, b = 0, e = error(0, 0);
                for (float step : {0.5f, 0.25f, 0.125f})
                    for (bool moved = true; moved;) {
                        moved = false;
                        for (auto [da, db] : {std::pair{-step, 0.0f}, {step, 0.0f}, {0.0f, -step}, {0.0f, step}}) {
                            if (std::abs(a + da) > 1 || std::abs(b + db) > 1) continue;
                            const float t = error(a + da, b + db);
                            if (t < e) e = t, a += da, b += db, moved = true;
                        }
                    }
                if (e < off[z]) off[z] = e, at[z] = {words[i], near_by, float(l) + a, float(r) + b};
            }
        }
        for (size_t z = 0; z < sizes; z++) total[z] += off[z], placed[z].push_back(at[z]);
    }
    for (size_t z = 0; z < sizes; z++)
        if (total[z] / ink < best.off)
            best = {total[z] / ink, kEms[z / std::size(kBases)], kBases[z % std::size(kBases)], placed[z]};
    return best;
}

// the picture's own letters at k times their size: a cubic through their edges' alpha, cut at half. Only from inside
// [left, left + w) x [top, top + h)
void Trace(const std::vector<float>& sheet, int left, int top, int w, int h, int k, std::vector<float>& out) {
    auto at = [&](int x, int y) {
        return x < 0 || y < 0 || x >= w || y >= h ? 0.0f : sheet[size_t(top + y) * kSheetW + size_t(left + x)];
    };
    auto weights = [](float f, float* o) {   // Catmull-Rom
        o[0] = f * (-0.5f + f * (1 - 0.5f * f)), o[1] = 1 + f * f * (-2.5f + 1.5f * f);
        o[2] = f * (0.5f + f * (2 - 1.5f * f)), o[3] = f * f * (-0.5f + 0.5f * f);
    };
    out.assign(size_t(w) * k * h * k, 0.0f);
    for (int y = 0; y < h * k; y++)
        for (int x = 0; x < w * k; x++) {
            const float sx = (float(x) + 0.5f) / float(k) - 0.5f, sy = (float(y) + 0.5f) / float(k) - 0.5f;
            const int ix = int(std::floor(sx)), iy = int(std::floor(sy));
            float wx[4], wy[4], v = 0;
            weights(sx - float(ix), wx), weights(sy - float(iy), wy);
            for (int j = 0; j < 4; j++)
                for (int i = 0; i < 4; i++) v += at(ix + i - 1, iy + j - 1) * wx[i] * wy[j];
            out[size_t(y) * w * k + x] = std::clamp((v - 0.45f) * float(k) * 0.45f + 0.5f, 0.0f, 1.0f);
        }
}

struct Copy {   // the picture in one of its two palettes
    std::vector<uint8_t> alpha;
    uint32_t colour = 0;   // BGR
    uint8_t full = 255;    // an opaque pixel's alpha
    std::vector<uint8_t> made_of;   // what img was made from
    std::shared_ptr<gpu::OverlayImage> img;   // null: made_of isn't the names (or nothing made yet)
};

std::mutex g_lock;
bool g_on = false, g_busy = false;
uint32_t g_data = 0, g_format = 0;
uint64_t g_sig = 0;
Copy g_copy[2];
std::vector<std::wstring> g_strings;
std::future<void> g_work;
bool g_said = false;

// the name table's strings, before a costume puts its own name in (at the first texture: the boot's)
void ReadStrings() {
    if (!g_strings.empty()) return;
    g_strings.resize(kNames);
    for (uint32_t n = 0; n < kNames; n++) {
        const uint32_t p = kernel::R32(kTable + 4 * n);
        if (p < 0x10000 || p >= 0x4000000) continue;
        const auto* s = static_cast<const uint8_t*>(kernel::HostPtr(p));
        std::wstring t;
        while (t.size() < 25 && s[t.size()] >= 0x20) t.push_back(wchar_t(s[t.size()]));
        if (t.size() < 25) g_strings[n] = t;
    }
}

std::shared_ptr<gpu::OverlayImage> Make(const Copy& from, const std::vector<std::wstring>& strings, int k, int which) {
    Word word;
    if (!word.ok()) return nullptr;
    std::vector<float> sheet(from.alpha.size());
    for (size_t i = 0; i < sheet.size(); i++) sheet[i] = float(from.alpha[i]) / float(from.full);
    auto img = std::make_shared<gpu::OverlayImage>();
    const size_t side = size_t(kSheetW) * k;
    img->width = uint32_t(side), img->height = uint32_t(kSheetH * k), img->gw = kSheetW, img->gh = kSheetH, img->cells = true;
    auto& px = img->levels.emplace_back(side * img->height * 4);
    for (size_t i = 0; i < px.size(); i += 4)
        px[i] = uint8_t(from.colour), px[i + 1] = uint8_t(from.colour >> 8), px[i + 2] = uint8_t(from.colour >> 16);
    std::vector<float> big;
    auto put = [&](int left, int top, int w, int h) {   // big, over what is there
        for (int y = 0; y < h * k; y++)
            for (int x = 0; x < w * k; x++) {
                uint8_t& a = px[(size_t(top * k + y) * side + size_t(left * k + x)) * 4 + 3];
                a = std::max(a, uint8_t(big[size_t(y) * w * k + x] * float(from.full) + 0.5f));
            }
    };
    int written = 0, traced = 0, seen = 0;
    std::string other;
    for (int row = 0; row < kDown; row++) {
        for (int col = 0; col < kAcross; col++) {
            const int n = row * kAcross + col, cx = col * kW, cy = row * kH;
            const bool name = row < kNameRows;
            Cell c;
            float ink = 0;
            for (int y = 0; y < kH; y++)
                for (int x = 0; x < kW; x++) {
                    const float a = sheet[size_t(cy + y) * kSheetW + size_t(cx + x)];
                    c[size_t(y) * kW + x] = a, ink += a * a;
                }
            if (ink < 0.5f) continue;
            Fit fit;
            if (name) {
                seen++;
                const std::wstring own[2] = {strings[size_t(n) * 2], strings[size_t(n) * 2 + 1]};
                for (const std::wstring& s : own)
                    if (Fit f = FitString(word, c, s, false); f.off < fit.off) fit = std::move(f);
                // not the names (another language's): not worth more looking
                if (seen == 24 && written < 8) return nullptr;
                if (fit.off > kFits) {
                    std::wstring found;
                    float least = kFits * 1.5f;
                    auto look = [&](const std::wstring& s) {
                        if (const Fit f = FitString(word, c, s, true); f.off < least) least = f.off, found = s;
                    };
                    for (std::wstring s : own) s.erase(std::remove(s.begin(), s.end(), L' '), s.end()), look(s);
                    if (found.empty())
                        for (const std::wstring& s : strings) look(s);
                    if (!found.empty()) {
                        fit = FitString(word, c, found, false);
                        if (fit.off <= kFits) other += (other.empty() ? "" : ", ") + std::string(found.begin(), found.end());
                    }
                }
            } else if (n * 2 + 1 >= 329) {
                for (const wchar_t* s : kAdded)
                    if (Fit f = FitString(word, c, s, false); f.off < fit.off) fit = std::move(f);
            }
            if (fit.off <= kFits) {
                for (const Placed& p : fit.words) {
                    word.Load(p.text, p.near_by);
                    const int from_x = std::max(int(p.x0) - 1, 0), to_x = std::min(int(p.x1) + 2, kW);
                    word.Draw(p.x0, p.x1, fit.em, fit.base, k, from_x, to_x, big);
                    put(cx + from_x, cy, to_x - from_x, kH);
                }
                written++;
            } else if (name || n * 2 >= 328) {
                Trace(sheet, cx, cy, kW, kH, k, big), put(cx, cy, kW, kH), traced++;
            }
        }
    }
    if (written < seen / 2) return nullptr;
    // the side headers' rows: words across the cells' edges, traced whole
    Trace(sheet, 0, kNameRows * kH, kSheetW, 4 * kH, k, big), put(0, kNameRows * kH, kSheetW, 4 * kH);
    LOGI("sharp text: the names' picture %d of 2 at %d times its size, %d written from strings, %d traced%s%s", which + 1, k, written,
         traced, other.empty() ? "" : "; pictures unlike their string: ", other.c_str());
    return img;
}

// (g_lock held) the pictures made shown, or taken away, as the option says
void Show() {
    for (int i = 0; i < 2; i++) {
        const Copy& c = g_copy[i];
        std::shared_ptr<gpu::OverlayImage> img;
        if (g_on && g_data && c.img && c.made_of == c.alpha) {
            if (c.img->format == g_format && c.img->guest_sig == g_sig) {
                gpu::SetOverlay(g_data, c.img, uint8_t(i + 1));
                continue;
            }
            // (made before the first drawing: not shown yet, so not copied, it is large)
            img = c.img.use_count() == 1 ? c.img : std::make_shared<gpu::OverlayImage>(*c.img);
            img->format = g_format, img->guest_sig = g_sig;
        }
        if (g_data) gpu::SetOverlay(g_data, img, uint8_t(i + 1));
        if (img) g_copy[i].img = std::move(img);
    }
}

void Work() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    // a dot for each of the screen's, more would shimmer: the console's picture is 480 lines
    const int k = std::clamp((GetSystemMetrics(SM_CYSCREEN) + 479) / 480, 2, 6);
    for (;;) {
        Copy from;
        std::vector<std::wstring> strings;
        int i = 0;
        {
            std::lock_guard lock(g_lock);
            while (i < 2 && (g_copy[i].alpha.empty() || g_copy[i].made_of == g_copy[i].alpha)) i++;
            if (!g_on || i == 2) {
                g_busy = false;
                return;
            }
            from.alpha = g_copy[i].alpha, from.colour = g_copy[i].colour, from.full = g_copy[i].full;
            strings = g_strings;
        }
        std::shared_ptr<gpu::OverlayImage> img = Make(from, strings, k, i);
        std::lock_guard lock(g_lock);
        if (img) img->format = g_format, img->guest_sig = g_sig;
        g_copy[i].img = std::move(img), g_copy[i].made_of = std::move(from.alpha);
        Show();
    }
}

void Start() {   // (g_lock held)
    if (g_busy || !g_on) return;
    if (std::all_of(std::begin(g_copy), std::end(g_copy), [](const Copy& c) { return c.alpha.empty() || c.made_of == c.alpha; })) return;
    g_busy = true;
    g_work = std::async(std::launch::async, Work);   // (the last one is past its own lock: over)
}

}  // namespace

void SharpNamesApply(bool on) {
    std::lock_guard lock(g_lock);
    g_on = on;
    Show();
    Start();
}

// media\name_us.tm2 as read at boot, the costumes' names in it, about to be converted (src/game/xl_japanese_text.cpp): the
// finer pictures made now from what each palette will show, long before the first name is drawn
void SharpNamesLoaded(const uint8_t* file, size_t size) {
    constexpr size_t kPixels = 0x40, kPalette = kPixels + kSheetW * 640 / 2;   // (4 bits a pixel, 640 rows; 2 x 16 colours)
    uint16_t wide = 0, high = 0;
    if (size < kPalette + 2 * 16 * 4 || std::memcmp(file, "TIM2", 4)) return;
    std::memcpy(&wide, file + 0x24, 2), std::memcpy(&high, file + 0x26, 2);
    if (wide != kSheetW || high < kSheetH || high > 640 || file[0x23] != 4) return;   // (4: 16 colours a pixel)
    std::lock_guard lock(g_lock);
    g_on = SharpText();
    ReadStrings();
    for (int i = 0; i < 2; i++) {
        const uint8_t* pal = file + kPalette + i * 16 * 4;
        Copy now;
        now.alpha.resize(size_t(kSheetW) * kSheetH);
        now.full = 0;
        for (size_t n = 0; n < now.alpha.size(); n++) {
            const uint8_t* c = pal + ((file[kPixels + n / 2] >> (n & 1) * 4) & 15) * 4;
            const uint8_t a = c[3] ? uint8_t(std::min(c[3] * 2 - 1, 255)) : uint8_t(0);   // (as the game converts it)
            if (!(now.alpha[n] = a)) continue;
            if (a > now.full) now.full = a, now.colour = uint32_t(c[2] | c[1] << 8 | c[0] << 16);
        }
        if (!now.full || g_copy[i].alpha == now.alpha) continue;
        g_copy[i].alpha = std::move(now.alpha), g_copy[i].colour = now.colour, g_copy[i].full = now.full;
    }
    Show();
    Start();
}

// a texture's pixels (BGRA) on their way to the graphics card, the render thread's: 1 or 2 for the names' picture in one of
// its two palettes, 0 for any other
int SharpNamesDecoded(const gpu::TextureDesc& d, const std::vector<uint8_t>& px, uint32_t pitch) {
    std::lock_guard lock(g_lock);
    g_on = SharpText();   // (at the start too, before any click)
    ReadStrings();
    constexpr uint32_t kP8 = 0x0B;
    if (d.format != kP8 || d.width != kSheetW || d.height != kSheetH || pitch != kSheetW * 4 || px.size() < size_t(pitch) * kSheetH) return 0;
    Copy now;
    now.alpha.resize(size_t(kSheetW) * kSheetH);
    now.full = 0;
    uint8_t levels[3] = {};
    size_t ink = 0;
    for (size_t i = 0; i < now.alpha.size(); i++) {
        const uint8_t *p = &px[i * 4], a = p[3];
        now.alpha[i] = a;
        if (!a) continue;
        const uint32_t c = uint32_t(p[0] | p[1] << 8 | p[2] << 16);
        if (!ink++) now.colour = c;
        else if (c != now.colour) return 0;   // (names are one colour in three strengths)
        if (a == levels[0] || a == levels[1] || a == levels[2]) continue;
        uint8_t* free = std::find(std::begin(levels), std::end(levels), uint8_t(0));
        if (free == std::end(levels)) return 0;
        *free = a;
        now.full = std::max(now.full, a);
    }
    if (ink < 5000) return 0;
    // which of the two: the one it has been (a costume's name may be new in it), else the one not seen yet
    auto like = [&](const Copy& c) {
        size_t same = 0;
        for (size_t i = 0; i < size_t(kSheetW) * kNameRows * kH; i++) same += c.alpha[i] && c.alpha[i] == now.alpha[i];
        return same * 10 > ink * 7;
    };
    int i = 0;
    while (i < 2 && !(!g_copy[i].alpha.empty() && like(g_copy[i]))) i++;
    if (i == 2) {
        if (!g_copy[0].alpha.empty() && !g_copy[1].alpha.empty()) {   // another language's picture: both anew
            if (g_data) gpu::SetOverlay(g_data, nullptr, 1), gpu::SetOverlay(g_data, nullptr, 2);
            g_copy[0] = {}, g_copy[1] = {};
        }
        i = g_copy[0].alpha.empty() ? 0 : 1;
    }
    const uint64_t sig = gpu::OverlaySig(d.data);
    if (g_data && g_data != d.data) gpu::SetOverlay(g_data, nullptr, 1), gpu::SetOverlay(g_data, nullptr, 2);
    const bool moved = g_data != d.data || g_format != d.format || g_sig != sig;
    g_data = d.data, g_format = d.format, g_sig = sig;
    Copy& c = g_copy[i];
    if (!c.alpha.empty() && c.alpha != now.alpha && !g_said) g_said = true, LOGI("sharp text: the names' picture is not as loaded, made again");
    const bool anew = c.alpha != now.alpha || c.colour != now.colour;
    if (anew) c.alpha = std::move(now.alpha), c.colour = now.colour, c.full = now.full;
    if (anew || moved) Show();
    Start();
    return i + 1;
}

}  // namespace dw3
