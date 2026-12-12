#pragma once
#include "Database/EventCommands/RotatePicture.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_RotatePicture : EventCommandDialog<RotatePictureCommand> {
  Dialog_RotatePicture() = delete;
  explicit Dialog_RotatePicture(const std::string& name, const std::shared_ptr<RotatePictureCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "RotatePicture", 32, 7) {
    m_picture = m_command->picture;
    m_rotation = m_command->rotation;
  }

protected:
  void drawContents() override;
  void save() override;

private:
  int m_picture;
  int m_rotation;
};