#include "Editor/Events/Commands/MovementRoute/Dialog_MovementChangeSpeed.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/EnumCombo.hpp"
#include "orei18n.hpp"

void Dialog_MovementChangeSpeed::drawContents() {
  GroupBox group(trNOOP("Speed"), "##speed_group", {-1, 0});
  if (group.begin()) {
    ImGui::SetNextItemWidth(-1);
    ImGui::EnumCombo<MovementSpeed>("##speed", m_speed);
  }
  group.end();
}

void Dialog_MovementChangeSpeed::save() { m_command->speed = m_speed; }
