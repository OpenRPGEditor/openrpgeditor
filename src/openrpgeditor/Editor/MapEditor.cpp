#include "Editor/MapEditor.hpp"

#include "Editor/ImGuiExt/Layouts.hpp"
#include "Editor/MainWindow.hpp"

#include <ImGuiNotify.hpp>
#include "Editor/MapEditor/MapEvent.hpp"
#include "Editor/Tilemap/TilePalette.hpp"

#include "Database/EventParser.hpp"
#include "Utils/JavaMath.hpp"

#include "imgui.h"
#include "imgui_internal.h"
#include "ImGuiExt/ImGuiUtils.hpp"
#include "Managers/MapToolsManager.hpp"
#include "Tilemap/TilemapView.hpp"
#include "Translator/Translator.hpp"

#include <clip.h>

#include <format>

static clip::format OREMapEventFormat = -1;

struct EventMoveUndoCommand : IUndoCommand {
  EventMoveUndoCommand() = delete;

  EventMoveUndoCommand(Event* event, const int x, const int y)
  : m_event(event)
  , m_x(x)
  , m_y(y) {}

  [[nodiscard]] constexpr std::string_view type() const override { return "Event Move"; }

  bool undo() override {
    if (m_event) {
      const int tmpX = m_event->x();
      m_event->setX(m_x);
      m_x = tmpX;
      const int tmpY = m_event->y();
      m_event->setY(m_y);
      m_y = tmpY;
      return true;
    }

    return false;
  }

  std::string description() override {
    if (!m_event) {
      return trNOOP("Invalid move command!");
    }
    if (!m_isRedo) {
      return trFormat("Move {} from {},{} to {},{}", Database::eventNameAndId(m_event), m_x, m_y, m_event->x(), m_event->y());
    }
    return trFormat("Move {} from {},{} to {},{}", Database::eventNameAndId(m_event), m_event->x(), m_event->y(), m_x, m_y);
  }

private:
  Event* m_event = nullptr;
  int m_x = -1;
  int m_y = -1;
};

struct EventDeleteUndoCommand final : IUndoCommand {
  explicit EventDeleteUndoCommand(Map* map, const Event* event)
  : m_map(map)
  , m_event(event->clone()) {};

  [[nodiscard]] constexpr std::string_view type() const override { return "Event Delete"; }

  bool undo() override {
    if (!m_map) {
      return false;
    }

    if (!m_isRedo) {
      if (m_map->setEventAtId(m_event.id(), m_event)) {
        MainWindow::instance()->mapEditor()->setSelectedEvent(m_map->event(m_event.id()));
      }
      return true;
    }
    m_map->deleteEvent(m_event.id());

    return false;
  }

  std::string description() override { return trFormat("Create Event {} at {},{}", Database::eventNameAndId(&m_event), m_event.x(), m_event.y()); }

private:
  Map* m_map = nullptr;
  Event m_event;
};

void MapEditor::setMap(MapInfo* info) {
  if (m_mapInfo && m_mapInfo->mapLoaded()) {
    m_mapInfo->map()->parallaxNameModified().disconnect<&MapEditor::onParallaxNameModified>(this);
  }
  m_tilemapView.setMap(nullptr);
  m_mapInfo = info;
  m_parallaxTexture = ParallaxTexture();
  if (m_mapInfo) {
    Translator::instance().setCurrentMap(m_mapInfo->id());
  }
}

int MapEditor::tileSize() const { return Database::instance()->system->tileSize(); }

void MapEditor::onParallaxNameModified(Map* info, const std::string& name) { m_parallaxTexture.setTexture(name); }

void MapEditor::drawParallax(ImGuiWindow* win) {
  if (!map()) {
    return;
  }

  if (map()->parallaxShow() && !map()->parallaxName().empty() && !m_parallaxTexture) {
    m_parallaxTexture = ParallaxTexture(map()->parallaxName(), {map()->width(), map()->height()}, {map()->parallaxSx(), map()->parallaxSy()}, map()->parallaxLoopX(), map()->parallaxLoopY());
    map()->parallaxNameModified().connect<&MapEditor::onParallaxNameModified>(this);
    // m_parallaxTexture.enableUpdates();
  } else if (map() && (!map()->parallaxShow() || map()->parallaxName().empty())) {
    m_parallaxTexture = ParallaxTexture();
  }

  if (!m_parallaxTexture) {
    return;
  }

  if (m_prisonMode != !m_parallaxTexture.areUpdatesEnabled()) {
    m_parallaxTexture.setUpdatesEnabled(!m_prisonMode);
  }

  if (m_parallaxTexture.width() != map()->width() || m_parallaxTexture.height() != map()->height()) {
    m_parallaxTexture.setSize(map()->width(), map()->height());
  }

  if (m_parallaxTexture.scroll().x() != map()->parallaxSx() || m_parallaxTexture.scroll().y() != map()->parallaxSy()) {
    m_parallaxTexture.setScroll(map()->parallaxSx(), map()->parallaxSy());
  }

  if (m_parallaxTexture.loopX() != map()->parallaxLoopX() || m_parallaxTexture.loopY() != map()->parallaxLoopY()) {
    m_parallaxTexture.setLoopX(map()->parallaxLoopX());
    m_parallaxTexture.setLoopY(map()->parallaxLoopY());
  }

  // TODO: Proper parallax implementation
  win->DrawList->AddImage(static_cast<ImTextureID>(m_parallaxTexture), win->ContentRegionRect.Min + ImVec2{0.f, 0.f},
                          win->ContentRegionRect.Min + (ImVec2{static_cast<float>(m_parallaxTexture.pixelWidth()), static_cast<float>(m_parallaxTexture.pixelHeight())} * m_mapScale));
}

