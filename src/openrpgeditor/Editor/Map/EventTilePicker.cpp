#include "Editor/Map/EventTilePicker.hpp"

#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include "Database/Database.hpp"
#include "orei18n.hpp"

#include "Database/MapInfos.hpp"
#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace {
// The size of a tile in the game, which the scale is relative to
// A tile in the game, in pixels: the project's tile size
float gameTileSize() { return static_cast<float>(ITileView::projectTileSize()); }
// The range of the scale, as the map editor's
constexpr float MinimumScale = 0.25f;
constexpr float MaximumScale = 4.f;

float toQuarterStep(const float scale) { return std::clamp(std::round(scale * 4.f) / 4.f, MinimumScale, MaximumScale); }
} // namespace

EventTilePicker::EventTilePicker(const int mapId, const bool showTree)
: IDialogController(trNOOP("Select Location"))
, m_currentMap(mapId)
, m_showTree(showTree) {

  for (const auto& mapInfo : Database::instance()->mapInfos->mapInfos()) {
    if (!mapInfo) {
      continue;
    }

    m_expandedState[mapInfo->id()] = mapInfo->expanded();
  }
}

const Map* EventTilePicker::currentMap() const {
  auto* info = Database::instance()->mapInfos->map(m_currentMap);
  return info && m_currentMap > 0 ? info->map(true) : nullptr;
}

float EventTilePicker::tileSize() const { return std::floor(ImGui::GetDPIScaledValue(gameTileSize() * m_scale)); }

std::tuple<bool, bool> EventTilePicker::draw() {
  if (!m_dialog.begin(tr(m_dialogId), m_open)) {
    return {!m_open, m_confirmed};
  }

  // The map fills what the dialog has room for. A child of height 0 would fill the rest of the dialog and push the
  // buttons out, so it has a height of its own until the layout has been measured.
  const float height = std::max(m_dialog.layout().addWidget(1.f), ImGui::GetFrameHeightWithSpacing() * 8);
  {
    ImGui::HBoxLayout contentLayout("##event_tile_picker_content_layout", {-1, 0}, 0.f);
    if (m_showTree) {
      if (ImGui::BeginChild("##event_tile_picker_map_tree", {ImGui::GetContentRegionAvail().x * .25f, height}, ImGuiChildFlags_ResizeX | ImGuiChildFlags_Borders, ImGuiWindowFlags_NoBackground)) {
        drawMapTreeRecursive(Database::instance()->mapInfos->root());
      }
      ImGui::EndChild();
    }
    drawMap({-FLT_MIN, height});
  }

  // The tile and the scale, to the left of the buttons like the MV editor's
  m_dialog.beginButtonBox();
  const Map* map = currentMap();
  ImGui::BeginDisabled(!map);
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(trNOOP("Scale:"));
  ImGui::SetNextItemWidth(ImGui::GetDPIScaledValue(120));
  if (float scale = m_scale; ImGui::SliderFloat("##event_tile_picker_scale", &scale, MinimumScale, MaximumScale, "%.02f")) {
    m_scale = toQuarterStep(scale);
    m_scrollToSelection = true;
  }
  ImGui::EndDisabled();
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(map ? std::format("{} ({}, {})", Database::instance()->mapNameOrId(m_currentMap), m_selectedTile.x(), m_selectedTile.y()).c_str() : trNOOP("Select a map"));

  m_dialog.setOkEnabled(map != nullptr);
  if (const auto button = m_dialog.end(); button == ModalDialog::Button::Ok) {
    m_confirmed = true;
    m_open = false;
  } else if (button == ModalDialog::Button::Cancel) {
    m_confirmed = false;
    m_open = false;
  }

  return {!m_open, m_confirmed};
}

