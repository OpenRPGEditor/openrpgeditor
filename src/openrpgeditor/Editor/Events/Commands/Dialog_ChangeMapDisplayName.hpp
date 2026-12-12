#pragma once
#include "Database/EventCommands/ChangeMapDisplayName.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_ChangeMapDisplayName : EventCommandDialog<ChangeMapNameDisplayCommand> {
  Dialog_ChangeMapDisplayName() = delete;
  explicit Dialog_ChangeMapDisplayName(const std::string& name, const std::shared_ptr<ChangeMapNameDisplayCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeMapDisplayName", 29, 5) {
    m_checkIfOn = static_cast<int>(m_command->checkIfOn);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  int m_checkIfOn;
  std::tuple<bool, bool> result;
};