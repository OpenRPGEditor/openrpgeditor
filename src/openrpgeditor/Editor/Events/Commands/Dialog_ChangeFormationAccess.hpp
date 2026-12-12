#pragma once
#include "Database/EventCommands/ChangeFormationAccess.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_ChangeFormationAccess : EventCommandDialog<ChangeFormationAccessCommand> {
  Dialog_ChangeFormationAccess() = delete;
  explicit Dialog_ChangeFormationAccess(const std::string& name, const std::shared_ptr<ChangeFormationAccessCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeFormationAccess", 29, 5) {
    isDisabled = static_cast<int>(m_command->access);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  int isDisabled;
  std::tuple<bool, bool> result;
};