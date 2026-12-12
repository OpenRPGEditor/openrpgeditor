#include "Editor/Database/DBTilesetsTab.hpp"
#include "Database/Tilesets.hpp"
#include "Editor/App/Application.hpp"

#include "Database/TileHelper.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Database/DBWidgets.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "Editor/Map/Tilemap/TilePalette.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include <misc/cpp/imgui_stdlib.h>
#include "orei18n.hpp"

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
    if (ImGui::BeginChild("##orpg_tilesets_editor_tilesets_tileset_properties", {0, 0}, 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse) && m_selectedTileset) {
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
  m_palette.setTileSize(ITileView::projectTileSize(), ITileView::projectTileSize());
  // The palette is painted from the tileset's sheets like the map editor's, and the flags are drawn over its tiles
  if (m_paletteNames != m_selectedTileset->tilesetNames() || m_paletteMode != m_selectedTileset->mode()) {
    m_paletteNames = m_selectedTileset->tilesetNames();
    m_paletteMode = m_selectedTileset->mode();
    m_palette.setMode(m_paletteMode);
    m_palette.setTilesetNames(m_paletteNames);
  }
  while (m_selectedTileTab > 0 && !m_palette.isPageValid(m_selectedTileTab)) {
    --m_selectedTileTab;
  }
  m_palette.setPageIndex(m_selectedTileTab);
  m_palette.paintTiles();
  if (!m_tileMarker) {
    m_tileMarker.emplace(TileFlags::None, 1, 256, 320);
  }

  const ImVec2 imageSize = static_cast<ImVec2>(m_palette.imageSize());
  const ImGuiStyle& style = ImGui::GetStyle();
  const float width = imageSize.x + style.ScrollbarSize + style.WindowPadding.x * 2;
  ImGui::BeginGroup();
  if (ImGui::BeginChild("##orpg_database_tilesets_viewer", {width, -ImGui::GetFrameHeightWithSpacing()}, ImGuiChildFlags_FrameStyle, ImGuiWindowFlags_AlwaysVerticalScrollbar)) {
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    if (m_palette.isPageValid(m_selectedTileTab)) {
      ImGui::Image(static_cast<ImTextureID>(m_palette), imageSize);
      const bool hovered = ImGui::IsItemHovered();
      const float cellSize = imageSize.x / TilePalette::kMaxColumns;
      ImDrawList* drawList = ImGui::GetWindowDrawList();

      // Only the rows that can be seen
      const int firstRow = std::max(0, static_cast<int>((ImGui::GetScrollY()) / cellSize));
      const int lastRow = std::min(m_palette.maxRows(), static_cast<int>((ImGui::GetScrollY() + ImGui::GetWindowHeight()) / cellSize) + 1);
      for (int y = firstRow; y < lastRow; ++y) {
        for (int x = 0; x < TilePalette::kMaxColumns; ++x) {
          const int tileId = paletteTileId(x, y);
          if (tileId < 0) {
            continue;
          }
          const ImVec2 cellMin = origin + ImVec2{static_cast<float>(x), static_cast<float>(y)} * cellSize;
          const bool cellHovered = hovered && ImGui::IsMouseHoveringRect(cellMin, cellMin + ImVec2{cellSize, cellSize});
          drawFlagMarker(drawList, cellMin, cellSize, tileId, cellHovered);
          if (!cellHovered) {
            continue;
          }
          drawList->AddRect(cellMin, cellMin + ImVec2{cellSize, cellSize}, IM_COL32_WHITE, 0.f, 0, ImGui::GetDPIScaledValue(1.5f));
          // Left click goes forward through the flag's states and right click goes back. For the four direction
          // passage the edge clicked is the direction changed, and the middle changes them all.
          const bool left = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
          if (left || ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
            const ImVec2 relative = (ImGui::GetMousePos() - cellMin) / cellSize;
            TileFlags direction = TileFlags::None;
            if (relative.x > 1.f / 3 && relative.x < 2.f / 3) {
              direction = relative.y < 1.f / 3 ? TileFlags::PassageNorth : relative.y > 2.f / 3 ? TileFlags::PassageSouth : TileFlags::None;
            } else if (relative.y > 1.f / 3 && relative.y < 2.f / 3) {
              direction = relative.x < 1.f / 3 ? TileFlags::PassageWest : TileFlags::PassageEast;
            }
            applyFlag(tileId, !left, direction);
          }
        }
      }
    }
  }
  ImGui::EndChild();

  // A tab for each sheet that's set: A, then B to E
  {
    ImGui::HBoxLayout tabs("##orpg_database_tilesets_selection_tabs", {width, 0});
    for (int tab = 0; tab < 5; ++tab) {
      if (!m_palette.isPageValid(tab)) {
        continue;
      }
      tabs.addWidget();
      const bool selected = m_selectedTileTab == tab;
      if (selected) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
      }
      const char label[] = {static_cast<char>('A' + tab), '\0'};
      if (ImGui::Button(std::format("{}##orpg_tileset_viewer_tab_{}", label, tab).c_str(), {ImGui::GetFrameHeight() * 1.5f, 0})) {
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

int DBTilesetsTab::paletteTileId(const int x, const int y) const {
  // The tile shown in the cell is the last one the palette layers there
  const auto tiles = TilePalette::paletteTiles(x, y, m_selectedTileTab, m_paletteNames, m_paletteMode, false);
  for (int i = static_cast<int>(tiles.size()) - 1; i >= 0; --i) {
    if (tiles[i] > 0) {
      return tiles[i];
    }
  }
  return -1;
}

int DBTilesetsTab::flagTileId(const int tileId) {
  // An autotile's shapes share the flags of its first shape
  return TileHelper::isAutoTile(tileId) ? TileHelper::TILE_ID_A1 + TileHelper::getAutoTileKind(tileId) * 48 : tileId;
}

void DBTilesetsTab::applyFlag(const int tileId, const bool reverse, const TileFlags direction) {
  // A1 and A2 tiles don't have directional passage
  if (m_flagSelection == 1 && (TileHelper::isTileA1(tileId) || TileHelper::isTileA2(tileId))) {
    return;
  }
  const int base = flagTileId(tileId);
  toggleTileState(base, reverse, direction);
  if (!TileHelper::isAutoTile(tileId)) {
    return;
  }

  // Every shape of the autotile gets the flags its first shape now has, in one change
  auto flags = m_selectedTileset->flags();
  if (flags.size() < static_cast<size_t>(base + 48)) {
    flags.resize(base + 48);
  }
  for (int id = base + 1; id < base + 48; ++id) {
    flags[id] = flags[base];
  }
  m_selectedTileset->setFlags(flags);
}

void DBTilesetsTab::drawFlagMarker(ImDrawList* drawList, const ImVec2& cellMin, const float cellSize, const int tileId, const bool hovered) {
  const int flag = m_selectedTileset->flag(flagTileId(tileId));
  const ImU32 tint = ImGui::GetColorU32(hovered ? kHoveredTint : kDefaultTint);
  // A marker filling the middle half of the cell, or a third of it at an offset for the directional markers
  const auto marker = [&](const int index, const ImVec2& offset = {}, const float size = 0.5f) {
    const ImVec2 markerSize{cellSize * size, cellSize * size};
    const ImVec2 min = cellMin + (ImVec2{cellSize, cellSize} - markerSize) * 0.5f + offset * cellSize;
    drawList->AddImage(m_tileMarker->texture(), min, min + markerSize, m_tileMarker->uv0(index), m_tileMarker->uv1(index), tint);
  };

  switch (m_flagSelection) {
  case 0: // Passage: a star is above characters, otherwise passable or not
    marker(TileHelper::hasHigherTile(flag) ? 8 : TileHelper::isTilePassable(flag) ? 0 : 1);
    break;
  case 1: { // Passage (4 dir): an arrow for each direction that can be passed
    if (TileHelper::isTileA1(tileId) || TileHelper::isTileA2(tileId)) {
      break;
    }
    constexpr float third = 1.f / 3;
    marker(3, {}, third);
    marker(TileHelper::isNorthPassage(flag) ? 7 : 3, {0, -third}, third);
    marker(TileHelper::isSouthPassage(flag) ? 4 : 3, {0, third}, third);
    marker(TileHelper::isWestPassage(flag) ? 5 : 3, {-third, 0}, third);
    marker(TileHelper::isEastPassage(flag) ? 6 : 3, {third, 0}, third);
    break;
  }
  case 2:
    marker(TileHelper::isLadder(flag) ? 2 : 3);
    break;
  case 3:
    marker(TileHelper::isBush(flag) ? 9 : 3);
    break;
  case 4:
    marker(TileHelper::isCounter(flag) ? 10 : 3);
    break;
  case 5:
    marker(TileHelper::isDamageFloor(flag) ? 11 : 3);
    break;
  case 6:
    marker(12 + std::clamp(TileHelper::getTerrainTag(flag), 0, 7));
    break;
  default:
    break;
  }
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
std::optional<UndoRecord> DBTilesetsTab::undoRecord() const {
  if (!m_selectedTileset) {
    return std::nullopt;
  }
  const int id = m_selectedTileset->id();
  return UndoRecord::make<Tileset>(std::format("tileset:{}", id), trFormat("Tileset {:04}", id), [id] { return Database::instance()->tilesets->tileset(id); });
}
