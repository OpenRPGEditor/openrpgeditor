#pragma once
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/OperandGroup.hpp"
#include "Editor/Events/Commands/Groups/OperationGroup.hpp"
#include "Editor/Events/Commands/Groups/TargetActorGroup.hpp"

#include "Database/Actor.hpp"
#include "Database/EventCommands/ChangeHP.hpp"

struct Dialog_ChangeHP : EventCommandDialog<ChangeHPCommand> {
  Dialog_ChangeHP() = delete;
  explicit Dialog_ChangeHP(const std::string& name, const std::shared_ptr<ChangeHPCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeHP", 29, 11, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoResize) {
    m_actorGroup.setup(m_command->comparison, m_command->value);
    m_operationGroup.setup(static_cast<int>(m_command->quantityOp));
    m_operandGroup.setup(m_command->quantitySource, m_command->quantity);
    m_allowKnockout = m_command->allowKnockout;
  }

protected:
  void drawContents() override;
  void drawButtonBoxAddons(ImGui::HBoxLayout& layout) override;
  void save() override;

private:
  TargetActorGroup m_actorGroup;
  OperationGroup m_operationGroup;
  OperandGroup m_operandGroup;
  bool m_allowKnockout{false};
};