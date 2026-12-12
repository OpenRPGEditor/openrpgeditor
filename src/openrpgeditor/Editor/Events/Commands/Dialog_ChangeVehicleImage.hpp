#pragma once
#include "Database/EventCommands/ChangeVehicleImage.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Widgets/ImageButtons.hpp"

struct Dialog_ChangeVehicleImage : EventCommandDialog<ChangeVehicleImageCommand> {
  Dialog_ChangeVehicleImage() = delete;
  explicit Dialog_ChangeVehicleImage(const std::string& name, const std::shared_ptr<ChangeVehicleImageCommand>& cmd = nullptr);

protected:
  void drawPickers() override { m_image.drawPicker(); }
  void drawContents() override;
  void save() override;

private:
  VehicleType m_vehicle;
  CharacterImageButton m_image;
};
