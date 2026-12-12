#pragma once
#include "Database/EventCommands/ChangeParallax.hpp"
#include "Editor/Widgets/ImagePicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_ChangeParallax : EventCommandDialog<ChangeParallaxCommand> {
  Dialog_ChangeParallax() = delete;
  explicit Dialog_ChangeParallax(const std::string& name, const std::shared_ptr<ChangeParallaxCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeParallax", 29, 10) {
    m_image = m_command->image;
    m_loopHorizontally = m_command->loopHorizontally;
    m_loopVertically = m_command->loopVertically;
    m_scrollX = m_command->scrollX;
    m_scrollY = m_command->scrollY;
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  std::string m_image;
  bool m_loopHorizontally;
  bool m_loopVertically;
  int m_scrollX;
  int m_scrollY;

  int m_image_selection{0};
  std::optional<ImagePicker> m_imagePicker;

  std::tuple<bool, bool> result;
};