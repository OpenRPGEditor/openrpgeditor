#include "Editor/Events/Commands/Groups/OperationGroup.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include "orei18n.hpp"

OperationGroup::OperationGroup()
: OperationGroup(trNOOP("Increase"), trNOOP("Decrease")) {}

OperationGroup::OperationGroup(std::string first, std::string second)
: m_first(std::move(first))
, m_second(std::move(second)) {}

void OperationGroup::draw() {
  ImGui::PushID(this);
  GroupBox group(trNOOP("Operation"), "##operation_group", {-1, 0});
  if (group.begin()) {
    ImGui::HBoxLayout layout("##operation_layout", {ImGui::GetContentRegionAvail().x, -1});
    layout.addStretch(0.33f);
    ImGui::RadioButton(m_first.c_str(), &m_operation, 0);
    layout.addStretch(0.33f);
    ImGui::RadioButton(m_second.c_str(), &m_operation, 1);
    layout.addStretch(0.33f);
  }
  group.end();
  ImGui::PopID();
}
