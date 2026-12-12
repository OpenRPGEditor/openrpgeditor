#include "Editor/Events/Commands/Groups/PictureBlendGroup.hpp"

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
      if (ImGui::BeginCombo("##mode", DecodeEnumName(static_cast<Blend>(m_blendMode)).c_str())) {
        for (const auto blend : magic_enum::enum_values<Blend>()) {
          const bool selected = m_blendMode == static_cast<int>(blend);
          if (ImGui::Selectable(DecodeEnumName(blend).c_str(), selected)) {
            m_blendMode = static_cast<int>(blend);
          }
          if (selected) {
            ImGui::SetItemDefaultFocus();
          }
        }
        ImGui::EndCombo();
      }
    }
    modeGroup.end();
  }
  group.end();
  ImGui::PopID();
}
