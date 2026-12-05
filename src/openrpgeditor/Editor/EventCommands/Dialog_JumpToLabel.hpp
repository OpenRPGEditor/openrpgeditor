#pragma once
#include "Database/EventCommands/JumpToLabel.hpp"
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

struct Dialog_JumpToLabel : EventCommandDialog<JumpToLabelCommand> {
  Dialog_JumpToLabel() = delete;
  explicit Dialog_JumpToLabel(const std::string& name, const std::shared_ptr<JumpToLabelCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "JumpToLabel", 29, 5) {
    m_label = m_command->label;
  }

protected:
  void drawContents() override;
  void save() override;

private:
  std::string m_label;
};