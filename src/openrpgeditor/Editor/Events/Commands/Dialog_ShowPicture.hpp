#pragma once
#include <memory>

#include "Database/EventCommands/ShowPicture.hpp"
#include "Editor/Widgets/ImagePicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/PictureBlendGroup.hpp"
#include "Editor/Events/Commands/Groups/PicturePositionGroup.hpp"
#include "Editor/Events/Commands/Groups/PictureZoomGroup.hpp"

struct Dialog_ShowPicture : EventCommandDialog<ShowPictureCommand> {
  Dialog_ShowPicture() = delete;
  explicit Dialog_ShowPicture(const std::string& name, const std::shared_ptr<ShowPictureCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ShowPicture", 60, 17) {
    m_number = m_command->number;
    m_imageName = m_command->imageName;
    m_positionGroup.setup(static_cast<int>(m_command->origin), static_cast<int>(m_command->type), m_command->value1, m_command->value2);
    m_zoomGroup.setup(m_command->zoomX, m_command->zoomY);
    m_blendGroup.setup(m_command->opacityValue, static_cast<int>(m_command->blendMode));

    m_imagePicker.emplace(ImagePicker::PickerMode::Picture, m_imageName, m_imageName);
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  int m_number;
  std::string m_imageName;
  PicturePositionGroup m_positionGroup;
  PictureZoomGroup m_zoomGroup;
  PictureBlendGroup m_blendGroup;

  std::optional<ImagePicker> m_imagePicker;
};