#include "Editor/Events/Commands/Dialog_ChangeState.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangeState::drawContents() {
  m_actorGroup.draw();
  m_operationGroup.draw();
  GroupBox skillGroupBox(trNOOP("Skill"), "##change_state_state_group", {-1, 0});
  if (skillGroupBox.begin()) {
    m_stateBox.draw();
  }
  skillGroupBox.end();
  layout().addStretch();
}

void Dialog_ChangeState::save() {
  m_command->comparison = static_cast<ActorComparisonSource>(m_actorGroup.type());
  m_command->state = m_stateBox.id();
  m_command->stateOp = static_cast<PartyMemberOperation>(m_operationGroup.operation());
  m_command->value = m_actorGroup.value();
}
