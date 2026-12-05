#pragma once
#include "Database/Class.hpp"
#include "Database/EventCommands/ChangeTileset.hpp"
#include "Database/Tilesets.hpp"
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

struct Dialog_ChangeTileset : EventCommandDialog<ChangeTilesetCommand> {
  Dialog_ChangeTileset() = delete;
  explicit Dialog_ChangeTileset(const std::string& name, const std::shared_ptr<ChangeTilesetCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeTileset", 29, 5) {
    m_tileset = m_command->tileset;
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  int m_tileset;

  std::optional<TilesetPicker> m_tilesetPicker;
};