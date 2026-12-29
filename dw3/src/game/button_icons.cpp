// Button icons: the Xbox controller pictures (A B X Y, L R, Start, Back, the Duke) or PlayStation ones (cross, circle,
// triangle, square, L2 R2, Start, Select, the DualShock 2), or the player's own keys and mouse buttons, as
// settings.toml's button_icons chooses: 0 auto (what was pressed last), 1 Xbox, 2 PlayStation, 3 keyboard and mouse.
//
// The keys are drawn here (key_icons.cpp) from the bindings, over the game's own atlas (13 cells of 24 x 24 from
// (376, 232), cell n in palette 36 + n) and the Database's note; again when a binding changes and when the menus' keys
// take over from the battle's. The Options' pictures of a controller stay the controller last used.
//
// Four pictures show controllers: the HUD atlas (linkdataUS 1, converted once at boot; the battle HUD and every menu's
// prompts are drawn from its bottom row), the Options orb's controller (1258 picture 38), the controller settings'
// Duke (1275 picture 11) and the Options list's CONTROLLER icon (1275 picture 9). tools\icons\make_ps_icons.py makes
// their PlayStation versions from the PS2 discs into icons\playstation\ beside the exe, each named by the hash of the
// Xbox picture's pixels and palette, with _menu, _options or _database for a picture of those screens' banks. (Also
// the Database's picture, 1277 picture 2: its note's A, the cross on PS2; and each language pack's own copies.)
//
// The game converts each TIM2 picture into its PS2-style texture memory with 0xD8B50 (menus) or 0xD8AA0 (the HUD,
// the atlas at boot), the file first on the stack. [[hook]]s at their entries know the Xbox pictures by their hash (and the PlayStation ones it put
// there itself, for a file the game keeps and converts again) and writes the chosen pixels and palette into the file
// before it is read, whether the file came from the disc or the game's Z: cache. On a change each picture is converted
// again with the game's own arguments: the atlas at the next Swap, a menu picture in the next frame that draws its
// screen (until then its place may hold another screen's pictures).
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

#include "app/app.h"
#include "common/settings_ui.h"
#include "core/input.h"
#include "core/log.h"
#include "game/key_icons.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {

bool InMenu();   // soft_reset.cpp

