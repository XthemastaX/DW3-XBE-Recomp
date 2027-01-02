// Controller `port` in `player`'s place for a while, with the settings of that player's own controller: the game keeps them
// by port, Options has them for players 1 and 2 (X, 27 Dec 2026: player 3 has player 1's, player 4 player 2's). The bow's up
// and down (0x2469E4) it asks by player anyway (0xB07DE). All as it was afterwards: the save is a copy of that memory.
#pragma once
#include <cstdint>
#include <cstring>

#include "kernel/kernel.h"
#include "kernel/memory.h"

namespace dw3 {
class GuardPad {
    static constexpr uint32_t kPorts = 0x3A5CEC;       // each player's controller, 4 none
    static constexpr uint32_t kButtons = 0x246A08;     // by port: what its 16 buttons do (0x6EBD0)
    static constexpr uint32_t kButtonsSize = 0x40;
    static constexpr uint32_t kNoShake = 0x2469D4;     // by port: vibration off (0xAFDF9)

public:
    GuardPad(uint32_t player, uint32_t port) : at_(kPorts + player * 4), port_(port), own_(::kernel::R32(at_)) {
        ::kernel::W32(at_, port);
        if (own_ > 3 || port > 3 || own_ == port) return;
        void* const buttons = ::kernel::HostPtr(kButtons + port * kButtonsSize);
        std::memcpy(buttons_, buttons, kButtonsSize);
        std::memcpy(buttons, ::kernel::HostPtr(kButtons + own_ * kButtonsSize), kButtonsSize);
        no_shake_ = ::kernel::R32(kNoShake + port * 4);
        ::kernel::W32(kNoShake + port * 4, ::kernel::R32(kNoShake + own_ * 4));
        set_ = true;
    }
    ~GuardPad() {
        ::kernel::W32(at_, own_);
        if (!set_) return;
        std::memcpy(::kernel::HostPtr(kButtons + port_ * kButtonsSize), buttons_, kButtonsSize);
        ::kernel::W32(kNoShake + port_ * 4, no_shake_);
    }
    GuardPad(const GuardPad&) = delete;
    GuardPad& operator=(const GuardPad&) = delete;

private:
    uint32_t at_, port_, own_, no_shake_ = 0;
    uint8_t buttons_[kButtonsSize];
    bool set_ = false;
};
}  // namespace dw3
