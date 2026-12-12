#pragma once
#include "Database/EventCommands/MovementRoute/ChangeImage.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Widgets/ImageButtons.hpp"

struct Dialog_MovementChangeImage : EventCommandDialog<MovementChangeImageCommand> {
  Dialog_MovementChangeImage() = delete;
  explicit Dialog_MovementChangeImage(const std::string& name, const std::shared_ptr<MovementChangeImageCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "MovementChangeImage", 40, 4) {
    m_image.set(m_command->image, m_command->character);
  }

protected:
  void drawPickers() override { m_image.drawPicker(); }
  void drawContents() override;
  void save() override {
    m_command->image = m_image.sheet();
    m_command->character = m_image.index();
  }

private:
  CharacterImageButton m_image;
};
