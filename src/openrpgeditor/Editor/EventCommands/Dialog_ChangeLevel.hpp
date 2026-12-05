#pragma once
#include "Database/Actor.hpp"
#include "Database/EventCommands/ChangeHP.hpp"
#include "Database/EventCommands/ChangeLevel.hpp"
#include "Database/Skills.hpp"
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"
#include "Editor/EventCommands/Groups/OperandGroup.hpp"
#include "Editor/EventCommands/Groups/OperationGroup.hpp"
#include "Editor/EventCommands/Groups/TargetActorGroup.hpp"

struct Dialog_ChangeLevel : EventCommandDialog<ChangeLevelCommand> {
  Dialog_ChangeLevel() = delete;
  explicit Dialog_ChangeLevel(const std::string& name, const std::shared_ptr<ChangeLevelCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeLevel", 29, 11) {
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
  OperandGroup m_operandGroup{1, 98};
  bool m_showLevelUp{false};
};