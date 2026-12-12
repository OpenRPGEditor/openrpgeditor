#include "Editor/Events/Commands/Dialog_ChangeParameter.hpp"
#include "Editor/Widgets/ImGuiExt/EnumCombo.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangeParameter::drawContents() {
  m_actorGroup.draw();
  GroupBox parameterGroupBox(trNOOP("Parameter"), "##change_parameter_parameter_group", {-1, 0});
  if (parameterGroupBox.begin()) {
    ImGui::SetNextItemWidth(-1);
    ImGui::EnumCombo<ParameterSource>("##parameter_selection", m_parameterSource);
  }
  parameterGroupBox.end();

  m_operationGroup.draw();

  m_operandGroup.draw();
}

void Dialog_ChangeParameter::save() {
  m_command->comparison = static_cast<ActorComparisonSource>(m_actorGroup.type());
  m_command->quantityOp = static_cast<QuantityChangeOp>(m_operationGroup.operation());
  m_command->quantitySource = static_cast<QuantityChangeSource>(m_operandGroup.type());
  m_command->param = static_cast<ParameterSource>(m_parameterSource);

  m_command->value = m_actorGroup.value();

  m_command->quantity = m_operandGroup.value();
}
