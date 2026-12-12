#pragma once
#include "Database/Class.hpp"
#include "Database/EventCommands/ChangeTileset.hpp"
#include "Database/Tilesets.hpp"
#include "Editor/Database/GameObjectBox.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_ChangeTileset : EventCommandDialog<ChangeTilesetCommand> {
  Dialog_ChangeTileset() = delete;
  explicit Dialog_ChangeTileset(const std::string& name, const std::shared_ptr<ChangeTilesetCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeTileset", 29, 5) {
    m_tilesetBox.setup(m_command->tileset);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  GameObjectBox<TilesetPicker> m_tilesetBox;
};