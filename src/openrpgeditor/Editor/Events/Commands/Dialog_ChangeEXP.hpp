#pragma once
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/OperandGroup.hpp"
#include "Editor/Events/Commands/Groups/OperationGroup.hpp"
#include "Editor/Events/Commands/Groups/TargetActorGroup.hpp"

#include "Database/Actor.hpp"
#include "Database/EventCommands/ChangeEXP.hpp"

struct Dialog_ChangeEXP : EventCommandDialog<ChangeEXPCommand> {
  Dialog_ChangeEXP() = delete;
  explicit Dialog_ChangeEXP(const std::string& name, const std::shared_ptr<ChangeEXPCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeEXP", 29, 11) {
    m_actorGroup.setup(m_command->comparison, m_command->value);
    m_operationGroup.setup(static_cast<int>(m_command->quantityOp));
    m_operandGroup.setup(m_command->quantitySource, m_command->quantity);
    m_showLevelUp = m_command->showLevelUp;
  }

protected:
  void drawContents() override;
  void drawButtonBoxAddons(ImGui::HBoxLayout& layout) override;
  void save() override;

private:
  TargetActorGroup m_actorGroup;
  OperationGroup m_operationGroup;
  OperandGroup m_operandGroup{1, 9999999};
  bool m_showLevelUp{false};
};