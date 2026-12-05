#include "Editor/EventCommands/Dialog_SelectItem.hpp"

#include "Database/Database.hpp"
#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <tuple>

void Dialog_SelectItem::drawContents() {
  GroupBox variableGroupBox(trNOOP("Variable"), "##select_item_variable_group_box", {-1, 0});
  if (variableGroupBox.begin()) {
    if (ImGui::EllipsesButton(Database::instance()->variableNameAndId(m_variable).c_str(), {-1, 0})) {
      m_variablePicker.emplace(VariableSwitchPicker::Type::Variable, Database::instance()->system->variables(), m_variable);
      m_variablePicker->setOpen(true);
    }
  }
  variableGroupBox.end();
  GroupBox itemTypeGroupBox(trNOOP("Item Type"), "##input_number_item_type_group_box", {-1, 0});
  if (itemTypeGroupBox.begin()) {
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##input_number_item_type_selection", DecodeEnumName(magic_enum::enum_cast<ItemType>(m_type).value_or(ItemType::Key_Item)).c_str())) {
      for (const auto& itemType : magic_enum::enum_values<ItemType>()) {
        bool selected = m_type == static_cast<int>(itemType);
        if (ImGui::Selectable(DecodeEnumName(itemType).c_str(), selected)) {
          m_type = static_cast<int>(itemType);
        }
        if (selected) {
          ImGui::SetItemDefaultFocus();
        }
      }
      ImGui::EndCombo();
    }
  }
  itemTypeGroupBox.end();
}

void Dialog_SelectItem::save() {
  m_command->item = m_variable;
  m_command->type = static_cast<ItemType>(m_type);
}

void Dialog_SelectItem::drawPickers() {
  if (m_variablePicker) {
    if (const auto [closed, confirmed] = m_variablePicker->draw(); closed) {
      if (confirmed) {
        m_variable = m_variablePicker->selection();
      }
      m_variablePicker.reset();
    }
  }
}