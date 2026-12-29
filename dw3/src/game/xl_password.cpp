// XL's Xtreme challenge password (SLUS_206.17 0x21E6A0 and its helpers; notes: side-session-notes
// challenge_password.md), shown by the end screen's GET PASSWORD (src/game/xl_challenge.cpp). A reimplementation
// checked against the original MIPS code run in an interpreter (thousands of random inputs). KOEI's ranking site that
// read these is gone; the password is kept as XL made it.
#include <cstdint>
#include <cstring>
#include <ctime>

namespace dw3 {
namespace {
struct XlPwRecord { int16_t life_max, musou_max; uint8_t b4, b5; };  // unit +0x220, +0x252, +0x24A, +0x24B
struct XlPwInput {               // XL's 0x60-byte struct; only these fields are used
    XlPwRecord rec[3];           // +0x00 / +0x18 / +0x30
    uint32_t chr;                // +0x48 character id (0..40)
    uint32_t type;               // +0x4C type code (SD 0, BA 1, CM 2, Ironman 3, Time Attack 4, Endurance 5)
    uint32_t v50;                // +0x50 19 bits
    uint32_t v54;                // +0x54 19 bits
    float    speed;              // +0x58 (<= 25.5)
};
struct XlPwState {
    uint64_t rand_seed = 1;      // newlib rand() state (_reent + 0xA8)
    uint32_t key_seed  = 2;      // gp-0x7D74 (0x2D03FC), initial 2, persists between calls
    uint32_t item_flag = 0;      // gp-0x6D2C, from 0x21CAC0: unit mask(+0x270) & 0xFFFFFD7FFF ? 1 : 0
    int rand() { rand_seed = rand_seed * 6364136223846793005ULL + 1; return (int)((rand_seed >> 32) & 0x7FFFFFFF); }
    void srand(uint32_t s) { rand_seed = s; }
};

uint64_t Rotr52(uint64_t v, uint32_t n) {
    if (n >= 53) n %= 52;
    return ((v & ((1ULL << n) - 1)) << (52 - n)) | (v >> n);
}
uint64_t SwapNib(uint64_t v, uint32_t a, uint32_t b) {   // 0x21D620
    a &= 15; b &= 15;
    if (a == b) return v;
    uint64_t na = (v >> (4 * a)) & 15, nb = (v >> (4 * b)) & 15;
    v &= ~((15ULL << (4 * a)) | (15ULL << (4 * b)));
    return v | (nb << (4 * a)) | (na << (4 * b));
}
uint32_t ByteSum6(uint64_t v) {
    uint32_t s = 0;
    for (int i = 0; i < 8; i++) s += (uint32_t)(v >> (8 * i)) & 0xFF;
    return (((s & 0xFFFF) + (s >> 16)) & 0xFF) & 0x3F;
}
void MakeKeys(XlPwState& st, uint32_t s3, uint32_t K[5]) {  // 0x21DD30
    const uint32_t A = 0x41C64E6D, C = 0x3039;
    uint32_t seed = s3 * 0x10001u;
    seed += seed << 8;
    if (seed) st.key_seed = seed;
    st.key_seed = st.key_seed * A + C;
    int32_t w[10];
    for (int i = 0; i < 10; i++)
        for (int j = 0; j < 15; j++) {
            st.key_seed = st.key_seed * A + C;
            uint32_t hi = (st.key_seed >> 16) & 0x7FFF;
            st.key_seed = st.key_seed * A + C;
            w[i] = (int32_t)((hi << 16) | ((st.key_seed >> 16) & 0x7FFF));
        }
    for (int k = 0; k < 5; k++) K[k] = (uint32_t)w[(w[0] >> k) % 10];
}
void Pack(const XlPwInput& in, uint64_t& P0, uint64_t& P1) {  // 0x21D8F0
    int m0 = 0, m1 = 0, m2 = 0, m3 = 0;
    for (const auto& r : in.rec) {
        if (r.life_max > m0) m0 = r.life_max;
        if (r.musou_max > m1) m1 = r.musou_max;
        if (r.b4 > m2) m2 = r.b4;
        if (r.b5 > m3) m3 = r.b5;
    }
    uint32_t c0 = (uint32_t)(m0 / 5 - 20), c1 = (uint32_t)(m1 / 5 - 20);
    if (c0 >= 64) c0 = 63;
    if (c1 >= 64) c1 = 63;
    const XlPwRecord *r0 = &in.rec[0], *r1 = &in.rec[1], *r2 = &in.rec[2];
    P0 = c0 | (uint64_t)(r0->life_max != r1->life_max) << 6 | (uint64_t)m2 << 8
       | (uint64_t)(r0->b4 != r1->b4) << 16 | (uint64_t)(r0->musou_max != r2->musou_max) << 17;
    P1 = c1 | (uint64_t)(r0->musou_max != r1->musou_max) << 6 | (uint64_t)(r0->life_max != r2->life_max) << 7
       | (uint64_t)m3 << 8 | (uint64_t)(r0->b5 != r1->b5) << 16 | (uint64_t)(r0->b4 != r2->b4) << 17;
    P0 |= (uint64_t)(in.v50 & 0x7FFFF) << 18;
    P1 |= (uint64_t)(in.v54 & 0x7FFFF) << 18;
    P0 |= (uint64_t)(in.chr & 0x3F) << 37;
    P0 |= (uint64_t)(in.type & 7) << 43;
}

// clock_bcd = {second, minute, hour} as the raw BCD bytes of sceCdReadClock, or nullptr if the read failed.
// Writes 24 letters + NUL to out. (The original's return value, an error mask, is ignored by its caller.)
void XlPasswordEncode(XlPwState& st, XlPwInput& in, const uint8_t* clock_bcd, char out[25]) {
    uint32_t s0 = in.v50;
    while (s0 >= 16) s0 >>= 1;
    uint32_t b1, b2, b3;
    if (!clock_bcd) {
        st.srand((uint32_t)st.rand());
        b2 = st.rand() % 24; b1 = st.rand() % 60; b3 = st.rand() % 60;
    } else { b1 = clock_bcd[0]; b2 = clock_bcd[1]; b3 = clock_bcd[2]; }
    s0 &= 15;
    uint32_t s3 = ((b1 + b2 + b3) & 0x75) | ((~s0 & 1) << 1) | (((s0 >> 1) & 1) << 3) | ((~(s0 >> 2) & 1) << 7);
    uint32_t K[5];
    MakeKeys(st, s3, K);
    uint64_t P0, P1;
    Pack(in, P0, P1);
    // speed code (6 bits)
    float f = 10.0f * in.speed;
    uint32_t v = (f >= 2147483648.0f) ? ((uint32_t)(int32_t)(f - 2147483648.0f) | 0x80000000u) : (uint32_t)(int32_t)f;
    uint32_t code;
    if (v < 191) code = (v - 90) / 5;
    else { code = (uint32_t)(st.rand() & 31) + 32; in.speed = (float)(int)(code * 5 + 90) / 10.0f; }
    P1 |= (uint64_t)(code & 0x3F) << 37;
    uint32_t c0 = ByteSum6(P0);
    P0 |= (uint64_t)c0 << 46;
    uint32_t c1 = ByteSum6(P1) & 7;
    P1 |= (uint64_t)c1 << 43;
    P1 |= (uint64_t)(((c0 | c1) + st.item_flag) & 0x3F) << 46;
    // scramble P0
    P0 = Rotr52(P0, K[2]);
    uint32_t a = K[3], b = K[4];
    for (int i = 0; i < 8; i++) { a >>= 1; b >>= 1; P0 = SwapNib(P0, a % 13, b % 13); }
    P0 ^= ((uint64_t)(K[0] & 0xFFFFF) << 32) | K[1];
    P0 += K[3];
    a = K[2]; b = K[0];
    for (int i = 0; i < 8; i++) { a >>= 1; b >>= 1; P0 = SwapNib(P0, a % 13, b % 13); }
    P0 = Rotr52(P0, K[1]);
    // scramble P1
    P1 = Rotr52(P1, K[3]);
    a = K[4]; b = K[0];
    for (int i = 0; i < 8; i++) { a >>= 1; b >>= 1; P1 = SwapNib(P1, a % 13, b % 13); }
    P1 ^= ((uint64_t)(K[1] & 0xFFFFF) << 32) | K[3];
    P1 = Rotr52(P1, K[4]);
    P1 += K[2];
    P0 |= (uint64_t)(s3 & 15) << 52;
    P1 |= (uint64_t)((s3 >> 4) & 15) << 52;
    // text (0x21D210)
    P0 ^= 0x4E45544E494EULL;   // "NINTEN" little-endian
    P1 ^= 0x454255434D47ULL;   // "GMCUBE" little-endian
    for (int i = 0; i < 12; i++) { out[i] = (char)('A' + P0 % 26); P0 /= 26; }
    for (int i = 0; i < 12; i++) { out[12 + i] = (char)('Z' - P1 % 26); P1 /= 26; }
    out[24] = 0;
    // the original's self-check decode (0x21E0B0) runs the key generator once more with the s3 read back
    MakeKeys(st, s3, K);
}

}  // namespace

// the screen's three lines of 9 (XL 0x5AA194: 4 letters, a space, 4 letters) from the run's values
void XlPassword(int16_t life_max, int16_t musou_max, uint32_t chr, uint32_t type, uint32_t v50, uint32_t v54,
                bool v54_random, bool speed_random, float speed, char out[27]) {
    static XlPwState st;
    static bool seeded = false;
    if (!seeded) seeded = true, st.srand(uint32_t(std::time(nullptr)));
    XlPwInput in{};
    for (auto& r : in.rec) r = XlPwRecord{life_max, musou_max, 0, 0};   // the stats at the end (XL also snapshots
                                                                          // them at the start and midway)
    in.chr = chr;
    in.type = type;
    in.v50 = v50;
    in.v54 = v54_random ? uint32_t(st.rand()) & 0x7FFFF : v54;
    in.speed = speed_random ? float(st.rand() % 180) / 10.0f : speed;
    std::time_t now = std::time(nullptr);
    std::tm t{};
#ifdef _WIN32
    localtime_s(&t, &now);
#else
    localtime_r(&now, &t);
#endif
    auto bcd = [](int v) { return uint8_t((v / 10) << 4 | (v % 10)); };
    uint8_t clock[3] = {bcd(t.tm_sec), bcd(t.tm_min), bcd(t.tm_hour)};
    char letters[25];
    XlPasswordEncode(st, in, clock, letters);
    for (int line = 0; line < 3; line++) {
        std::memcpy(out + 9 * line, letters + 8 * line, 4);
        out[9 * line + 4] = ' ';
        std::memcpy(out + 9 * line + 5, letters + 8 * line + 4, 4);
    }
}

}  // namespace dw3
