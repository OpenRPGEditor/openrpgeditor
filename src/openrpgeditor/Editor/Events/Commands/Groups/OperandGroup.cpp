#include "Editor/Events/Commands/Groups/OperandGroup.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include "orei18n.hpp"

#include <algorithm>

OperandGroup::OperandGroup(const int minimum, const int maximum)
: m_minimum(minimum)
, m_maximum(maximum)
, m_constant(minimum) {}

void OperandGroup::setup(const Type type, const int value) {
  m_type = static_cast<int>(type);
  if (type == Type::Constant) {
    m_constant = value;
  } else {
    m_variableBox.setup(value);
  }
}

void OperandGroup::draw() {
  ImGui::PushID(this);
  GroupBox group(trNOOP("Operand"), "##operand_group", {-1, 0});
  if (group.begin()) {
    ImGui::HBoxLayout layout("##operand_layout", {-1, -1});
    {
      ImGui::VBoxLayout radiosLayout("##operand_radios", {-1, -1});
      ImGui::RadioButton(trNOOP("Constant"), &m_type, 0);
      ImGui::RadioButton(trNOOP("Variable"), &m_type, 1);
    }
    layout.addStretch();
    {
      ImGui::VBoxLayout inputsLayout("##operand_inputs", {-1, -1});
      ImGui::BeginDisabled(m_type != 0);
      ImGui::SetNextItemWidth(-1);
      if (ImGui::SpinInt("##operand_constant", &m_constant, 1, 100, m_type == 0 ? nullptr : "")) {
        m_constant = std::clamp(m_constant, m_minimum, m_maximum);
      }
      ImGui::EndDisabled();

      ImGui::BeginDisabled(m_type != 1);
      m_variableBox.draw();
      ImGui::EndDisabled();
    }
  }
  group.end();
  ImGui::PopID();
}
