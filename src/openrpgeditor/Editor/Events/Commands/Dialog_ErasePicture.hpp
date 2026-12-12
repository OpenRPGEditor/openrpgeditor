#pragma once
#include "Database/EventCommands/ErasePicture.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_ErasePicture : EventCommandDialog<ErasePictureCommand> {
  Dialog_ErasePicture() = delete;
  explicit Dialog_ErasePicture(const std::string& name, const std::shared_ptr<ErasePictureCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ErasePicture", 32, 5) {
    m_picture = m_command->picture;
  }

protected:
  void drawContents() override;
  void save() override;

private:
  int m_picture;
  std::tuple<bool, bool> result;
};