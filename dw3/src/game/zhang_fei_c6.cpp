// Zhang Fei's C6 damage, a core fix of the port (always on: the charge is otherwise useless). His ground stomp deals 1 point of damage in
// DW3 and XL; DW4 on and the Remaster fixed it. The PS2 patch: in his attack data (linkdataUS file 537, XL's LINKDAT2
// 410, the same record at +0x1CB) the first byte of
//   04 27 37 3C 32 0F 0D 1B 00 0F 0C 67 03 00 09 27 FF 00 00 00 00 01 00 00 00 20 08 00 00 05 FF 06
// becomes 0x14. Here the file is patched as it is read (0x32580(file, buffer): every load ends at 0x325CF with edi =
// the file, esi = its buffer, the cached path included), only where those 32 bytes are found.
#include <cstdint>
#include <cstring>

#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace {
constexpr uint32_t kFile = 537, kAt = 0x1CB;
constexpr uint8_t kRecord[32] = {0x04, 0x27, 0x37, 0x3C, 0x32, 0x0F, 0x0D, 0x1B, 0x00, 0x0F, 0x0C, 0x67, 0x03, 0x00, 0x09, 0x27,
                                 0xFF, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x20, 0x08, 0x00, 0x00, 0x05, 0xFF, 0x06};
}  // namespace

// [[hook]] at 0x325CF, a file read into its buffer (edi = the file, esi = the buffer)
void Dw3ZhangFeiC6(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.edi != kFile || !ctx.esi) return;
    uint8_t* p = static_cast<uint8_t*>(::kernel::HostPtr(ctx.esi + kAt));
    if (std::memcmp(p, kRecord, sizeof(kRecord))) return;
    p[0] = 0x14;
    LOGI("fix: Zhang Fei's C6 damage fixed (file %u +0x%X: 04 -> 14)", kFile, kAt);
}