void MapEditor::drawGrid(ImGuiWindow* win) {
  for (int y = tileSize() * m_mapScale; y < (map()->height() * tileSize()) * m_mapScale; y += tileSize() * m_mapScale) {
    win->DrawList->AddLine(win->ContentRegionRect.Min + ImVec2{0.f, static_cast<float>(y)}, win->ContentRegionRect.Min + ImVec2{(map()->width() * tileSize()) * m_mapScale, static_cast<float>(y)},
                           IM_COL32(10, 10, 10, 240), ImGui::GetDPIScaledValue(1.5f));
  }

  for (int x = tileSize() * m_mapScale; x < (map()->width() * tileSize()) * m_mapScale; x += tileSize() * m_mapScale) {
    win->DrawList->AddLine(win->ContentRegionRect.Min + ImVec2{static_cast<float>(x), 0.f}, win->ContentRegionRect.Min + ImVec2{static_cast<float>(x), (map()->height() * tileSize()) * m_mapScale},
                           IM_COL32(10, 10, 10, 240), ImGui::GetDPIScaledValue(1.5f));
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

    m_movingEvent->setX(m_tileCursor.tileX());
    m_movingEvent->setY(m_tileCursor.tileY());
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
  const bool wasCursorVisible = m_tileCursor.visible();

  if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_RightArrow) || ImGui::IsKeyPressed(ImGuiKey_UpArrow) || ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
    m_tileCursor.setKeyboardMode();
  } else if (std::fabs(ImGui::GetIO().MouseDelta.x) > 0.5f || std::fabs(ImGui::GetIO().MouseDelta.y) > 0.5f) {
    m_tileCursor.setMouseMode();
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

  if (ImGui::IsWindowHovered() && m_parent->editMode() == EditMode::Map) {
    m_tileCursor.update(m_mapScale, map()->width(), map()->height(), Database::instance()->system->tileSize(), win);
  } else if (ImGui::IsWindowHovered() && ImGui::IsMouseDown(ImGuiMouseButton_Left) && (m_parent->editMode() == EditMode::Event || m_movingEvent)) {
    m_tileCursor.update(m_mapScale, map()->width(), map()->height(), Database::instance()->system->tileSize(), win);
    handleEventDrag();
  } else if (m_scaleChanged || m_tileCursor.mode() == MapCursorMode::Keyboard) {
    m_tileCursor.update(m_mapScale, map()->width(), map()->height(), Database::instance()->system->tileSize(), win);
    handleEventDrag();
  }

  if (m_scaleChanged && ImGui::IsWindowHovered()) {
    ImGui::SetScrollX((win->ContentRegionRect.Min.x / 2) + ((m_tileCursor.absoluteX() * m_mapScale) - (win->ContentRegionRect.Max.x / 2)));
    ImGui::SetScrollY((win->ContentRegionRect.Min.y / 2) + ((m_tileCursor.absoluteY() * m_mapScale) - (win->ContentRegionRect.Max.y / 2)));
    m_tileCursor.setVisible(wasCursorVisible);
    m_scaleChanged = false;
  }

  if (m_parent->editMode() == EditMode::Event && m_tileCursor.mode() == MapCursorMode::Keyboard && (ImGui::IsKeyDown(ImGuiKey_LeftShift) || ImGui::IsKeyDown(ImGuiKey_RightShift)) &&
      (!m_movingEvent || !m_selectedEvent)) {
    const auto events = map()->eventsAt(m_tileCursor.tileX(), m_tileCursor.tileY());
    m_selectedEvent = map()->eventAt(m_tileCursor.tileX(), m_tileCursor.tileY());
    if (m_selectedEvent && m_selectedEvent->id() == 0) {
      m_selectedEvent = nullptr;
    }
    m_movingEvent = m_selectedEvent;
    if (m_movingEvent) {
      m_movingEventX = m_movingEvent->x();
      m_movingEventY = m_movingEvent->y();
    }
  } else if (m_parent->editMode() == EditMode::Event && m_tileCursor.mode() == MapCursorMode::Keyboard && (ImGui::IsKeyReleased(ImGuiKey_LeftShift) || ImGui::IsKeyReleased(ImGuiKey_RightShift))) {
    if (m_movingEvent) {
      m_movingEvent->setX(m_tileCursor.tileX());
      m_movingEvent->setY(m_tileCursor.tileY());
    }
  }

  if (m_selectedEvent && !m_movingEvent && m_selectedEvent->x() != m_tileCursor.tileX() && m_selectedEvent->y() != m_tileCursor.tileY()) {
    m_selectedEvent = nullptr;
  }

  if ((ImGui::IsMouseClicked(ImGuiMouseButton_Left) && m_parent->editMode() == EditMode::Event && (m_movingEvent || m_selectedEvent))) {
    auto event = map()->eventAt(m_tileCursor.tileX(), m_tileCursor.tileY());
    if (event == nullptr) {
      m_movingEvent = nullptr;
      m_selectedEvent = nullptr;
    } else {
      m_selectedEvent = event;
    }
    m_hasScrolled = true;
  }

  if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsWindowHovered() && m_parent->editMode() == EditMode::Event && m_movingEvent == nullptr) {
    m_selectedEvent = map()->eventAt(m_tileCursor.tileX(), m_tileCursor.tileY());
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
      m_selectedEvent->editor()->open();
    } else if (ImGui::IsWindowFocused()) {
      /* Prevent creating an event on top of the start event */
      if (const auto* tmp = map()->eventAt(tileCellX(), tileCellY()); !tmp || tmp->id() != 0) {
        /* TODO: Use temporary event object */
        const auto ev = map()->createNewEvent();
        ev->setX(tileCellX());
        ev->setY(tileCellY());
        ev->editor()->open();
      }
    }
  }

  if ((ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsMouseDragging(ImGuiMouseButton_Left)) && m_parent->editMode() == EditMode::Map &&
      (ImGui::IsWindowFocused() && ImGui::IsWindowHovered()) && map()) {
    // TODO: Figure out proper API for this, I'm not entirely convinced this is the best approach
    // const auto& tool = MapToolsManager::instance().currentTool();
    // if (tool) {
    //   tool->setPalettePenSize(m_parent->tilesetPicker().penSize());
    //   const auto tileData = tool->execute(-1, m_parent->tilesetPicker().penData());
    //   for (int y = 0; y < tool->height(); y++) {
    //     for (int x = 0; x < tool->width(); x++) {
    //       for (int z = 0; z < 6; ++z) {
    //         const int tileId = tileData[(z * tool->height() + y) * tool->width() + x];
    //         if (tileId == -1) {
    //           continue;
    //         }
    //         map()->setTileAt(tileId, m_tileCursor.tileX() + x, m_tileCursor.tileY() + y, z);
    //         m_tilemapView.setDirtyRect(m_tileCursor.tileX() + x, m_tileCursor.tileY() + y, tool->width(), tool->height());
    //         if (TileHelper::isAutoTile(tileId)) {
    //           updateAutotilesAroundPoint({m_tileCursor.tileX() + x, m_tileCursor.tileY() + y}, z);
    //         }
    //       }
    //     }
    //   }
    //
    //   updateAllAutotiles();
    // }

    const auto& penData = m_parent->tilesetPicker().penData();
    int layer = -2;
    if (!penData.empty()) {
      m_tilemapView.setTileDirty(0, 0);
      if (m_parent->tilesetPicker().isRegionMode()) {
        map()->setTileAt(penData[0][0], m_tileCursor.tileX(), m_tileCursor.tileY(), 5);
      } else {
        switch (m_parent->drawTool()) {
        case DrawTool::Pencil: {
          if (layer == -1) {
            for (int i = 0; i < 4; ++i) {
              if (penData[0][i] == -1) {
                continue;
              }
              map()->setTileAt(penData[0][i], m_tileCursor.tileX(), m_tileCursor.tileY(), i);
              updateAutotilesAroundPoint({m_tileCursor.tileX(), m_tileCursor.tileY()}, i);
            }
          } else {
            const int layerCount = layer == -2 ? 4 : 1;
            layer = layer == -2 ? 0 : layer;
            for (int i = 0; i < penData.size(); ++i) {
              for (int z = layer; z < layerCount; ++z) {
                if (penData[i][z] == -1) {
                  continue;
                }
                map()->setTileAt(penData[i][z], m_tileCursor.tileX(), m_tileCursor.tileY(), z);
                if (TileHelper::isAutoTile(penData[i][z])) {
                  updateAutotilesAroundPoint({m_tileCursor.tileX(), m_tileCursor.tileY()}, z);
                }
              }
            }
          }
        } break;
        case DrawTool::Rectangle:
          break;
        case DrawTool::Ellipse:
          break;
        case DrawTool::Flood_Fill:
          break;
        case DrawTool::Shadow_Pen:
          break;
        case DrawTool::Eraser:
          if (m_parent->tilesetPicker().isRegionMode()) {
            // Clear region tiles
            map()->setTileAt(0, m_tileCursor.tileX(), m_tileCursor.tileY(), 5);
          } else {
            for (int i = 0; i < 5; ++i) {
              map()->setTileAt(0, m_tileCursor.tileX(), m_tileCursor.tileY(), i);
              updateAutotilesAroundPoint({m_tileCursor.tileX(), m_tileCursor.tileY()}, i);
            }
          }
          break;
        }
      }
    }
  }

  if (((m_tileCursor.mode() == MapCursorMode::Keyboard && (ImGui::IsKeyReleased(ImGuiKey_LeftShift)) || ImGui::IsKeyReleased(ImGuiKey_RightShift)) || ImGui::IsMouseReleased(ImGuiMouseButton_Left)) &&
      m_parent->editMode() == EditMode::Event) {
    /* If we have a selected actor, and it's no longer in its original location, push it onto the undo stack
     * as an operation
     */
    if (m_movingEvent != nullptr && (m_movingEvent->x() != m_movingEventX || m_movingEvent->y() != m_movingEventY)) {
      // TODO: Actually implement undo
      m_parent->addUndo(std::make_shared<EventMoveUndoCommand>(m_movingEvent, m_movingEventX, m_movingEventY));
    }
    m_movingEvent = nullptr;
  }
}

