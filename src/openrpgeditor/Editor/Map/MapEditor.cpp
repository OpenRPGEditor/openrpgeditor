#include "Editor/Map/MapEditor.hpp"

#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "Editor/App/MainWindow.hpp"

#include <ImGuiNotify.hpp>
#include "Editor/Map/MapEvent.hpp"
#include "Editor/Map/Tilemap/TilePalette.hpp"

#include "Database/EventParser.hpp"
#include "Utils/JavaMath.hpp"

#include "Editor/App/Managers/ClipboardManager.hpp"
#include "Editor/App/Managers/MapToolsManager.hpp"
#include "Editor/App/Translator/Translator.hpp"
#include "Editor/Map/Tilemap/TilemapView.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "imgui.h"
#include "imgui_internal.h"

#include "Editor/App/Undo/MapUndoCommands.hpp"


#include <format>


void MapEditor::refreshTiles() {
  if (map()) {
    m_tilemapView.setDirtyRect(0, 0, map()->width() + 1, map()->height() + 1);
  }
}

EventEditor& MapEditor::eventEditor(Event& event) {
  auto& editor = m_editors[event.id()];
  if (!editor || editor->event() != &event)
    editor = std::make_unique<EventEditor>(&event);
  return *editor;
}

void MapEditor::setMap(MapInfo* info) {
  m_editors.clear();
  // A stroke is on the map it began on
  finishStroke();
  m_toolPreview.clear();
  m_hover.reset();
  clearGhost();
  m_tilemapView.setMap(nullptr);
  m_mapInfo = info;
  m_parallaxTexture = ParallaxTexture();
  if (m_mapInfo) {
    Translator::instance().setCurrentMap(m_mapInfo->id());
  }
}

int MapEditor::tileSize() const { return Database::instance()->system->tileSize(); }

void MapEditor::drawParallax(ImGuiWindow* win) {
  // "Show in the Editor" is only for editing: the game always shows it, so game preview does too
  if (!map() || map()->parallaxName().empty() || (m_prisonMode && !map()->parallaxShow())) {
    m_parallaxTexture = ParallaxTexture();
    return;
  }

  // It follows the map's settings as they're changed, and scrolls in game preview as it would in the game
  m_parallaxTexture.setName(map()->parallaxName());
  m_parallaxTexture.setScroll(map()->parallaxSx(), map()->parallaxSy());
  m_parallaxTexture.setLoop(map()->parallaxLoopX(), map()->parallaxLoopY());
  m_parallaxTexture.setScrolling(!m_prisonMode);
  m_parallaxTexture.update(ImGui::GetIO().DeltaTime);

  const ImVec2 origin = win->ContentRegionRect.Min;
  const ImVec2 size = ImVec2{static_cast<float>(map()->width() * tileSize()), static_cast<float>(map()->height() * tileSize())} * m_mapScale;
  m_parallaxTexture.draw(win->DrawList, origin, origin + size, m_mapScale);
}

void MapEditor::drawCursor(ImGuiWindow* win) const {
  if (!m_tilemapView.hasCursor()) {
    return;
  }
  // A black outline with a white one inside it, a little inside the tile
  const RectF rect = m_tilemapView.cursorPixelRect();
  const ImVec2 inset = ImGui::GetScaledSize(1.5f, 1.5f);
  const ImVec2 min = win->ContentRegionRect.Min + ImVec2{rect.left(), rect.top()} + inset;
  const ImVec2 max = win->ContentRegionRect.Min + ImVec2{rect.right(), rect.bottom()} - inset;
  win->DrawList->AddRect(min, max, IM_COL32_BLACK, 0.f, 0, ImGui::GetScaledValue(2.f));
  win->DrawList->AddRect(min, max, IM_COL32_WHITE, 0.f, 0, ImGui::GetScaledValue(1.5f));
}

void MapEditor::zoomTo(ImGuiWindow* win, const float scale, const ImVec2& anchor) {
  const float next = std::clamp(std::round(scale * 4.f) / 4.f, 0.25f, 4.f);
  if (next == m_mapScale || m_mapScale <= 0.f) {
    return;
  }
  // The map grows or shrinks around its top left, so what's at the anchor moves by how much further from it it is now;
  // scrolling by as much keeps it in place. Applied now, so this frame's drawn at the new scale and scroll together.
  const ImVec2 point = anchor / m_mapScale;
  ImGui::SetScrollNow(ImMax(win->Scroll + point * (next - m_mapScale), ImVec2{0.f, 0.f}));
  m_mapScale = next;
  m_tilemapView.setDisplayScale(next);
}

void MapEditor::keepCursorInView(ImGuiWindow* win) {
  if (!m_tilemapView.hasCursor()) {
    return;
  }
  // The view, in pixels from the map's top left, scrolled as little as keeps the cursor a few tiles in from its edges,
  // or as far as the view has room for
  const RectF cursor = m_tilemapView.cursorPixelRect();
  const ImVec2 view = win->InnerRect.GetSize() - win->WindowPadding * 2.f;
  const ImVec2 tile{m_tilemapView.displayTileWidth(), m_tilemapView.displayTileHeight()};
  ImVec2 scroll = win->Scroll;
  for (int axis = 0; axis < 2; ++axis) {
    const float low = axis == 0 ? cursor.left() : cursor.top();
    const float high = axis == 0 ? cursor.right() : cursor.bottom();
    const float margin = std::clamp((view[axis] - tile[axis]) * 0.5f, 0.f, tile[axis] * 3.f);
    if (low - margin < scroll[axis]) {
      scroll[axis] = low - margin;
    } else if (high + margin > scroll[axis] + view[axis]) {
      scroll[axis] = high + margin - view[axis];
    }
  }
  ImGui::SetScrollNow(ImMax(scroll, ImVec2{0.f, 0.f}));
}

