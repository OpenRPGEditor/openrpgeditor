#pragma once
#include "Database/EventCommands/TintScreen.hpp"
#include "Editor/Widgets/ColorTonePicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/DurationGroup.hpp"
#include <algorithm>
#include <memory>

struct Dialog_TintScreen : EventCommandDialog<TintScreenCommand> {
  Dialog_TintScreen() = delete;
  explicit Dialog_TintScreen(const std::string& name, const std::shared_ptr<TintScreenCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "TintScreen", 60, 17) {
    m_durationGroup.setup(m_command->duration, m_command->waitForCompletion);

    m_colorPicker.setValues(m_command->color.r, m_command->color.g, m_command->color.b, m_command->color.gray);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  DurationGroup m_durationGroup;
  int m_currentTemplate{-1};

  ColorTonePicker m_colorPicker;
};