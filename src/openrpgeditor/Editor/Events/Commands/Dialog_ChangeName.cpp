#include "Editor/Events/Commands/Dialog_ChangeName.hpp"

#include "Database/Database.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangeName::drawContents() {
  GroupBox actorGroupBox(trNOOP("Actor"), "##change_name_actor_group", {-1, 0});
  if (actorGroupBox.begin()) {
    // Actor Button
    m_actorBox.draw();
  }
  actorGroupBox.end();

  GroupBox nameGroupBox(trNOOP("Name"), "##change_name_name_group", {-1, 0});
  if (nameGroupBox.begin()) {
    ImGui::SetNextItemWidth(-1);
    ImGui::InputText("##name_input", &m_actorName);
  }
  nameGroupBox.end();
}

void Dialog_ChangeName::save() {
  m_command->actor = m_actorBox.id();
  m_command->name = m_actorName;
}