void MapEditor::handleKeyboardShortcuts() {
  /* General */
  if (ImGui::IsKeyDown(ImGuiKey_Delete) || ImGui::IsKeyDown(ImGuiKey_Backspace)) {
    // TODO: Undo command
    if (ImGui::IsWindowFocused() && selectedEvent()) {
      m_parent->addUndo(std::make_shared<EventDeleteUndoCommand>(m_mapInfo->map(), m_selectedEvent));
      map()->deleteEvent(selectedEvent()->id());
      setSelectedEvent(nullptr);
    }
  }
  if (ImGui::IsKeyDown(ImGuiKey_LeftCtrl) || ImGui::IsKeyDown(ImGuiKey_RightCtrl)) {
    if (ImGui::IsKeyPressed(ImGuiKey_C)) {
      if (OREMapEventFormat == -1) {
        OREMapEventFormat = clip::register_format("application/ore-MapEvent");
      }
      if (ImGui::IsWindowFocused() && selectedEvent()) {
        clip::lock l;
        nlohmann::ordered_json pageJson = *m_selectedEvent;
        auto v = pageJson.dump();
        l.set_data(OREMapEventFormat, v.data(), v.size());
      }
    }
    if (ImGui::IsKeyPressed(ImGuiKey_X)) {
      if (OREMapEventFormat == -1) {
        OREMapEventFormat = clip::register_format("application/ore-MapEvent");
      }
      if (ImGui::IsWindowFocused() && selectedEvent()) {
        clip::lock l;
        nlohmann::ordered_json pageJson = *m_selectedEvent;
        auto v = pageJson.dump();
        l.set_data(OREMapEventFormat, v.data(), v.size());

        map()->deleteEvent(selectedEvent()->id());
        setSelectedEvent(nullptr);
      }
    }
    if (ImGui::IsKeyPressed(ImGuiKey_V)) {
      if (OREMapEventFormat == -1) {
        OREMapEventFormat = clip::register_format("application/ore-MapEvent");
      }
      if (ImGui::IsWindowFocused() && !selectedEvent() && selectedEvent() == nullptr) {
        clip::lock l;
        if (l.is_convertible(OREMapEventFormat)) {
          auto len = l.get_data_length(OREMapEventFormat);
          std::string page;
          page.resize(len);
          if (l.get_data(OREMapEventFormat, page.data(), len)) {
            // Parse from clipboard
            nlohmann::ordered_json pageJson = nlohmann::ordered_json::parse(page);
            Event pastedEvent = pageJson.get<Event>();

            // Set properties
            pastedEvent.setId(map()->findOrMakeFreeId());
            pastedEvent.setX(tileCellX());
            pastedEvent.setY(tileCellY());

            map()->createEventFromTemplate(pastedEvent);
          }
        }
      }
    }
  }
}

