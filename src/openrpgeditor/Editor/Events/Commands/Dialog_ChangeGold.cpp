#include "Editor/Events/Commands/Dialog_ChangeGold.hpp"

#include "Database/Database.hpp"
#include "imgui.h"
#include <tuple>

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include "Database/Database.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangeGold::drawContents() {
  m_operationGroup.draw();
  m_operandGroup.draw();
}

void Dialog_ChangeGold::save() {
  m_command->operation = static_cast<QuantityChangeOp>(m_operationGroup.operation());
  m_command->operandSource = static_cast<QuantityChangeSource>(m_operandGroup.type());
  m_command->operand = m_operandGroup.value();
}
