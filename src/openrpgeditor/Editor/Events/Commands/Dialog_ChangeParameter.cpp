#include "Editor/Events/Commands/Dialog_ChangeParameter.hpp"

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
    if (ImGui::BeginCombo("##parameter_selection", DecodeEnumName(magic_enum::enum_value<ParameterSource>(m_parameterSource)).c_str())) {
      for (auto& parameter : magic_enum::enum_values<ParameterSource>()) {
        bool isSelected = m_parameterSource == static_cast<int>(parameter);
        if (ImGui::Selectable(DecodeEnumName(parameter).c_str(), isSelected)) {
          m_parameterSource = static_cast<int>(parameter);
        }
        if (isSelected)
          ImGui::SetItemDefaultFocus();
      }
      ImGui::EndCombo();
    }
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