namespace {

// the game's two TIM2 converters, both (file, ...) on the stack:
// 0xD8B50(file, place, &next place, palette slot, palette flag): the menus' banks
// 0xD8AA0(file, a, b, table index, palette slot, palette flag), all values: the HUD atlas and battle pictures
constexpr uint32_t kConvertMenu = 0xD8B50;
constexpr uint32_t kConvertHud = 0xD8AA0;

uint32_t g_mode = 0;  // the setting: 0 auto, 1 Xbox, 2 PlayStation, 3 keyboard and mouse

enum Set { kXbox, kPs, kKeys };
constexpr const char* kSetNames[] = {"Xbox", "PlayStation", "keyboard and mouse"};

enum Screen { kAlways, kMainMenu, kOptions, kDatabase, kScreens };

struct Picture {
    uint64_t xbox_key = 0, ps_key = 0;  // hashes of the pixels and palette
    uint32_t size = 0, data = 0;        // TIM2 file size, offset of the pixels (palette follows, to the end)
    std::vector<uint8_t> ps;            // the PlayStation file
    std::vector<uint8_t> xbox;          // the game's own file, kept when first seen
    int screen = kAlways;               // when it may be converted again on a change (below)
    bool seen = false;
    Set shows = kXbox;                  // what the last conversion got
    input::KeyLayout keys{};            // kKeys: the keys it shows
    uint32_t fn = 0, args[6] = {};      // the last conversion: which converter, its arguments
    uint32_t buffer = 0;                // guest copy for converting it again
};

std::vector<Picture> g_pics;
bool g_loaded = false;
std::mutex g_lock;
// A menu picture's place in texture memory is only its own while its screen is up (another screen's pictures go
// there later), so it is converted again only in a frame that drew its screen: the main menu's frame (0x97140) or
// the Options screens' picture draw (0x9BA40), [[hook]]s that set these. The atlas stays for the whole run.
std::atomic<bool> g_drawn[kScreens] = {};
bool g_auto_ps = false;  // the controller last pressed is a PlayStation one (checked every frame)
bool g_auto_keys = false;  // the keyboard or mouse was pressed after it
input::KeyLayout g_keys{};  // the bindings in force: the menus' or the battle's (read every frame)
int g_pad_message = 0;     // Swaps left of a message about a controller itself (Dw3IconsPadMessage)
std::vector<uint64_t> g_key_rows;  // the atlas button rows written with keys (Hash of the row): not a new atlas

uint64_t Hash(const uint8_t* p, size_t n) {
    uint64_t h = 0xCBF29CE484222325ull;
    for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 0x100000001B3ull;
    return h;
}

uint32_t Rd32(const uint8_t* p) {
    uint32_t v;
    std::memcpy(&v, p, 4);
    return v;
}

uint16_t Rd16(const uint8_t* p) {
    uint16_t v;
    std::memcpy(&v, p, 2);
    return v;
}

// a TIM2 file's size and pixel offset; false when it is not one picture as the converter takes it
bool Shape(const uint8_t* f, size_t avail, uint32_t& size, uint32_t& data) {
    if (avail < 48 || std::memcmp(f, "TIM2", 4) != 0) return false;
    uint32_t tot = Rd32(f + 16);
    uint32_t hdr = Rd16(f + 28);
    if (tot > 0x400000 || hdr < 48 || hdr >= tot) return false;
    size = 16 + tot;
    data = 16 + hdr;
    return size <= avail;
}

void Load() {
    if (g_loaded) return;
    g_loaded = true;
    std::filesystem::path dir = app::ExeDir() / "icons" / "playstation";
    std::error_code ec;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const std::filesystem::path& p = it->path();
        if (p.extension() != ".tm2") continue;
        Picture pic;
        std::string stem = p.stem().string();
        // <hash of the Xbox picture>[_menu|_options]: the suffix names the screen drawing it (none: any frame)
        if (stem.size() < 16) continue;
        pic.xbox_key = std::strtoull(stem.substr(0, 16).c_str(), nullptr, 16);
        std::string screen = stem.substr(16);
        pic.screen = screen == "_menu"       ? kMainMenu
                     : screen == "_options"  ? kOptions
                     : screen == "_database" ? kDatabase
                                             : kAlways;
        std::ifstream f(p, std::ios::binary);
        pic.ps.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        if (!Shape(pic.ps.data(), pic.ps.size(), pic.size, pic.data) || pic.size != pic.ps.size()) {
            LOGW("button icons: %s is not a TIM2 picture", p.string().c_str());
            continue;
        }
        pic.ps_key = Hash(pic.ps.data() + pic.data, pic.size - pic.data);
        g_pics.push_back(std::move(pic));
    }
    LOGR("button icons: %zu PlayStation pictures in %s", g_pics.size(), dir.string().c_str());
}

// the controller pictures' set; with the keys chosen, the controller last used
bool WantPs() { return g_mode == 2 || (g_mode != 1 && g_auto_ps); }
bool WantKeys() { return g_mode == 3 || (g_mode == 0 && g_auto_keys); }

// ---- the atlas ----
constexpr uint32_t kAtlasW = 1024, kRowX = 376, kRowY = 232, kRowPalette = 36;

bool IsAtlas(const uint8_t* f) {
    return Rd16(f + 16 + 20) == kAtlasW && Rd16(f + 16 + 22) == 256 && Rd16(f + 16 + 14) == 1568 && f[16 + 19] == 4;
}

uint64_t RowHash(const uint8_t* f, uint32_t data) {
    uint64_t h = 0;
    for (uint32_t y = 0; y < uint32_t(kKeyCell); y++)
        h = h * 31 + Hash(f + data + ((kRowY + y) * kAtlasW + kRowX) / 2, kKeyCells * kKeyCell / 2);
    return h;
}

