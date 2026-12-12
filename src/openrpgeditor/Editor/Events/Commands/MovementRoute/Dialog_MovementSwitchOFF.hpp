#pragma once
#include "Database/Database.hpp"
#include "Database/EventCommands/MovementRoute/SwitchOFF.hpp"
#include "Editor/Events/Commands/PickerCommandDialog.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"

struct Dialog_MovementSwitchOFF final : PickerCommandDialog<MovementSwitchOFFCommand, VariableSwitchPicker, &MovementSwitchOFFCommand::id> {
  explicit Dialog_MovementSwitchOFF(const std::string& name, const std::shared_ptr<MovementSwitchOFFCommand>& command = nullptr)
  : PickerCommandDialog(name, command, VariableSwitchPicker::Type::Switch, Database::instance()->system->switches()) {}
};
