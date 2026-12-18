#include "Editor/Events/MovementRoutePreview.hpp"

#include "Database/Database.hpp"
#include "Database/EventCommands/MovementRoute/ChangeImage.hpp"
#include "Database/EventCommands/MovementRoute/Jump.hpp"
#include "Database/EventCommands/MovementRoute/MoveDown.hpp"
#include "Database/EventCommands/MovementRoute/MoveLeft.hpp"
#include "Database/EventCommands/MovementRoute/MoveRight.hpp"
#include "Database/EventCommands/MovementRoute/MoveUp.hpp"
#include "Database/EventCommands/MovementRoute/Speed.hpp"
#include "Database/EventCommands/MovementRoute/Wait.hpp"
#include "Database/Map.hpp"
#include "Database/MovementRoute.hpp"
#include "Editor/App/GameClock.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"

#include "IconsFontAwesome6.h"

#include <imgui_internal.h>
#include "orei18n.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <format>

namespace {
// The size of a tile in the game, which the scale is relative to
// A tile in the game, in pixels: the project's tile size
float gameTileSize() { return static_cast<float>(ITileView::projectTileSize()); }
constexpr float MinimumScale = 0.25f;
constexpr float MaximumScale = 4.f;

float toQuarterStep(const float scale) { return std::clamp(std::round(scale * 4.f) / 4.f, MinimumScale, MaximumScale); }

Point offset(const Direction direction) {
  switch (direction) {
  case Direction::Down:
    return {0, 1};
  case Direction::Left:
    return {-1, 0};
  case Direction::Right:
    return {1, 0};
  case Direction::Up:
    return {0, -1};
  default:
    return {0, 0};
  }
}

ImU32 withAlpha(const ImU32 color, const float alpha) {
  ImVec4 c = ImGui::ColorConvertU32ToFloat4(color);
  c.w *= alpha;
  return ImGui::ColorConvertFloat4ToU32(c);
}

// The path's colors, readable over any tiles under the dimming
constexpr ImU32 PathColor = IM_COL32(110, 200, 255, 255);
constexpr ImU32 SelectedColor = IM_COL32(255, 210, 70, 255);
constexpr ImU32 OutlineColor = IM_COL32(0, 0, 0, 200);
constexpr ImU32 BlockedColor = IM_COL32(255, 80, 80, 255);
constexpr ImU32 UnknownColor = IM_COL32(220, 150, 255, 255);
constexpr ImU32 StartColor = IM_COL32(90, 220, 120, 255);

// How far along from its tile to the next a move's arrow reaches
constexpr float MoveArrowReach = 0.82f;

// The control point of a jump's arc, higher the farther it goes
ImVec2 jumpControl(const ImVec2& from, const ImVec2& to, const float tile) {
  const float distance = std::sqrt(ImLengthSqr(to - from));
  return (from + to) * 0.5f - ImVec2{0.f, std::max(tile * 0.8f, distance * 0.5f)};
}

float distanceToSegment(const ImVec2& point, const ImVec2& a, const ImVec2& b) {
  const ImVec2 ab = b - a;
  const float lengthSqr = ImLengthSqr(ab);
  const float t = lengthSqr > 0.f ? std::clamp(ImDot(point - a, ab) / lengthSqr, 0.f, 1.f) : 0.f;
  return std::sqrt(ImLengthSqr(point - (a + ab * t)));
}

void drawArrowHead(ImDrawList* drawList, const ImVec2& tip, const ImVec2& direction, const float size, const ImU32 color) {
  const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y);
  if (length <= 0.f) {
    return;
  }
  const ImVec2 forward = direction / length;
  const ImVec2 side{-forward.y, forward.x};
  drawList->AddTriangleFilled(tip, tip - forward * size + side * size * 0.6f, tip - forward * size - side * size * 0.6f, color);
}
} // namespace

void MovementRoutePreview::setMap(const Map* map) {
  if (m_map == map) {
    return;
  }
  m_map = map;
  m_passage.clear();
  m_path.clear();
  m_pathTo = {-1, -1};
  m_startOverride.reset();
  m_scrollToStart = true;
  m_playing = false;
  refreshBlockingEvents();
}

void MovementRoutePreview::setStartOverride(const std::optional<Point>& start) {
  if (m_startOverride == start) {
    return;
  }
  m_startOverride = start;
  m_scrollToStart = true;
}

void MovementRoutePreview::setCharacter(const Character& character) {
  if (m_character.position != character.position || m_character.positionKnown != character.positionKnown) {
    m_scrollToStart = true;
  }
  const bool eventChanged = m_character.eventId != character.eventId;
  m_character = character;
  if (eventChanged) {
    refreshBlockingEvents();
  }
}

uint8_t MovementRoutePreview::directionBit(const Direction d) {
  switch (d) {
  case Direction::Down:
    return 1;
  case Direction::Left:
    return 2;
  case Direction::Right:
    return 4;
  case Direction::Up:
    return 8;
  default:
    return 0;
  }
}

void MovementRoutePreview::refreshPassage() {
  m_world.passage = &m_passage;
  if (!m_map) {
    m_passage.clear();
    return;
  }
  const size_t count = static_cast<size_t>(m_map->width()) * static_cast<size_t>(m_map->height());
  if (m_passage.size() == count) {
    return;
  }
  // Tried again next frame until the tileset has loaded
  if (m_tilemap.tilesetFlags().empty()) {
    return;
  }
  m_passage.assign(count, 0);
  for (int y = 0; y < m_map->height(); ++y) {
    for (int x = 0; x < m_map->width(); ++x) {
      uint8_t bits = 0;
      for (const Direction d : {Direction::Down, Direction::Left, Direction::Right, Direction::Up}) {
        if (m_tilemap.isPassable(x, y, static_cast<int>(d))) {
          bits |= directionBit(d);
        }
      }
      m_passage[static_cast<size_t>(y) * static_cast<size_t>(m_map->width()) + static_cast<size_t>(x)] = bits;
    }
  }
}

