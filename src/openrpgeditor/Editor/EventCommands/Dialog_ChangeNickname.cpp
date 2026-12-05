#include "Editor/EventCommands/Dialog_ChangeNickname.hpp"

#include "Database/Database.hpp"
#include "imgui.h"
#include <tuple>

#include "Database/Database.hpp"

#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangeNickname::drawContents() {
  GroupBox actorGroupBox(trNOOP("Actor"), "##change_nickname_actor_group", {-1, 0});
  if (actorGroupBox.begin()) {
    // Actor Button
    ImGui::PushID("##name_selection_actor");
    if (ImGui::EllipsesButton(Database::instance()->actorNameAndId(m_actor).c_str(), ImVec2{-1, 0})) {
      m_actorPicker = ActorPicker(Database::instance()->actors->actorList(), m_actor);
      m_actorPicker->setOpen(true);
    }
    ImGui::PopID();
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
  m_command->actor = m_actor;
  m_command->nick = m_actorNickname;
}

void Dialog_ChangeNickname::drawPickers() {
  if (m_actorPicker) {
    if (const auto [closed, confirmed] = m_actorPicker->draw(); closed) {
      if (confirmed) {
        m_actor = m_actorPicker->selection();
      }
      m_actorPicker.reset();
    }
  }
}