void MapEditor::updateAllAutotiles() {
  const auto rect = mapRect();
  updateAutotilesInRect(rect, 0);
  updateAutotilesInRect(rect, 1);
}

void MapEditor::updateAutotilesInRect(const Rect& rect, const int layer) {
  for (int y = 0; y < rect.height(); ++y) {
    for (int x = 0; x < rect.width(); ++x) {
      int flags = 0x10 | 0x08 | 0x01;
      if (x != rect.width()) {
        flags = (x == 0 ? 0x40 | 0x04 | 0x02 : 0xFF);
      }

      if (y == rect.height()) {
        flags &= 0x20 | 0x02 | 0x01;
      } else if (y == 0) {
        flags &= 0x80 | 0x08 | 0x04;
      }

      Point p{rect.left() + x, rect.top() + y};
      if (!isMapPointValid(p)) {
        break;
      }
      updateAutotile(p, layer, flags);
    }
  }
}

void MapEditor::updateAutotile(const Point& point, const int layer, const int flags) {
  if (isRegionMode() || !isMapPointValid(point)) {
    return;
  }

  auto tileId = readMapData(point, layer);
  if (TileHelper::isFloorTypeAutotile(tileId)) {
    tileId = updateFloorTypeAutotile(point, layer, flags);
  } else if (TileHelper::isWallTypeAutotile(tileId)) {
    tileId = updateWallTypeAutotile(point, layer, flags);
  } else if (TileHelper::isWaterfallTile(tileId)) {
    tileId = updateWaterfallTypeAutotile(point, layer, flags);
  }

  writeMapData(point, layer, tileId);

  if (layer == 0 && (flags & (0x10 | 0x08 | 0x01))) {
    updateShadowData(point);
  }
}