void MapEditor::drawGrid(ImGuiWindow* win) {
  for (int y = tileSize() * m_mapScale; y < (map()->height() * tileSize()) * m_mapScale; y += tileSize() * m_mapScale) {
    win->DrawList->AddLine(win->ContentRegionRect.Min + ImVec2{0.f, static_cast<float>(y)}, win->ContentRegionRect.Min + ImVec2{(map()->width() * tileSize()) * m_mapScale, static_cast<float>(y)},
                           IM_COL32(10, 10, 10, 240), ImGui::GetScaledValue(1.5f));
  }

  for (int x = tileSize() * m_mapScale; x < (map()->width() * tileSize()) * m_mapScale; x += tileSize() * m_mapScale) {
    win->DrawList->AddLine(win->ContentRegionRect.Min + ImVec2{static_cast<float>(x), 0.f}, win->ContentRegionRect.Min + ImVec2{static_cast<float>(x), (map()->height() * tileSize()) * m_mapScale},
                           IM_COL32(10, 10, 10, 240), ImGui::GetScaledValue(1.5f));
  }
}

float roundToNearestQuarter(float num) { return static_cast<float>(static_cast<int>(num * 4)) / 4; }

void MapEditor::handleEventDrag() {
  if (m_movingEvent) {
    /* For now we'll prevent events from occupying the same tile */
    /* TODO(phil): Implement some way to sort through events on the same tile */
    const int oldX = m_movingEvent->x();
    const int oldY = m_movingEvent->y();

    const auto it = std::ranges::find_if(map()->events(), [&](const std::optional<Event>& e) { return e && e->x() == tileCellX() && e->y() == tileCellY() && &e.value() != m_movingEvent; });

    m_movingEvent->setX(tileCellX());
    m_movingEvent->setY(tileCellY());
    // if (it != map()->events().end()) {
    //   m_movingEvent->setX(oldX);
    //   m_movingEvent->setY(oldY);
    // }
  }
}

void MapEditor::handleMouseInput(ImGuiWindow* win) {
  // if (map()) {
  //   map()->data[(tileCellY() * map()->width) + tileCellX()] = 2086;
  //   updateAutotilesAroundPoint(Point{tileCellX(), tileCellY()}, 0);
  // }
  const bool hovered = ImGui::IsWindowHovered();
  // The arrow keys move the cursor a tile at a time while the map has focus, and the view follows it
  if (ImGui::IsWindowFocused()) {
    const int dx = (ImGui::IsKeyPressed(ImGuiKey_RightArrow) ? 1 : 0) - (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) ? 1 : 0);
    const int dy = (ImGui::IsKeyPressed(ImGuiKey_DownArrow) ? 1 : 0) - (ImGui::IsKeyPressed(ImGuiKey_UpArrow) ? 1 : 0);
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_RightArrow) || ImGui::IsKeyPressed(ImGuiKey_UpArrow) || ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
      m_tilemapView.onCursorMoved(dx, dy);
      keepCursorInView(win);
    }
  }

  static bool m_isMiddleDragging = false;
  if (ImGui::IsWindowHovered() && ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
    static SDL_Cursor* nwse = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_CROSSHAIR);
    if (!m_isMiddleDragging) {
      SDL_SetCursor(nwse);
    }
    // TODO: Add sensitivity control
    const auto delta = ImGui::GetMouseDragDelta(ImGuiMouseButton_Middle) * 0.05f;
    ImGui::SetScrollX(ImGui::GetScrollX() + delta.x);
    ImGui::SetScrollY(ImGui::GetScrollY() + delta.y);
    m_isMiddleDragging = true;
  } else if (!ImGui::IsMouseDragging(ImGuiMouseButton_Middle) && m_isMiddleDragging) {
    SDL_SetCursor(SDL_GetDefaultCursor());
    m_isMiddleDragging = false;
  }

  // The mouse takes the cursor back from the keyboard when it moves or clicks. While a stroke goes on the cursor follows
  // the mouse even if something else has taken the hover; in event mode it follows a click or drag.
  const bool keyboard = m_tilemapView.cursorMode() == TilemapView::CursorMode::Keyboard;
  const bool mouseMoved = std::fabs(ImGui::GetIO().MouseDelta.x) > 0.5f || std::fabs(ImGui::GetIO().MouseDelta.y) > 0.5f || ImGui::IsMouseClicked(ImGuiMouseButton_Left);
  const bool eventDrag = hovered && ImGui::IsMouseDown(ImGuiMouseButton_Left) && (m_parent->editMode() == EditMode::Event || m_movingEvent);
  if ((!keyboard || mouseMoved) && (((hovered || m_stroke) && m_parent->editMode() == EditMode::Map) || eventDrag)) {
    const ImVec2 mouse = ImGui::GetIO().MousePos - win->ContentRegionRect.Min;
    m_tilemapView.onCursorHovered({mouse.x, mouse.y});
  }
  if (eventDrag || m_tilemapView.cursorMode() == TilemapView::CursorMode::Keyboard) {
    handleEventDrag();
  }

  if (m_parent->editMode() == EditMode::Event && m_tilemapView.cursorMode() == TilemapView::CursorMode::Keyboard && (ImGui::IsKeyDown(ImGuiKey_LeftShift) || ImGui::IsKeyDown(ImGuiKey_RightShift)) &&
      (!m_movingEvent || !m_selectedEvent)) {
    const auto events = map()->eventsAt(tileCellX(), tileCellY());
    m_selectedEvent = map()->eventAt(tileCellX(), tileCellY());
    if (m_selectedEvent && m_selectedEvent->id() == 0) {
      m_selectedEvent = nullptr;
    }
    m_movingEvent = m_selectedEvent;
    if (m_movingEvent) {
      m_movingEventX = m_movingEvent->x();
      m_movingEventY = m_movingEvent->y();
    }
  } else if (m_parent->editMode() == EditMode::Event && m_tilemapView.cursorMode() == TilemapView::CursorMode::Keyboard &&
             (ImGui::IsKeyReleased(ImGuiKey_LeftShift) || ImGui::IsKeyReleased(ImGuiKey_RightShift))) {
    if (m_movingEvent) {
      m_movingEvent->setX(tileCellX());
      m_movingEvent->setY(tileCellY());
    }
  }

  if (m_selectedEvent && !m_movingEvent && m_selectedEvent->x() != tileCellX() && m_selectedEvent->y() != tileCellY()) {
    m_selectedEvent = nullptr;
  }

  if ((ImGui::IsMouseClicked(ImGuiMouseButton_Left) && m_parent->editMode() == EditMode::Event && (m_movingEvent || m_selectedEvent))) {
    auto event = map()->eventAt(tileCellX(), tileCellY());
    if (event == nullptr) {
      m_movingEvent = nullptr;
      m_selectedEvent = nullptr;
    } else {
      m_selectedEvent = event;
    }
    m_hasScrolled = true;
  }

  if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsWindowHovered() && m_parent->editMode() == EditMode::Event && m_movingEvent == nullptr) {
    m_selectedEvent = map()->eventAt(tileCellX(), tileCellY());
    if (m_selectedEvent && m_selectedEvent->id() == 0) {
      m_selectedEvent = nullptr;
    }
    m_movingEvent = m_selectedEvent;
    if (m_movingEvent) {
      m_movingEventX = m_movingEvent->x();
      m_movingEventY = m_movingEvent->y();
    }
    m_hasScrolled = true;
  }

  if ((ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) || ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) && m_parent->editMode() == EditMode::Event &&
      ImGui::IsWindowFocused()) {
    if (m_selectedEvent != nullptr) {
      eventEditor(*m_selectedEvent).open();
    } else if (ImGui::IsWindowFocused()) {
      /* Prevent creating an event on top of the start event */
      if (const auto* tmp = map()->eventAt(tileCellX(), tileCellY()); !tmp || tmp->id() != 0) {
        /* TODO: Use temporary event object */
        const auto ev = map()->createNewEvent();
        ev->setX(tileCellX());
        ev->setY(tileCellY());
        m_parent->mapUndoStack(m_mapInfo->id()).push(std::make_unique<EventChangeCommand>(trFormat("New {}", Database::eventNameAndId(ev)), m_mapInfo->id(), ev->id(), std::nullopt, ev->clone()));
        eventEditor(*ev).open();
      }
    }
  }

  handleDrawing(win);

  if (((m_tilemapView.cursorMode() == TilemapView::CursorMode::Keyboard && (ImGui::IsKeyReleased(ImGuiKey_LeftShift)) || ImGui::IsKeyReleased(ImGuiKey_RightShift)) ||
       ImGui::IsMouseReleased(ImGuiMouseButton_Left)) &&
      m_parent->editMode() == EditMode::Event) {
    /* If we have a selected actor, and it's no longer in its original location, push it onto the undo stack
     * as an operation
     */
    if (m_movingEvent != nullptr && (m_movingEvent->x() != m_movingEventX || m_movingEvent->y() != m_movingEventY)) {
      m_parent->mapUndoStack(m_mapInfo->id()).push(std::make_unique<EventMoveCommand>(m_mapInfo->id(), m_movingEvent->id(), m_movingEventX, m_movingEventY, m_movingEvent->x(), m_movingEvent->y()));
    }
    m_movingEvent = nullptr;
  }
}

