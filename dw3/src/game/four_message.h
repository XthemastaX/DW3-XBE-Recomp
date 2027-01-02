// The battle's notices and dialogue with three or four screens (four_message.cpp, drawn by four_views.cpp)
#pragma once
struct X86Context;

namespace dw3 {
constexpr int kMessageMiddle = 320, kMessageTop = 100;   // where the box is in its own layout
bool FourMessage(X86Context& ctx, int width, int& height);
}