void MovementRoutePreview::refreshBlockingEvents() {
  m_world.map = m_map;
  m_world.blockingEvents.clear();
  if (!m_map) {
    return;
  }
  // Events on the same level as characters block them, unless they can be walked through, as in the game. The one
  // moving doesn't block itself.
  for (const auto& event : m_map->events()) {
    if (!event || event->id() == 0 || event->id() == m_character.eventId || event->pageCount() == 0 || !event->page(0)) {
      continue;
    }
    if (const auto* page = event->page(0); page->priorityType() == EventPriority::Same_as_characters && !page->through()) {
      m_world.blockingEvents.emplace_back(event->x(), event->y());
    }
  }
}

bool MovementRoutePreview::World::isValid(const double x, const double y) const { return map && x >= 0 && y >= 0 && x < map->width() && y < map->height(); }

bool MovementRoutePreview::World::isPassable(const double x, const double y, const Direction d) const {
  if (!passage || passage->empty() || !isValid(x, y)) {
    return false;
  }
  return ((*passage)[static_cast<size_t>(y) * static_cast<size_t>(map->width()) + static_cast<size_t>(x)] & directionBit(d)) != 0;
}

bool MovementRoutePreview::World::isCollidedWithCharacters(const double x, const double y, const GameCharacter&) const {
  return std::ranges::find(blockingEvents, Point{static_cast<int>(x), static_cast<int>(y)}) != blockingEvents.end();
}

bool MovementRoutePreview::isValid(const Point& point) const { return m_world.isValid(point.x(), point.y()); }

void MovementRoutePreview::setUp(GameCharacter& character) const {
  const Point start = m_startOverride.value_or(m_character.position);
  character.setWorld(&m_world);
  character.locate(start.x(), start.y());
  character.setDirectionFix(false);
  character.setDirection(m_character.direction == Direction::Retain ? Direction::Down : m_character.direction);
  character.setMoveSpeed(m_character.speed);
  character.setImage(m_character.characterName, m_character.characterIndex);
  character.setThrough(false);
  // What only the game can decide is marked rather than guessed at
  character.setSkipUndecidedSteps(true);
}

MovementRoutePreview::State MovementRoutePreview::stateOf(const GameCharacter& character) const {
  return {{static_cast<int>(character.x()), static_cast<int>(character.y())}, character.direction(), character.isThrough(), character.characterName(), character.characterIndex()};
}

void MovementRoutePreview::simulate(const MovementRoute& route) {
  m_steps.clear();
  m_states.clear();

  // Each step at once, as GameCharacter runs it when the game reaches it, with the move or jump it starts finished
  GameCharacter character;
  setUp(character);
  for (int i = 0; i < static_cast<int>(route.list().size()); ++i) {
    const auto& command = route.list().at(i);
    Step step;
    step.index = i;
    step.before = stateOf(character);
    m_states.push_back(step.before);

    const EventCode code = command->code();
    if (code != EventCode::Event_Dummy) {
      character.processMoveCommand(command);
      character.finishMovement();
    }
    step.after = stateOf(character);

    if (GameCharacter::isUndecidedStep(code)) {
      step.kind = StepKind::Unknown;
    } else if (code == EventCode::Jump) {
      step.kind = StepKind::Jump;
    } else if (code == EventCode::Wait_del_Movement) {
      step.kind = StepKind::Wait;
    } else if ((code >= EventCode::Move_Down && code <= EventCode::Move_Upper_Right) || code == EventCode::_1_Step_Forward || code == EventCode::_1_Step_Backward) {
      if (character.isMovementSucceeded()) {
        step.kind = StepKind::Move;
      } else {
        // Where it tried to go: straight ahead the way it faces now, or along the diagonal
        step.kind = StepKind::Blocked;
        Point target = step.before.position;
        const auto add = [&](const Direction d) { target = Point{static_cast<int>(GameCharacter::xWithDirection(target.x(), d)), static_cast<int>(GameCharacter::yWithDirection(target.y(), d))}; };
        switch (code) {
        case EventCode::Move_Lower_Left:
          add(Direction::Left);
          add(Direction::Down);
          break;
        case EventCode::Move_Lower_Right:
          add(Direction::Right);
          add(Direction::Down);
          break;
        case EventCode::Move_Upper_Left:
          add(Direction::Left);
          add(Direction::Up);
          break;
        case EventCode::Move_Upper_Right:
          add(Direction::Right);
          add(Direction::Up);
          break;
        case EventCode::_1_Step_Backward:
          add(GameCharacter::reverseDir(step.after.direction));
          break;
        default:
          add(step.after.direction);
          break;
        }
        step.target = target;
      }
    } else if (code >= EventCode::Turn_Down && code <= EventCode::Turn_away_from_Player) {
      step.kind = StepKind::Turn;
    }
    m_steps.push_back(step);
  }
  m_states.push_back(stateOf(character));
}

std::vector<Direction> MovementRoutePreview::findPath(const Point& from, const Point& to, const bool through) const {
  // The shortest way there in straight moves, around what's in the way, by the rules a character moves by
  if (!isValid(from) || !isValid(to) || from == to) {
    return {};
  }
  GameCharacter probe;
  probe.setWorld(&m_world);
  probe.setThrough(through);

  const int width = m_map->width();
  const auto indexOf = [width](const Point& p) { return p.y() * width + p.x(); };
  std::vector<int> cameFrom(static_cast<size_t>(width * m_map->height()), -1);
  std::vector<Direction> cameBy(cameFrom.size(), Direction::Retain);
  std::deque<Point> queue{from};
  cameFrom[indexOf(from)] = indexOf(from);
  constexpr std::array Directions{Direction::Down, Direction::Left, Direction::Right, Direction::Up};
  while (!queue.empty()) {
    const Point current = queue.front();
    queue.pop_front();
    if (current == to) {
      break;
    }
    for (const Direction direction : Directions) {
      const Point next = current + offset(direction);
      if (!probe.canPass(current.x(), current.y(), direction) || cameFrom[indexOf(next)] != -1) {
        continue;
      }
      cameFrom[indexOf(next)] = indexOf(current);
      cameBy[indexOf(next)] = direction;
      queue.push_back(next);
    }
  }
  if (cameFrom[indexOf(to)] == -1) {
    return {};
  }
  std::vector<Direction> path;
  for (int i = indexOf(to); i != indexOf(from); i = cameFrom[i]) {
    path.push_back(cameBy[i]);
  }
  std::ranges::reverse(path);
  return path;
}

