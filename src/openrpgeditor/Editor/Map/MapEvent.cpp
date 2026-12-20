#include "Editor/Map/MapEvent.hpp"

#include "Editor/App/GameClock.hpp"
#include "Editor/Map/Tilemap/ITileView.hpp"

#include "Editor/App/MainWindow.hpp"
#include "Editor/Map/MapEditor.hpp"
#include "Editor/Project/ResourceManager.hpp"

#include "Editor/Graphics/Texture.hpp"
#include "Utils/JavaMath.hpp"

#include "Database/EventCommands/MovementRoute/BlendMode.hpp"
#include "Database/EventCommands/MovementRoute/ChangeOpacity.hpp"
#include "Database/EventCommands/MovementRoute/Jump.hpp"
#include "Database/EventCommands/MovementRoute/PlaySE.hpp"
#include "Database/EventCommands/MovementRoute/Speed.hpp"
#include "Database/EventCommands/MovementRoute/Wait.hpp"
#include "imgui.h"
#include "imgui_internal.h"

#define _USE_MATH_DEFINES
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"

#include <math.h>

uint32_t MapEvent::mSpriteId = 0;

MapEvent::MapEvent(Event* event)
: m_event(event) {
  setWorld(&m_world);
  setupPageSettings();
  locate(m_event->x(), m_event->y());
}

double oscillate(const double minValue, const double maxValue, const double period, const double currentTime) {
  const double rangeDelta = maxValue - minValue;
  const double phase = (sin(2 * M_PI * currentTime / period) + 1) / 2;
  return minValue + phase * rangeDelta;
}

