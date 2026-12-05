#pragma once
#include <memory>

#include "Database/EventCommands/ShowPicture.hpp"
#include "Editor/CommonUI/ImagePicker.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

struct Dialog_ShowPicture : EventCommandDialog<ShowPictureCommand> {
  Dialog_ShowPicture() = delete;
  explicit Dialog_ShowPicture(const std::string& name, const std::shared_ptr<ShowPictureCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ShowPicture", 60, 17) {
    m_number = m_command->number;
    m_imageName = m_command->imageName;
    m_origin = static_cast<int>(m_command->origin);
    m_type = static_cast<int>(m_command->type);
    m_xVariable = m_command->value1;
    m_yVariable = m_command->value2;
    m_zoomX = m_command->zoomX;
    m_zoomY = m_command->zoomY;
    m_opacityValue = m_command->opacityValue;
    m_blendMode = static_cast<int>(m_command->blendMode);

    m_imagePicker.emplace(ImagePicker::PickerMode::Picture, m_imageName, m_imageName);
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  int m_number;
  std::string m_imageName;
  int m_origin;
  int m_type;
  int m_xVariable; // direct X value or indirect from global variables
  int m_yVariable; // direct Y value or indirect from global variables
  int m_zoomX;
  int m_zoomY;
  int m_opacityValue;
  int m_blendMode;

  bool m_isPickingY{false};
  int m_xConstant{0};
  int m_yConstant{0};

  std::optional<VariableSwitchPicker> m_varPicker;
  std::optional<ImagePicker> m_imagePicker;
};