float MovementRoutePreview::tileSize() const { return std::floor(ImGui::GetScaledValue(gameTileSize() * m_scale)); }

ImVec2 MovementRoutePreview::tileCenter(const Point& point) const {
  const float tile = tileSize();
  return m_origin + ImVec2{(static_cast<float>(point.x()) + 0.5f) * tile, (static_cast<float>(point.y()) + 0.5f) * tile};
}

ImVec2 MovementRoutePreview::tileCenter(const double x, const double y) const {
  const float tile = tileSize();
  return m_origin + ImVec2{(static_cast<float>(x) + 0.5f) * tile, (static_cast<float>(y) + 0.5f) * tile};
}

const CharacterSheet* MovementRoutePreview::sheet(const std::string& characterName) {
  if (characterName.empty()) {
    return nullptr;
  }
  auto it = m_sheets.find(characterName);
  if (it == m_sheets.end()) {
    it = m_sheets.emplace(characterName, CharacterSheet(characterName)).first;
  }
  return it->second ? &it->second : nullptr;
}

void MovementRoutePreview::drawBackdrop(ImDrawList* drawList) {
  const float tile = tileSize();
  const ImVec2 mapSize{static_cast<float>(m_map->width()) * tile, static_cast<float>(m_map->height()) * tile};
  drawList->AddRectFilled(m_origin, m_origin + mapSize, IM_COL32(0, 0, 0, 255));
  drawList->AddImage(m_tilemap.lowerTiles().get(), m_origin, m_origin + mapSize);
  drawList->AddImage(m_tilemap.upperTiles().get(), m_origin, m_origin + mapSize);
  // Dimmed, so the route stands out
  drawList->AddRectFilled(m_origin, m_origin + mapSize, IM_COL32(0, 0, 0, 140));

  // Tiles that can't be entered from any side are crossed out, and sides that can't be crossed are marked along their
  // edge, so the passable ground reads at a glance
  const float thickness = std::max(1.f, ImGui::GetScaledValue(1.5f));
  const ImU32 blockedFill = IM_COL32(200, 40, 40, 70);
  const ImU32 blockedLine = IM_COL32(255, 90, 90, 150);
  if (m_passage.empty()) {
    return;
  }
  // Only the tiles in view, as a big map has tens of thousands
  const ImVec2 clipMin = drawList->GetClipRectMin();
  const ImVec2 clipMax = drawList->GetClipRectMax();
  const int firstX = std::max(0, static_cast<int>(std::floor((clipMin.x - m_origin.x) / tile)));
  const int firstY = std::max(0, static_cast<int>(std::floor((clipMin.y - m_origin.y) / tile)));
  const int lastX = std::min(m_map->width() - 1, static_cast<int>(std::floor((clipMax.x - m_origin.x) / tile)));
  const int lastY = std::min(m_map->height() - 1, static_cast<int>(std::floor((clipMax.y - m_origin.y) / tile)));
  for (int y = firstY; y <= lastY; ++y) {
    for (int x = firstX; x <= lastX; ++x) {
      const ImVec2 min = m_origin + ImVec2{static_cast<float>(x) * tile, static_cast<float>(y) * tile};
      const ImVec2 max = min + ImVec2{tile, tile};
      const uint8_t bits = m_passage[static_cast<size_t>(y) * static_cast<size_t>(m_map->width()) + static_cast<size_t>(x)];
      const bool down = (bits & directionBit(Direction::Down)) != 0;
      const bool left = (bits & directionBit(Direction::Left)) != 0;
      const bool right = (bits & directionBit(Direction::Right)) != 0;
      const bool up = (bits & directionBit(Direction::Up)) != 0;
      if (!down && !left && !right && !up) {
        drawList->AddRectFilled(min, max, blockedFill);
        const ImVec2 inset{tile * 0.3f, tile * 0.3f};
        drawList->AddLine(min + inset, max - inset, blockedLine, thickness);
        drawList->AddLine({min.x + inset.x, max.y - inset.y}, {max.x - inset.x, min.y + inset.y}, blockedLine, thickness);
        continue;
      }
      const float edge = thickness * 1.5f;
      if (!down) {
        drawList->AddRectFilled({min.x, max.y - edge}, max, blockedLine);
      }
      if (!left) {
        drawList->AddRectFilled(min, {min.x + edge, max.y}, blockedLine);
      }
      if (!right) {
        drawList->AddRectFilled({max.x - edge, min.y}, max, blockedLine);
      }
      if (!up) {
        drawList->AddRectFilled(min, {max.x, min.y + edge}, blockedLine);
      }
    }
  }

  // Events in the way, as boxes
  for (const Point& event : m_world.blockingEvents) {
    const ImVec2 min = m_origin + ImVec2{static_cast<float>(event.x()) * tile, static_cast<float>(event.y()) * tile};
    const ImVec2 inset{tile * 0.15f, tile * 0.15f};
    drawList->AddRectFilled(min + inset, min + ImVec2{tile, tile} - inset, IM_COL32(200, 40, 40, 90), tile * 0.1f);
    drawList->AddRect(min + inset, min + ImVec2{tile, tile} - inset, blockedLine, tile * 0.1f, 0, thickness);
  }
}

void MovementRoutePreview::drawCharacter(ImDrawList* drawList, const std::string& characterName, const int characterIndex, const Direction direction, const ImVec2& center, const int pattern,
                                         const float lift, const float alpha) {
  const float tile = tileSize();
  if (const CharacterSheet* characterSheet = sheet(characterName)) {
    const auto [uvMin, uvMax] = characterSheet->getRectForCharacter(characterIndex, pattern, direction);
    const float scale = tile / gameTileSize();
    const ImVec2 size{static_cast<float>(characterSheet->characterWidth()) * scale, static_cast<float>(characterSheet->characterHeight()) * scale};
    const ImVec2 min{center.x - size.x * 0.5f, center.y + tile * 0.5f - size.y - lift};
    drawList->AddImage(characterSheet->texture(), min, min + size, uvMin, uvMax, withAlpha(IM_COL32_WHITE, alpha));
    return;
  }
  // No image: a marker with a notch the way it faces
  const float radius = tile * 0.3f;
  const ImVec2 c = center - ImVec2{0.f, lift};
  drawList->AddCircleFilled(c, radius, withAlpha(StartColor, alpha));
  drawList->AddCircle(c, radius, withAlpha(OutlineColor, alpha), 0, ImGui::GetScaledValue(1.5f));
  const Point facing = offset(direction);
  const ImVec2 dir{static_cast<float>(facing.x()), static_cast<float>(facing.y())};
  drawArrowHead(drawList, c + dir * radius * 1.4f, dir, radius * 0.7f, withAlpha(OutlineColor, alpha));
}

