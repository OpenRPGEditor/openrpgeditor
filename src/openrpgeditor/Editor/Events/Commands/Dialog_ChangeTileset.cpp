#include "Editor/Events/Commands/Dialog_ChangeTileset.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "imgui.h"
#include "imgui_internal.h"

#include <tuple>

void Dialog_ChangeTileset::drawContents() {
  GroupBox operationGroupBox(trNOOP("Tileset"), "##change_tileset_layout", {-1, 0});
  if (operationGroupBox.begin()) {
    {
      ImGui::HBoxLayout rowLayout("##change_tileset_group_horizontal", {ImGui::GetContentRegionAvail().x, -1});
      rowLayout.addStretch(.5);
      m_tilesetBox.draw();
      rowLayout.addStretch(.5);
    }
  }
  operationGroupBox.end();
}

void Dialog_ChangeTileset::save() { m_command->tileset = m_tilesetBox.id(); }
