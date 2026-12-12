#include "Editor/Events/Commands/Dialog_ChangeHP.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include "Database/Database.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangeHP::drawContents() {
  m_actorGroup.draw();
  m_operationGroup.draw();
  m_operandGroup.draw();
}

void Dialog_ChangeHP::drawButtonBoxAddons(ImGui::HBoxLayout& layout) {
  ImGui::BeginDisabled(m_operationGroup.operation() != 1);
  ImGui::Checkbox("Allow Knockout", &m_allowKnockout);
  ImGui::EndDisabled();
}

void Dialog_ChangeHP::save() {
  m_command->comparison = static_cast<ActorComparisonSource>(m_actorGroup.type());
  m_command->quantityOp = static_cast<QuantityChangeOp>(m_operationGroup.operation());
  m_command->quantitySource = static_cast<QuantityChangeSource>(m_operandGroup.type());
  m_command->allowKnockout = m_allowKnockout;

  m_command->value = m_actorGroup.value();

  m_command->quantity = m_operandGroup.value();
}
