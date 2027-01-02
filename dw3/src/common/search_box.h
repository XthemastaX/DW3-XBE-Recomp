#pragma once
// A box to type a part of a name into, for the long lists of the F2 windows.
#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstddef>
#include <cstring>
#include <string_view>

#include <imgui.h>
#include <imgui_internal.h>   // NavInputSource

namespace dw3 {
// every word typed is somewhere in the text, in capitals or not; with nothing typed everything fits
inline bool SearchHas(std::string_view text, const char* typed) {
    auto same = [](char a, char b) { return std::tolower(uint8_t(a)) == std::tolower(uint8_t(b)); };
    std::string_view left = typed;
    while (true) {
        while (!left.empty() && left.front() == ' ') left.remove_prefix(1);
        if (left.empty()) return true;
        const std::string_view word = left.substr(0, left.find(' '));
        if (std::search(text.begin(), text.end(), word.begin(), word.end(), same) == text.end()) return false;
        left.remove_prefix(word.size());
    }
}

// the box, and a button that empties it while there is something in it
template <size_t N>
void SearchBox(const char* id, const char* hint, char (&typed)[N], float width) {
    ImGui::PushID(id);
    ImGui::SetNextItemWidth(width);
    ImGui::InputTextWithHint("##typed", hint, typed, N);
    if (typed[0]) {
        ImGui::SameLine();
        if (ImGui::Button("Clear")) typed[0] = 0;
    }
    ImGui::PopID();
}

// A combo with the box on top; the list scrolls under it. True while it is open: then the items (SearchItem) with SearchHas
// on typed, and SearchComboEnd. It opens ready to type, unless a controller opened it: that one goes through the list.
inline bool SearchCombo(const char* id, const char* now, const char* hint, const char*& typed) {
    static char part[48] = "";   // (one is open at a time)
    typed = part;
    if (!ImGui::BeginCombo(id, now, ImGuiComboFlags_HeightLargest)) return false;
    if (ImGui::IsWindowAppearing()) {
        part[0] = 0;
        if (ImGui::GetCurrentContext()->NavInputSource != ImGuiInputSource_Gamepad) ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##typed", hint, part, sizeof(part));
    const ImGuiIO& io = ImGui::GetIO();
    ImGui::BeginChild("##list", ImVec2(0, std::min(ImGui::GetTextLineHeightWithSpacing() * 20, io.DisplaySize.y * 0.4f)), ImGuiChildFlags_NavFlattened);
    return true;
}
// one of its items; true when it was picked, which closes the list
inline bool SearchItem(const char* label, bool now) {
    const bool picked = ImGui::Selectable(label, now);
    if (now) {
        ImGui::SetItemDefaultFocus();
        if (ImGui::IsWindowAppearing()) ImGui::SetScrollHereY(0.5f);
    }
    if (picked) ImGui::CloseCurrentPopup();
    return picked;
}
inline void SearchComboEnd(bool any) {
    if (!any) ImGui::TextDisabled("Nothing found.");
    ImGui::EndChild();
    ImGui::EndCombo();
}
}  // namespace dw3