void EventTilePicker::drawMap(const ImVec2& size) {
  const Map* map = currentMap();
  // With Ctrl held the mouse wheel zooms rather than scrolls
  const ImGuiWindowFlags scrollFlags = ImGui::GetIO().KeyCtrl ? ImGuiWindowFlags_NoScrollWithMouse : ImGuiWindowFlags_None;
  if (!ImGui::BeginChild("##event_tile_picker_map", size, ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoNav | scrollFlags)) {
    ImGui::EndChild();
    return;
  }
  if (!map) {
    ImGui::TextDisabled("%s", trNOOP("Select a map to choose a location on."));
    ImGui::EndChild();
    return;
  }

  // The tiles are rendered as the map editor's, and only redrawn when the map changes
  m_tilemap.setTileSize(ITileView::projectTileSize(), ITileView::projectTileSize());
  m_tilemap.setMap(map);
  m_tilemap.render();

  const ImVec2 origin = ImGui::GetCursorScreenPos();
  // Ctrl and the mouse wheel zoom as in the map editor, keeping the point under the mouse where it is. This is done
  // before the map is laid out, so it's laid out at the new scale and can be scrolled to.
  if (const float wheel = ImGui::GetIO().MouseWheel; wheel != 0.f && ImGui::GetIO().KeyCtrl && ImGui::IsWindowHovered()) {
    if (const float scale = toQuarterStep(m_scale + (wheel > 0.f ? 0.25f : -0.25f)); scale != m_scale) {
      const ImVec2 mouse = ImGui::GetMousePos();
      const ImVec2 inMap = (mouse - origin) * (scale / m_scale);
      // Where the mouse is in the view, the map's origin unscrolled
      const ImVec2 inView = mouse - origin - ImVec2{ImGui::GetScrollX(), ImGui::GetScrollY()};
      m_scale = scale;
      ImGui::SetScrollX(inMap.x - inView.x);
      ImGui::SetScrollY(inMap.y - inView.y);
    }
  }

  const float tile = tileSize();
  const ImVec2 mapSize{static_cast<float>(map->width()) * tile, static_cast<float>(map->height()) * tile};
  ImDrawList* drawList = ImGui::GetWindowDrawList();

  ImGui::InvisibleButton("##event_tile_picker_map_canvas", mapSize);
  const bool hovered = ImGui::IsItemHovered();
  const auto clampTile = [map](const Point& point) { return Point{std::clamp(point.x(), 0, map->width() - 1), std::clamp(point.y(), 0, map->height() - 1)}; };
  const Point hoveredTile = clampTile({static_cast<int>(std::floor((ImGui::GetMousePos().x - origin.x) / tile)), static_cast<int>(std::floor((ImGui::GetMousePos().y - origin.y) / tile))});

  // A click picks a tile, a double click picks it and closes the dialog, as in the MV editor
  if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
    m_selectedTile = hoveredTile;
  }
  if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
    m_selectedTile = hoveredTile;
    m_confirmed = true;
    m_open = false;
    ImGui::CloseCurrentPopup();
  }
  // The arrow keys move the selection while the map has focus
  if (ImGui::IsWindowFocused()) {
    Point moved = m_selectedTile;
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) {
      moved.xr() -= 1;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) {
      moved.xr() += 1;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) {
      moved.yr() -= 1;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
      moved.yr() += 1;
    }
    if (moved != m_selectedTile) {
      m_selectedTile = clampTile(moved);
      ImGui::ScrollToRect(ImGui::GetCurrentWindow(),
                          {origin + ImVec2{m_selectedTile.x() * tile, m_selectedTile.y() * tile}, origin + ImVec2{(m_selectedTile.x() + 1) * tile, (m_selectedTile.y() + 1) * tile}});
    }
  }
  m_selectedTile = clampTile(m_selectedTile);

  // Lower tiles, then the events, then the tiles drawn over them
  drawList->AddRectFilled(origin, origin + mapSize, IM_COL32(0, 0, 0, 255));
  drawList->AddImage(m_tilemap.lowerTiles().get(), origin, origin + mapSize);
  drawEvents(*map, drawList, origin, tile);
  drawList->AddImage(m_tilemap.upperTiles().get(), origin, origin + mapSize);

  const float thickness = ImGui::GetDPIScaledValue(1.f);
  if (hovered) {
    const ImVec2 min = origin + ImVec2{hoveredTile.x() * tile, hoveredTile.y() * tile};
    drawList->AddRect(min, min + ImVec2{tile, tile}, IM_COL32(255, 255, 255, 96), 0.f, 0, thickness);
  }
  // The selected tile, outlined in white over black so it shows on any tile
  const ImVec2 selectedMin = origin + ImVec2{m_selectedTile.x() * tile, m_selectedTile.y() * tile};
  drawList->AddRect(selectedMin, selectedMin + ImVec2{tile, tile}, IM_COL32(0, 0, 0, 255), 0.f, 0, thickness * 4);
  drawList->AddRect(selectedMin + ImVec2{thickness, thickness}, selectedMin + ImVec2{tile, tile} - ImVec2{thickness, thickness}, IM_COL32(255, 255, 255, 255), 0.f, 0, thickness * 2);

  if (m_scrollToSelection) {
    // Centered on the selected tile when the dialog opens, the map changes or the zoom does
    const ImVec2 center = ImVec2{(m_selectedTile.x() + 0.5f) * tile, (m_selectedTile.y() + 0.5f) * tile};
    ImGui::SetScrollX(center.x - ImGui::GetWindowWidth() * 0.5f);
    ImGui::SetScrollY(center.y - ImGui::GetWindowHeight() * 0.5f);
    m_scrollToSelection = false;
  }
  ImGui::EndChild();
}