// the keys over the game's own atlas in f: the button cells and their palettes only
void PutKeyRow(uint8_t* f, uint32_t data, const input::KeyLayout& keys) {
    struct Row {
        input::KeyLayout keys;
        uint8_t px[kKeyCell][kKeyCells * kKeyCell];
    };
    static std::vector<Row> rows;   // the last few drawn: the battle's and the menus' come and go
    size_t r = 0;
    while (r < rows.size() && std::memcmp(&rows[r].keys, &keys, sizeof(keys)) != 0) r++;
    if (r == rows.size()) {
        if (rows.size() >= 4) rows.erase(rows.begin());
        rows.emplace_back();
        r = rows.size() - 1;
        rows[r].keys = keys;
        DrawKeyCells(keys, rows[r].px);
    }
    KeyRowPut(keys, rows[r].px);
    for (uint32_t y = 0; y < uint32_t(kKeyCell); y++) {
        uint8_t* to = f + data + ((kRowY + y) * kAtlasW + kRowX) / 2;
        for (int x = 0; x < kKeyCells * kKeyCell; x += 2) to[x / 2] = uint8_t(rows[r].px[y][x] | rows[r].px[y][x + 1] << 4);
    }
    uint8_t pal[16][4];
    KeyPalette(pal);
    uint8_t* clut = f + data + kAtlasW * 256 / 2;
    for (uint32_t n = 0; n < uint32_t(kKeyCells); n++) std::memcpy(clut + (kRowPalette + n) * 64, pal, 64);
    uint64_t row = RowHash(f, data);
    for (uint64_t k : g_key_rows)
        if (k == row) return;
    g_key_rows.push_back(row);
}

// ---- the Database's note: "Hold down (A) button to remove text", 512 x 512, 8 bits ----
// The PlayStation picture has its cross in the A's place and in the colours only the A used: where the two pictures
// differ is the button, and the colours used nowhere else are free for the key
bool IsDatabase(const Picture& p) {
    const uint8_t* f = p.ps.data();
    return p.screen == kDatabase && p.ps.size() >= p.data + 512 * 512 + 1024 && Rd16(f + 16 + 20) == 512 &&
           Rd16(f + 16 + 22) == 512 && f[16 + 19] == 5 && Rd16(f + 16 + 14) == 256;
}

void PutKeyNote(uint8_t* f, const Picture& p, const input::KeyLayout& keys) {
    const uint8_t *ps = p.ps.data() + p.data, *xbox = p.xbox.data() + p.data;
    std::memcpy(f + p.data, ps, p.size - p.data);
    uint8_t *px = f + p.data, *pal = px + 512 * 512;
    auto colour = [&](int v) { return pal + 4 * ((v & 0xE7) | (v & 8) << 1 | (v & 16) >> 1); };   // (the PS2's order)
    int x0 = 512, y0 = 512, x1 = 0, y1 = 0;
    bool used[256] = {};
    for (int y = 0; y < 512; y++)
        for (int x = 0; x < 512; x++) {
            int i = y * 512 + x;
            if (ps[i] == xbox[i]) {
                used[ps[i]] = true;
                continue;
            }
            x0 = std::min(x0, x), x1 = std::max(x1, x + 1), y0 = std::min(y0, y), y1 = std::max(y1, y + 1);
        }
    const int size = std::min({x1 - x0, y1 - y0, 64});
    int clear = -1;
    for (int v = 0; v < 256 && clear < 0; v++)
        if (used[v] && colour(v)[3] == 0) clear = v;
    std::vector<int> spare;
    for (int v = 0; v < 256; v++)
        if (!used[v]) spare.push_back(v);
    if (size < 8 || clear < 0 || spare.size() < 15) return;   // (left as the PlayStation's)
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++)
            if (ps[y * 512 + x] != xbox[y * 512 + x]) px[y * 512 + x] = uint8_t(clear);
    uint8_t rgba[16][4];
    KeyPalette(rgba);
    for (int i = 1; i < 16; i++) std::memcpy(colour(spare[size_t(i - 1)]), rgba[i], 4);
    std::vector<uint8_t> key(size_t(size) * size_t(size));
    DrawKey(keys, input::kA, size, size, key.data());
    const int ox = x0 + (x1 - x0 - size) / 2, oy = y0 + (y1 - y0 - size) / 2;
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++)
            if (uint8_t v = key[size_t(y * size + x)]) px[(oy + y) * 512 + ox + x] = uint8_t(spare[size_t(v - 1)]);
}