MapToolPoint MapEditor::toolPoint(const ImGuiWindow* win) const {
  MapToolPoint point{.x = tileCellX(), .y = tileCellY(), .quarterX = tileCellX() * 2, .quarterY = tileCellY() * 2};
  if (m_tilemapView.cursorMode() == TilemapView::CursorMode::Mouse) {
    // Which quarter of the tile the mouse is over
    const float quarterSize = tileSize() * m_mapScale / 2.f;
    const ImVec2 mouse = ImGui::GetIO().MousePos - win->ContentRegionRect.Min;
    if (quarterSize > 0.f) {
      point.quarterX = std::clamp(static_cast<int>(std::floor(mouse.x / quarterSize)), point.x * 2, point.x * 2 + 1);
      point.quarterY = std::clamp(static_cast<int>(std::floor(mouse.y / quarterSize)), point.y * 2, point.y * 2 + 1);
    }
  }
  return point;
}

TilePainter::Stamp MapEditor::toolSelection() const {
  const auto& picker = m_parent->tilesetPicker();
  return {.width = picker.penSize().width(), .height = picker.penSize().height(), .cells = picker.penData()};
}

void MapEditor::handleDrawing(const ImGuiWindow* win) {
  const auto& tool = MapToolsManager::instance().currentTool();
  if (m_parent->editMode() != EditMode::Map || !map() || !tool) {
    finishStroke();
    m_toolPreview.clear();
    m_hover.reset();
    return;
  }

  // A stroke is cancelled with Escape or a right click, and when the map missed frames, as it couldn't see the mouse
  // then: the button may have gone up and down again since
  const int frame = ImGui::GetFrameCount();
  const bool missedFrames = m_lastDrawingFrame >= 0 && frame - m_lastDrawingFrame > 1;
  m_lastDrawingFrame = frame;
  if (m_stroke && (missedFrames || ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsMouseClicked(ImGuiMouseButton_Right))) {
    // A right click that cancels doesn't open the context menu as well
    m_rightClickCancelled = ImGui::IsMouseClicked(ImGuiMouseButton_Right);
    cancelStroke();
  }

  const MapToolPoint point = toolPoint(win);
  // Not only once the map has focus: ImGui focuses a window at the end of the frame it's clicked in, so the click that
  // focuses the map, as after picking tiles, would be lost. Clicks on the scrollbars aren't strokes.
  if (!m_stroke && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsWindowHovered() && !ImGui::IsAnyItemHovered() && m_tilemapView.hasCursor()) {
    if (TilePainter::Stamp selection = toolSelection(); !tool->needsSelection() || !selection.cells.empty()) {
      const bool regionMode = m_parent->tilesetPicker().isRegionMode();
      // Everything a stroke changes, until the mouse comes back up, is one step in the map's history
      m_strokeBefore = map()->data();
      m_strokeText = tool->undoText(regionMode);
      m_strokeTool = tool;
      m_stroke.emplace(*map(), painter(), std::move(selection), regionMode, point, m_toolPreview);
      m_hover.reset();
      tool->begin(*m_stroke);
    }
  } else if (m_stroke && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
    const MapToolPoint& last = m_stroke->point();
    const bool moved = m_strokeTool->usesQuarters() ? point.quarterX != last.quarterX || point.quarterY != last.quarterY : point.x != last.x || point.y != last.y;
    // Strokes go on outside the map, for shapes dragged past its edge, but the cursor stops at it
    if (moved && m_tilemapView.hasCursor()) {
      m_stroke->setPoint(point);
      m_strokeTool->move(*m_stroke);
    }
  }

  if (m_stroke && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
    finishStroke();
  }

  if (!m_stroke) {
    // What a stroke would do from here, worked out again when anything it depends on changes
    if (!ImGui::IsWindowHovered() || !m_tilemapView.hasCursor()) {
      m_toolPreview.clear();
      m_hover.reset();
    } else if (HoverState state{tool.get(), point, m_parent->tilesetPicker().isRegionMode(), toolSelection()}; !m_hover || *m_hover != state) {
      MapToolStroke hover(*map(), painter(), state.selection, state.regionMode, point, m_toolPreview);
      tool->hover(hover);
      m_hover = std::move(state);
    }
  }
  updateGhost();
}

