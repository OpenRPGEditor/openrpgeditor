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

void MovementRoutePreview::drawToolbar(const MovementRoute& route) {
  if (ImGui::Button(m_playing ? trNOOP("Stop") : trNOOP("Play"))) {
    if (m_playing) {
      m_playing = false;
    } else {
      startPlayback(route);
    }
  }
  ImGui::SameLine();
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(trNOOP("Scale:"));
  ImGui::SameLine();
  ImGui::SetNextItemWidth(ImGui::GetScaledValue(120));
  if (float scale = m_scale; ImGui::SliderFloat("##movement_route_preview_scale", &scale, MinimumScale, MaximumScale, "%.02f")) {
    m_scale = toQuarterStep(scale);
    m_scrollToStart = true;
  }
  ImGui::SameLine();
  ImGui::AlignTextToFramePadding();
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

  const ImGuiWindowFlags scrollFlags = ImGui::GetIO().KeyCtrl ? ImGuiWindowFlags_NoScrollWithMouse : ImGuiWindowFlags_None;
  if (!ImGui::BeginChild("##movement_route_preview_map", {size.x, std::max(size.y - ImGui::GetFrameHeightWithSpacing(), ImGui::GetFrameHeight() * 4)}, ImGuiChildFlags_Borders,
                         ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoNav | scrollFlags)) {
    ImGui::EndChild();
    return result;
  }

  m_origin = ImGui::GetCursorScreenPos();
  // Ctrl and the mouse wheel zoom as in the map editor, keeping the point under the mouse where it is
  if (const float wheel = ImGui::GetIO().MouseWheel; wheel != 0.f && ImGui::GetIO().KeyCtrl && ImGui::IsWindowHovered()) {
    if (const float scale = toQuarterStep(m_scale + (wheel > 0.f ? 0.25f : -0.25f)); scale != m_scale) {
      const ImVec2 mouse = ImGui::GetMousePos();
      const ImVec2 inMap = (mouse - m_origin) * (scale / m_scale);
      const ImVec2 inView = mouse - m_origin - ImVec2{ImGui::GetScrollX(), ImGui::GetScrollY()};
      m_scale = scale;
      ImGui::SetScrollX(inMap.x - inView.x);
      ImGui::SetScrollY(inMap.y - inView.y);
    }
  }

  const float tile = tileSize();
  const ImVec2 mapSize{static_cast<float>(m_map->width()) * tile, static_cast<float>(m_map->height()) * tile};
  ImGui::InvisibleButton("##movement_route_preview_canvas", mapSize, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
  const bool hovered = ImGui::IsItemHovered();
  ImDrawList* drawList = ImGui::GetWindowDrawList();

  drawBackdrop(drawList);
  // A step's mark under the mouse is picked before the tile under it, so steps can be selected from the map
  const std::optional<int> hoveredStep = hovered ? stepAt(ImGui::GetMousePos()) : std::nullopt;
  if (hoveredStep) {
    drawHoveredStep(drawList, m_steps[*hoveredStep]);
  }
  drawRoute(drawList, selectedBegin, selectedEnd);
  if (m_playing) {
    drawPlayback(drawList);
  }

  if (hovered && hoveredStep) {
    if (ImGui::BeginItemTooltip()) {
      ImGui::Text("%s %d: %s", trNOOP("Step"), *hoveredStep + 1, route.list().at(*hoveredStep)->stringRep(*Database::instance()).c_str());
      ImGui::TextDisabled("%s", trNOOP("Click to select, Shift+click to select up to it"));
      ImGui::EndTooltip();
    }
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
      result.selectStep = *hoveredStep;
      result.extendSelection = ImGui::GetIO().KeyShift;
    }
  } else if (hovered) {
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

    if (ImGui::BeginItemTooltip()) {
      ImGui::Text("(%d, %d)", hoveredTile.x(), hoveredTile.y());
      if (hoveredTile == from.position) {
        ImGui::TextDisabled("%s", trNOOP("Right click to start the preview here"));
      } else if (path.empty()) {
        ImGui::TextDisabled("%s", trNOOP("Can't be reached from here"));
      } else {
        ImGui::TextDisabled("%s", std::format("{} {}", trNOOP("Click to add moves:"), path.size()).c_str());
        ImGui::TextDisabled("%s", trNOOP("Right click to start the preview here"));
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
    if (ImGui::IsItemClicked(ImGuiMouseButton_Right) && isValid(hoveredTile)) {
      // Only the preview starts there; the character's own position is untouched
      m_startOverride = hoveredTile;
    }
  }

  if (m_scrollToStart) {
    const ImVec2 center = tileCenter(m_states.front().position) - m_origin;
    ImGui::SetScrollX(center.x - ImGui::GetWindowWidth() * 0.5f);
    ImGui::SetScrollY(center.y - ImGui::GetWindowHeight() * 0.5f);
    m_scrollToStart = false;
  }
  ImGui::EndChild();

  if (!m_character.positionKnown && !m_startOverride) {
    ImGui::TextDisabled("%s", trNOOP("Where the character starts isn't known here: right click a tile to start from it."));
  }
  return result;
}
