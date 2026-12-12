#pragma once
#include "Database/Database.hpp"
#include "Database/EventCommands/CommonEvent.hpp"
#include "Editor/Events/Commands/PickerCommandDialog.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"

struct Dialog_CommonEvent final : PickerCommandDialog<CommonEventCommand, CommonEventPicker, &CommonEventCommand::event> {
  explicit Dialog_CommonEvent(const std::string& name, const std::shared_ptr<CommonEventCommand>& command = nullptr)
  : PickerCommandDialog(name, command, Database::instance()->commonEvents->events()) {}
};