void MapEditor::clearGhost() {
  m_ghostKey.reset();
  m_ghostCells.clear();
}

bool MapEditor::ghostIsStale() const {
  const Map* current = map();
  if (!current || !m_ghostMap || current->data().size() != m_ghostBase.size() || current->width() != m_ghostMap->width() || current->height() != m_ghostMap->height()) {
    return true;
  }
  // The area, and the tiles next to it, which autotiles join up with
  const int width = current->width();
  const int height = current->height();
  const int layers = width * height > 0 ? static_cast<int>(m_ghostBase.size()) / (width * height) : 0;
  const auto& data = current->data();
  for (int z = 0; z < layers; ++z) {
    for (int y = std::max(0, m_ghostArea.top() - 1); y <= std::min(height - 1, m_ghostArea.bottom() + 1); ++y) {
      for (int x = std::max(0, m_ghostArea.left() - 1); x <= std::min(width - 1, m_ghostArea.right() + 1); ++x) {
        const size_t index = (static_cast<size_t>(z) * height + y) * width + x;
        if (data[index] != m_ghostBase[index]) {
          return true;
        }
      }
    }
  }
  return false;
}

void MapEditor::updateGhost() {
  // Only previews that say how they'd be drawn, on the map's tiles
  if (!map() || m_parent->editMode() != EditMode::Map || !m_toolPreview.paintOrigin || m_toolPreview.cells.empty()) {
    clearGhost();
    return;
  }
  GhostKey key{m_toolPreview.cells, *m_toolPreview.paintOrigin, m_stroke ? m_stroke->isRegionMode() : m_parent->tilesetPicker().isRegionMode(), m_stroke ? m_stroke->selection() : toolSelection()};
  if (m_ghostKey && *m_ghostKey == key && !ghostIsStale()) {
    return;
  }

  Map& current = *map();
  if (!m_ghostMap) {
    m_ghostMap.emplace();
  }
  m_ghostMap->setWidth(current.width());
  m_ghostMap->setHeight(current.height());
  m_ghostMap->setTilesetId(current.tilesetId());
  m_ghostMap->setData(current.data());
  m_ghostBase = current.data();

  // Painted as the tool would, keeping the cells it changes
  std::vector<TilePainter::Cell> changed;
  {
    MapToolPreview unused;
    const MapToolPoint origin{key.origin.x, key.origin.y, key.origin.x * 2, key.origin.y * 2};
    MapToolStroke ghost(*m_ghostMap, TilePainter(*m_ghostMap, [&changed](const int x, const int y) { changed.push_back({x, y}); }), key.selection, key.regionMode, origin, unused);
    ghost.paint(key.cells, key.origin.x, key.origin.y);
  }
  std::ranges::sort(changed, [](const TilePainter::Cell& a, const TilePainter::Cell& b) { return std::tie(a.y, a.x) < std::tie(b.y, b.x); });
  changed.erase(std::unique(changed.begin(), changed.end()), changed.end());
  std::erase_if(changed, [&](const TilePainter::Cell& c) { return c.x < 0 || c.y < 0 || c.x >= current.width() || c.y >= current.height(); });
  m_ghostCells = std::move(changed);
  m_ghostKey = std::move(key);
  if (m_ghostCells.empty()) {
    return;
  }

  // Their area, drawn whole into an image of its own, so nothing from before is left in it
  Rect area;
  for (const auto& [x, y] : m_ghostCells) {
    area |= Rect(x, y, 1, 1);
  }
  m_ghostArea = area;
  const int width = static_cast<int>(area.width() * m_tilemapView.realTileWidth());
  const int height = static_cast<int>(area.height() * m_tilemapView.realTileHeight());
  if (!m_ghostImage || m_ghostImage.gpuTexture()->width() != width || m_ghostImage.gpuTexture()->height() != height) {
    m_ghostImage = RenderImage(width, height, false);
    m_ghostImage.setFilterMode(RenderImage::FilterMode::Nearest);
  }
  m_tilemapView.renderTiles(m_ghostImage, m_ghostMap->data(), area);
}

void MapEditor::drawGhost(ImGuiWindow* win) const {
  if (m_ghostCells.empty() || !m_ghostImage || m_parent->editMode() != EditMode::Map) {
    return;
  }
  // Each run of changed cells along a row, from its part of the image
  const float cell = tileSize() * m_mapScale;
  const ImVec2 origin = win->ContentRegionRect.Min;
  const ImVec2 areaSize{static_cast<float>(m_ghostArea.width()), static_cast<float>(m_ghostArea.height())};
  for (size_t i = 0; i < m_ghostCells.size();) {
    size_t end = i + 1;
    while (end < m_ghostCells.size() && m_ghostCells[end].y == m_ghostCells[i].y && m_ghostCells[end].x == m_ghostCells[end - 1].x + 1) {
      ++end;
    }
    const auto& first = m_ghostCells[i];
    const auto& last = m_ghostCells[end - 1];
    const ImVec2 min = origin + ImVec2{first.x * cell, first.y * cell};
    const ImVec2 max = origin + ImVec2{(last.x + 1) * cell, (last.y + 1) * cell};
    if (max.x >= win->ClipRect.Min.x && min.x <= win->ClipRect.Max.x && max.y >= win->ClipRect.Min.y && min.y <= win->ClipRect.Max.y) {
      const ImVec2 uv0{(first.x - m_ghostArea.left()) / areaSize.x, (first.y - m_ghostArea.top()) / areaSize.y};
      const ImVec2 uv1{(last.x + 1 - m_ghostArea.left()) / areaSize.x, (last.y + 1 - m_ghostArea.top()) / areaSize.y};
      win->DrawList->AddImage(static_cast<ImTextureID>(m_ghostImage), min, max, uv0, uv1);
    }
    i = end;
  }
}

