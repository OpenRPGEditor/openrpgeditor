#pragma once
#include "Database/Database.hpp"
#include "Database/EventCommands/MovementRoute/SwitchON.hpp"
#include "Editor/Events/Commands/PickerCommandDialog.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"

struct Dialog_MovementSwitchON final : PickerCommandDialog<MovementSwitchONCommand, VariableSwitchPicker, &MovementSwitchONCommand::id> {
  explicit Dialog_MovementSwitchON(const std::string& name, const std::shared_ptr<MovementSwitchONCommand>& command = nullptr)
  : PickerCommandDialog(name, command, VariableSwitchPicker::Type::Switch, Database::instance()->system->switches()) {}
};
