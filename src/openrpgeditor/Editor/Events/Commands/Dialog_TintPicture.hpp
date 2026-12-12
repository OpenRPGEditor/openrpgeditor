#pragma once
#include <memory>

#include "Database/EventCommands/TintPicture.hpp"
#include "Editor/Widgets/ColorTonePicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/DurationGroup.hpp"

struct Dialog_TintPicture : EventCommandDialog<TintPictureCommand> {
  Dialog_TintPicture() = delete;
  explicit Dialog_TintPicture(const std::string& name, const std::shared_ptr<TintPictureCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "TintPicture", 60, 19) {
    m_picture = m_command->picture;
    m_durationGroup.setup(m_command->duration, m_command->waitForCompletion);
    m_colorPicker.setValues(m_command->color.r, m_command->color.g, m_command->color.b, m_command->color.gray);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  DurationGroup m_durationGroup;
  int m_picture;

  std::tuple<bool, bool> result;

  ColorTonePicker m_colorPicker;
};