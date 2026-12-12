#pragma once
#include "Database/EventCommands/ChangeWindowColor.hpp"
#include "Editor/Widgets/GameWindowColorPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_ChangeWindowColor : EventCommandDialog<ChangeWindowColorCommand> {
  Dialog_ChangeWindowColor() = delete;
  explicit Dialog_ChangeWindowColor(const std::string& name, const std::shared_ptr<ChangeWindowColorCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeWindowColor", 60, 10) {
    red = m_command->r;
    green = m_command->g;
    blue = m_command->b;
    m_colorPicker.setValues(red, green, blue);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  int red;
  int green;
  int blue;

  std::tuple<bool, bool> result;
  GameWindowColorPicker m_colorPicker;
};