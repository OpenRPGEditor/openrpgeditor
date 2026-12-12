#pragma once
#include "Database/EventCommands/ChangeMenuAccess.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_ChangeMenuAccess : EventCommandDialog<ChangeMenuAccessCommand> {
  Dialog_ChangeMenuAccess() = delete;
  explicit Dialog_ChangeMenuAccess(const std::string& name, const std::shared_ptr<ChangeMenuAccessCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeMenuAccess", 29, 5) {
    isDisabled = static_cast<int>(m_command->access);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  int isDisabled;
  std::tuple<bool, bool> result;
};