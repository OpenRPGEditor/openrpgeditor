#include "Editor/Events/Commands/MovementRoute/Dialog_MovementChangeBlendMode.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/EnumCombo.hpp"
#include "orei18n.hpp"

void Dialog_MovementChangeBlendMode::drawContents() {
  GroupBox group(trNOOP("Blend"), "##blend_group", {-1, 0});
  if (group.begin()) {
    ImGui::SetNextItemWidth(-1);
    ImGui::EnumCombo("##blend", m_blendMode);
  }
  group.end();
}

void Dialog_MovementChangeBlendMode::save() { m_command->mode = m_blendMode; }