void MapEditor::updateAutotilesAroundPoint(const Point& point, const int layer) {
  updateAutotile(point, layer, 0xFF);
  updateAutotile(Point{point.x(), point.y() - 1}, layer, 0x80 | 0x08 | 0x04);
  updateAutotile(Point{point.x() - 1, point.y()}, layer, 0x40 | 0x04 | 0x02);
  updateAutotile(Point{point.x(), point.y() + 1}, layer, 0x20 | 0x02 | 0x01);
  updateAutotile(Point{point.x() + 1, point.y()}, layer, 0x10 | 0x08 | 0x01);
  updateAutotile(Point{point.x() + 1, point.y() - 1}, layer, 0x08);
  updateAutotile(Point{point.x() - 1, point.y() - 1}, layer, 0x04);
  updateAutotile(Point{point.x() - 1, point.y() + 1}, layer, 0x02);
  updateAutotile(Point{point.x() + 1, point.y() + 1}, layer, 0x01);
}

void MapEditor::updateShadowData(const Point& point) {
  const int tileId = (isGroundTile(point, 0) && isShadowingTile(Point{point.x() - 1, point.y()}, 0) && isShadowingTile(Point{point.x() - 1, point.y() - 1}, 0)) ? 5 : 0;
  writeMapData(point, 4, tileId);
}

int MapEditor::updateFloorTypeAutotile(const Point& point, const int layer, const int flags) const {
  const auto tileId = readMapData(point, layer);
  const auto kind = TileHelper::getAutoTileKind(tileId);
  const auto shape = TileHelper::getAutoTileShape(tileId);
  const auto dir = TileHelper::floorShapeToDir(shape);
  const auto leftTop = makeDirectionBit(Point{point.x() - 1, point.y() - 1}, tileId, layer, flags & 0x01, false);
  const auto rightTop = makeDirectionBit(Point{point.x() + 1, point.y() - 1}, tileId, layer, flags & 0x02, false);
  const auto rightBottom = makeDirectionBit(Point{point.x() + 1, point.y() + 1}, tileId, layer, flags & 0x04, false);
  const auto leftBottom = makeDirectionBit(Point{point.x() - 1, point.y() + 1}, tileId, layer, flags & 0x08, false);
  const auto leftMiddle = makeDirectionBit(Point{point.x() - 1, point.y()}, tileId, layer, flags & 0x10, false);
  const auto topMiddle = makeDirectionBit(Point{point.x(), point.y() - 1}, tileId, layer, flags & 0x20, false);
  const auto rightMiddle = makeDirectionBit(Point{point.x() + 1, point.y()}, tileId, layer, flags & 0x40, false);
  const auto bottomMiddle = makeDirectionBit(Point{point.x(), point.y() + 1}, tileId, layer, flags & 0x80, false);
  const auto newShape = TileHelper::floorDirToShape(rightBottom | rightTop | leftTop | leftBottom | leftMiddle | topMiddle | rightMiddle | bottomMiddle | (dir & ~flags));

  return TileHelper::makeAutoTileId(kind, newShape);
}

