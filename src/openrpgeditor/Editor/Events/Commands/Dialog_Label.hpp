#pragma once
#include "Database/EventCommands/Label.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_Label : EventCommandDialog<LabelCommand> {
  Dialog_Label() = delete;
  explicit Dialog_Label(const std::string& name, const std::shared_ptr<LabelCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "Label", 29, 5) {
    m_label = m_command->label;
  }

protected:
  void drawContents() override;
  void save() override;

private:
  std::string m_label;
};