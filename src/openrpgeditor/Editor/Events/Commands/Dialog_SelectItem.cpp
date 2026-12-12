#include "Editor/Events/Commands/Dialog_SelectItem.hpp"
#include "Editor/Widgets/ImGuiExt/EnumCombo.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <tuple>

void Dialog_SelectItem::drawContents() {
  GroupBox variableGroupBox(trNOOP("Variable"), "##select_item_variable_group_box", {-1, 0});
  if (variableGroupBox.begin()) {
    m_variableBox.draw();
  }
  variableGroupBox.end();
  GroupBox itemTypeGroupBox(trNOOP("Item Type"), "##input_number_item_type_group_box", {-1, 0});
  if (itemTypeGroupBox.begin()) {
    ImGui::SetNextItemWidth(-1);
    ImGui::EnumCombo<ItemType>("##input_number_item_type_selection", m_type);
  }
  itemTypeGroupBox.end();
}

void Dialog_SelectItem::save() {
  m_command->item = m_variableBox.id();
  m_command->type = static_cast<ItemType>(m_type);
}