void EventTilePicker::drawEvents(const Map& map, ImDrawList* drawList, const ImVec2& origin, const float tileSize) {
  for (const auto& event : map.events()) {
    if (!event || event->id() == 0 || event->pageCount() == 0 || !event->page(0)) {
      continue;
    }
    // Events are shown with their first page's image, as the MV editor does
    const auto& image = event->page(0)->image();
    const ImVec2 min = origin + ImVec2{event->x() * tileSize, event->y() * tileSize};
    const ImVec2 max = min + ImVec2{tileSize, tileSize};
    const std::string key = image.tileId() > 0 ? std::format("tile:{}:{}", map.tilesetId(), image.tileId()) : std::string(image.characterName());
    if (!key.empty() && !m_sheets.contains(key)) {
      m_sheets.emplace(key, image.tileId() > 0 ? CharacterSheet(image.characterName(), image.tileId(), map.tilesetId()) : CharacterSheet(image.characterName()));
    }
    const CharacterSheet* sheet = key.empty() ? nullptr : &m_sheets.at(key);
    if (sheet && *sheet && image.tileId() > 0) {
      const auto [uvMin, uvMax] = sheet->getRectForTile(image.tileId());
      drawList->AddImage(sheet->texture(), min, max, uvMin, uvMax);
    } else if (sheet && *sheet) {
      // A character is drawn standing on its tile, as wide and as tall as its frame
      const auto [uvMin, uvMax] = sheet->getRectForCharacter(image.characterIndex(), image.pattern(), image.direction());
      const float scale = tileSize / gameTileSize();
      const float width = static_cast<float>(sheet->characterWidth()) * scale;
      const float height = static_cast<float>(sheet->characterHeight()) * scale;
      const ImVec2 spriteMin{min.x + (tileSize - width) * 0.5f, max.y - height};
      drawList->PushClipRect(origin, origin + ImVec2{static_cast<float>(map.width()), static_cast<float>(map.height())} * tileSize, true);
      drawList->AddImage(sheet->texture(), spriteMin, spriteMin + ImVec2{width, height}, uvMin, uvMax);
      drawList->PopClipRect();
    } else {
      // An event without an image is a box, as in the map editor
      const ImVec2 inset{tileSize * 0.1f, tileSize * 0.1f};
      drawList->AddRectFilled(min + inset, max - inset, IM_COL32(0, 0, 0, 127));
      drawList->AddRect(min + inset, max - inset, IM_COL32(255, 255, 255, 255), 0.f, 0, ImGui::GetDPIScaledValue(1.f));
    }
  }
}

void EventTilePicker::drawMapTreeRecursive(MapInfo& info) {
  const std::string id = std::format("#event_tile_picker_map{:03}_node", info.id());
  std::string nameStr = info.id() == 0 ? Database::instance()->system->gameTitle() : info.name();

  if (nameStr.empty()) {
    nameStr = info.name();
  }

  const bool open = ImGui::TreeNodeEx(id.c_str(),
                                      (m_expandedState[info.id()] ? ImGuiTreeNodeFlags_DefaultOpen : 0) | (info.children().empty() ? ImGuiTreeNodeFlags_Leaf : 0) |
                                          (m_currentMap == info.id() ? ImGuiTreeNodeFlags_Selected : 0) | ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick,
                                      "%s", nameStr.c_str());

  if (ImGui::IsItemClicked(ImGuiMouseButton_Left) || ImGui::IsItemFocused() && m_currentMap != info.id()) {
    if (m_currentMap != info.id()) {
      m_scrollToSelection = true;
    }
    m_currentMap = info.id();
    info.map(true);
  }

  if (open) {
    for (const auto& mapInfo : info.children()) {
      if (!mapInfo) {
        continue;
      }

      drawMapTreeRecursive(*mapInfo);
    }
  }

  if (ImGui::IsItemToggledOpen()) {
    m_expandedState[info.id()] ^= 1;
  }

  if (open) {
    ImGui::TreePop();
  }
}
