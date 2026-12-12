#include "Editor/Events/Commands/Dialog_ChangeItems.hpp"

#include "Database/Database.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangeItems::drawContents() {
  GroupBox itemGroupBox(trNOOP("Item"), "##change_items_item_group", {-1, 0});
  if (itemGroupBox.begin()) {
    m_itemBox.draw();
  }
  itemGroupBox.end();

  m_operationGroup.draw();

  m_operandGroup.draw();
}

void Dialog_ChangeItems::save() {
  m_command->item = m_itemBox.id();
  m_command->operation = static_cast<QuantityChangeOp>(m_operationGroup.operation());
  m_command->operandSource = static_cast<QuantityChangeSource>(m_operandGroup.type());

  m_command->operand = m_operandGroup.value();
}
