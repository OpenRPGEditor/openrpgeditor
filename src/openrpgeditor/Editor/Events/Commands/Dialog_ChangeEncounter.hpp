#pragma once
#include "Database/EventCommands/ChangeEncounterDisable.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_ChangeEncounter : EventCommandDialog<ChangeEncounterDisableCommand> {
  Dialog_ChangeEncounter() = delete;
  explicit Dialog_ChangeEncounter(const std::string& name, const std::shared_ptr<ChangeEncounterDisableCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeEncounter", 29, 5) {
    isDisabled = static_cast<int>(m_command->access);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  int isDisabled = 0;
  std::tuple<bool, bool> result;
};