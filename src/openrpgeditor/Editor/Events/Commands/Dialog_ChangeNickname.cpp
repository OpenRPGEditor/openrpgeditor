#include "Editor/Events/Commands/Dialog_ChangeNickname.hpp"

#include "Database/Database.hpp"
#include "imgui.h"
#include <tuple>

#include "Database/Database.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangeNickname::drawContents() {
  GroupBox actorGroupBox(trNOOP("Actor"), "##change_nickname_actor_group", {-1, 0});
  if (actorGroupBox.begin()) {
    // Actor Button
    m_actorBox.draw();
  }
  actorGroupBox.end();

  GroupBox nameGroupBox(trNOOP("Nickname"), "##change_nickname_nickname_group", {-1, 0});
  if (nameGroupBox.begin()) {
    ImGui::SetNextItemWidth(-1);
    ImGui::InputText("##name_input", &m_actorNickname);
  }
  nameGroupBox.end();
}

void Dialog_ChangeNickname::save() {
  m_command->actor = m_actorBox.id();
  m_command->nick = m_actorNickname;
}