void MapEditor::cancelStroke() {
  if (!m_stroke) {
    return;
  }
  m_strokeTool->cancel(*m_stroke);
  // What it drew as it went, as the Pencil does, goes back to what was there
  if (map() && m_strokeBefore && map()->data() != *m_strokeBefore) {
    map()->setData(*m_strokeBefore);
    refreshTiles();
  }
  m_stroke.reset();
  m_strokeTool.reset();
  m_strokeBefore.reset();
  m_toolPreview.clear();
  m_hover.reset();
  clearGhost();
}

void MapEditor::finishStroke() {
  if (!m_stroke) {
    return;
  }
  m_strokeTool->end(*m_stroke);
  if (map() && m_strokeBefore) {
    if (auto changes = TileChangeCommand::diff(*m_strokeBefore, map()->data()); !changes.empty()) {
      m_parent->mapUndoStack(m_mapInfo->id()).push(std::make_unique<TileChangeCommand>(m_strokeText, m_mapInfo->id(), std::move(changes)));
    }
  }
  m_stroke.reset();
  m_strokeTool.reset();
  m_strokeBefore.reset();
  m_toolPreview.clear();
  m_hover.reset();
  clearGhost();
}

void MapEditor::drawToolPreview(ImGuiWindow* win) const {
  if (m_toolPreview.empty() || m_parent->editMode() != EditMode::Map) {
    return;
  }
  const float cell = tileSize() * m_mapScale;
  const ImVec2 origin = win->ContentRegionRect.Min;
  // Outlined in black and white as the cursor is, so it stands out on any tiles, and tinted with the theme's accent
  // where the tiles it would draw aren't shown
  const ImU32 fill = ImGui::GetColorU32(ImGuiCol_CheckMark, 0.35f);
  const float outer = ImGui::GetScaledValue(3.f);
  const float inner = ImGui::GetScaledValue(1.5f);
  const auto visible = [&](const ImVec2& min, const ImVec2& max) {
    return max.x >= win->ClipRect.Min.x - outer && min.x <= win->ClipRect.Max.x + outer && max.y >= win->ClipRect.Min.y - outer && min.y <= win->ClipRect.Max.y + outer;
  };
  // Cells come row by row, so each run along a row is filled as one rectangle
  const auto fillRuns = [&](const std::vector<TilePainter::Cell>& cells, const float size) {
    for (size_t i = 0; i < cells.size();) {
      size_t end = i + 1;
      while (end < cells.size() && cells[end].y == cells[i].y && cells[end].x == cells[end - 1].x + 1) {
        ++end;
      }
      const ImVec2 min = origin + ImVec2{cells[i].x * size, cells[i].y * size};
      const ImVec2 max = origin + ImVec2{(cells[end - 1].x + 1) * size, (cells[i].y + 1) * size};
      if (visible(min, max)) {
        win->DrawList->AddRectFilled(min, max, fill);
      }
      i = end;
    }
  };
  // The region's edge, whatever its shape; the black's ends reach past the corners so the white is framed there too
  const auto outline = [&](const std::vector<TilePainter::Cell>& cells, const float size, CachedOutline& cache) {
    if (cache.cells != cells) {
      cache.cells = cells;
      cache.segments = RegionOutline::outline(cells);
    }
    const auto& segments = cache.segments;
    for (const ImU32 color : {IM_COL32_BLACK, IM_COL32_WHITE}) {
      const float thickness = color == IM_COL32_BLACK ? outer : inner;
      const float reach = color == IM_COL32_BLACK ? outer / 2.f : 0.f;
      for (const auto& [x0, y0, x1, y1] : segments) {
        const ImVec2 along = x0 == x1 ? ImVec2{0.f, reach} : ImVec2{reach, 0.f};
        const ImVec2 from = origin + ImVec2{x0 * size, y0 * size} - along;
        const ImVec2 to = origin + ImVec2{x1 * size, y1 * size} + along;
        if (visible(ImMin(from, to), ImMax(from, to))) {
          win->DrawList->AddLine(from, to, color, thickness);
        }
      }
    }
  };
  // The tiles that would be drawn are shown in place where there's a ghost; anything else is tinted
  if (m_ghostCells.empty()) {
    fillRuns(m_toolPreview.cells, cell);
  }
  fillRuns(m_toolPreview.quarters, cell / 2.f);
  outline(m_toolPreview.cells, cell, m_cellsOutline);
  outline(m_toolPreview.quarters, cell / 2.f, m_quartersOutline);
}

void MapEditor::handleKeyboardShortcuts() {
  /* General */
  if (ImGui::IsKeyDown(ImGuiKey_Delete) || ImGui::IsKeyDown(ImGuiKey_Backspace)) {
    if (ImGui::IsWindowFocused() && selectedEvent()) {
      m_parent->mapUndoStack(m_mapInfo->id())
          .push(std::make_unique<EventChangeCommand>(trFormat("Delete {}", Database::eventNameAndId(selectedEvent())), m_mapInfo->id(), selectedEvent()->id(), selectedEvent()->clone(), std::nullopt));
      map()->deleteEvent(selectedEvent()->id());
      setSelectedEvent(nullptr);
    }
  }
  if (ImGui::IsKeyDown(ImGuiKey_LeftCtrl) || ImGui::IsKeyDown(ImGuiKey_RightCtrl)) {
    // Once a press, without the key repeating
    if (ImGui::IsKeyPressed(ImGuiKey_C, false)) {
      if (ImGui::IsWindowFocused() && selectedEvent()) {
        ClipboardManager::instance().set(ClipboardManager::Kind::Event, *m_selectedEvent);
      }
    }
    if (ImGui::IsKeyPressed(ImGuiKey_X, false)) {
      if (ImGui::IsWindowFocused() && selectedEvent()) {
        ClipboardManager::instance().set(ClipboardManager::Kind::Event, *m_selectedEvent);

        m_parent->mapUndoStack(m_mapInfo->id())
            .push(std::make_unique<EventChangeCommand>(trFormat("Cut {}", Database::eventNameAndId(selectedEvent())), m_mapInfo->id(), selectedEvent()->id(), selectedEvent()->clone(), std::nullopt));
        map()->deleteEvent(selectedEvent()->id());
        setSelectedEvent(nullptr);
      }
    }
    if (ImGui::IsKeyPressed(ImGuiKey_V, false)) {
      // As in MV and MZ, onto a tile with no event
      if (ImGui::IsWindowFocused() && !selectedEvent() && !map()->eventAt(tileCellX(), tileCellY())) {
        // An event copied here, in MV or in MZ; MV and MZ also copy where a vehicle or the party starts, as its name, which
        // isn't an event
        if (const auto json = ClipboardManager::instance().get(ClipboardManager::Kind::Event); json && json->is_object()) {
          std::optional<Event> pastedEvent;
          try {
            pastedEvent = json->get<Event>();
          } catch (const nlohmann::json::exception&) {
            // Something else's JSON under the type; there's no event to paste
          }
          if (pastedEvent) {
            pastedEvent->setId(map()->findOrMakeFreeId());
            pastedEvent->setX(tileCellX());
            pastedEvent->setY(tileCellY());

            // Pasting goes into a free slot, so it's the one event that changes
            const Event* pasted = map()->createEventFromTemplate(*pastedEvent);
            m_parent->mapUndoStack(m_mapInfo->id())
                .push(std::make_unique<EventChangeCommand>(trFormat("Paste {}", Database::eventNameAndId(pasted)), m_mapInfo->id(), pasted->id(), std::nullopt, pasted->clone()));
          }
        }
      }
    }
  }
}