void MovementRoutePreview::drawRoute(ImDrawList* drawList, const int selectedBegin, const int selectedEnd) {
  const float tile = tileSize();
  const float width = std::max(2.f, tile * 0.08f);
  const auto isSelected = [&](const int index) { return index >= selectedBegin && index <= std::max(selectedBegin, selectedEnd); };

  // The character where it starts, and its tile
  const State& start = m_states.front();
  const ImVec2 startMin = m_origin + ImVec2{static_cast<float>(start.position.x()) * tile, static_cast<float>(start.position.y()) * tile};
  drawList->AddRect(startMin, startMin + ImVec2{tile, tile}, StartColor, 0.f, 0, width);
  if (!m_playing) {
    drawCharacter(drawList, start.characterName, start.characterIndex, start.direction, tileCenter(start.position), 1, 0.f, 0.6f);
  }

  for (const Step& step : m_steps) {
    const bool selected = isSelected(step.index);
    const ImU32 color = selected ? SelectedColor : PathColor;
    const float lineWidth = selected ? width * 1.6f : width;
    const ImVec2 from = tileCenter(step.before.position);
    const ImVec2 to = tileCenter(step.after.position);
    switch (step.kind) {
    case StepKind::Move: {
      // Stops short of the tile's center, so consecutive moves read as separate arrows
      const ImVec2 tip = from + (to - from) * MoveArrowReach;
      drawList->AddLine(from, tip, OutlineColor, lineWidth + 2.f);
      drawList->AddLine(from, tip, color, lineWidth);
      drawArrowHead(drawList, tip + (to - from) * 0.1f, to - from, tile * 0.22f, color);
      break;
    }
    case StepKind::Jump: {
      // An arc over whatever's between, higher the farther it goes
      const ImVec2 control = jumpControl(from, to, tile);
      drawList->AddBezierQuadratic(from, control, to, OutlineColor, lineWidth + 2.f);
      drawList->AddBezierQuadratic(from, control, to, color, lineWidth);
      drawList->AddCircleFilled(to, tile * 0.12f, color);
      if (!isValid(step.after.position)) {
        drawList->AddText(to, BlockedColor, trNOOP("Off the map"));
      }
      break;
    }
    case StepKind::Blocked: {
      // Where the move stopped: a cross on the side it couldn't pass
      const ImVec2 edge = from + (tileCenter(step.target) - from) * 0.5f;
      const float r = tile * 0.16f;
      drawList->AddLine(edge - ImVec2{r, r}, edge + ImVec2{r, r}, BlockedColor, lineWidth * 1.4f);
      drawList->AddLine(edge + ImVec2{-r, r}, edge + ImVec2{r, -r}, BlockedColor, lineWidth * 1.4f);
      break;
    }
    case StepKind::Turn: {
      const Point facing = offset(step.after.direction);
      const ImVec2 dir{static_cast<float>(facing.x()), static_cast<float>(facing.y())};
      drawArrowHead(drawList, from + dir * tile * 0.45f, dir, tile * 0.2f, color);
      break;
    }
    case StepKind::Unknown: {
      const float r = tile * 0.2f;
      const ImVec2 c = from + ImVec2{tile * 0.25f, -tile * 0.25f};
      drawList->AddCircleFilled(c, r, withAlpha(UnknownColor, selected ? 1.f : 0.85f));
      drawList->AddCircle(c, r, selected ? SelectedColor : OutlineColor, 0, selected ? lineWidth : 1.f);
      const char* mark = "?";
      const ImVec2 textSize = ImGui::CalcTextSize(mark);
      drawList->AddText(c - textSize * 0.5f, IM_COL32_BLACK, mark);
      break;
    }
    case StepKind::Wait: {
      const float r = tile * 0.14f;
      const ImVec2 c = from + ImVec2{-tile * 0.25f, -tile * 0.25f};
      drawList->AddCircle(c, r, color, 0, lineWidth * 0.6f);
      drawList->AddLine(c, c - ImVec2{0.f, r * 0.7f}, color, lineWidth * 0.6f);
      drawList->AddLine(c, c + ImVec2{r * 0.5f, 0.f}, color, lineWidth * 0.6f);
      break;
    }
    case StepKind::None:
      break;
    }
    if (selected) {
      // The tile the selected step ends on
      const ImVec2 min = m_origin + ImVec2{static_cast<float>(step.after.position.x()) * tile, static_cast<float>(step.after.position.y()) * tile};
      drawList->AddRect(min, min + ImVec2{tile, tile}, SelectedColor, 0.f, 0, width);
    }
  }
}

float MovementRoutePreview::distanceToStep(const Step& step, const ImVec2& point) const {
  // Where drawRoute() draws each kind of step's mark
  const float tile = tileSize();
  const ImVec2 from = tileCenter(step.before.position);
  const ImVec2 to = tileCenter(step.after.position);
  switch (step.kind) {
  case StepKind::Move:
    return distanceToSegment(point, from, from + (to - from) * (MoveArrowReach + 0.1f));
  case StepKind::Jump: {
    // The arc, as a few straight pieces
    const ImVec2 control = jumpControl(from, to, tile);
    float nearest = FLT_MAX;
    ImVec2 last = from;
    for (int i = 1; i <= 12; ++i) {
      const float t = static_cast<float>(i) / 12.f;
      const ImVec2 next = from * ((1.f - t) * (1.f - t)) + control * (2.f * (1.f - t) * t) + to * (t * t);
      nearest = std::min(nearest, distanceToSegment(point, last, next));
      last = next;
    }
    return nearest;
  }
  case StepKind::Blocked:
    return std::sqrt(ImLengthSqr(point - (from + (tileCenter(step.target) - from) * 0.5f)));
  case StepKind::Turn: {
    const Point facing = offset(step.after.direction);
    return std::sqrt(ImLengthSqr(point - (from + ImVec2{static_cast<float>(facing.x()), static_cast<float>(facing.y())} * tile * 0.45f)));
  }
  case StepKind::Unknown:
    return std::sqrt(ImLengthSqr(point - (from + ImVec2{tile * 0.25f, -tile * 0.25f})));
  case StepKind::Wait:
    return std::sqrt(ImLengthSqr(point - (from + ImVec2{-tile * 0.25f, -tile * 0.25f})));
  case StepKind::None:
    break;
  }
  return FLT_MAX;
}