void MapEvent::draw(const float mapScale, const bool isHovered, const bool selected, const bool halfAlpha, const bool updateOnly) {
  if (!m_mapEditor || !page()) {
    return;
  }
  if (!m_signalConnected) {
    m_event->modified().connect<&MapEvent::onModified>(this);
    m_signalConnected = true;
  }

  if ((!page()->walkAnime() && page()->moveType() != MoveType::Custom) || m_mapEditor->prisonMode()) {
    locate(m_event->x(), m_event->y());
    m_direction = page()->image().direction();
  }

  if (!m_mapEditor->prisonMode() && m_event->id() != 0) {
    // Once for each of the game's frames, at its fixed 60 a second, whatever the editor's frame rate
    for (int frame = 0; frame < GameClock::frames(); ++frame) {
      update();
    }
  }

  if (updateOnly) {
    return;
  }
  const bool hasCharacterSheet = !page()->image().characterName().empty();
  const bool isTile = page()->image().tileId() > 0;
  const int characterIndex = page()->image().characterIndex();
  const Direction direction = this->direction();
  const ImGuiWindow* win = ImGui::GetCurrentWindow();
  constexpr ImU32 NormalOutlineCol = 0xFF000000;
  constexpr ImU32 NormalBorderCol = 0xFFFFFFFF;

  ImU32 outlineCol = NormalOutlineCol;
  ImU32 borderCol = NormalBorderCol;

  ImU32 bgColor = 0x7f000000;
  ImU32 imageColor = 0xFFFFFFFF;
  if (selected) {
    const ImU8 r = static_cast<ImU8>(oscillate(0.5, 1.0, 2.0, ImGui::GetTime()) * 255.f);
    bgColor &= 0xFFFFFF00;
    bgColor |= r;
    imageColor = (0xFF << 24) | (r << 16) | (r << 8) | (r << 0);
  }

  if (halfAlpha) {
    outlineCol &= 0x00FFFFFF;
    outlineCol |= (127 << 24);
    borderCol &= 0x00FFFFFF;
    borderCol |= (127 << 24);
    bgColor &= 0x00FFFFFF;
    bgColor |= (63 << 24);
    imageColor &= 0x00FFFFFF;
    imageColor |= (127 << 24);
  }

  auto eventX = static_cast<float>(m_realX * m_mapEditor->tileSize()) * mapScale;
  auto eventY = static_cast<float>(m_realY * m_mapEditor->tileSize()) * mapScale;
  eventX += win->ContentRegionRect.Min.x;
  eventY += win->ContentRegionRect.Min.y;
  const auto eventS = m_mapEditor->tileSize() * mapScale;
  auto evMin = ImVec2{eventX, eventY};
  auto evMax = ImVec2{(eventX + eventS), (eventY + eventS)};

  const auto outerThickness = ImGui::GetScaledValue(2.0f);
  const auto innerThickness = ImGui::GetScaledValue(1.5f);

  // A tile image comes from the tileset of the event's own map (MV: maps[mapId].tilesetId), which can
  // differ from the map that was current when the page was set up, or change afterwards.
  if (isTile && m_mapEditor->map() && m_mapEditor->map()->tilesetId() != m_sheetTilesetId) {
    m_sheetTilesetId = m_mapEditor->map()->tilesetId();
    m_characterSheet = CharacterSheet(page()->image().characterName(), page()->image().tileId(), m_sheetTilesetId);
  }

  // MV's EventPanel: a box inset 4 px into the tile at 100%, scaling with the map zoom (jailed mode
  // and the player start). Game preview keeps its fixed inset for events without an image.
  const bool jailed = m_mapEditor->prisonMode() || m_event->id() == 0;
  const bool boxed = jailed || ((!hasCharacterSheet || !m_characterSheet) && !isTile);
  const ImVec2 inset = jailed ? ImVec2{4.f * mapScale, 4.f * mapScale} : ImGui::GetScaledSize(4, 4);
  const ImVec2 boxMin = evMin + inset;
  const ImVec2 boxMax = evMax - inset;
  if (boxed && (jailed || mapScale > 0.5f)) {
    win->DrawList->AddRectFilled(boxMin, boxMax, bgColor);
  }

  if (!jailed) {
    // Game preview: the sprite as the game draws it.
    if (mapScale > 0.5f) {
      if (hasCharacterSheet && !isTile && m_characterSheet) {
        auto [min, max] = m_characterSheet.getRectForCharacter(characterIndex, pattern(), direction);

        evMin.x -= ((static_cast<float>(m_characterSheet.characterWidth()) - m_mapEditor->tileSize()) / 2.f) * mapScale;
        evMax.x += ((static_cast<float>(m_characterSheet.characterWidth()) - m_mapEditor->tileSize()) / 2.f) * mapScale;
        evMin.y -= (static_cast<float>(m_characterSheet.characterHeight()) - m_mapEditor->tileSize()) * mapScale;
        win->DrawList->AddImage(m_characterSheet.texture(), evMin, evMax, min, max, imageColor);
      } else if (m_mapEditor->map() && isTile && m_characterSheet) {
        const auto& [min, max] = m_characterSheet.getRectForTile(page()->image().tileId());
        win->DrawList->AddImage(m_characterSheet, evMin, evMax, min, max, imageColor);
      }
    }
  } else if (eventS >= 16.f && m_characterSheet && (isTile || hasCharacterSheet)) {
    // MV's EventImageClip: one frame at its own size (times the map zoom), centered on the tile and
    // clipped to the inside of the box. The frame is cropped, never scaled down to fit.
    SimpleRect uv;
    ImVec2 frameSize;
    if (isTile) {
      uv = m_characterSheet.getRectForTile(page()->image().tileId());
      frameSize = {static_cast<float>(ITileView::projectTileSize()), static_cast<float>(ITileView::projectTileSize())};
    } else {
      uv = m_characterSheet.getRectForCharacter(characterIndex, m_originalPattern, direction);
      frameSize = {static_cast<float>(m_characterSheet.characterWidth()), static_cast<float>(m_characterSheet.characterHeight())};
    }
    const ImVec2 center = (evMin + evMax) * 0.5f;
    const ImVec2 half = frameSize * mapScale * 0.5f;
    const ImVec2 border{ImGui::GetScaledValue(1.f), ImGui::GetScaledValue(1.f)};
    win->DrawList->PushClipRect(boxMin + border, boxMax - border, true);
    win->DrawList->AddImage(m_characterSheet, center - half, center + half, uv.min, uv.max, imageColor);
    win->DrawList->PopClipRect();
  }

  if (boxed) {
    win->DrawList->AddRect(boxMin, boxMax, outlineCol, 0, 0, outerThickness);
    win->DrawList->AddRect(boxMin, boxMax, borderCol, 0, 0, innerThickness);
  }
}

