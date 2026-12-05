#pragma once
#include "Database/EventCommands/BattleProcessing.hpp"
#include "Database/Troops.hpp"
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

struct Dialog_BattleProcessing : EventCommandDialog<BattleProcessingCommand> {
  Dialog_BattleProcessing() = delete;
  explicit Dialog_BattleProcessing(const std::string& name, const std::shared_ptr<BattleProcessingCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "BattleProcessing", 40, 9) {
    m_type = static_cast<int>(m_command->type);
    m_id = m_command->id;
    m_canEscape = m_command->canEscape;
    m_canLose = m_command->canLose;
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void drawButtonBoxAddons(ImGui::HBoxLayout& layout) override;
  void save() override;

private:
  int m_type;
  int m_id;
  bool m_canEscape;
  bool m_canLose;

  int m_varSelection{1};

  std::optional<TroopPicker> m_enemyPicker;
  std::optional<VariableSwitchPicker> m_variablePicker;
};