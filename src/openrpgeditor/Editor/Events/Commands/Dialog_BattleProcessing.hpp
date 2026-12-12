#pragma once
#include "Database/EventCommands/BattleProcessing.hpp"
#include "Database/Troops.hpp"
#include "Editor/Database/GameObjectBox.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_BattleProcessing : EventCommandDialog<BattleProcessingCommand> {
  Dialog_BattleProcessing() = delete;
  explicit Dialog_BattleProcessing(const std::string& name, const std::shared_ptr<BattleProcessingCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "BattleProcessing", 40, 9) {
    m_type = static_cast<int>(m_command->type);
    m_troopBox.setup(m_command->id);
    m_canEscape = m_command->canEscape;
    m_canLose = m_command->canLose;
  }

protected:
  void drawContents() override;
  void drawButtonBoxAddons(ImGui::HBoxLayout& layout) override;
  void save() override;

private:
  int m_type;
  GameObjectBox<TroopPicker> m_troopBox;
  bool m_canEscape;
  bool m_canLose;

  GameVariableBox m_variableBox;
};