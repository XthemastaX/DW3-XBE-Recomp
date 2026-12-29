// Shared pieces of the XL celebration port (src/game/xl_celebration.cpp) for the per-cut files (xl_celeb_*.cpp).
#pragma once
#include <cstdint>
#include <initializer_list>

#include "xdk/hle.h"

namespace dw3::xlc {

constexpr uint32_t kChunkLoader = 0x5A5328;   // 0x108660() (oped's file / chunk object)
constexpr uint32_t kLoadChunk = 0x108770, kChunkStart = 0x108980, kChunkGet = 0x108930, kConvert = 0x10CCA0;
constexpr uint32_t kAddItem = 0xF7C90, kItemModel = 0xF7CF0, kInstance = 0x10B8A0;
constexpr uint32_t kLipTrack = 0xF4C00, kLipStart = 0x10BA30, kFaceStart = 0x10BB00;
constexpr uint32_t kKingdomAddr = 0x5A4570;

// the XL-only shot cut `cut` plays in the celebration now (0: the script's Xbox shot)
uint32_t Shot(int cut);
// one of XL's scripts is playing
bool XlScript();
// thiscall from a hook (ecx = self; the callee pops its arguments)
uint32_t This(X86Context& ctx, uint32_t fn, uint32_t self, std::initializer_list<uint32_t> args);
// loads XL OPED.BNS chunk (xl_sector, count) through the oped loader (served from oped.ovl)
void LoadChunk(X86Context& ctx, uint32_t xl_sector, uint32_t count);
// waits for chunk i of the last loads (0x108980 / 0x108930, retried until ready) and converts it (0x10CCA0)
uint32_t ConvertChunk(X86Context& ctx, uint32_t scene, uint32_t i);
// a free item number for XL model `xl` in this cut's loader (not one of `taken`), served from celebrations.bin's
// converted models; 0xA0 if none. Call in a cut's setup before it resets its loader.
uint32_t BorrowItem(uint32_t loader, uint32_t xl, std::initializer_list<uint32_t> taken);

}  // namespace dw3::xlc