// what a picture should show now
Set Want(const Picture& p) {
    if (WantKeys() && ((p.screen == kAlways && g_pad_message == 0) || IsDatabase(p))) return kKeys;
    return WantPs() && !p.ps.empty() ? kPs : kXbox;
}

bool Current(const Picture& p, Set want) {
    return p.shows == want && (want != kKeys || std::memcmp(&p.keys, &g_keys, sizeof(g_keys)) == 0);
}

}  // namespace

uint32_t& ButtonIcons() { return g_mode; }

bool ButtonIconsReady() {
    std::lock_guard<std::mutex> lock(g_lock);
    Load();
    for (const Picture& p : g_pics)
        if (!p.ps.empty()) return true;   // (an atlas of the game's own may be there without one)
    return false;
}

bool ButtonIconsPs() { return WantPs(); }
bool ButtonIconsKeys() { return WantKeys(); }

void ButtonIconsPadMessage() { g_pad_message = 10; }

// at each Swap (taller_view.cpp's hook): auto follows the controller last pressed, whatever its port, or the keyboard
// and mouse; a picture showing another set, or other keys, is converted again (the atlas at once, a menu picture in a
// frame that drew its screen)
void ButtonIconsFrame(X86Context& ctx) {
    bool ps = input::LastUsedIsPlayStation();  // every frame: a quick press on the other pad still counts
    bool keys = input::KeyboardLastUsed();
    if (ps != g_auto_ps) LOGR("button icons: controller in use is %s", ps ? "PlayStation" : "Xbox");
    if (keys != g_auto_keys) LOGR("button icons: %s in use", keys ? "keyboard and mouse" : "a controller");
    g_auto_ps = ps;
    g_auto_keys = keys;
    g_keys = input::CurrentKeys(InMenu());
    if (g_pad_message > 0) g_pad_message--;
    bool drawn[kScreens];
    for (int s = 0; s < kScreens; s++) drawn[s] = s == kAlways || g_drawn[s].exchange(false);
    for (size_t i = 0;; i++) {
        uint32_t fn, buffer, need, a[6];
        const char* what;
        uint64_t key;
        Set want;
        {
            std::lock_guard<std::mutex> lock(g_lock);
            if (i >= g_pics.size()) return;
            Picture& p = g_pics[i];
            want = Want(p);
            if (!p.seen || p.xbox.empty() || Current(p, want) || !drawn[p.screen]) continue;
            need = (p.size + 15u) & ~15u;
            if (!p.buffer) p.buffer = mem::AllocSystem(need + 64, 64);
            if (!p.buffer) continue;
            // the game's own file: the converter hook writes the chosen set into it
            std::memcpy(::kernel::HostPtr(p.buffer), p.xbox.data(), p.size);
            // the atlas's last two palettes (96, 97, the Xbox's additions, unused by the buttons) share their slots
            // with the menu bank loaded after it (the battle preparation panels' colours): only the first 96 again
            if (p.screen == kAlways && Rd16(p.xbox.data() + 16 + 14) == 1568) {
                auto* h = static_cast<uint8_t*>(::kernel::HostPtr(p.buffer)) + 16;
                const uint16_t ncol = 1536;
                const uint32_t clut = 1536 * 4;
                std::memcpy(h + 14, &ncol, 2);
                std::memcpy(h + 4, &clut, 4);
            }
            fn = p.fn;
            buffer = p.buffer;
            std::memcpy(a, p.args, sizeof(a));
            what = p.screen == kMainMenu  ? "main menu"
                   : p.screen == kOptions ? "Options"
                   : p.screen == kDatabase ? "Database"
                                           : "HUD";
            key = p.xbox_key;
        }
        // the converter keeps one texture record per place: converting again swaps that record's block, nothing piles
        // up (checked: the converters' record table, 0x5A0D00, stays the same size over many switches)
        LOGR("button icons: %s picture %016llx to %s", what, (unsigned long long)key, kSetNames[want]);
        if (fn == kConvertMenu)  // its third argument is where it writes the next place: a scratch word
            ::kernel::CallGuest(ctx, kConvertMenu, {buffer, a[1], buffer + need, a[3], a[4]});
        else
            ::kernel::CallGuest(ctx, kConvertHud, {buffer, a[1], a[2], a[3], a[4], a[5]});
    }
}