int MapEditor::updateWallTypeAutotile(const Point& point, const int layer, const int flags) const {
  const int tileId = readMapData(point, layer);
  const int autotileKind = TileHelper::getAutoTileKind(tileId);
  const int autotileShape = TileHelper::getAutoTileShape(tileId);
  const int direction = TileHelper::wallShapeToDir(autotileShape);

  const int yCoord = point.y();
  const int xCoord = point.x();

  int tmpYStart = yCoord;
  while (isSameKindTile(Point{xCoord, tmpYStart--}, layer, tileId))
    ;

  int tmpYEnd = yCoord;
  while (isSameKindTile(Point{xCoord, tmpYEnd++}, layer, tileId))
    ;

  bool hasSameKindLeft = false;
  bool hasSameKindRight = false;

  if (isSameKindTile(Point{xCoord - 1, yCoord}, layer, tileId)) {
    hasSameKindLeft = !isSameKindTile(Point{xCoord - 1, tmpYStart}, layer, tileId) || !isSameKindTile(Point{xCoord - 1, tmpYEnd}, layer, tileId);
  }

  if (isSameKindTile(Point{xCoord + 1, yCoord}, layer, tileId)) {
    hasSameKindRight = !isSameKindTile(Point{xCoord + 1, tmpYStart}, layer, tileId) || !isSameKindTile(Point{xCoord + 1, tmpYEnd}, layer, tileId);
  }

  if (TileHelper::isWallSideTile(tileId)) {
    if (!hasSameKindLeft) {
      hasSameKindLeft = !isWallOrRoofTile(Point{xCoord - 1, yCoord}, layer) || !isWallOrRoofTile(Point{xCoord - 1, tmpYStart}, layer) || !isWallOrRoofTile(Point{xCoord - 1, tmpYEnd}, layer);
    }

    if (!hasSameKindRight) {
      hasSameKindRight = !isWallOrRoofTile(Point{xCoord + 1, yCoord}, layer) || !isWallOrRoofTile(Point{xCoord + 1, tmpYStart}, layer) || !isWallOrRoofTile(Point{xCoord + 1, tmpYEnd}, layer);
    }
  }

  int updatedDirection = (direction & ~flags) & ~0x10;
  if (!hasSameKindLeft) {
    updatedDirection = (direction & ~flags) | 0x10;
  }
  updatedDirection &= ~0x40;
  if (!hasSameKindRight) {
    updatedDirection |= 0x40;
  }

  const int northDirectionBit = makeDirectionBit(Point{xCoord, yCoord - 1}, tileId, layer, flags & 0x20, true);
  const int southDirectionBit = makeDirectionBit(Point{xCoord, yCoord + 1}, tileId, layer, flags & 0x80, true);

  const int shape = TileHelper::wallDirToShape(southDirectionBit | northDirectionBit | updatedDirection);
  return TileHelper::makeAutoTileId(autotileKind, shape);
}

int MapEditor::updateWaterfallTypeAutotile(const Point& point, const int layer, const int flags) const {
  const auto tileId = readMapData(point, layer);
  const auto kind = TileHelper::getAutoTileKind(tileId);
  const auto shape = TileHelper::getAutoTileShape(tileId);
  const auto dir = TileHelper::waterfallShapeToDir(shape);
  const auto x = point.x();
  const auto y = point.y();
  const auto left = makeDirectionBit(Point{x - 1, y}, tileId, layer, flags & 0x10, false);
  const auto right = makeDirectionBit(Point{x + 1, y}, tileId, layer, flags & 0x40, false);
  return TileHelper::makeAutoTileId(kind, TileHelper::waterfallDirToShape(left | right | (dir & ~flags)));
}

int MapEditor::makeDirectionBit(const Point& nextPos, const int tileId, const int layer, const int flags, const bool skipBorder) const {
  int ret = 0;
  if (flags) {
    const auto nextTileId = readMapData(nextPos, layer);
    if (nextTileId < 0) {
      return 0;
    }
    ret = flags;
    if (!skipBorder) {
      ret = 0;
      if (TileHelper::shouldCreateBorder(tileId, nextTileId)) {
        ret = flags;
      }
    }
  }
  return ret;
}

bool MapEditor::isWallOrRoofTile(const Point& p, const int layer) const { return TileHelper::isWallOrRoofTile(readMapData(p, layer)); }

bool MapEditor::isGroundTile(const Point& p, const int layer) const { return TileHelper::isGroundTile(readMapData(p, layer)); }

bool MapEditor::isShadowingTile(const Point& p, const int layer) const { return TileHelper::isShadowingTile(readMapData(p, layer)); }

bool MapEditor::isSameKindTile(const Point& p, const int layer, const int tileId) const { return TileHelper::isSameKindTile(readMapData(p, layer), tileId); }