std::optional<int> MovementRoutePreview::stepAt(const ImVec2& point) const {
  // Within about a fifth of a tile of a mark, or a few pixels when the map's zoomed out
  const float reach = std::max(tileSize() * 0.2f, ImGui::GetScaledValue(5.f));
  std::optional<int> nearest;
  float nearestDistance = reach;
  for (const Step& step : m_steps) {
    // Later steps are drawn over earlier ones, so a tie goes to the later
    if (const float distance = distanceToStep(step, point); distance <= nearestDistance) {
      nearest = step.index;
      nearestDistance = distance;
    }
  }
  return nearest;
}

void MovementRoutePreview::drawHoveredStep(ImDrawList* drawList, const Step& step) {
  // A white glow under the step's mark, so what a click would select stands out
  const float tile = tileSize();
  const float width = std::max(2.f, tile * 0.08f) * 3.f;
  const ImU32 glow = IM_COL32(255, 255, 255, 150);
  const ImVec2 from = tileCenter(step.before.position);
  const ImVec2 to = tileCenter(step.after.position);
  switch (step.kind) {
  case StepKind::Move:
    drawList->AddLine(from, from + (to - from) * (MoveArrowReach + 0.1f), glow, width);
    break;
  case StepKind::Jump:
    drawList->AddBezierQuadratic(from, jumpControl(from, to, tile), to, glow, width);
    break;
  case StepKind::Blocked:
  case StepKind::Turn:
  case StepKind::Unknown:
  case StepKind::Wait: {
    const Point facing = offset(step.after.direction);
    const ImVec2 at = step.kind == StepKind::Blocked   ? from + (tileCenter(step.target) - from) * 0.5f
                      : step.kind == StepKind::Turn    ? from + ImVec2{static_cast<float>(facing.x()), static_cast<float>(facing.y())} * tile * 0.45f
                      : step.kind == StepKind::Unknown ? from + ImVec2{tile * 0.25f, -tile * 0.25f}
                                                       : from + ImVec2{-tile * 0.25f, -tile * 0.25f};
    drawList->AddCircleFilled(at, tile * 0.28f, glow);
    break;
  }
  case StepKind::None:
    break;
  }
  // And the tile it ends on
  const ImVec2 min = m_origin + ImVec2{static_cast<float>(step.after.position.x()) * tile, static_cast<float>(step.after.position.y()) * tile};
  drawList->AddRect(min, min + ImVec2{tile, tile}, glow, 0.f, 0, std::max(1.f, width / 3.f));
}

void MovementRoutePreview::startPlayback(const MovementRoute& route) {
  // A copy, so editing the route while it plays can't pull it from under the character
  m_playRoute = route.clone();
  m_player = GameCharacter();
  setUp(m_player);
  m_player.setWalkAnime(true);
  m_player.forceMoveRoute(&m_playRoute);
  m_playing = true;
}

void MovementRoutePreview::drawPlayback(ImDrawList* drawList) {
  // The character runs the route a game frame at a time, on the clock events in game preview run on
  for (int frame = 0; frame < GameClock::frames(); ++frame) {
    m_player.update();
  }
  const ImVec2 center = tileCenter(m_player.realX(), m_player.realY());
  const float lift = static_cast<float>(m_player.jumpHeight()) * tileSize() / gameTileSize();
  drawCharacter(drawList, m_player.characterName(), m_player.characterIndex(), m_player.direction(), center, m_player.pattern(), lift, 1.f);
  // A route that doesn't repeat ends with the character standing where it finished
  if (!m_player.isMoveRouteForcing() && m_player.isStopping()) {
    m_playing = false;
  }
}

void MovementRoutePreview::drawToolButton(const char* label, const Tool tool, const char* tooltip) {
  // The tool in use is shown pressed
  const bool active = s_tool == tool;
  if (active) {
    ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
  }
  if (ImGui::Button(label)) {
    s_tool = tool;
  }
  if (active) {
    ImGui::PopStyleColor();
  }
  ImGui::SetItemTooltip("%s", tooltip);
}

