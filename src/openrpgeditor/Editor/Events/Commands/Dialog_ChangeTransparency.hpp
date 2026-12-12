#pragma once
#include "Database/EventCommands/ChangeTransparency.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_ChangeTransparency : EventCommandDialog<ChangeTransparencyCommand> {
  Dialog_ChangeTransparency() = delete;
  explicit Dialog_ChangeTransparency(const std::string& name, const std::shared_ptr<ChangeTransparencyCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeTransparency", 29, 5) {
    isDisabled = static_cast<int>(m_command->transparency);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  int isDisabled;
  std::tuple<bool, bool> result;
};