TilePainter MapEditor::painter() {
  return TilePainter(*map(), [this](const int x, const int y) { m_tilemapView.setTileDirty(x, y); });
}

AutotileUpdater MapEditor::autotiles() {
  return AutotileUpdater(*map(), [this](const int x, const int y) { m_tilemapView.setTileDirty(x, y); });
}

void MapEditor::updateAutotilesAroundPoint(const Point& point, const int layer) {
  if (map() && !isRegionMode()) {
    autotiles().updateAround(point.x(), point.y(), layer);
  }
}

void MapEditor::updateAllAutotiles() {
  if (map() && !isRegionMode()) {
    autotiles().updateAll();
  }
}

void MapEditor::draw() {
  if (!m_checkeredBack) {
    m_checkeredBack = CheckerboardTexture(64, 64, CellSizes::_48, 255, 220);
  }
  // MZ projects can change it in System
  m_tilemapView.setTileSize(ITileView::projectTileSize(), ITileView::projectTileSize());
  // Game preview animates water and waterfalls as the game does: a step every 30 of its frames at 60 a second, so twice
  // a second. They hold still while the map's being edited.
  m_tilemapView.setAnimationFrame(m_prisonMode ? 0 : static_cast<int>(ImGui::GetTime() * 2.0));
  if (m_mapInfo != nullptr && m_mapInfo->map() != nullptr && m_tilemapView.map() != m_mapInfo->map()) {
    if (m_mapInfo->id() == Database::instance()->system->startMapId()) {
      const auto& party = Database::instance()->system->partyMembers();
      const auto* actor = Database::instance()->actors->actor(!party.empty() ? party[0] : 1);
      EventImage image;
      if (actor) {
        image.setCharacterName(actor->characterName());
        image.setCharacterIndex(actor->characterIndex());
        image.setDirection(Direction::Down);
      }
      map()->setDummyEvent(image, Database::instance()->system->startX(), Database::instance()->system->startY());
    }

    m_tilemapView.setMap(map());
    m_tempMapWidth = m_mapInfo->map()->width();
    m_tempMapHeight = m_mapInfo->map()->height();
    m_initialScrollX = m_mapInfo->scrollX();
    m_initialScrollY = m_mapInfo->scrollY();
    m_initialScrollSet = true;
    const float mapW = (m_tempMapWidth * tileSize());
    const float mapH = (m_tempMapHeight * tileSize());

    if (m_checkeredBack.width() != mapW) {
      m_checkeredBack.setWidth(mapW);
    }

    if (m_checkeredBack.height() != mapH) {
      m_checkeredBack.setHeight(mapH);
    }

    float zoomX = m_mapScale;
    float zoomY = m_mapScale;
    if (m_initialScrollX > mapW) {
      zoomX = m_initialScrollX / mapW;
      // give it a little nudge
      if (zoomX - std::trunc(zoomX) > 0.f) {
        zoomX += 0.2;
      }
    }
    if (m_initialScrollY > mapH) {
      zoomY = m_initialScrollY / mapH;
      // give it a little nudge
      if (zoomY - std::trunc(zoomY) > 0.f) {
        zoomY += 0.2;
      }
    }
    m_mapScale = roundToNearestQuarter(std::max(zoomX, zoomY));
  }

  if (map()) {
    for (auto& event : map()->events()) {
      if (!event || event->id() == 0) {
        continue;
      }
      if (m_editors.contains(event->id()))
        eventEditor(*map()->event(event->id())).draw();
    }
  }

  ImGui::SetNextWindowSizeConstraints(ImGui::GetScaledSize(320, 240 + ImGui::GetMinimumPanelHeight()), {FLT_MAX, FLT_MAX});
  if (ImGui::Begin((tr("Map Editor") + "###mapeditor").c_str(), nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
    ImGui::BeginChild("##mapcontent_child", ImGui::GetContentRegionAvail(), 0, ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoNav);
    {
      // Zooms come before anything's drawn in the map's window, so they're drawn scrolled to where they keep the view
      ImGuiWindow* contentWindow = ImGui::GetCurrentWindow();
      m_tilemapView.setDisplayScale(m_mapScale);
      if (map() && ImGui::IsWindowHovered() && ImGui::GetIO().KeyCtrl && ImGui::GetIO().MouseWheel != 0.f) {
        // Around the mouse, so what's under it stays there
        zoomTo(contentWindow, m_mapScale + ImGui::GetIO().MouseWheel * 0.25f, ImGui::GetIO().MousePos - contentWindow->ContentRegionRect.Min);
      }
      if (m_requestedScale) {
        // Around the cursor while it's shown, or the middle of the view
        ImVec2 anchor = contentWindow->Scroll + (contentWindow->InnerRect.GetSize() - contentWindow->WindowPadding * 2.f) * 0.5f;
        if (m_tilemapView.hasCursor()) {
          const RectF cursor = m_tilemapView.cursorPixelRect();
          anchor = ImVec2{(cursor.left() + cursor.right()) * 0.5f, (cursor.top() + cursor.bottom()) * 0.5f};
        }
        if (map()) {
          zoomTo(contentWindow, *m_requestedScale, anchor);
        }
        m_requestedScale.reset();
      }
      // An event picked from outside the map, as from the event list, is brought to the middle of the view
      if (m_selectedEvent && !m_hasScrolled && map()) {
        const ImVec2 view = contentWindow->InnerRect.GetSize() - contentWindow->WindowPadding * 2.f;
        const ImVec2 tile{m_tilemapView.displayTileWidth(), m_tilemapView.displayTileHeight()};
        const ImVec2 center = ImVec2{static_cast<float>(m_selectedEvent->x()), static_cast<float>(m_selectedEvent->y())} * tile + tile * 0.5f;
        ImGui::SetScrollNow(ImMax(center - view * 0.5f, ImVec2{0.f, 0.f}));
        m_hasScrolled = true;
      }

      // We don't want to align the scroll position while the cursor is in keyboard mode otherwise the view won't track the tile cursor
      if (map()) {
        const float mapW = (m_tempMapWidth * tileSize()) * m_mapScale;
        const float mapH = (m_tempMapHeight * tileSize()) * m_mapScale;

        if (m_checkeredBack.width() != mapW) {
          m_checkeredBack.setWidth(mapW);
        }

        if (m_checkeredBack.height() != mapH) {
          m_checkeredBack.setHeight(mapH);
        }

        ImGuiWindow* win = ImGui::GetCurrentWindow();
        if (!(ImGui::GetCurrentContext()->CurrentItemFlags & ImGuiItemFlags_Disabled)) {
          handleMouseInput(win);
          handleKeyboardShortcuts();
        }
        const auto mapSize = ImVec2{mapW, mapH};
        ImGui::Dummy(mapSize);

        win->DrawList->AddImage(static_cast<ImTextureID>(m_checkeredBack), win->ContentRegionRect.Min, win->ContentRegionRect.Min + mapSize);

        // Not for the right click that cancelled a stroke, which opens it as it comes up
        const bool contextMenuAllowed = !m_rightClickCancelled;
        if (m_rightClickCancelled && !ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
          m_rightClickCancelled = false;
        }
        if (contextMenuAllowed && ImGui::BeginPopupContextWindow()) {
          if (ImGui::MenuItem(trNOOP("Change event id..."))) {}
          ImGui::SeparatorText("Templates");
          ImGui::BeginDisabled(m_selectedEvent);
          if (ImGui::MenuItem(trNOOP("Insert..."))) {
            m_templateSaving = false;
            m_templatePicker = TemplatePicker(Database::instance()->templates->templateList(Template::TemplateType::Event), 0);
            m_templatePicker->setNoSelectionMeansAdd(false);
            m_templatePicker->setOpen(true);
          }
          ImGui::EndDisabled();
          ImGui::BeginDisabled(m_selectedEvent == nullptr);
          if (ImGui::MenuItem(trNOOP("Save as..."))) {
            m_templateSaving = true;
            m_templatePicker = TemplatePicker(Database::instance()->templates->templateList(Template::TemplateType::Event), 0);
            m_templatePicker->setNoSelectionMeansAdd(true);
            m_templatePicker->setOpen(true);
          }
          ImGui::EndDisabled();
          ImGui::EndPopup();
        }

        if (m_templatePicker) {
          auto [closed, confirmed] = m_templatePicker->draw();
          if (closed) {
            if (confirmed) {
              if (m_templateSaving) {
                nlohmann::ordered_json eventJson;
                EventParser::serialize(eventJson, *m_selectedEvent);
                if (m_templatePicker.value().selection() == 0) {
                  Database::instance()->templates->addTemplate(Template(Database::instance()->templates->templates.size() + 1,
                                                                        tr("New Event Template") + " " + std::to_string(Database::instance()->templates->templates.size() + 1), "",
                                                                        Template::TemplateType::Event, eventJson.dump(), {}));
                  m_templateNamePicker = TemplateName(&Database::instance()->templates->templates.back());
                } else {
                  Database::instance()->templates->templates.at(m_templatePicker.value().selection() - 1).setCommands(eventJson.dump());
                  m_templateNamePicker = TemplateName(&Database::instance()->templates->templates.at(m_templatePicker.value().selection() - 1));
                }
                Database::instance()->templates->templates.back().setCommands(eventJson.dump());
              } else {
                EventParser parser;
                nlohmann::ordered_json eventJson = nlohmann::ordered_json::parse(Database::instance()->templates->templates.at(m_templatePicker->selection() - 1).commands());

                m_templateEvent.emplace(parser.parse(eventJson));
                m_templateEvent.value().setId(map()->events().size() - 1);
                m_eventProperties = TemplatesEvent(&m_templateEvent.value(), map(), tileCellX(), tileCellY());
              }
            }
            m_templatePicker.reset();
          }
        }
        if (m_eventProperties) {
          m_eventProperties->draw();
          if (m_eventProperties->hasChanges()) {
            m_eventProperties.reset();
          }
        }
        if (m_templateNamePicker) {
          m_templateNamePicker->draw();
          if (m_templateNamePicker->hasChanges()) {
            if (Database::instance()->templates->serialize(Database::instance()->basePath / "data/Templates.json")) {
              ImGui::InsertNotification(ImGuiToast{ImGuiToastType::Success, trNOOP("Saved event as template successfully!")});
            } else {
              ImGui::InsertNotification(ImGuiToast{ImGuiToastType::Error, trNOOP("Failed to saved event as template!")});
            }
            m_templateNamePicker.reset();
          }
        }

        if (m_initialScrollSet) {
          ImGui::SetScrollX(m_initialScrollX);
          ImGui::SetScrollY(m_initialScrollY);
          m_initialScrollX = m_initialScrollY = 0.0;
          m_initialScrollSet = false;
        }

        m_mapInfo->setScrollX(ImGui::GetScrollX());
        m_mapInfo->setScrollY(ImGui::GetScrollY());

        drawParallax(win);
        const auto size = ImVec2{map()->width() * m_tilemapView.realTileWidth(), map()->height() * m_tilemapView.realTileHeight()} * m_mapScale;
        // Everything on the map is placed from the same origin: WorkRect's is rounded to whole pixels and the events'
        // and cursor's isn't, so layers placed from each would be apart by a fraction of a pixel
        const ImVec2 origin = win->ContentRegionRect.Min;
        const auto drawUpperTiles = [&] { win->DrawList->AddImage(m_tilemapView.upperTiles().get(), origin, origin + size); };
        win->DrawList->AddImage(m_tilemapView.lowerTiles().get(), origin, origin + size);
        // While editing the upper tiles are under every event, so all of them can be seen. In game preview they're
        // layered as the game layers them, above events below or the same as characters and below those above them.
        constexpr int UpperTilesZ = 4;
        bool upperTilesDrawn = prisonMode();
        if (upperTilesDrawn) {
          drawUpperTiles();
        }

        auto sortedEvents = map()->getSorted();
        if (!prisonMode()) {
          std::ranges::sort(sortedEvents, {}, [this](Event* event) {
            const auto& preview = eventEditor(*event).preview();
            return std::tuple{preview.screenZ(), preview.y(), preview.spriteId()};
          });
        }
        for (auto* event : sortedEvents) {
          auto* renderer = &eventEditor(*event).preview();
          if (!event) {
            continue;
          }
          if (!upperTilesDrawn && renderer->screenZ() > UpperTilesZ) {
            drawUpperTiles();
            upperTilesDrawn = true;
          }

          const auto evX = (renderer->x() * tileSize()) * m_mapScale;
          const auto evY = (renderer->y() * tileSize()) * m_mapScale;
          const auto tileSize = this->tileSize() * m_mapScale;
          const auto min = origin + ImVec2{static_cast<float>(evX), static_cast<float>(evY)};
          const auto max = min + ImVec2{tileSize, tileSize};
          const bool isHovered = event->x() == tileCellX() && event->y() == tileCellY();
          const bool updateOnly =
              !((min.x > win->ClipRect.Min.x - tileSize && max.x < win->ClipRect.Max.x + tileSize) || (min.y > win->ClipRect.Min.y - tileSize && max.y < win->ClipRect.Max.y + tileSize));
          {
            renderer->setMapEditor(this);
            renderer->draw(m_mapScale, isHovered, m_selectedEvent == event, m_parent->editMode() != EditMode::Event || event->id() == 0, updateOnly);
          }
        }

        if (!upperTilesDrawn) {
          drawUpperTiles();
        }

        if (m_prisonMode) {
          // drawGrid(win);
        }
        drawGhost(win);
        drawToolPreview(win);
        if (ImGui::IsWindowHovered() || m_parent->editMode() == EditMode::Event) {
          drawCursor(win);
        }

        // ORE_CHECK_DEBUG_BEGIN()
        // win->DrawList->AddImage(m_tilemapView.debugTexture().get(), win->WorkRect.Min + ImVec2{0, 0}, win->WorkRect.Min + size);
        // ORE_CHECK_DEBUG_END()
      }
    }
    ImGui::EndChild();
  }
  ImGui::End();
}

std::string MapEditor::cursorInfo() const {
  // TL-NOTE: The braces denote the tile ID x and y positions, they get replaced at runtime with those values
  std::string info = trFormat("Tile {}, ({}, {})", m_tilemapView.tileId(tileCellX(), tileCellY(), 0), tileCellX(), tileCellY());
  if (map()) {
    if (const auto ev = std::ranges::find_if(map()->events(), [&](const std::optional<Event>& e) { return e && e->id() != 0 && tileCellX() == e->x() && tileCellY() == e->y(); });
        ev != map()->events().end()) {
      info += std::format(" {} ({:03})", (*ev)->name(), (*ev)->id());
    }
  }
  return info;
}

double MapEditor::adjustX(double x) { return x + ((ImGui::GetCurrentWindow()->ContentRegionRect.Min.x / (tileSize() * m_mapScale))); }

double MapEditor::adjustY(double y) { return y + ((ImGui::GetCurrentWindow()->ContentRegionRect.Min.y / (tileSize() * m_mapScale))); }

double MapEditor::roundX(const double x) { return isLoopHorizontally() ? Math::mod(x, map()->width()) : x; }
double MapEditor::roundY(const double y) { return isLoopVertically() ? Math::mod(y, map()->height()) : y; }

double MapEditor::xWithDirection(const double x, const Direction d) { return x + (d == Direction::Right ? 1 : d == Direction::Left ? -1 : 0); }

double MapEditor::yWithDirection(const double y, const Direction d) { return y + (d == Direction::Down ? 1 : d == Direction::Up ? -1 : 0); }

double MapEditor::roundXWithDirection(const double x, const Direction d) { return roundX(x + (d == Direction::Right ? 1 : d == Direction::Left ? -1 : 0)); }

double MapEditor::roundYWithDirection(const double y, const Direction d) { return roundY(y + (d == Direction::Down ? 1 : d == Direction::Up ? -1 : 0)); }

bool MapEditor::checkLayeredTilesFlags(const double x, const double y, const int bit) const {
  const auto& flags = m_tilemapView.tilesetFlags();
  return std::ranges::any_of(m_tilemapView.layeredTiles(x, y), [&bit, &flags](const auto& tileId) { return (flags[tileId].value_or(0) & bit) != 0; });
}

bool MapEditor::isLadder(const double x, const double y) const { return isValid(x, y) && checkLayeredTilesFlags(x, y, static_cast<int>(TileFlags::Ladder)); }

bool MapEditor::isBush(const double x, const double y) const { return isValid(x, y) && checkLayeredTilesFlags(x, y, static_cast<int>(TileFlags::Bush)); }

bool MapEditor::isCounter(const double x, const double y) const { return isValid(x, y) && checkLayeredTilesFlags(x, y, static_cast<int>(TileFlags::Counter)); }

bool MapEditor::isDamageFloor(const double x, const double y) const { return isValid(x, y) && checkLayeredTilesFlags(x, y, static_cast<int>(TileFlags::Damage)); }