void MovementRoutePreview::drawToolbar(const MovementRoute& route) {
  // Puts what's next on the same line, or the next when there isn't room for it
  const auto next = [](const char* label) {
    const float width = ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2.f;
    ImGui::SameLine();
    if (ImGui::GetContentRegionAvail().x < width) {
      ImGui::NewLine();
    }
  };
  const auto gap = [] {
    ImGui::SameLine();
    ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
  };

  // What a click on the map does
  drawToolButton(std::format("{} {}", ICON_FA_ARROW_POINTER, trNOOP("Select")).c_str(), Tool::Select,
                 trNOOP("Click a step on the map to select it in the list.\nShift+click selects from the selected step to it."));
  const std::string walk = std::format("{} {}", ICON_FA_PERSON_WALKING, trNOOP("Walk to"));
  next(walk.c_str());
  drawToolButton(walk.c_str(), Tool::WalkTo, trNOOP("Click a tile to add the moves that walk there,\nbefore the selected step."));
  const std::string start = std::format("{} {}", ICON_FA_LOCATION_DOT, trNOOP("Set start"));
  next(start.c_str());
  drawToolButton(start.c_str(), Tool::SetStart, trNOOP("Click a tile to preview the route from there.\nOnly the preview moves: where the character is doesn't change."));

  // Playback
  gap();
  const std::string play = m_playing ? std::format("{} {}", ICON_FA_STOP, trNOOP("Stop")) : std::format("{} {}", ICON_FA_PLAY, trNOOP("Play"));
  next(play.c_str());
  if (ImGui::Button(play.c_str())) {
    if (m_playing) {
      m_playing = false;
    } else {
      startPlayback(route);
    }
  }
  ImGui::SetItemTooltip("%s", trNOOP("Plays the route back with the character, at the game's speed"));

  // The view
  gap();
  next(ICON_FA_MAGNIFYING_GLASS_MINUS);
  ImGui::BeginDisabled(m_scale <= MinimumScale);
  if (ImGui::Button(ICON_FA_MAGNIFYING_GLASS_MINUS)) {
    m_requestedScale = m_scale - 0.25f;
  }
  ImGui::EndDisabled();
  ImGui::SetItemTooltip("%s", trNOOP("Zoom out (Ctrl+mouse wheel)"));
  ImGui::SameLine(0.f, ImGui::GetStyle().ItemInnerSpacing.x);
  ImGui::AlignTextToFramePadding();
  ImGui::Text("%d%%", static_cast<int>(std::round(m_scale * 100.f)));
  ImGui::SameLine(0.f, ImGui::GetStyle().ItemInnerSpacing.x);
  ImGui::BeginDisabled(m_scale >= MaximumScale);
  if (ImGui::Button(ICON_FA_MAGNIFYING_GLASS_PLUS)) {
    m_requestedScale = m_scale + 0.25f;
  }
  ImGui::EndDisabled();
  ImGui::SetItemTooltip("%s", trNOOP("Zoom in (Ctrl+mouse wheel)"));
  ImGui::SameLine(0.f, ImGui::GetStyle().ItemInnerSpacing.x);
  if (ImGui::Button(ICON_FA_EXPAND)) {
    m_fitRequested = true;
  }
  ImGui::SetItemTooltip("%s", trNOOP("Zoom to fit the whole map"));

  // Where it starts
  gap();
  next(ICON_FA_CROSSHAIRS);
  if (ImGui::Button(ICON_FA_CROSSHAIRS)) {
    m_scrollToStart = true;
  }
  ImGui::SetItemTooltip("%s", trNOOP("Go to where the route starts"));
  ImGui::SameLine(0.f, ImGui::GetStyle().ItemInnerSpacing.x);
  ImGui::BeginDisabled(!m_startOverride);
  if (ImGui::Button(ICON_FA_ROTATE_LEFT)) {
    setStartOverride(std::nullopt);
  }
  ImGui::EndDisabled();
  ImGui::SetItemTooltip("%s", trNOOP("Start from where the character is again, rather than the tile set with Set start"));

  // What the marks mean
  gap();
  next(ICON_FA_CIRCLE_INFO);
  if (ImGui::Button(ICON_FA_CIRCLE_INFO)) {
    ImGui::OpenPopup("##movement_route_preview_legend");
  }
  ImGui::SetItemTooltip("%s", trNOOP("What the marks on the map mean"));
  if (ImGui::BeginPopup("##movement_route_preview_legend")) {
    drawLegend();
    ImGui::EndPopup();
  }
}

void MovementRoutePreview::drawLegend() const {
  // Each mark as the map draws it, small, with what it means
  const float size = ImGui::GetFrameHeight() * 1.25f;
  const float width = std::max(2.f, size * 0.08f);
  const auto item = [&](const char* text, const auto& sample) {
    const ImVec2 min = ImGui::GetCursorScreenPos();
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->AddRectFilled(min, min + ImVec2{size, size}, IM_COL32(40, 40, 40, 255), size * 0.1f);
    sample(drawList, min, min + ImVec2{size * 0.5f, size * 0.5f});
    ImGui::Dummy({size, size});
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(text);
  };
  item(trNOOP("A move, toward the tile it goes to"), [&](ImDrawList* d, const ImVec2& min, const ImVec2& c) {
    const ImVec2 from{min.x + size * 0.15f, c.y}, to{min.x + size * 0.85f, c.y};
    d->AddLine(from, to - ImVec2{size * 0.15f, 0.f}, PathColor, width);
    drawArrowHead(d, to, to - from, size * 0.25f, PathColor);
  });
  item(trNOOP("A jump, landing where the dot is"), [&](ImDrawList* d, const ImVec2& min, const ImVec2&) {
    const ImVec2 from{min.x + size * 0.15f, min.y + size * 0.8f}, to{min.x + size * 0.85f, min.y + size * 0.8f};
    d->AddBezierQuadratic(from, (from + to) * 0.5f - ImVec2{0.f, size * 0.9f}, to, PathColor, width);
    d->AddCircleFilled(to, size * 0.1f, PathColor);
  });
  item(trNOOP("A turn, the way it then faces"), [&](ImDrawList* d, const ImVec2&, const ImVec2& c) { drawArrowHead(d, c + ImVec2{size * 0.2f, 0.f}, {1.f, 0.f}, size * 0.3f, PathColor); });
  item(trNOOP("A move that's blocked, where it stops"), [&](ImDrawList* d, const ImVec2&, const ImVec2& c) {
    const float r = size * 0.2f;
    d->AddLine(c - ImVec2{r, r}, c + ImVec2{r, r}, BlockedColor, width * 1.4f);
    d->AddLine(c + ImVec2{-r, r}, c + ImVec2{r, -r}, BlockedColor, width * 1.4f);
  });
  item(trNOOP("Decided in the game, such as a random move"), [&](ImDrawList* d, const ImVec2&, const ImVec2& c) {
    d->AddCircleFilled(c, size * 0.3f, UnknownColor);
    const ImVec2 textSize = ImGui::CalcTextSize("?");
    d->AddText(c - textSize * 0.5f, IM_COL32_BLACK, "?");
  });
  item(trNOOP("A wait"), [&](ImDrawList* d, const ImVec2&, const ImVec2& c) {
    const float r = size * 0.25f;
    d->AddCircle(c, r, PathColor, 0, width * 0.8f);
    d->AddLine(c, c - ImVec2{0.f, r * 0.7f}, PathColor, width * 0.8f);
    d->AddLine(c, c + ImVec2{r * 0.5f, 0.f}, PathColor, width * 0.8f);
  });
  item(trNOOP("Where the route starts"),
       [&](ImDrawList* d, const ImVec2& min, const ImVec2&) { d->AddRect(min + ImVec2{size * 0.15f, size * 0.15f}, min + ImVec2{size * 0.85f, size * 0.85f}, StartColor, 0.f, 0, width); });
  item(trNOOP("The selected steps"), [&](ImDrawList* d, const ImVec2& min, const ImVec2& c) {
    const ImVec2 from{min.x + size * 0.15f, c.y}, to{min.x + size * 0.85f, c.y};
    d->AddLine(from, to - ImVec2{size * 0.15f, 0.f}, SelectedColor, width * 1.6f);
    drawArrowHead(d, to, to - from, size * 0.25f, SelectedColor);
  });
  item(trNOOP("A tile that can't be entered"), [&](ImDrawList* d, const ImVec2& min, const ImVec2&) {
    d->AddRectFilled(min, min + ImVec2{size, size}, IM_COL32(200, 40, 40, 70));
    const ImVec2 inset{size * 0.3f, size * 0.3f};
    d->AddLine(min + inset, min + ImVec2{size, size} - inset, IM_COL32(255, 90, 90, 150), width);
    d->AddLine(ImVec2{min.x + inset.x, min.y + size - inset.y}, ImVec2{min.x + size - inset.x, min.y + inset.y}, IM_COL32(255, 90, 90, 150), width);
  });
  item(trNOOP("A side of a tile that can't be crossed"),
       [&](ImDrawList* d, const ImVec2& min, const ImVec2&) { d->AddRectFilled(min, ImVec2{min.x + size, min.y + width * 1.5f}, IM_COL32(255, 90, 90, 150)); });
  item(trNOOP("An event in the way"), [&](ImDrawList* d, const ImVec2& min, const ImVec2&) {
    const ImVec2 inset{size * 0.15f, size * 0.15f};
    d->AddRectFilled(min + inset, min + ImVec2{size, size} - inset, IM_COL32(200, 40, 40, 90), size * 0.1f);
    d->AddRect(min + inset, min + ImVec2{size, size} - inset, IM_COL32(255, 90, 90, 150), size * 0.1f, 0, width);
  });
}

