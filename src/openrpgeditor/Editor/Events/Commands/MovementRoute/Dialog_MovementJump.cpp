#include "Editor/Events/Commands/MovementRoute/Dialog_MovementJump.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "orei18n.hpp"
#include <imgui.h>

void Dialog_MovementJump::drawContents() {
  ImGui::HBoxLayout row("##jump_layout", {-1, 0}, 0);
  GroupBox xGroup(trNOOP("X"), "##jump_x_group", {row.addWidget(1.f), 0});
  if (xGroup.begin()) {
    ImGui::SetNextItemWidth(-1);
    ImGui::InputInt("##jump_x", &m_x);
  }
  xGroup.end();
  GroupBox yGroup(trNOOP("Y"), "##jump_y_group", {row.addWidget(1.f), 0});
  if (yGroup.begin()) {
    ImGui::SetNextItemWidth(-1);
    ImGui::InputInt("##jump_y", &m_y);
  }
  yGroup.end();
}

void Dialog_MovementJump::save() {
  m_command->x = m_x;
  m_command->y = m_y;
}
