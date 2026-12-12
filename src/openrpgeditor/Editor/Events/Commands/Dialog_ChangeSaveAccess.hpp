#pragma once
#include "Database/EventCommands/ChangeSaveAccess.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_ChangeSaveAccess : EventCommandDialog<ChangeSaveAccessCommand> {
  Dialog_ChangeSaveAccess() = delete;
  explicit Dialog_ChangeSaveAccess(const std::string& name, const std::shared_ptr<ChangeSaveAccessCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeSaveAccess", 29, 5) {
    isDisabled = static_cast<int>(m_command->access);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  int isDisabled;
  std::tuple<bool, bool> result;
};