#pragma once
#include "Database/EventCommands/ChangeEnemyHP.hpp"
#include "Database/Troops.hpp"
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

struct Dialog_ChangeEnemyHP : EventCommandDialog<ChangeEnemyHPCommand> {
  Dialog_ChangeEnemyHP() = delete;
  explicit Dialog_ChangeEnemyHP(const std::string& name, const std::shared_ptr<ChangeEnemyHPCommand>& cmd = nullptr, const int troopId = 0)
  : EventCommandDialog(name, cmd, "ChangeEnemyHP", 29, 10)
  , m_troopId(troopId) {
    m_troopMemberSelection = static_cast<int>(m_command->troopMember);
    m_troopMemberOp = static_cast<int>(m_command->troopMemberOp);
    m_quantitySource = static_cast<int>(m_command->quantitySource);
    m_allowKnockout = m_command->allowKnockOut;

    if (m_command->quantitySource == QuantityChangeSource::Variable)
      m_quantityVar = m_command->quantity;
    else
      m_quantity = m_command->quantity;
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void drawButtonBoxAddons(ImGui::HBoxLayout& layout) override;
  void save() override;

private:
  int m_troopId{0};
  int m_troopMemberSelection{0};
  int m_troopMemberOp{0};
  int m_quantitySource{0};
  int m_quantity{1};
  int m_quantityVar{1};
  bool m_allowKnockout{false};

  std::optional<TroopPicker> m_actorPicker;
  std::optional<VariableSwitchPicker> m_variablePicker;
};