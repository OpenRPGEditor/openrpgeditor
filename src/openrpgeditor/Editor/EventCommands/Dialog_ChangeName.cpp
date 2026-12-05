#include "Editor/EventCommands/Dialog_ChangeName.hpp"

#include "Database/Database.hpp"

#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangeName::drawContents() {
  GroupBox actorGroupBox(trNOOP("Actor"), "##change_name_actor_group", {-1, 0});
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

  GroupBox nameGroupBox(trNOOP("Name"), "##change_name_name_group", {-1, 0});
  if (nameGroupBox.begin()) {
    ImGui::SetNextItemWidth(-1);
    ImGui::InputText("##name_input", &m_actorName);
  }
  nameGroupBox.end();
}

void Dialog_ChangeName::save() {
  m_command->actor = m_actor;
  m_command->name = m_actorName;
}

void Dialog_ChangeName::drawPickers() {
  if (m_actorPicker) {
    if (const auto [closed, confirmed] = m_actorPicker->draw(); closed) {
      if (confirmed) {
        m_actor = m_actorPicker->selection();
      }
      m_actorPicker.reset();
    }
  }
}