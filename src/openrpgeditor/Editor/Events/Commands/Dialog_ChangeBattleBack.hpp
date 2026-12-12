#pragma once
#include "Database/EventCommands/ChangeBattleback.hpp"
#include "Editor/Widgets/ImagePicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_ChangeBattleBack : EventCommandDialog<ChangeBattlebackCommand> {
  Dialog_ChangeBattleBack() = delete;
  explicit Dialog_ChangeBattleBack(const std::string& name, const std::shared_ptr<ChangeBattlebackCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeBattleback", 29, 5) {
    m_image = m_command->battleBack1Name;
    m_image_2 = m_command->battleBack2Name;
    m_imagePicker.emplace(ImagePicker::PickerMode::Battleback, m_image, m_image_2);
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  std::string m_image;
  std::string m_image_2;

  std::tuple<bool, bool> result;
  std::optional<ImagePicker> m_imagePicker;
};