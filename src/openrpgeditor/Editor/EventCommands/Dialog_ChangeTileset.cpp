#include "Editor/EventCommands/Dialog_ChangeTileset.hpp"

#include "Database/Database.hpp"
#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"
#include "imgui.h"
#include "imgui_internal.h"

#include <tuple>

void Dialog_ChangeTileset::drawContents() {
  GroupBox operationGroupBox(trNOOP("Tileset"), "##change_tileset_layout", {-1, 0});
  if (operationGroupBox.begin()) {
    {
      ImGui::HBoxLayout rowLayout("##change_tileset_group_horizontal", {ImGui::GetContentRegionAvail().x, -1});
      rowLayout.addStretch(.5);
      ImGui::PushID("##tileset_selection");
      if (ImGui::EllipsesButton(Database::instance()->tilesetNameAndId(m_tileset).c_str(), ImVec2{-1, 0})) {
        m_tilesetPicker = TilesetPicker(Database::instance()->tilesets->tilesets(), m_tileset);
        m_tilesetPicker->setOpen(true);
      }
      ImGui::PopID();
      rowLayout.addStretch(.5);
    }
  }
  operationGroupBox.end();
}

void Dialog_ChangeTileset::save() { m_command->tileset = m_tileset; }

void Dialog_ChangeTileset::drawPickers() {
  if (m_tilesetPicker) {
    if (const auto [closed, confirmed] = m_tilesetPicker->draw(); closed) {
      if (confirmed) {
        m_tileset = m_tilesetPicker->selection();
      }
      m_tilesetPicker.reset();
    }
  }
}
