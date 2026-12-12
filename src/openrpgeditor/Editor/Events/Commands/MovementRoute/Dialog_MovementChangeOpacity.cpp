#include "Editor/Events/Commands/MovementRoute/Dialog_MovementChangeOpacity.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "orei18n.hpp"
#include <algorithm>

void Dialog_MovementChangeOpacity::drawContents() {
  GroupBox group(trNOOP("Opacity"), "##opacity_group", {-1, 0});
  if (group.begin()) {
    ImGui::SetNextItemWidth(-1);
    if (ImGui::SpinInt("##opacity", &m_opacity)) {
      m_opacity = std::clamp(m_opacity, 0, 255);
    }
  }
  group.end();
}

void Dialog_MovementChangeOpacity::save() { m_command->opacity = m_opacity; }
