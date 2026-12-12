#include "Editor/Events/Commands/Groups/PictureBlendGroup.hpp"
#include "Editor/Widgets/ImGuiExt/EnumCombo.hpp"

#include "Database/Globals.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"

#include <imgui.h>
#include "orei18n.hpp"

#include <algorithm>

void PictureBlendGroup::draw() {
  ImGui::PushID(this);
  GroupBox group(trNOOP("Blend"), "##blend_group", {-1, 0});
  if (group.begin()) {
    GroupBox opacityGroup(trNOOP("Opacity"), "##opacity_group", {-1, 0});
    if (opacityGroup.begin()) {
      ImGui::SetNextItemWidth(-1);
      if (ImGui::SpinInt("##opacity", &m_opacity, 1, 100)) {
        m_opacity = std::clamp(m_opacity, 0, 255);
      }
    }
    opacityGroup.end();
    GroupBox modeGroup(trNOOP("Mode"), "##mode_group", {-1, 0});
    if (modeGroup.begin()) {
      ImGui::SetNextItemWidth(-1);
      ImGui::EnumCombo<Blend>("##mode", m_blendMode);
    }
    modeGroup.end();
  }
  group.end();
  ImGui::PopID();
}
