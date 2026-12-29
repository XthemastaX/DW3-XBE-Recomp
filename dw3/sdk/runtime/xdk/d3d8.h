#pragma once
#include <mutex>

#include "gpu/state.h"

namespace d3d {

gpu::State& State();
std::recursive_mutex& Lock();
// the title has drawn nothing of this frame, to catch up: its Swap shows no new picture
void SkipPicture();

}  // namespace d3d
