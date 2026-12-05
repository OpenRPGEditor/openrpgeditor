#include "Editor/EventCommands/Dialog_ChangeItems.hpp"

#include "Database/Database.hpp"

#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangeItems::drawContents() {
  GroupBox itemGroupBox(trNOOP("Item"), "##change_items_item_group", {-1, 0});
  if (itemGroupBox.begin()) {
    ImGui::PushID("##change_items_item");
    if (ImGui::EllipsesButton(Database::instance()->itemNameAndId(m_item).c_str(), ImVec2{-1, 0})) {
      m_itemPicker = ItemPicker(Database::instance()->items->items(), m_item);
      m_itemPicker->setOpen(true);
    }
    ImGui::PopID();
  }
  itemGroupBox.end();

  m_operationGroup.draw();

  m_operandGroup.draw();
}

void Dialog_ChangeItems::save() {
  m_command->item = m_item;
  m_command->operation = static_cast<QuantityChangeOp>(m_operationGroup.operation());
  m_command->operandSource = static_cast<QuantityChangeSource>(m_operandGroup.type());

  m_command->operand = m_operandGroup.value();
}

void Dialog_ChangeItems::drawPickers() {
  if (m_itemPicker) {
    if (const auto [closed, confirmed] = m_itemPicker->draw(); closed) {
      if (confirmed) {
        m_item = m_itemPicker->selection();
      }
      m_itemPicker.reset();
    }
  }
}