void MovementRoutePreview::drawStatus(const MovementRoute& route) const {
  const State& end = m_states.back();
  const auto blocked = std::ranges::count_if(m_steps, [](const Step& step) { return step.kind == StepKind::Blocked; });
  const auto unknown = std::ranges::count_if(m_steps, [](const Step& step) { return step.kind == StepKind::Unknown; });
  std::string status = std::format("{} ({}, {}) → ({}, {})", trNOOP("From"), m_states.front().position.x(), m_states.front().position.y(), end.position.x(), end.position.y());
  if (blocked > 0) {
    status += std::format(", {} {}", blocked, trNOOP("blocked"));
  }
  if (unknown > 0) {
    status += std::format(", {} {}", unknown, trNOOP("decided in game"));
  }
  if (route.repeat()) {
    status += std::format(", {}", trNOOP("repeats"));
  }
  ImGui::TextUnformatted(status.c_str());
}

void MovementRoutePreview::zoomTo(ImGuiWindow* view, const float scale, const ImVec2& anchor) {
  const float before = tileSize();
  m_scale = toQuarterStep(scale);
  const float after = tileSize();
  if (before <= 0.f || after == before) {
    return;
  }
  // The map grows or shrinks from its top left, so what's at the anchor moves by as much further from it as it's now
  // scaled; scrolling as far keeps it in place, in the frame the zoom's made in
  ImGui::SetScrollNow(ImMax(view->Scroll + anchor * (after / before - 1.f), ImVec2{0.f, 0.f}));
}

