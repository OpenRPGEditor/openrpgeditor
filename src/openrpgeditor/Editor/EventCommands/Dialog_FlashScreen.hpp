#pragma once
#include "Database/EventCommands/FlashScreen.hpp"
#include "Editor/CommonUI/ColorFlashPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

struct Dialog_FlashScreen : EventCommandDialog<FlashScreenCommand> {
  Dialog_FlashScreen() = delete;
  explicit Dialog_FlashScreen(const std::string& name, const std::shared_ptr<FlashScreenCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "TintPicture", 60, 17) {
    r = m_command->color.r;
    g = m_command->color.g;
    b = m_command->color.b;
    m_intensity = m_command->color.intensity;
    m_duration = m_command->duration;
    m_waitForCompletion = m_command->waitForCompletion;

    m_colorPicker.setValues(r, g, b, m_intensity);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  int r;
  int g;
  int b;
  int m_intensity;
  int m_duration;
  bool m_waitForCompletion;

  std::tuple<bool, bool> result;

  ColorFlashPicker m_colorPicker;
};