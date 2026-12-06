#include "Editor/DatabaseEditor/DBTilesetsTab.hpp"
#include "Database/Tilesets.hpp"
#include "Editor/Application.hpp"

#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/DatabaseEditor/DBWidgets.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"
#include "Editor/Tilemap/TilePalette.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include <misc/cpp/imgui_stdlib.h>
#include <orei18n.hpp>

#include <algorithm>
#include <array>
#include <format>

void DBTilesetsTab::draw() {
  if (!m_tilesets) {
    return;
  }

  // The picker comes first so what it changes shows up in the same frame
  if (!m_imagePicker) {
    m_imagePicker.emplace(ImagePicker::PickerMode::Tileset, "", "");
  }
  if (const auto [closed, confirmed] = m_imagePicker->draw(); closed) {
    if (confirmed && m_selectedTileset) {
      m_imagePicker->accept();
      m_selectedTileset->setTilesetName(m_pickerSelection, m_imagePicker->selectedImage());

      m_checkerBoardHeight = 0;
      m_updateCheckerboard = true;
    }
  }

  if (ImGui::BeginChild("#orpg_tilesets_editor", {0, 0}, 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
    const float listWidth = ImGui::CalcTextSize("ABCDEFGHIJKLMNOPQRSTUV").x + ImGui::GetStyle().ItemSpacing.x * 2;
    if (ImGui::BeginChild("##orpg_tilesets_editor_tilesets", {listWidth, 0}, ImGuiChildFlags_ResizeX, ImGuiWindowFlags_NoScrollbar)) {
      const auto ids = RecordListBox::allIds(m_tilesets->count());
      const auto [selected, maximum] =
          m_tilesetList.draw(ids, m_tilesets->count(), m_selectedTileset ? m_selectedTileset->id() : 0, [](const int id) { return Database::instance()->tilesetNameAndId(id); });
      if (selected) {
        m_selectedTileset = m_tilesets->tileset(*selected);
      }
      if (maximum) {
        const int id = m_selectedTileset ? m_selectedTileset->id() : 1;
        m_tilesets->resize(*maximum);
        // The selected tileset may have been removed, the last one takes its place
        m_selectedTileset = m_tilesets->tileset(std::min(id, m_tilesets->count()));
      }
    }
    ImGui::EndChild();
    ImGui::SameLine();
    if (ImGui::BeginChild("##orpg_tilesets_editor_tilesets_tileset_properties", {0, 0}, 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse) && m_selectedTileset &&
        PropertiesEnabled) {
      if (ImGui::BeginChild("##orpg_tilesets_tileset_panel_left", {ImGui::GetContentRegionAvail().x / 4, 0.f}, ImGuiChildFlags_ResizeX)) {
        drawGeneralSettings();
        drawImages();
      }
      ImGui::EndChild();
      ImGui::SameLine();
      drawViewer();
      ImGui::SameLine();
      if (ImGui::BeginChild("##orpg_tilesets_tileset_panel_right")) {
        drawFlags();
        GroupBox noteGroup(trNOOP("Note"), "##orpg_tilesets_note_group", {-FLT_MIN, -FLT_MIN});
        if (noteGroup.begin()) {
          if (std::string note = m_selectedTileset->note(); ImGui::InputTextMultiline("##orpg_database_tilesets_note", &note, {-FLT_MIN, -FLT_MIN})) {
            m_selectedTileset->setNote(note);
          }
        }
        noteGroup.end();
      }
      ImGui::EndChild();
    }
    ImGui::EndChild();
  }
  ImGui::EndChild();
}

void DBTilesetsTab::drawGeneralSettings() {
  GroupBox group(trNOOP("General Settings"), "##orpg_tilesets_general_settings", {-FLT_MIN, 0});
  if (group.begin()) {
    ImGui::FormLayout form("##orpg_tilesets_general_settings_form");
    form.addRow(trNOOP("Name"));
    if (std::string name = m_selectedTileset->name(); ImGui::InputText("##orpg_tilesets_tileset_name", &name)) {
      m_selectedTileset->setName(name);
    }
    form.addRow(trNOOP("Mode"));
    if (Tileset::Mode mode = m_selectedTileset->mode(); DBWidgets::EnumCombo("##orpg_tilesets_tileset_mode", mode)) {
      m_selectedTileset->setMode(mode);
    }
  }
  group.end();
}

void DBTilesetsTab::drawImages() {
  const std::array<const char*, 9> slots{
      trNOOP("A1 (Animation)"), trNOOP("A2 (Ground)"), trNOOP("A3 (Buildings)"), trNOOP("A4 (Walls)"), trNOOP("A5 (Normal)"), "B", "C", "D", "E",
  };

  GroupBox group(trNOOP("Images"), "##orpg_tilesets_images", {-FLT_MIN, 0});
  if (group.begin()) {
    ImGui::FormLayout form("##orpg_tilesets_images_form");
    for (int slot = 0; slot < static_cast<int>(slots.size()); ++slot) {
      form.addRow(slots[slot]);
      if (ImGui::Button(std::format("{}##orpg_tileset_image_{}", m_selectedTileset->tilesetName(slot), slot).c_str(), {-FLT_MIN, 0})) {
        m_pickerSelection = slot;
        m_imagePicker->setImageInfo(m_selectedTileset->tilesetName(slot), "");
        m_imagePicker->setOpen(true);
      }
    }
  }
  group.end();
}

void DBTilesetsTab::drawViewer() {
  // The viewer is laid out in tile coordinates, so it keeps the size of the sheets
  constexpr float ViewerWidth = 410;
  const ImGuiStyle& style = ImGui::GetStyle();
  ImGui::BeginGroup();
  if (ImGui::BeginChild("##orpg_tilesets_tileset_panel_middle", {ViewerWidth + style.FramePadding.x * 4, -ImGui::GetFrameHeightWithSpacing()})) {
    ImGui::BeginChild("##orpg_database_tilesets_viewer", {ViewerWidth + style.FramePadding.x * 2, 1542}, ImGuiChildFlags_Border,
                      ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    {
      if (m_updateCheckerboard || !m_checkerboardTexture || !m_checkerboardTexture2) {
        m_checkerboardTexture.setSize(384, 768);
        m_checkerboardTexture2.setSize(384, 1536);
        m_updateCheckerboard = false;
      }

      const auto* win = ImGui::GetCurrentWindow();
      ImGui::GetWindowDrawList()->AddImage(static_cast<ImTextureID>(m_checkerboardTexture), win->ContentRegionRect.Min, win->ContentRegionRect.Min + ImVec2{384.f, 768.f});
      ImGui::GetWindowDrawList()->AddImage(static_cast<ImTextureID>(m_checkerboardTexture2), win->ContentRegionRect.Min + ImVec2{0.f, 768.f}, win->ContentRegionRect.Min + ImVec2{384.f, 1536.f});
      if (m_selectedTileTab == 0) {
        drawA1();
        drawA2();
        drawA3();
        drawA4();
        drawA5();
      } else if (m_selectedTileTab > 0) {
        drawTileset(m_selectedTileTab + 4);
      }
    }
    ImGui::EndChild();
  }
  ImGui::EndChild();

  // A tab for each sheet that's set: A, then B to E
  {
    ImGui::HBoxLayout tabs("##orpg_database_tilesets_selection_tabs", {ViewerWidth + style.FramePadding.x * 4, 0});
    for (int tab = 0; tab < 5; ++tab) {
      if (tab > 0 && m_selectedTileset->tilesetName(tab + 4).empty()) {
        continue;
      }
      tabs.addWidget();
      const bool selected = m_selectedTileTab == tab;
      if (selected) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
      }
      const char label[] = {static_cast<char>('A' + tab), '\0'};
      if (ImGui::Button(std::format("{}##orpg_tileset_viewer_tab_{}", label, tab).c_str(), {ImGui::GetFrameHeight() * 1.5f, 0})) {
        m_updateCheckerboard = true;
        m_selectedTileTab = tab;
      }
      if (selected) {
        ImGui::PopStyleColor();
      }
    }
    tabs.addStretch();
  }
  ImGui::EndGroup();
}

void DBTilesetsTab::drawFlags() {
  const std::array<const char*, 7> flags{
      trNOOP("Passage"), trNOOP("Passage (4 dir)"), trNOOP("Ladder"), trNOOP("Bush"), trNOOP("Counter"), trNOOP("Damage Floor"), trNOOP("Terrain Tag"),
  };

  GroupBox group(trNOOP("Flags"), "##orpg_tilesets_flags", {-FLT_MIN, 0});
  if (group.begin()) {
    // Which flag clicking a tile changes, like a set of tabs
    for (int flag = 0; flag < static_cast<int>(flags.size()); ++flag) {
      const bool selected = m_flagSelection == flag;
      if (selected) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
      }
      if (ImGui::Button(std::format("{}##orpg_tileset_flags_{}", flags[flag], flag).c_str(), {-FLT_MIN, 0})) {
        m_flagSelection = flag;
      }
      if (selected) {
        ImGui::PopStyleColor();
      }
    }
  }
  group.end();
}

