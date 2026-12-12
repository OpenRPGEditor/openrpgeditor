#include "Editor/Events/Commands/Dialog_ChangePartyMember.hpp"

#include "Database/Database.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangePartyMember::drawContents() {
  GroupBox actorGroupBox(trNOOP("Actor"), "##change_party_member_actor_group", {-1, 0});
  if (actorGroupBox.begin()) {
    ImGui::SetNextItemWidth(-1);
    m_actorBox.draw();
  }
  actorGroupBox.end();

  m_operationGroup.draw();
}

void Dialog_ChangePartyMember::drawButtonBoxAddons(ImGui::HBoxLayout& layout) {
  ImGui::BeginDisabled(m_operationGroup.operation() != 0);
  ImGui::Checkbox("Initialize", &m_isInit);
  ImGui::EndDisabled();
}

void Dialog_ChangePartyMember::save() {
  m_command->member = m_actorBox.id();
  m_command->operation = static_cast<PartyMemberOperation>(m_operationGroup.operation());
  m_command->initialize = m_isInit;
}