// either converter's entry: an Xbox button picture gets the chosen set's pixels and palette
void ConvertPicture(X86Context& ctx, uint32_t fn) {
    uint32_t file = ::kernel::R32(ctx.esp + 4);
    auto* f = static_cast<uint8_t*>(::kernel::HostPtr(file));
    uint32_t size, data;
    if (!f || !Shape(f, 0x400000, size, data)) return;
    std::lock_guard<std::mutex> lock(g_lock);
    Load();
    // the HUD atlas without a PlayStation version (none installed, or another release's): the keys can still go in it
    if (IsAtlas(f) && size >= data + kAtlasW * 128 + 1568 * 4) {
        uint64_t key = Hash(f + data, size - data);
        bool known = false;
        for (const Picture& p : g_pics) known |= key == p.xbox_key || (!p.ps.empty() && key == p.ps_key);
        const uint64_t row = RowHash(f, data);
        for (uint64_t k : g_key_rows) known |= k == row;
        if (!known) {
            LOGW("button icons: a HUD atlas without a PlayStation version (%016llx)", (unsigned long long)key);
            Picture pic;
            pic.xbox_key = key;
            pic.size = size;
            pic.data = data;
            g_pics.push_back(std::move(pic));
        }
    }
    for (Picture& p : g_pics) {
        if (p.size != size || p.data != data) continue;
        uint64_t key = Hash(f + data, size - data);
        bool xbox = key == p.xbox_key;
        if (!xbox && (p.ps.empty() || key != p.ps_key)) continue;
        if (xbox && p.xbox.empty()) p.xbox.assign(f, f + size);
        Set want = Want(p);
        if (want != kPs && p.xbox.empty()) return;  // never saw the game's own: leave it
        const std::vector<uint8_t>& from = want == kPs ? p.ps : p.xbox;
        if (xbox != (want != kPs)) std::memcpy(f + data, from.data() + data, size - data);
        if (want == kKeys && p.screen == kDatabase) PutKeyNote(f, p, g_keys);
        else if (want == kKeys) PutKeyRow(f, data, g_keys);
        if (file != p.buffer) {  // the game's own conversion (ours repeats it)
            p.fn = fn;
            for (int i = 0; i < 6; i++) p.args[i] = ::kernel::R32(ctx.esp + 4 + 4 * i);
        }
        if (!p.seen || p.shows != want)
            LOGR("button icons: picture %016llx (%u bytes) as %s", (unsigned long long)p.xbox_key, size, kSetNames[want]);
        p.seen = true;
        p.shows = want;
        p.keys = g_keys;
        return;
    }
}

}  // namespace dw3

// [[hook]] at the entry of 0xD8B50, the menus' TIM2 converter
void Dw3ConvertPicture(X86Context& ctx, uint8_t* base) {
    (void)base;
    dw3::ConvertPicture(ctx, dw3::kConvertMenu);
}

// [[hook]] at the entry of 0xD8AA0, the HUD's TIM2 converter (the atlas, at boot)
void Dw3ConvertHudPicture(X86Context& ctx, uint8_t* base) {
    (void)base;
    dw3::ConvertPicture(ctx, dw3::kConvertHud);
}

// [[hook]] at 0xD8010, each turn of the loop holding "Please Press START on the Player 2 Controller" up: its START is
// that controller's (the keyboard only plays controller 1)
void Dw3IconsPadMessage(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    dw3::ButtonIconsPadMessage();
}

// [[hook]] at the entry of 0x97140, one frame of the main menu (its bank, with the Options orb's controller, is up)
void Dw3IconsMainMenuFrame(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    dw3::g_drawn[dw3::kMainMenu] = true;
}

// [[hook]] at the entry of 0x1AF20, the Database's tabs drawn (each of its frames: its bank, with the note's button
// picture, 1277 picture 2, is up)
void Dw3IconsDatabaseDraw(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    dw3::g_drawn[dw3::kDatabase] = true;
}

// [[hook]] at the entry of 0x9BA40, the Options screens' picture draw (their bank, with the controller picture, is up)
void Dw3IconsOptionsDraw(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    dw3::g_drawn[dw3::kOptions] = true;
}