void DBTilesetsTab::drawA1() {
  if (m_selectedTileset->tilesetName(0) == "")
    return;

  // Constants and data
  std::vector<std::array<int, 4>> tileData;
  m_image.emplace(m_selectedTileset->tilesetNames().at(0), ImagePicker::PickerMode::Tileset, false);
  const int tilesetWidth = m_image->imageWidth();
  const int tilesetHeight = m_image->imageHeight();
  int tileIndex{TileHelper::TILE_ID_A1};
  ImVec2 cursorPos = ImGui::GetCursorPos();

  if (m_updateCheckerboard) {
    m_checkerBoardHeight += 2;
  }

  ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.f, 0.f, 0.f, 0.f));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.f, 0.f, 0.f, 0.f));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.f, 0.f, 0.f, 0.f));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0, 0});

  ImVec2 uvTileSize = ImVec2(1.0f / (tilesetWidth / m_tileSize), 1.0f / (tilesetHeight / m_tileSize));
  ImVec2 uvTileSizeTest = ImVec2(1.0f / (tilesetWidth / 24), 1.0f / (tilesetHeight / 72));
  ImVec2 tileRect = ImVec2(m_tileSize, m_tileSize) * m_scale;

  ImVec2 uv0_1 = ImVec2(0 * uvTileSize.x, 0 * uvTileSize.y);             // Top-left UV
  ImVec2 uv1_1 = ImVec2((0 + 1) * uvTileSize.x, (0 + 1) * uvTileSize.y); // Bottom-right UV

  ImGui::Image(m_image->texture(), tileRect, uv0_1, uv1_1); // Tile 1

  ImGui::SetCursorPos(cursorPos);
  ImGui::PushID(std::format("##orpg_database_tileset_{}_flag_{}", 6, 1).c_str());
  drawTileMarker(m_flagSelection, ImVec2{static_cast<float>(0), static_cast<float>(0)}, tileIndex);
  ImGui::PopID();
  ImGui::SameLine();

  ImGui::SetCursorPosX(ImGui::GetCursorPosX() - 8);
  ImVec2 uv0_2 = ImVec2(0 * uvTileSize.x, 3 * uvTileSize.y);             // Top-left UV
  ImVec2 uv1_2 = ImVec2((0 + 1) * uvTileSize.x, (3 + 1) * uvTileSize.y); // Bottom-right UV
  cursorPos = ImGui::GetCursorPos();

  ImGui::Image(m_image->texture(), tileRect, uv0_2, uv1_2); // Tile 2

  ImGui::SetCursorPos(cursorPos);
  ImGui::PushID(std::format("##orpg_database_tileset_{}_flag_{}", 7, 1).c_str());
  drawTileMarker(m_flagSelection, ImVec2{static_cast<float>(1), static_cast<float>(0)}, tileIndex + 1);
  ImGui::PopID();
  ImGui::SameLine();
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() - 8);

  ImVec2 a1_5Cursor = ImGui::GetCursorPos(); // Mask cursor position
  cursorPos = ImGui::GetCursorPos();         // Tilemarker cursor position

  // Display tiles -- not actually part of the viewer (shown under the masks)
  ImVec2 uv0_3 = ImVec2((0 * uvTileSize.x) + uvTileSizeTest.x, (0 * uvTileSize.y) + uvTileSizeTest.y);             // Top-left UV
  ImVec2 uv1_3 = ImVec2(((0 + 1) * uvTileSize.x) + uvTileSizeTest.x, ((0 + 1) * uvTileSize.y) + uvTileSizeTest.y); // Bottom-right UV
  ImGui::Image(m_image->texture(), tileRect, uv0_3, uv1_3);                                                        // Tile 3

  ImGui::SameLine();

  ImGui::SetCursorPosX(ImGui::GetCursorPosX() - 8);
  // ImVec2 a1_6Cursor = ImGui::GetCursorPos();
  ImVec2 uv0_4 = ImVec2((0 * uvTileSize.x) + uvTileSizeTest.x, (0 * uvTileSize.y) + uvTileSizeTest.y);             // Top-left UV
  ImVec2 uv1_4 = ImVec2(((0 + 1) * uvTileSize.x) + uvTileSizeTest.x, ((0 + 1) * uvTileSize.y) + uvTileSizeTest.y); // Bottom-right UV
  ImGui::Image(m_image->texture(), tileRect, uv0_4, uv1_4);

  // Masks -- these are displayed over base tiles as extra detail
  ImGui::SetCursorPos(a1_5Cursor);
  ImVec2 uv0_5 = ImVec2(6 * uvTileSize.x, 0 * uvTileSize.y);             // Top-left UV
  ImVec2 uv1_5 = ImVec2((6 + 1) * uvTileSize.x, (0 + 1) * uvTileSize.y); // Bottom-right UV3

  cursorPos = ImGui::GetCursorPos();

  ImGui::Image(m_image->texture(), tileRect, uv0_5, uv1_5); // Tile 5

  ImGui::SetCursorPos(cursorPos);
  ImGui::PushID(std::format("##orpg_database_tileset_{}_flag_{}", 10, 1).c_str());
  drawTileMarker(m_flagSelection, ImVec2{static_cast<float>(2), static_cast<float>(0)}, tileIndex + 2);
  ImGui::PopID();
  ImGui::SameLine();

  ImGui::SetCursorPosX(ImGui::GetCursorPosX() - 8);
  ImVec2 uv0_6 = ImVec2(6 * uvTileSize.x, 3 * uvTileSize.y);             // Top-left UV
  ImVec2 uv1_6 = ImVec2((6 + 1) * uvTileSize.x, (3 + 1) * uvTileSize.y); // Bottom-right UV3

  cursorPos = ImGui::GetCursorPos();

  ImGui::Image(m_image->texture(), tileRect, uv0_6, uv1_6); // Tile 6

  ImGui::SetCursorPos(cursorPos);
  ImGui::PushID(std::format("##orpg_database_tileset_{}_flag_{}", 11, 1).c_str());
  drawTileMarker(m_flagSelection, ImVec2{static_cast<float>(3), static_cast<float>(0)}, tileIndex + 3);
  ImGui::PopID();
  ImGui::SameLine();
  // Masks -- these are displayed over base tiles as extra detail

  ImGui::SetCursorPosX(ImGui::GetCursorPosX() - 8);
  ImVec2 uv0_7 = ImVec2(8 * uvTileSize.x, 0 * uvTileSize.y);             // Top-left UV
  ImVec2 uv1_7 = ImVec2((8 + 1) * uvTileSize.x, (0 + 1) * uvTileSize.y); // Bottom-right UV

  cursorPos = ImGui::GetCursorPos();

  ImGui::Image(m_image->texture(), tileRect, uv0_7, uv1_7); // Tile 7

  ImGui::SetCursorPos(cursorPos);
  ImGui::PushID(std::format("##orpg_database_tileset_{}_flag_{}", 12, 1).c_str());
  drawTileMarker(m_flagSelection, ImVec2{static_cast<float>(4), static_cast<float>(0)}, tileIndex + 4);
  ImGui::PopID();
  ImGui::SameLine();

  ImGui::SetCursorPosX(ImGui::GetCursorPosX() - 8);
  ImVec2 uv0_8 = ImVec2(14 * uvTileSize.x, 0 * uvTileSize.y);             // Top-left UV
  ImVec2 uv1_8 = ImVec2((14 + 1) * uvTileSize.x, (0 + 1) * uvTileSize.y); // Bottom-right UV

  cursorPos = ImGui::GetCursorPos();

  ImGui::Image(m_image->texture(), tileRect, uv0_8, uv1_8); // Tile 8

  ImGui::SetCursorPos(cursorPos);
  ImGui::PushID(std::format("##orpg_database_tileset_{}_flag_{}", 13, 1).c_str());
  drawTileMarker(m_flagSelection, ImVec2{static_cast<float>(5), static_cast<float>(0)}, tileIndex + 5);
  ImGui::PopID();
  ImGui::SameLine();

  ImGui::SetCursorPosX(ImGui::GetCursorPosX() - 8);
  ImVec2 uv0_9 = ImVec2(8 * uvTileSize.x, 3 * uvTileSize.y);             // Top-left UV
  ImVec2 uv1_9 = ImVec2((8 + 1) * uvTileSize.x, (3 + 1) * uvTileSize.y); // Bottom-right UV

  cursorPos = ImGui::GetCursorPos();
  ImGui::Image(m_image->texture(), tileRect, uv0_9, uv1_9);
  ImGui::SetCursorPos(cursorPos);
  ImGui::PushID(std::format("##orpg_database_tileset_{}_flag_{}", 14, 1).c_str());
  drawTileMarker(m_flagSelection, ImVec2{static_cast<float>(6), static_cast<float>(0)}, tileIndex + 6);
  ImGui::PopID();
  ImGui::SameLine();

  ImGui::SetCursorPosX(ImGui::GetCursorPosX() - 8);
  ImVec2 uv0_10 = ImVec2(14 * uvTileSize.x, 3 * uvTileSize.y);             // Top-left UV
  ImVec2 uv1_10 = ImVec2((14 + 1) * uvTileSize.x, (3 + 1) * uvTileSize.y); // Bottom-right UV

  cursorPos = ImGui::GetCursorPos();
  ImGui::Image(m_image->texture(), tileRect, uv0_10, uv1_10);
  ImGui::SetCursorPos(cursorPos);
  ImGui::PushID(std::format("##orpg_database_tileset_{}_flag_{}", 15, 1).c_str());
  drawTileMarker(m_flagSelection, ImVec2{static_cast<float>(7), static_cast<float>(0)}, tileIndex + 7);
  ImGui::PopID();
  ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 4.f);

  // This begins the new line

  // ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 8.f);
  ImVec2 uv0_11 = ImVec2(0 * uvTileSize.x, 6 * uvTileSize.y);             // Top-left UV
  ImVec2 uv1_11 = ImVec2((0 + 1) * uvTileSize.x, (6 + 1) * uvTileSize.y); // Bottom-right UV

  cursorPos = ImGui::GetCursorPos();
  ImGui::Image(m_image->texture(), tileRect, uv0_11, uv1_11);
  ImGui::SetCursorPos(cursorPos);
  ImGui::PushID(std::format("##orpg_database_tileset_{}_flag_{}", 16, 1).c_str());
  drawTileMarker(m_flagSelection, ImVec2{static_cast<float>(0), static_cast<float>(1)}, tileIndex + 8);
  ImGui::PopID();
  ImGui::SameLine();

  ImGui::SetCursorPosX(ImGui::GetCursorPosX() - 8);
  ImVec2 uv0_12 = ImVec2(8 * uvTileSize.x, 6 * uvTileSize.y);             // Top-left UV
  ImVec2 uv1_12 = ImVec2((8 + 1) * uvTileSize.x, (6 + 1) * uvTileSize.y); // Bottom-right UV

  cursorPos = ImGui::GetCursorPos();
  ImGui::Image(m_image->texture(), tileRect, uv0_12, uv1_12);
  ImGui::SetCursorPos(cursorPos);
  ImGui::PushID(std::format("##orpg_database_tileset_{}_flag_{}", 17, 1).c_str());
  drawTileMarker(m_flagSelection, ImVec2{static_cast<float>(1), static_cast<float>(1)}, tileIndex + 9);
  ImGui::PopID();
  ImGui::SameLine();
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() - 8);
  ImVec2 uv0_13 = ImVec2(0 * uvTileSize.x, 9 * uvTileSize.y);             // Top-left UV
  ImVec2 uv1_13 = ImVec2((0 + 1) * uvTileSize.x, (9 + 1) * uvTileSize.y); // Bottom-right UV

  cursorPos = ImGui::GetCursorPos();
  ImGui::Image(m_image->texture(), tileRect, uv0_13, uv1_13);
  ImGui::SetCursorPos(cursorPos);
  ImGui::PushID(std::format("##orpg_database_tileset_{}_flag_{}", 18, 1).c_str());
  drawTileMarker(m_flagSelection, ImVec2{static_cast<float>(2), static_cast<float>(1)}, tileIndex + 10);
  ImGui::PopID();
  ImGui::SameLine();

  ImGui::SetCursorPosX(ImGui::GetCursorPosX() - 8);
  ImVec2 uv0_14 = ImVec2(8 * uvTileSize.x, 9 * uvTileSize.y);             // Top-left UV
  ImVec2 uv1_14 = ImVec2((8 + 1) * uvTileSize.x, (9 + 1) * uvTileSize.y); // Bottom-right UV

  cursorPos = ImGui::GetCursorPos();
  ImGui::Image(m_image->texture(), tileRect, uv0_14, uv1_14);
  ImGui::SetCursorPos(cursorPos);
  ImGui::PushID(std::format("##orpg_database_tileset_{}_flag_{}", 19, 1).c_str());
  drawTileMarker(m_flagSelection, ImVec2{static_cast<float>(3), static_cast<float>(1)}, tileIndex + 11);
  ImGui::PopID();
  ImGui::SameLine();

  ImGui::SetCursorPosX(ImGui::GetCursorPosX() - 8);
  ImVec2 uv0_15 = ImVec2(8 * uvTileSize.x, 6 * uvTileSize.y);             // Top-left UV
  ImVec2 uv1_15 = ImVec2((8 + 1) * uvTileSize.x, (6 + 1) * uvTileSize.y); // Bottom-right UV

  cursorPos = ImGui::GetCursorPos();
  ImGui::Image(m_image->texture(), tileRect, uv0_15, uv1_15);
  ImGui::SetCursorPos(cursorPos);
  ImGui::PushID(std::format("##orpg_database_tileset_{}_flag_{}", 20, 1).c_str());
  drawTileMarker(m_flagSelection, ImVec2{static_cast<float>(4), static_cast<float>(1)}, tileIndex + 12);
  ImGui::PopID();
  ImGui::SameLine();

  ImGui::SetCursorPosX(ImGui::GetCursorPosX() - 8);
  ImVec2 uv0_16 = ImVec2(14 * uvTileSize.x, 6 * uvTileSize.y);             // Top-left UV
  ImVec2 uv1_16 = ImVec2((14 + 1) * uvTileSize.x, (6 + 1) * uvTileSize.y); // Bottom-right UV

  cursorPos = ImGui::GetCursorPos();
  ImGui::Image(m_image->texture(), tileRect, uv0_16, uv1_16);
  ImGui::SetCursorPos(cursorPos);
  ImGui::PushID(std::format("##orpg_database_tileset_{}_flag_{}", 21, 1).c_str());
  drawTileMarker(m_flagSelection, ImVec2{static_cast<float>(5), static_cast<float>(1)}, tileIndex + 13);
  ImGui::PopID();
  ImGui::SameLine();
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() - 8);
  ImVec2 uv0_17 = ImVec2(8 * uvTileSize.x, 9 * uvTileSize.y);             // Top-left UV
  ImVec2 uv1_17 = ImVec2((8 + 1) * uvTileSize.x, (9 + 1) * uvTileSize.y); // Bottom-right UV

  cursorPos = ImGui::GetCursorPos();
  ImGui::Image(m_image->texture(), tileRect, uv0_17, uv1_17);
  ImGui::SetCursorPos(cursorPos);
  ImGui::PushID(std::format("##orpg_database_tileset_{}_flag_{}", 22, 1).c_str());
  drawTileMarker(m_flagSelection, ImVec2{static_cast<float>(6), static_cast<float>(1)}, tileIndex + 14);
  ImGui::PopID();
  ImGui::SameLine();

  ImGui::SetCursorPosX(ImGui::GetCursorPosX() - 8);
  ImVec2 uv0_18 = ImVec2(14 * uvTileSize.x, 9 * uvTileSize.y);             // Top-left UV
  ImVec2 uv1_18 = ImVec2((14 + 1) * uvTileSize.x, (9 + 1) * uvTileSize.y); // Bottom-right UV

  cursorPos = ImGui::GetCursorPos();
  ImGui::Image(m_image->texture(), tileRect, uv0_18, uv1_18);
  ImGui::SetCursorPos(cursorPos);
  ImGui::PushID(std::format("##orpg_database_tileset_{}_a1_flag_{}", 23, 1).c_str());
  drawTileMarker(m_flagSelection, ImVec2{static_cast<float>(7), static_cast<float>(1)}, tileIndex + 15);
  ImGui::PopID();
  ImGui::PopStyleColor(3);
  ImGui::PopStyleVar(2);
  m_image.reset();
}
void DBTilesetsTab::drawA2() {
  if (m_selectedTileset->tilesetName(1) == "")
    return;

  m_image.emplace(m_selectedTileset->tilesetNames().at(1), ImagePicker::PickerMode::Tileset, false);
  const int tilesetWidth = m_image->imageWidth();
  const int tilesetHeight = m_image->imageHeight();
  int tileIndex{TileHelper::TILE_ID_A2};
  if (m_updateCheckerboard) {
    m_checkerBoardHeight += 4;
  }
  ImVec2 uvTileSize = ImVec2(1.0f / (tilesetWidth / m_tileSize), 1.0f / (tilesetHeight / m_tileSize));

  int xTile{0};
  int yTile{2};
  for (int y = 0; y < tilesetHeight / m_tileSize; ++y) {
    for (int x = 0; x < m_gridCols; ++x) {
      if (x == 0) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 8.f);
      }
      ImVec2 uv0 = ImVec2(x * uvTileSize.x, y * uvTileSize.y);             // Top-left UV
      ImVec2 uv1 = ImVec2((x + 1) * uvTileSize.x, (y + 1) * uvTileSize.y); // Bottom-right UV
      ImVec2 tileRect = ImVec2(m_tileSize, m_tileSize) * m_scale;

      ImGui::PushID(std::format("##orpg_database_tileset_a2_{} ", y * m_gridCols + x).c_str());

      ImGui::SetCursorPosX(ImGui::GetCursorPosX() - 8.f);
      ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
      ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0, 0});
      ImVec2 cursorPos = ImGui::GetCursorPos();
      ImGui::Image(m_image->texture(), tileRect, uv0, uv1);
      ImGui::PopID();
      ImGui::SetCursorPos(cursorPos);
      ImGui::PushID(std::format("##orpg_database_tileset_{}_a2_flag_{}", 2, y * m_gridCols + x).c_str());
      ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.f, 0.f, 0.f, 0.f));
      ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.f, 0.f, 0.f, 0.f));
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.f, 0.f, 0.f, 0.f));
      drawTileMarker(m_flagSelection, ImVec2{static_cast<float>(xTile), static_cast<float>(yTile)}, tileIndex);

      ImGui::PopStyleColor(3);
      ImGui::PopStyleVar(2);
      x += 1;
      ImGui::PopID();
      ImGui::SameLine();
      xTile++;
      tileIndex++;
    }
    ImGui::NewLine(); // Move to the next row
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 4.f);
    xTile = 0;
    yTile++;
    y += 2;
  }
  m_image.reset();
}
void DBTilesetsTab::drawA3() {
  if (m_selectedTileset->tilesetName(2) == "")
    return;

  m_image.emplace(m_selectedTileset->tilesetNames().at(2), ImagePicker::PickerMode::Tileset, false);

  int xTile{0};
  int yTile{6};
  const int tilesetWidth = m_image->imageWidth();
  const int tilesetHeight = m_image->imageHeight();
  int tileIndex{TileHelper::TILE_ID_A3};
  if (m_updateCheckerboard) {
    m_checkerBoardHeight += 4;
  }
  ImVec2 uvTileSize = ImVec2(1.0f / (tilesetWidth / 96), 1.0f / (tilesetHeight / 96));

  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0, 0});
  ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.f, 0.f, 0.f, 0.f));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.f, 0.f, 0.f, 0.f));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.f, 0.f, 0.f, 0.f));
  for (int y = 0; y < tilesetHeight / 96; ++y) {
    for (int x = 0; x < (m_gridCols / 2); ++x) {
      if (x == 0) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 8.f);
      }
      ImVec2 uv0 = ImVec2(x * uvTileSize.x, y * uvTileSize.y);             // Top-left UV
      ImVec2 uv1 = ImVec2((x + 1) * uvTileSize.x, (y + 1) * uvTileSize.y); // Bottom-right UV
      ImVec2 tileRect = ImVec2(m_tileSize, m_tileSize) * m_scale;

      ImGui::SetCursorPosX(ImGui::GetCursorPosX() - 8.f);
      ImVec2 cursorPos = ImGui::GetCursorPos();
      ImGui::PushID(std::format("##orpg_database_tileset_a3_{} ", y * m_gridCols + x).c_str());
      ImGui::Image(m_image->texture(), tileRect, uv0, uv1);
      ImGui::PopID();
      ImGui::SetCursorPos(cursorPos);
      ImGui::PushID(std::format("##orpg_database_tileset_{}_a3_flag_{}", 3, y * m_gridCols + x).c_str());

      drawTileMarker(m_flagSelection, ImVec2{static_cast<float>(xTile), static_cast<float>(yTile)}, tileIndex);
      ImGui::PopID();
      ImGui::SameLine();
      tileIndex++;
      xTile++;
    }
    xTile = 0;
    yTile++;
    ImGui::NewLine(); // Move to the next row
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 5.f);
  }
  ImGui::PopStyleColor(3);
  ImGui::PopStyleVar(2);
  m_image.reset();
}
void DBTilesetsTab::drawA4() {
  if (m_selectedTileset->tilesetName(3) == "")
    return;

  m_image.emplace(m_selectedTileset->tilesetNames().at(3), ImagePicker::PickerMode::Tileset, false);
  int xTile{0};
  int yTile{10};
  const int tilesetWidth = m_image->imageWidth();
  const int tilesetHeight = m_image->imageHeight();
  int tileIndex{TileHelper::TILE_ID_A4};
  if (m_updateCheckerboard) {
    m_checkerBoardHeight += 5;
  }
  ImVec2 uvTileSize = ImVec2(1.0f / (tilesetWidth / m_tileSize), 1.0f / (tilesetHeight / m_tileSize));

  bool yBool{false};
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0, 0});
  ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.f, 0.f, 0.f, 0.f));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.f, 0.f, 0.f, 0.f));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.f, 0.f, 0.f, 0.f));
  for (int y = 0; y < tilesetHeight / m_tileSize; ++y) {
    for (int x = 0; x < m_gridCols; ++x) {
      if (x == 0) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 8.f);
      }
      ImVec2 uv0 = ImVec2(x * uvTileSize.x, y * uvTileSize.y);             // Top-left UV
      ImVec2 uv1 = ImVec2((x + 1) * uvTileSize.x, (y + 1) * uvTileSize.y); // Bottom-right UV
      ImVec2 tileRect = ImVec2(m_tileSize, m_tileSize) * m_scale;

      ImGui::SetCursorPosX(ImGui::GetCursorPosX() - 8.f);
      ImVec2 cursorPos = ImGui::GetCursorPos();
      ImGui::PushID(std::format("##orpg_database_tileset_a4_{} ", y * m_gridCols + x).c_str());
      ImGui::Image(m_image->texture(), tileRect, uv0, uv1);
      ImGui::PopID();
      ImGui::SetCursorPos(cursorPos);
      ImGui::PushID(std::format("##orpg_database_tileset_{}_a4_flag_{}", 4, y * m_gridCols + x).c_str());
      drawTileMarker(m_flagSelection, ImVec2{static_cast<float>(xTile), static_cast<float>(yTile)}, tileIndex);
      ImGui::PopID();
      ImGui::SameLine();
      x += 1;
      tileIndex++;
      xTile++;
    }
    xTile = 0;
    yTile++;
    ImGui::NewLine(); // Move to the next row
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 4.f);
    if (yBool) {
      yBool = false;
    } else {
      yBool = true;
      y += 3;
    }
  }
  ImGui::PopStyleColor(3);
  ImGui::PopStyleVar(2);
  m_image.reset();
}
void DBTilesetsTab::drawA5() {
  if (m_selectedTileset->tilesetName(4) == "")
    return;

  m_image.emplace(m_selectedTileset->tilesetNames().at(4), ImagePicker::PickerMode::Tileset, false);
  int xTile{0};
  int yTile{16};
  const int tilesetWidth = m_image->imageWidth();
  const int tilesetHeight = m_image->imageHeight();
  int tileIndex{TileHelper::TILE_ID_A5};
  if (m_updateCheckerboard) {
    // checkerBoardHeight += 18;
  }
  ImVec2 uvTileSize = ImVec2(1.0f / (tilesetWidth / m_tileSize), 1.0f / (tilesetHeight / m_tileSize));

  for (int y = 0; y < tilesetHeight / m_tileSize; ++y) {
    for (int x = 0; x < m_gridCols / 2; ++x) {
      if (x == 0) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 8.f);
      }
      ImVec2 uv0 = ImVec2(x * uvTileSize.x, y * uvTileSize.y);             // Top-left UV
      ImVec2 uv1 = ImVec2((x + 1) * uvTileSize.x, (y + 1) * uvTileSize.y); // Bottom-right UV
      ImVec2 tileRect = ImVec2(m_tileSize, m_tileSize) * m_scale;

      ImGui::PushID(std::format("##orpg_database_tileset_a5_{} ", y * m_gridCols + x).c_str());

      ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
      ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0, 0});

      ImGui::SetCursorPosX(ImGui::GetCursorPosX() - 8.f);

      ImVec2 cursorPos = ImGui::GetCursorPos();
      ImGui::Image(m_image->texture(), tileRect, uv0, uv1);
      ImGui::PopID();
      ImGui::SetCursorPos(cursorPos);
      ImGui::PushID(std::format("##orpg_database_tileset_{}_a5_flag_{}", 5, y * m_gridCols + x).c_str());
      ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.f, 0.f, 0.f, 0.f));
      ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.f, 0.f, 0.f, 0.f));
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.f, 0.f, 0.f, 0.f));
      drawTileMarker(m_flagSelection, ImVec2{static_cast<float>(xTile), static_cast<float>(yTile)}, tileIndex);

      ImGui::PopStyleColor(3);
      ImGui::PopStyleVar(2);
      ImGui::PopID();
      ImGui::SameLine();
      tileIndex++;
      xTile++;
    }
    xTile = 0;
    yTile++;
    ImGui::NewLine(); // Move to the next row
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 4.f);
  }
  m_image.reset();
}
void DBTilesetsTab::drawTileset(int type) {

  if (m_selectedTileset->tilesetName(type) == "")
    return;

  m_image.emplace(m_selectedTileset->tilesetNames().at(type), ImagePicker::PickerMode::Tileset, false);
  m_tileMarker.emplace(TileFlags::None, 1, 256, 320);
  const int tilesetWidth = m_image->imageWidth();
  const int tilesetHeight = m_image->imageHeight();
  ImVec2 uvTileSize = ImVec2(1.0f / (tilesetWidth / m_tileSize), 1.0f / (tilesetHeight / m_tileSize));
  m_checkerBoardHeight = 32;
  int tileIndex{0};
  if (type > 5) {
    tileIndex += (256 * (type - 5));
  }
  for (int y = 0; y < tilesetHeight / m_tileSize; ++y) {
    for (int x = 0; x < m_gridCols / 2; ++x) {
      if (x == 0) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 8.f);
      }
      ImVec2 uv0 = ImVec2(x * uvTileSize.x, y * uvTileSize.y);             // Top-left UV
      ImVec2 uv1 = ImVec2((x + 1) * uvTileSize.x, (y + 1) * uvTileSize.y); // Bottom-right UV
      ImVec2 tileRect = ImVec2(m_tileSize, m_tileSize) * m_scale;

      ImGui::PushID(std::format("##orpg_database_tileset_{}_t_{} ", type, y * m_gridCols + x).c_str());

      ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
      ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0, 0});
      ImGui::SetCursorPosX(ImGui::GetCursorPosX() - 8.f);
      ImVec2 cursorPos = ImGui::GetCursorPos();
      ImGui::Image(m_image->texture(), tileRect, uv0, uv1);
      ImGui::PopID();
      ImGui::SetCursorPos(cursorPos);
      ImGui::PushID(std::format("##orpg_database_tileset_{}_flag_{}", type, y * m_gridCols + x).c_str());
      ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.f, 0.f, 0.f, 0.f));
      ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.f, 0.f, 0.f, 0.f));
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.f, 0.f, 0.f, 0.f));
      drawTileMarker(m_flagSelection, ImVec2{static_cast<float>(x), static_cast<float>(y)}, tileIndex);
      ImGui::PopID();
      ImGui::PopStyleColor(3);
      ImGui::PopStyleVar(2);
      ImGui::SameLine();
      tileIndex++;
    }
    ImGui::NewLine(); // Move to the next row
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 4.f);
  }
  auto win = ImGui::GetCurrentWindow();

  // Second group
  for (int y = 0; y < tilesetHeight / m_tileSize; ++y) {
    for (int x = 0; x < m_gridCols / 2; ++x) {
      if (x == 0) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 8.f);
      }
      ImVec2 uv0 = ImVec2((x + 8) * uvTileSize.x, y * uvTileSize.y);       // Top-left UV
      ImVec2 uv1 = ImVec2((x + 9) * uvTileSize.x, (y + 1) * uvTileSize.y); // Bottom-right UV
      ImVec2 tileRect = ImVec2(m_tileSize, m_tileSize) * m_scale;

      ImGui::PushID(std::format("##orpg_database_tileset_{}_t2_{} ", type, y * m_gridCols + x).c_str());

      ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
      ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0, 0});
      ImGui::SetCursorPosX(ImGui::GetCursorPosX() - 8.f);
      ImVec2 cursorPos = ImGui::GetCursorPos();
      ImGui::Image(m_image->texture(), tileRect, uv0, uv1);
      ImGui::PopID();
      ImGui::SetCursorPos(cursorPos);
      ImGui::PushID(std::format("##orpg_database_tileset_{}_flag2_{} ", type, y * m_gridCols + x).c_str());
      ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.f, 0.f, 0.f, 0.f));
      ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.f, 0.f, 0.f, 0.f));
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.f, 0.f, 0.f, 0.f));
      drawTileMarker(m_flagSelection, ImVec2{static_cast<float>(x), static_cast<float>(y)}, tileIndex);
      ImGui::PopID();
      ImGui::PopStyleColor(3);
      ImGui::PopStyleVar(2);
      ImGui::SameLine();
      tileIndex++;
    }
    ImGui::NewLine(); // Move to the next row
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 4.f);
  }
  m_image.reset();
}
void DBTilesetsTab::drawTileMarker(int flagType, ImVec2 tilePos, int tileIndex) {
  // Tile Rect Size
  ImVec2 tileRect{48, 48};

  // Tile Palette Data
  std::vector<std::array<int, 4>> tileData;
  tileData.emplace_back(TilePalette::paletteTiles(static_cast<int>(tilePos.x), static_cast<int>(tilePos.y), m_selectedTileTab, m_selectedTileset->tilesetNames(), m_selectedTileset->mode(), true));

  if (flagType == 0) {
    // Passage

    if (m_selectedTileTab == 0) {
      // A1 - A5

      bool isPassable = true;
      bool isHigherTile = false;
      int index = -1;

      if (TileHelper::isTileA5(tileIndex)) {
        index = 0;
        isPassable = TileHelper::isTilePassable(m_selectedTileset->flag(tileIndex));
        isHigherTile = TileHelper::hasHigherTile(m_selectedTileset->flag(tileIndex));
      } else if (tileIndex < TileHelper::TILE_ID_A1 + 4) {
        index = 1;
        isPassable = TileHelper::isTilePassable(m_selectedTileset->flag(tileData.at(0).at(index)));
        isHigherTile = TileHelper::hasHigherTile(m_selectedTileset->flag(tileData.at(0).at(index)));
      } else {
        index = getTileId(tileData);

        if (index == -1) {
          isPassable = true;
          isHigherTile = false;
        } else {
          int flag = m_selectedTileset->flag(tileData.at(0).at(index));
          isPassable = TileHelper::isTilePassable(flag);
          isHigherTile = TileHelper::hasHigherTile(flag);
        }
      }

      if (isHigherTile) {
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
          toggleSelection(tileData.at(0).at(index), tileIndex, true);
        }
        ImVec4 tint = ImGui::IsItemHovered() ? kHoveredTint : kDefaultTint;
        if (ImGui::ImageButton("##orpg_database_tilesets_tileset_button_higherTile", m_tileMarker->texture(), tileRect, m_tileMarker->uv0(8), m_tileMarker->uv1(8), ImVec4(0.0f, 0.0f, 0.0f, 0.0f),
                               tint)) {
          toggleSelection(tileData.at(0).at(index), tileIndex, false);
        }
      } else {
        if (isPassable) {
          // Passable
          if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
            toggleSelection(tileData.at(0).at(index), tileIndex, true);
          }
          ImVec4 tint = ImGui::IsItemHovered() ? kHoveredTint : kDefaultTint;
          if (ImGui::ImageButton("##orpg_database_tilesets_tileset_button_passable", m_tileMarker->texture(), tileRect, m_tileMarker->uv0(0), m_tileMarker->uv1(0), ImVec4(0.0f, 0.0f, 0.0f, 0.0f),
                                 tint)) {
            toggleSelection(tileData.at(0).at(index), tileIndex, false);
          }
        } else {
          // Impassable
          if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
            toggleSelection(tileData.at(0).at(index), tileIndex, true);
          }
          ImVec4 tint = ImGui::IsItemHovered() ? kHoveredTint : kDefaultTint;
          if (ImGui::ImageButton("##orpg_database_tilesets_tileset_button_impassable", m_tileMarker->texture(), tileRect, m_tileMarker->uv0(1), m_tileMarker->uv1(1), ImVec4(0.0f, 0.0f, 0.0f, 0.0f),
                                 tint)) {
            toggleSelection(tileData.at(0).at(index), tileIndex, false);
          }
        }
      }
    } else {
      // B - E tilesets
      bool isPassable = TileHelper::isTilePassable(m_selectedTileset->flag(tileIndex));
      bool hasHigherTile = TileHelper::hasHigherTile(m_selectedTileset->flag(tileIndex));

      if (tileIndex > m_selectedTileset->flags().size()) {
        return;
      }
      if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
        toggleTileState(tileIndex, true);
      }
      ImVec4 tint = ImGui::IsItemHovered() ? kHoveredTint : kDefaultTint;
      if (ImGui::ImageButton("##orpg_database_tilesets_tileset_button", m_tileMarker->texture(), tileRect, m_tileMarker->uv0(hasHigherTile ? 8 : (isPassable ? 0 : 1)),
                             m_tileMarker->uv1(hasHigherTile ? 8 : (isPassable ? 0 : 1)), ImVec4(0.0f, 0.0f, 0.0f, 0.0f), tint)) {
        toggleTileState(tileIndex, false);
      }
    }
  } else if (flagType == 1) {
    // Passage (4-dir)
    if (TileHelper::isTileA3(tileIndex) || TileHelper::isTileA4(tileIndex)) {
      tileIndex = tileData.at(0).at(getTileId(tileData)); // Obtains the tileId position for autotiles by iterating through tileData with getTileId()
    }
    // Texture and grid details
    const int iconSize = 16; // Size of each icon in pixels

    // Grid configuration
    const int gridCols = 3;                    // Number of columns
    const int gridRows = 3;                    // Number of rows
    const ImVec2 iconSpacing = ImVec2(14, 14); // Spacing between icons

    ImVec2 startPos = ImGui::GetCursorScreenPos();
    startPos.x += 3.f;
    startPos.y += 3.f;
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    ImVec2 quadrantSize = ImVec2(16, 16); // tileRect quadrant sizes

    // Loop through rows and columns
    for (int y = 0; y < gridRows; y++) {
      for (int x = 0; x < gridCols; x++) {
        bool isDot = y == 1 && x == 1;
        bool isUpArrow = y == 0 && x == 1;
        bool isDownArrow = y == 2 && x == 1;
        bool isLeftArrow = y == 1 && x == 0;
        bool isRightArrow = y == 1 && x == 2;

        ImVec2 minPos = startPos + ImVec2(x * iconSpacing.x, y * iconSpacing.y);
        ImVec2 maxPos = minPos + ImVec2(iconSize, iconSize);
        ImVec2 quadrantMin = startPos + ImVec2(x * quadrantSize.x, y * quadrantSize.y);
        ImVec2 quadrantMax = quadrantMin + quadrantSize;

        ImVec4 tintColor = kDefaultTint;

        if (isDot) {
          quadrantMin.x += 5.f;
          quadrantMin.y += 5.f;
          quadrantMax.x -= 5.f;
          quadrantMax.y -= 5.f;
        }

        if (TileHelper::isTileA1(tileIndex) || TileHelper::isTileA2(tileIndex)) {
          if (ImGui::ImageButton("##orpg_database_tilesets_tileset_button", m_tileMarker->texture(), tileRect, m_tileMarker->uv0(-1), m_tileMarker->uv1(-1), ImVec4(0.0f, 0.0f, 0.0f, 0.0f),
                                 ImVec4{1.f, 1.f, 1.f, 0.f})) {}
          return; // A1 and A2 does not have any 4-dir flags
        }

        if (ImGui::IsWindowFocused() || ImGui::IsWindowHovered()) {
          if (ImGui::IsMouseHoveringRect(quadrantMin, quadrantMax)) {
            tintColor.w = kHoveredTint.w; // Reduce alpha for transparency

            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
              toggleTileState(tileIndex, false,
                              isUpArrow      ? TileFlags::PassageNorth
                              : isDownArrow  ? TileFlags::PassageSouth
                              : isLeftArrow  ? TileFlags::PassageWest
                              : isRightArrow ? TileFlags::PassageEast
                                             : TileFlags::None);
            } else if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
              toggleTileState(tileIndex, true,
                              isUpArrow      ? TileFlags::PassageNorth
                              : isDownArrow  ? TileFlags::PassageSouth
                              : isLeftArrow  ? TileFlags::PassageWest
                              : isRightArrow ? TileFlags::PassageEast
                                             : TileFlags::None);
            }
          }
        }

        if (isDot) {
          // Dot
          drawList->AddImage(m_tileMarker->texture(), minPos, maxPos, m_tileMarker->uv0(3), m_tileMarker->uv1(3), ImGui::ColorConvertFloat4ToU32(tintColor));
        }
        if (isUpArrow) {
          // Up Arrow
          if (TileHelper::isNorthPassage(m_selectedTileset->flag(tileIndex))) {
            drawList->AddImage(m_tileMarker->texture(), minPos, maxPos, m_tileMarker->uv0(7), m_tileMarker->uv1(7), ImGui::ColorConvertFloat4ToU32(tintColor));
          } else {
            drawList->AddImage(m_tileMarker->texture(), minPos, maxPos, m_tileMarker->uv0(3), m_tileMarker->uv1(3), ImGui::ColorConvertFloat4ToU32(tintColor));
          }
        }
        if (isLeftArrow) {
          // Left arrow
          if (TileHelper::isWestPassage(m_selectedTileset->flag(tileIndex))) {
            drawList->AddImage(m_tileMarker->texture(), minPos, maxPos, m_tileMarker->uv0(5), m_tileMarker->uv1(5), ImGui::ColorConvertFloat4ToU32(tintColor));
          } else {
            drawList->AddImage(m_tileMarker->texture(), minPos, maxPos, m_tileMarker->uv0(3), m_tileMarker->uv1(3), ImGui::ColorConvertFloat4ToU32(tintColor));
          }
        }
        if (isRightArrow) {
          // Right arrow
          if (TileHelper::isEastPassage(m_selectedTileset->flag(tileIndex))) {
            drawList->AddImage(m_tileMarker->texture(), minPos, maxPos, m_tileMarker->uv0(6), m_tileMarker->uv1(6), ImGui::ColorConvertFloat4ToU32(tintColor));
          } else {
            drawList->AddImage(m_tileMarker->texture(), minPos, maxPos, m_tileMarker->uv0(3), m_tileMarker->uv1(3), ImGui::ColorConvertFloat4ToU32(tintColor));
          }
        }
        if (isDownArrow) {
          // Down arrow
          if (TileHelper::isSouthPassage(m_selectedTileset->flag(tileIndex))) {
            drawList->AddImage(m_tileMarker->texture(), minPos, maxPos, m_tileMarker->uv0(4), m_tileMarker->uv1(4), ImGui::ColorConvertFloat4ToU32(tintColor));
          } else {
            drawList->AddImage(m_tileMarker->texture(), minPos, maxPos, m_tileMarker->uv0(3), m_tileMarker->uv1(3), ImGui::ColorConvertFloat4ToU32(tintColor));
          }
        }
      }
    }
  } else if (flagType == 2) {
    // Ladder
    if (TileHelper::isAutoTile(tileIndex)) {
      tileIndex = tileData.at(0).at(getTileId(tileData)); // Obtains the tileId position for autotiles by iterating through tileData with getTileId()
    }

    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
      toggleTileState(tileIndex, true);
    }
    ImVec4 tint = ImGui::IsItemHovered() ? kHoveredTint : kDefaultTint;
    if (ImGui::ImageButton("##orpg_database_tilesets_tileset_button", m_tileMarker->texture(), tileRect, m_tileMarker->uv0(TileHelper::isLadder(m_selectedTileset->flag(tileIndex)) ? 2 : 3),
                           m_tileMarker->uv1(TileHelper::isLadder(m_selectedTileset->flag(tileIndex)) ? 2 : 3), ImVec4(0.0f, 0.0f, 0.0f, 0.0f), tint)) {

      toggleTileState(tileIndex, false);
    }
  } else if (flagType == 3) {
    // Bush
    if (TileHelper::isAutoTile(tileIndex)) {
      tileIndex = tileData.at(0).at(getTileId(tileData)); // Obtains the tileId position for autotiles by iterating through tileData with getTileId()
    }

    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
      toggleTileState(tileIndex, true);
    }
    ImVec4 tint = ImGui::IsItemHovered() ? kHoveredTint : kDefaultTint;
    if (ImGui::ImageButton("##orpg_database_tilesets_tileset_button", m_tileMarker->texture(), tileRect, m_tileMarker->uv0(TileHelper::isBush(m_selectedTileset->flag(tileIndex)) ? 9 : 3),
                           m_tileMarker->uv1(TileHelper::isBush(m_selectedTileset->flag(tileIndex)) ? 9 : 3), ImVec4(0.0f, 0.0f, 0.0f, 0.0f), tint)) {

      toggleTileState(tileIndex, false);
    }
  } else if (flagType == 4) {
    // Counter
    if (TileHelper::isAutoTile(tileIndex)) {
      tileIndex = tileData.at(0).at(getTileId(tileData)); // Obtains the tileId position for autotiles by iterating through tileData with getTileId()
    }

    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
      toggleTileState(tileIndex, true);
    }
    ImVec4 tint = ImGui::IsItemHovered() ? kHoveredTint : kDefaultTint;
    if (ImGui::ImageButton("##orpg_database_tilesets_tileset_button", m_tileMarker->texture(), tileRect, m_tileMarker->uv0(TileHelper::isCounter(m_selectedTileset->flag(tileIndex)) ? 10 : 3),
                           m_tileMarker->uv1(TileHelper::isCounter(m_selectedTileset->flag(tileIndex)) ? 10 : 3), ImVec4(0.0f, 0.0f, 0.0f, 0.0f), tint)) {

      toggleTileState(tileIndex, false);
    }
  } else if (flagType == 5) {
    // Damage Floor
    if (TileHelper::isAutoTile(tileIndex)) {
      tileIndex = tileData.at(0).at(getTileId(tileData)); // Obtains the tileId position for autotiles by iterating through tileData with getTileId()
    }
    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
      toggleTileState(tileIndex, true);
    }
    ImVec4 tint = ImGui::IsItemHovered() ? kHoveredTint : kDefaultTint;
    if (ImGui::ImageButton("##orpg_database_tilesets_tileset_button", m_tileMarker->texture(), tileRect, m_tileMarker->uv0(TileHelper::isDamageFloor(m_selectedTileset->flag(tileIndex)) ? 11 : 3),
                           m_tileMarker->uv1(TileHelper::isDamageFloor(m_selectedTileset->flag(tileIndex)) ? 11 : 3), ImVec4(0.0f, 0.0f, 0.0f, 0.0f), tint)) {

      toggleTileState(tileIndex, false);
    }
  } else if (flagType == 6) {
    // Terrain Tag
    if (TileHelper::isAutoTile(tileIndex)) {
      tileIndex = tileData.at(0).at(getTileId(tileData)); // Obtains the tileId position for autotiles by iterating through tileData with getTileId()
    }

    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
      toggleTileState(tileIndex, true);
    }
    ImVec4 tint = ImGui::IsItemHovered() ? kHoveredTint : kDefaultTint;
    if (ImGui::ImageButton("##orpg_database_tilesets_tileset_button", m_tileMarker->texture(), tileRect,
                           m_tileMarker->uv0(TileHelper::isTerrainTag(m_selectedTileset->flag(tileIndex)) ? TileHelper::getTerrainTag(m_selectedTileset->flag(tileIndex)) + 12 : 12),
                           m_tileMarker->uv1(TileHelper::isTerrainTag(m_selectedTileset->flag(tileIndex)) ? TileHelper::getTerrainTag(m_selectedTileset->flag(tileIndex)) + 12 : 12),
                           ImVec4(0.0f, 0.0f, 0.0f, 0.0f), tint)) {

      toggleTileState(tileIndex, false);
    }
  }
}
void DBTilesetsTab::toggleTileState(int tileIndex, bool reverse, TileFlags subTileFlag) {

  if (tileIndex >= TileHelper::TILE_ID_MAX) {
    return;
  }
  if (tileIndex < 1) {
    return;
  }

  int currentFlags = m_selectedTileset->flag(tileIndex);
  APP_INFO("==============================");
  APP_INFO(std::format("Current Flag: {}", tileIndex));

  if (m_flagSelection == 0) {
    // Passage
    // Determine the current state
    bool hasHigherTile = TileHelper::hasHigherTile(currentFlags);
    bool isPassable = TileHelper::isTilePassable(currentFlags) && (hasHigherTile == false);
    bool isImpassable = TileHelper::isTilePassable(currentFlags) == false && hasHigherTile == false;

    APP_INFO(std::format("hasHigherTile: {}", hasHigherTile));
    APP_INFO(std::format("isPassable: {}", isPassable));
    APP_INFO(std::format("isImpassable: {}", isImpassable));

    if (reverse) {
      if (isPassable) {
        // Transition to Higher Tile
        if (TileHelper::isAutoTile(tileIndex) == false && TileHelper::isTileA5(tileIndex) == false) { // Temporary higher tile condition
          APP_INFO(std::format("Tile: {}, Flag: {}", tileIndex, "(Reverse) Passable => Higher Tile"));

          m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::Impassable), false);
          m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::PassageHigherTile), true);
        } else {
          APP_INFO(std::format("Tile: {}, Flag: {}", tileIndex, "(Reverse) Passable => Impassable"));
          m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::Impassable), true);
        }
      } else if (isImpassable) {
        // Transition to Passable
        if (TileHelper::isAutoTile(tileIndex) == false && TileHelper::isTileA5(tileIndex) == false) { // Temporary higher tile condition
          APP_INFO(std::format("Tile: {}, Flag: {}", tileIndex, "(Reverse) Impassable => Passable"));
          m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::Impassable), false);
          // m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::PassageHigherTile), false);
        } else {
          APP_INFO(std::format("Tile: {}, Flag: {}", tileIndex, "(Reverse) Impassable => Passable"));
          m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::Impassable), false);
        }
      } else if (hasHigherTile) {
        // Transition to Impassable
        APP_INFO(std::format("Tile: {}, Flag: {}", tileIndex, "(Reverse) HigherTile => Impassable"));
        m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::Impassable), true);
        m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::PassageHigherTile), false);
      }
    } else {
      if (isPassable) {
        // Transition to Impassable
        APP_INFO(std::format("Tile: {}, Flag: {}", tileIndex, "Passable => Impassable"));
        m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::Impassable), true);
      } else if (isImpassable) {
        // Transition to Higher Tile
        APP_INFO(std::format("Tile: {}, Flag: {}", tileIndex, "Impassable => Passable"));
        m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::Impassable), false);
        if (TileHelper::isAutoTile(tileIndex) == false && TileHelper::isTileA5(tileIndex) == false) { // Temporary higher tile condition
          APP_INFO(std::format("Tile: {}, Flag: {}", tileIndex, "Impassable => Higher Tile"));
          m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::PassageHigherTile), true);
        }
      } else if (hasHigherTile) {
        // Transition to Passable
        m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::Impassable), false);
        m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::PassageHigherTile), false);
        APP_INFO(std::format("Tile: {}, Flag: {}", tileIndex, "HigherTile => Passable"));
      }
    }
  } else if (m_flagSelection == 1) {
    // Passage (4-dir)
    if (subTileFlag == TileFlags::PassageNorth || subTileFlag == TileFlags::PassageSouth || subTileFlag == TileFlags::PassageWest || subTileFlag == TileFlags::PassageEast) {

      if (static_cast<int>(subTileFlag) & m_selectedTileset->flag(tileIndex)) {

        m_selectedTileset->setFlag(tileIndex, static_cast<int>(subTileFlag), false);
      } else {
        m_selectedTileset->setFlag(tileIndex, static_cast<int>(subTileFlag), true);
      }
    } else {
      // Dot behavior
      if (TileHelper::isNorthPassage(m_selectedTileset->flag(tileIndex)) || TileHelper::isSouthPassage(m_selectedTileset->flag(tileIndex)) ||
          TileHelper::isWestPassage(m_selectedTileset->flag(tileIndex)) || TileHelper::isEastPassage(m_selectedTileset->flag(tileIndex))) {

        m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::PassageNorth), true);
        m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::PassageSouth), true);
        m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::PassageWest), true);
        m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::PassageEast), true);
      } else {
        m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::PassageNorth), false);
        m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::PassageSouth), false);
        m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::PassageWest), false);
        m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::PassageEast), false);
      }
    }
  } else if (m_flagSelection == 2) {
    // Ladder
    if (TileHelper::isLadder(m_selectedTileset->flag(tileIndex))) {

      m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::Ladder), false);
    } else {
      m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::Ladder), true);
    }
  } else if (m_flagSelection == 3) {
    // Bush
    if (TileHelper::isBush(m_selectedTileset->flag(tileIndex))) {

      m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::Bush), false);
    } else {
      m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::Bush), true);
    }
  } else if (m_flagSelection == 4) {
    // Counter
    if (TileHelper::isCounter(m_selectedTileset->flag(tileIndex))) {

      m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::Counter), false);
    } else {
      m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::Counter), true);
    }
  } else if (m_flagSelection == 5) {
    // Damage Floor
    if (TileHelper::isDamageFloor(m_selectedTileset->flag(tileIndex))) {

      m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::Damage), false);
    } else {
      m_selectedTileset->setFlag(tileIndex, static_cast<int>(TileFlags::Damage), true);
    }
  } else if (m_flagSelection == 6) {
    // Terrain Tag
    int tag = TileHelper::getTerrainTag(m_selectedTileset->flag(tileIndex));
    if (reverse) {
      tag--;
      if (tag < 0) {
        tag = 7;
      }
    } else {
      tag++;
      if (tag > 7) {
        tag = 0;
      }
    }
    m_selectedTileset->setTerrainTag(tileIndex, std::clamp(tag, 0, 7));
  }
}
void DBTilesetsTab::toggleSelection(int flagIndex, int tileIndex, bool reverse) {
  if (flagIndex < 1 && TileHelper::isTileA5(tileIndex) == false) {
    return;
  }
  if (tileIndex < TileHelper::TILE_ID_A1 + 4 && tileIndex > TileHelper::TILE_ID_A1) {
    // First three tiles
    toggleTileState(flagIndex, reverse);
  } else if (TileHelper::isTileA5(tileIndex)) {
    toggleTileState(tileIndex, reverse);
  } else {
    toggleTileState(flagIndex, reverse);
  }
}
int DBTilesetsTab::getTileId(const std::vector<std::array<int, 4>>& tileData) {
  for (int i = 3; i >= 0; --i) {
    if (tileData.at(0).at(i) > 0) {
      return i;
    }
  }
  return 0;
}

std::optional<UndoRecord> DBTilesetsTab::undoRecord() const {
  if (!m_selectedTileset) {
    return std::nullopt;
  }
  const int id = m_selectedTileset->id();
  return UndoRecord::make<Tileset>(std::format("tileset:{}", id), trFormat("Tileset {:04}", id), [id] { return Database::instance()->tilesets->tileset(id); });
}
