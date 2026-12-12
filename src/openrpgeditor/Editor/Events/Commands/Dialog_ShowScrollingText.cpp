#include "Editor/Events/Commands/Dialog_ShowScrollingText.hpp"

#include "Database/Globals.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "orei18n.hpp"

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>

void Dialog_ShowScrollingText::drawContents() {
  GroupBox textGroup(trNOOP("Text"), "##text_group", {-1, 0});
  if (textGroup.begin()) {
    ImGui::InputTextMultiline("##text", &m_text, {-1, ImGui::GetTextLineHeightWithSpacing() * 7 + ImGui::GetStyle().FramePadding.y});
  }
  textGroup.end();

  GroupBox speedGroup(trNOOP("Speed"), "##speed_group", {-1, 0});
  if (speedGroup.begin()) {
    ImGui::SetNextItemWidth(-1);
    if (ImGui::SpinInt("##speed", &m_speed)) {
      m_speed = std::clamp(m_speed, 1, 8);
    }
  }
  speedGroup.end();
}

void Dialog_ShowScrollingText::drawButtonBoxAddons(ImGui::HBoxLayout& layout) { ImGui::Checkbox(trNOOP("No Fast Forward"), &m_noFast); }

void Dialog_ShowScrollingText::save() {
  m_command->speed = m_speed;
  m_command->noFast = m_noFast;
  // The lines replace the command's, each a Next Scrolling Text command
  m_command->text.clear();
  for (const auto& line : splitString(m_text, '\n')) {
    m_command->text.emplace_back(std::make_shared<NextScrollingTextCommand>())->text = line;
  }
}
