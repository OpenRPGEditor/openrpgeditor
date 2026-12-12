#pragma once
#include "Database/EventCommands/MovePicture.hpp"
#include "Database/EventCommands/ShowPicture.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/DurationGroup.hpp"
#include "Editor/Events/Commands/Groups/PictureBlendGroup.hpp"
#include "Editor/Events/Commands/Groups/PicturePositionGroup.hpp"
#include "Editor/Events/Commands/Groups/PictureZoomGroup.hpp"

struct Dialog_MovePicture : EventCommandDialog<MovePictureCommand> {
  Dialog_MovePicture() = delete;
  explicit Dialog_MovePicture(const std::string& name, const std::shared_ptr<MovePictureCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "MovePicture", 60, 18) {
    m_number = m_command->picture;
    m_positionGroup.setup(static_cast<int>(m_command->origin), static_cast<int>(m_command->pictureLocation), m_command->x, m_command->y);
    m_zoomGroup.setup(m_command->width, m_command->height);
    m_blendGroup.setup(m_command->opacity, static_cast<int>(m_command->blendMode));
    m_durationGroup.setup(m_command->duration, m_command->waitForCompletion);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  int m_number;
  PicturePositionGroup m_positionGroup;
  PictureZoomGroup m_zoomGroup;
  PictureBlendGroup m_blendGroup;
  DurationGroup m_durationGroup;
};