MovementRoutePreview::Result MovementRoutePreview::draw(const ImVec2& size, const MovementRoute& route, const int selectedBegin, const int selectedEnd, const int insertAt) {
  Result result;
  auto& added = result.added;
  if (!m_map) {
    ImGui::TextDisabled("%s", trNOOP("The route is previewed on the current map."));
    return result;
  }
  m_tilemap.setTileSize(ITileView::projectTileSize(), ITileView::projectTileSize());
  m_tilemap.setMap(m_map);
  m_tilemap.render();
  refreshPassage();
  m_world.player = m_character.playerPosition;
  simulate(route);

  drawToolbar(route);

  // The map takes what's left of the height, less two lines under it for what's going on
  const float below = ImGui::GetTextLineHeightWithSpacing() * 2.f;
  const float height = std::max(ImGui::GetContentRegionAvail().y - below, ImGui::GetFrameHeight() * 4);
  if (!ImGui::BeginChild("##movement_route_preview_map", {size.x, height}, ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoNav)) {
    ImGui::EndChild();
    return result;
  }

  // Zooms and jumps to the start come before the map's drawn, so the frame they're made in is drawn at the new scale and
  // scroll together
  ImGuiWindow* view = ImGui::GetCurrentWindow();
  const ImVec2 viewSize = view->InnerRect.GetSize() - view->WindowPadding * 2.f;
  // Ctrl and the mouse wheel zoom as in the map editor, keeping the point under the mouse where it is
  if (const float wheel = ImGui::GetIO().MouseWheel; wheel != 0.f && ImGui::GetIO().KeyCtrl && ImGui::IsWindowHovered()) {
    zoomTo(view, m_scale + (wheel > 0.f ? 0.25f : -0.25f), ImGui::GetMousePos() - ImGui::GetCursorScreenPos());
  }
  // The toolbar's zoom keeps the middle of the view where it is
  if (m_requestedScale) {
    zoomTo(view, *m_requestedScale, view->Scroll + viewSize * 0.5f);
    m_requestedScale.reset();
  }
  if (m_fitRequested) {
    // The largest zoom the whole map fits at, then the start in view
    const float unit = ImGui::GetScaledValue(gameTileSize());
    const float fit = std::min(viewSize.x / (unit * static_cast<float>(m_map->width())), viewSize.y / (unit * static_cast<float>(m_map->height())));
    // To the 5% below, so the map fills the view rather than the quarter below, which can leave half of it empty
    m_scale = std::clamp(std::floor(fit * 20.f) / 20.f, MinimumScale, MaximumScale);
    m_scrollToStart = true;
    m_fitRequested = false;
  }
  if (m_scrollToStart) {
    const float startTile = tileSize();
    const ImVec2 start = (ImVec2{static_cast<float>(m_states.front().position.x()), static_cast<float>(m_states.front().position.y())} + ImVec2{0.5f, 0.5f}) * startTile;
    ImGui::SetScrollNow(ImMax(start - viewSize * 0.5f, ImVec2{0.f, 0.f}));
    m_scrollToStart = false;
  }
  const float tile = tileSize();
  const ImVec2 mapSize{static_cast<float>(m_map->width()) * tile, static_cast<float>(m_map->height()) * tile};
  // A map smaller than the view sits in its middle, as after zooming to fit it
  const ImVec2 margin = ImMax((viewSize - mapSize) * 0.5f, ImVec2{0.f, 0.f});
  ImGui::SetCursorPos(ImGui::GetCursorPos() + ImTrunc(margin));
  m_origin = ImGui::GetCursorScreenPos();

  ImGui::InvisibleButton("##movement_route_preview_canvas", mapSize, ImGuiButtonFlags_MouseButtonLeft);
  const bool hovered = ImGui::IsItemHovered();
  ImDrawList* drawList = ImGui::GetWindowDrawList();

  drawBackdrop(drawList);
  // A step's mark under the mouse is picked before the tile under it, so steps can be selected from the map
  const std::optional<int> hoveredStep = hovered && s_tool == Tool::Select ? stepAt(ImGui::GetMousePos()) : std::nullopt;
  if (hoveredStep) {
    drawHoveredStep(drawList, m_steps[*hoveredStep]);
  }
  drawRoute(drawList, selectedBegin, selectedEnd);
  if (m_playing) {
    drawPlayback(drawList);
  }

  if (hovered && hoveredStep) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (ImGui::BeginItemTooltip()) {
      ImGui::Text("%s %d: %s", trNOOP("Step"), *hoveredStep + 1, route.list().at(*hoveredStep)->stringRep(*Database::instance()).c_str());
      ImGui::TextDisabled("%s", trNOOP("Click to select, Shift+click to select up to it"));
      ImGui::EndTooltip();
    }
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
      result.selectStep = *hoveredStep;
      result.extendSelection = ImGui::GetIO().KeyShift;
    }
  } else if (hovered && s_tool == Tool::SetStart) {
    const Point hoveredTile{static_cast<int>(std::floor((ImGui::GetMousePos().x - m_origin.x) / tile)), static_cast<int>(std::floor((ImGui::GetMousePos().y - m_origin.y) / tile))};
    if (isValid(hoveredTile)) {
      // Where the preview would start, as the start is drawn
      const ImVec2 min = m_origin + ImVec2{static_cast<float>(hoveredTile.x()) * tile, static_cast<float>(hoveredTile.y()) * tile};
      drawList->AddRect(min, min + ImVec2{tile, tile}, withAlpha(StartColor, 0.8f), 0.f, 0, std::max(2.f, tile * 0.08f));
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
        // Only the preview starts there; the character's own position is untouched
        m_startOverride = hoveredTile;
      }
    }
  } else if (hovered && s_tool == Tool::WalkTo) {
    const Point hoveredTile{static_cast<int>(std::floor((ImGui::GetMousePos().x - m_origin.x) / tile)), static_cast<int>(std::floor((ImGui::GetMousePos().y - m_origin.y) / tile))};
    // New moves go where the selected step is, so they start from where the character is before it
    const State& from = m_states[std::clamp(insertAt, 0, static_cast<int>(m_states.size()) - 1)];
    // Searched for again only when the tile or where it starts from changes, not every frame
    if (hoveredTile != m_pathTo || from.position != m_pathFrom || from.through != m_pathThrough) {
      m_pathTo = hoveredTile;
      m_pathFrom = from.position;
      m_pathThrough = from.through;
      m_path = isValid(hoveredTile) ? findPath(from.position, hoveredTile, from.through) : std::vector<Direction>{};
    }
    const auto& path = m_path;
    const ImVec2 min = m_origin + ImVec2{static_cast<float>(hoveredTile.x()) * tile, static_cast<float>(hoveredTile.y()) * tile};
    drawList->AddRect(min, min + ImVec2{tile, tile}, IM_COL32(255, 255, 255, 160), 0.f, 0, ImGui::GetScaledValue(1.f));

    // The moves a click would add, faintly
    Point p = from.position;
    for (const Direction direction : path) {
      const Point next = p + offset(direction);
      drawList->AddLine(tileCenter(p), tileCenter(next), IM_COL32(255, 255, 255, 110), std::max(2.f, tile * 0.06f));
      p = next;
    }

    if (!path.empty()) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
    if (ImGui::BeginItemTooltip()) {
      ImGui::Text("(%d, %d)", hoveredTile.x(), hoveredTile.y());
      if (path.empty()) {
        ImGui::TextDisabled("%s", hoveredTile == from.position ? trNOOP("The character's already here") : trNOOP("Can't be reached from here"));
      } else {
        ImGui::TextDisabled("%s", std::format("{} {}", trNOOP("Click to add moves:"), path.size()).c_str());
      }
      ImGui::EndTooltip();
    }

    if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
      for (const Direction direction : path) {
        switch (direction) {
        case Direction::Down:
          added.push_back(std::make_shared<MovementMoveDownCommand>());
          break;
        case Direction::Left:
          added.push_back(std::make_shared<MovementMoveLeftCommand>());
          break;
        case Direction::Right:
          added.push_back(std::make_shared<MovementMoveRightCommand>());
          break;
        case Direction::Up:
          added.push_back(std::make_shared<MovementMoveUpCommand>());
          break;
        default:
          break;
        }
      }
    }
  }
  ImGui::EndChild();

  // Where the route goes, and what a click on the map does now
  drawStatus(route);
  if (!m_character.positionKnown && !m_startOverride) {
    ImGui::TextColored(ImGui::GetStyleColorVec4(ImGuiCol_PlotHistogram), "%s", trNOOP("Where the character starts isn't known here: use Set start to pick a tile to start from."));
  } else {
    switch (s_tool) {
    case Tool::Select:
      ImGui::TextDisabled("%s", trNOOP("Select: click a step on the map to select it."));
      break;
    case Tool::WalkTo:
      ImGui::TextDisabled("%s", trNOOP("Walk to: click a tile to add the moves that get there."));
      break;
    case Tool::SetStart:
      ImGui::TextDisabled("%s", trNOOP("Set start: click a tile to preview the route from there."));
      break;
    }
  }
  return result;
}
