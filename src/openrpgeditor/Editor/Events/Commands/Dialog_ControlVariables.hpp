#pragma once
#include "Database/EventCommands/ControlVariables.hpp"
#include "Editor/Events/Commands/Dialog_GameData.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/RangeGroup.hpp"
#include "Editor/Widgets/TextEditor.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"

#include <optional>

struct Dialog_ControlVariables : EventCommandDialog<ControlVariables> {
  Dialog_ControlVariables() = delete;
  explicit Dialog_ControlVariables(const std::string& name, const std::shared_ptr<ControlVariables>& cmd = nullptr, int troopId = 0);

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  [[nodiscard]] std::string gameDataText() const;

  int m_troopId{0};
  RangeGroup m_rangeGroup{trNOOP("Variable"), VariableSwitchPicker::Type::Variable};
  int m_operation{};
  int m_operandType{0};
  int m_constant{0};
  int m_variableOperand{1};
  int m_randMin{0};
  int m_randMax{0};
  int m_gameDataType{static_cast<int>(GameDataType::Other)};
  int m_gameDataRawSource{0};
  int m_gameDataValue{0};
  TextEditor m_script;

  std::optional<VariableSwitchPicker> m_variablePicker;
  std::optional<Dialog_GameData> m_gameDataDialog;
};
