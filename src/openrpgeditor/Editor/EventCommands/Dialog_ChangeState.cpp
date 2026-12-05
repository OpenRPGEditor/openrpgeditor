#include "Editor/EventCommands/Dialog_ChangeState.hpp"

#include "Database/Database.hpp"
#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangeState::drawContents() {
  m_actorGroup.draw();
  m_operationGroup.draw();
  GroupBox skillGroupBox(trNOOP("Skill"), "##change_state_state_group", {-1, 0});
  if (skillGroupBox.begin()) {
    ImGui::PushID("##change_state_state_selection");
    if (ImGui::EllipsesButton(Database::instance()->stateNameAndId(m_state).c_str(), ImVec2{-1, 0})) {
      m_statePicker = StatePicker(Database::instance()->states->states(), m_state);
      m_statePicker->setOpen(true);
    }
    ImGui::PopID();
  }
  skillGroupBox.end();
  layout().addStretch();
}

void Dialog_ChangeState::save() {
  m_command->comparison = static_cast<ActorComparisonSource>(m_actorGroup.type());
  m_command->state = m_state;
  m_command->stateOp = static_cast<PartyMemberOperation>(m_operationGroup.operation());
  m_command->value = m_actorGroup.value();
}

void Dialog_ChangeState::drawPickers() {
  if (m_statePicker) {
    if (const auto [closed, confirmed] = m_statePicker->draw(); closed) {
      if (confirmed) {
        m_state = m_statePicker->selection();
      }
      m_statePicker.reset();
    }
  }
}