void MapEditor::draw(const bool closeRequested) {
  if (!m_checkeredBack) {
    m_checkeredBack = CheckerboardTexture(64, 64, CellSizes::_48, 255, 220);
  }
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

  if (map() && !closeRequested) {
    for (auto& event : map()->events()) {
      if (!event || event->id() == 0) {
        continue;
      }
      event->editor()->draw();
    }
  }

  ImGui::SetNextWindowSizeConstraints(ImGui::GetDPIScaledSize(320, 240 + ImGui::GetMinimumPanelHeight()), {FLT_MAX, FLT_MAX});
  if (ImGui::Begin((tr("Map Editor") + "###mapeditor").c_str(), nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
    ImGui::BeginChild("##mapcontent_child", {ImGui::GetContentRegionAvail().x, ImGui::GetContentRegionAvail().y - (ImGui::GetFrameHeightWithSpacing() * 1.5f)}, 0,
                      ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoNav);
    {
      if (ImGui::IsWindowHovered()) {
        // Keep mapScale to a quarter step
        if (ImGui::IsKeyDown(ImGuiKey_MouseWheelY) && ImGui::IsKeyDown(ImGuiKey_LeftCtrl)) {
          m_mapScale += ImGui::GetIO().MouseWheel * 0.25f;
          m_scaleChanged = true;
        }

        m_mapScale = roundToNearestQuarter(m_mapScale);
        m_mapScale = std::clamp(m_mapScale, .25f, 4.f);
      }

      // Keep mapScale to a quarter step
      if (m_scaleChanged) {
        m_tileCursor.update(m_mapScale, map()->width(), map()->height(), Database::instance()->system->tileSize(), ImGui::GetCurrentWindow());
      }
      // We don't want to align the scroll position while the cursor is in keyboard mode otherwise the view won't track the tile cursor
      if (map()) {
        const float mapW = (m_tempMapWidth * tileSize()) * m_mapScale;
        const float mapH = (m_tempMapHeight * tileSize()) * m_mapScale;

        if (m_checkeredBack.width() != mapW && m_scaleChanged) {
          m_checkeredBack.setWidth(mapW);
        }

        if (m_checkeredBack.height() != mapH && m_scaleChanged) {
          m_checkeredBack.setHeight(mapH);
        }

        ImGuiWindow* win = ImGui::GetCurrentWindow();
        if (!(ImGui::GetCurrentContext()->CurrentItemFlags & ImGuiItemFlags_Disabled)) {
          handleMouseInput(win);
          handleKeyboardShortcuts();
        }
        const auto mapSize = ImVec2{mapW, mapH};
        ImGui::Dummy(mapSize);

        win->DrawList->AddImage(static_cast<ImTextureID>(m_checkeredBack), win->WorkRect.Min, win->WorkRect.Min + mapSize);

        if (ImGui::BeginPopupContextWindow()) {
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
        win->DrawList->AddImage(m_tilemapView.lowerTiles().get(), win->WorkRect.Min + ImVec2{0, 0}, win->WorkRect.Min + size);
        if (prisonMode()) {
          win->DrawList->AddImage(m_tilemapView.upperTiles().get(), win->WorkRect.Min + ImVec2{0, 0}, win->WorkRect.Min + size);
        }

        for (const auto sortedEvents = prisonMode() ? map()->getSorted() : map()->getRenderSorted(); const auto& event : sortedEvents) {
          if (!event) {
            continue;
          }

          const auto evX = (event->renderer()->x() * tileSize()) * m_mapScale;
          const auto evY = (event->renderer()->y() * tileSize()) * m_mapScale;
          const auto tileSize = m_tileCursor.tileSize() * m_mapScale;
          if (m_selectedEvent == event && !m_hasScrolled) {
            ImGui::SetScrollX((win->ContentRegionRect.Min.x / 2) + (evX - (win->ContentRegionRect.Max.x / 2)));
            ImGui::SetScrollY((win->ContentRegionRect.Min.y / 2) + (evY - (win->ContentRegionRect.Max.y / 2)));
            m_hasScrolled = true;
          }
          const auto min = win->ContentRegionRect.Min + ImVec2{static_cast<float>(evX), static_cast<float>(evY)};
          const auto max = min + ImVec2{tileSize, tileSize};
          const bool isHovered = event->x() == tileCellX() && event->y() == tileCellY();
          const bool updateOnly =
              !((min.x > win->ClipRect.Min.x - tileSize && max.x < win->ClipRect.Max.x + tileSize) || (min.y > win->ClipRect.Min.y - tileSize && max.y < win->ClipRect.Max.y + tileSize));
          if (auto* renderer = static_cast<MapEvent*>(event->renderer())) {
            renderer->setMapEditor(this);
            renderer->draw(m_mapScale, isHovered, m_selectedEvent == event, m_parent->editMode() != EditMode::Event || event->id() == 0, updateOnly);
          }
        }

        if (!m_prisonMode) {
          win->DrawList->AddImage(m_tilemapView.upperTiles().get(), win->ContentRegionRect.Min + ImVec2{0, 0}, win->ContentRegionRect.Min + size);
        }

        if (m_prisonMode) {
          // drawGrid(win);
        }
        if (ImGui::IsWindowHovered() || m_parent->editMode() == EditMode::Event) {
          m_tileCursor.draw(win);
        }

        // ORE_CHECK_DEBUG_BEGIN()
        // win->DrawList->AddImage(m_tilemapView.debugTexture().get(), win->WorkRect.Min + ImVec2{0, 0}, win->WorkRect.Min + size);
        // ORE_CHECK_DEBUG_END()

        // if (m_tileCursor.mode() != MapCursorMode::Keyboard && !m_scaleChanged) {
        //   static float tempX = win->Scroll.x;
        //   if (fabs(win->Scroll.x - tempX) > (m_tileCursor.tileSize() * m_mapScale) / 2 || !ImGui::IsKeyDown(ImGuiKey_MouseWheelX)) {
        //     win->Scroll.x = m_tileCursor.alignCoord(win->Scroll.x + (m_tileCursor.tileSize() * m_mapScale) / 2);
        //     tempX = win->Scroll.x;
        //   }
        //   static float tempY = win->Scroll.y;
        //   if (fabs(win->Scroll.y - tempY) > (m_tileCursor.tileSize() * m_mapScale) / 2 || !ImGui::IsKeyDown(ImGuiKey_MouseWheelY)) {
        //     win->Scroll.y = m_tileCursor.alignCoord(win->Scroll.y + (m_tileCursor.tileSize() * m_mapScale) / 2);
        //     tempY = win->Scroll.y;
        //   }
        // }
      }
    }
    ImGui::EndChild();
    ImGui::BeginChild("##map_editor_bottom_panel", ImVec2{}, ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding,
                      ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    {
      {
        ImGui::VBoxLayout mainLayout("##map_editor_bottom_panel_layout", ImGui::GetContentRegionAvail(), 0);
        mainLayout.addStretch(0.5f);
        {
          ImGui::HBoxLayout innerLayout("##map_editor_bottom_panel_inner_layout", {-1, 0}, 0);
          ImGui::AlignTextToFramePadding();
          ImGui::TextUnformatted(trNOOP("Scale:"));
          if (ImGui::SliderFloat("##map_scale", &m_mapScale, 0.25f, 4.f, "%.02f")) {
            m_mapScale = roundToNearestQuarter(m_mapScale);
          }
          innerLayout.addStretch();
          // TL-NOTE: The braces denote the tile ID x and y positions, they get replaced at runtime with those values
          std::string fmt = trFormat("Tile {}, ({}, {})", m_tilemapView.tileId(m_tileCursor.tileX(), m_tileCursor.tileY(), 0), m_tileCursor.tileX(), m_tileCursor.tileY());
          if (map()) {
            if (const auto ev =
                    std::ranges::find_if(map()->events(), [&](const std::optional<Event>& e) { return e && e->id() != 0 && m_tileCursor.tileX() == e->x() && m_tileCursor.tileY() == e->y(); });
                ev != map()->events().end()) {
              fmt += std::format(" {} ({:03})", (*ev)->name(), (*ev)->id());
            }
          }
          ImGui::TextUnformatted(fmt.c_str());
        }
        mainLayout.addStretch(0.5f);
      }
    }
    ImGui::EndChild();
  }
  ImGui::End();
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
  auto flags = m_tilemapView.tilesetFlags();
  return std::ranges::any_of(m_tilemapView.layeredTiles(x, y), [&bit, &flags](const auto& tileId) { return (flags[tileId].value_or(0) & bit) != 0; });
}

bool MapEditor::isLadder(const double x, const double y) const { return isValid(x, y) && checkLayeredTilesFlags(x, y, static_cast<int>(TileFlags::Ladder)); }

bool MapEditor::isBush(const double x, const double y) const { return isValid(x, y) && checkLayeredTilesFlags(x, y, static_cast<int>(TileFlags::Bush)); }

bool MapEditor::isCounter(const double x, const double y) const { return isValid(x, y) && checkLayeredTilesFlags(x, y, static_cast<int>(TileFlags::Counter)); }

bool MapEditor::isDamageFloor(const double x, const double y) const { return isValid(x, y) && checkLayeredTilesFlags(x, y, static_cast<int>(TileFlags::Damage)); }