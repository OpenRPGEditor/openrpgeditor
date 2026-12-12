#include "Editor/Events/Commands/Groups/PictureZoomGroup.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"

#include <imgui.h>
#include "orei18n.hpp"

#include <algorithm>

void PictureZoomGroup::draw() {
  ImGui::PushID(this);
  GroupBox group(trNOOP("Scale"), "##scale_group", {-1, 0});
  if (group.begin()) {
    GroupBox widthGroup(trNOOP("Width"), "##width_group", {-1, 0});
    if (widthGroup.begin()) {
      ImGui::SetNextItemWidth(-1.f);
      if (ImGui::SpinInt("##width", &m_width, 1, 100, "%d %%")) {
        m_width = std::clamp(m_width, -2000, 2000);
      }
    }
    widthGroup.end();
    GroupBox heightGroup(trNOOP("Height"), "##height_group", {-1, 0});
    if (heightGroup.begin()) {
      ImGui::SetNextItemWidth(-1.f);
      if (ImGui::SpinInt("##height", &m_height, 1, 100, "%d %%")) {
        m_height = std::clamp(m_height, -2000, 2000);
      }
    }
    heightGroup.end();
  }
  group.end();
  ImGui::PopID();
}