void MapEvent::setMapEditor(MapEditor* mapEditor) {
  m_mapEditor = mapEditor;
  m_world.mapEditor = mapEditor;
  m_prisonMode = !m_mapEditor || m_mapEditor->prisonMode();
}

bool MapEvent::World::isValid(const double x, const double y) const { return mapEditor && mapEditor->isValid(x, y); }
bool MapEvent::World::isPassable(const double x, const double y, const Direction d) const { return mapEditor && mapEditor->isPassable(x, y, d); }
bool MapEvent::World::isCollidedWithCharacters(const double x, const double y, const GameCharacter& self) const {
  // Events on the same level as characters block them, unless they can be walked through
  if (!mapEditor) {
    return false;
  }
  const auto events = mapEditor->eventsAtNoThrough(static_cast<int>(x), static_cast<int>(y));
  return std::ranges::any_of(events, [&](Event* e) {
    const auto* renderer = &MapEvent::forEvent(e);
    return renderer != &self && renderer->page() && renderer->page()->priorityType() == EventPriority::Same_as_characters;
  });
}
double MapEvent::World::roundX(const double x) const { return mapEditor ? mapEditor->roundX(x) : x; }
double MapEvent::World::roundY(const double y) const { return mapEditor ? mapEditor->roundY(y) : y; }
double MapEvent::World::deltaX(const double x1, const double x2) const { return mapEditor ? mapEditor->deltaX(x1, x2) : x1 - x2; }
double MapEvent::World::deltaY(const double y1, const double y2) const { return mapEditor ? mapEditor->deltaY(y1, y2) : y1 - y2; }
// The tile cursor stands in for the player
double MapEvent::World::playerX() const { return mapEditor ? mapEditor->tileCellX() : 0; }
double MapEvent::World::playerY() const { return mapEditor ? mapEditor->tileCellY() : 0; }
bool MapEvent::World::isLadder(const double x, const double y) const { return mapEditor && mapEditor->isLadder(x, y); }
bool MapEvent::World::isBush(const double x, const double y) const { return mapEditor && mapEditor->isBush(x, y); }

void MapEvent::clearPageSettings() {
  m_moveType = MoveType::Fixed;
  m_trigger = EventTriggerType::Action_Button;
  setThrough(true);
}

void MapEvent::rebind(Event* event) {
  m_event = event;
  m_signalConnected = false;
  clearPageSettings();
  const auto page = m_page;
  setPage(-1);
  setPage(page);
}

MapEvent& MapEvent::forEvent(Event* event) { return static_cast<EventEditor*>(event->editor())->preview(); }

double MapEvent::scrolledX() const { return m_mapEditor->adjustX(m_realX); }
double MapEvent::scrolledY() const { return m_mapEditor->adjustY(m_realY); }

bool MapEvent::isNearTheScreen() const {
  double gw = ImGui::GetCurrentWindow()->ClipRect.Max.x;
  double gh = ImGui::GetCurrentWindow()->ClipRect.Max.y;
  double tw = m_mapEditor->tileSize();
  double th = m_mapEditor->tileSize();

  double px = scrolledX() * tw + tw / 2 - gw / 2;
  double py = scrolledY() * th + th / 2 - gh / 2;

  return px >= -gw && px <= gw && py >= -gh && py <= gh;
}