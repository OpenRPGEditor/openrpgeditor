#include "Editor/EventCommands/Dialog_ChangePartyMember.hpp"

#include "Database/Database.hpp"

#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangePartyMember::drawContents() {
  GroupBox actorGroupBox(trNOOP("Actor"), "##change_party_member_actor_group", {-1, 0});
  if (actorGroupBox.begin()) {
    ImGui::SetNextItemWidth(-1);
    ImGui::PushID("##change_party_member_actor_selection");
    if (ImGui::EllipsesButton(Database::instance()->actorNameAndId(m_actor).c_str(), ImVec2{-1, 0})) {
      m_actorPicker = ActorPicker(Database::instance()->actors->actorList(), m_actor);
      m_actorPicker->setOpen(true);
    }
    ImGui::PopID();
  }
  actorGroupBox.end();

  GroupBox operationGroupBox(trNOOP("Operation"), "##change_party_member_operation_group", {-1, 0});
  if (operationGroupBox.begin()) {
    {
      ImGui::HBoxLayout operationLayout("##change_party_member_operation_group_layout", {ImGui::GetContentRegionAvail().x, -1});
      operationLayout.addStretch(.33f);
      ImGui::RadioButton("Add", &m_operation, 0);
      operationLayout.addStretch(.33f);
      ImGui::RadioButton("Remove", &m_operation, 1);
      operationLayout.addStretch(.33f);
    }
  }
  operationGroupBox.end();
}

void Dialog_ChangePartyMember::drawButtonBoxAddons(ImGui::HBoxLayout& layout) {
  ImGui::BeginDisabled(m_operation != 0);
  ImGui::Checkbox("Initialize", &m_isInit);
  ImGui::EndDisabled();
}

void Dialog_ChangePartyMember::save() {
  m_command->member = m_actor;
  m_command->operation = static_cast<PartyMemberOperation>(m_operation);
  m_command->initialize = m_isInit;
}

void Dialog_ChangePartyMember::drawPickers() {
  if (m_actorPicker) {
    if (const auto [closed, confirmed] = m_actorPicker->draw(); closed) {
      if (confirmed) {
        m_actor = m_actorPicker->selection();
      }
      m_actorPicker.reset();
    }
  }
}