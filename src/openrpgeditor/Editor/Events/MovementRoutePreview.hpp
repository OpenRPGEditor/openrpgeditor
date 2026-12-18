#pragma once

#include "Database/Globals.hpp"
#include "Database/MovementRoute.hpp"
#include "Editor/Graphics/CharacterSheet.hpp"
#include "Editor/Map/GameCharacter.hpp"
#include "Editor/Map/Tilemap/TilemapView.hpp"
#include "OREMath/Point.hpp"

#include <imgui.h>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class Map;
class MovementRoute;
struct IEventCommand;
struct ImGuiWindow;

/**
 * A simplified view of a movement route on its map, for building routes: the map dimmed, with the tiles a character
 * can't pass marked, and the route drawn over it from where the character starts. The route is followed by a
 * GameCharacter, so it moves as it does on the map editor and in the game.
 *
 * Moves are drawn as a path, jumps as arcs and turns as arrows. Steps that can't be worked out in the editor, like
 * moving at random or toward the player, are marked with a question mark and the path carries on from where the
 * character was. Moves that a tile or an event blocks are marked where they stop. The selected steps are highlighted,
 * clicking a tile adds the moves that get there, and the route can be played back with the character's sprite.
 */
class MovementRoutePreview {
public:
  /**
   * Who moves: where they start, which way they face and how they look.
   */
  struct Character {
    Point position;
    Direction direction{Direction::Down};
    std::string characterName;
    int characterIndex{0};
    int speed{4};
    // Whether the character's position is known, rather than a guess at the middle of the map
    bool positionKnown{true};
    // The event that moves, which doesn't get in its own way, or 0 for the player
    int eventId{0};
    // Where the player is, for steps toward or away from them, when it's known
    std::optional<Point> playerPosition;
  };

  void setMap(const Map* map);
  void setCharacter(const Character& character);
  // The tile set with Set start, which the preview starts from rather than where the character is, if there's one
  [[nodiscard]] const std::optional<Point>& startOverride() const { return m_startOverride; }
  void setStartOverride(const std::optional<Point>& start);

  // What the preview was asked for by a click
  struct Result {
    // Moves to add before the step new moves go at, from a click on a tile
    std::vector<std::shared_ptr<IEventCommand>> added;
    // A step clicked on the map, to select
    std::optional<int> selectStep;
    // Whether the selection's to run from what's selected to that step, rather than being only it, as with Shift
    bool extendSelection{false};
  };

  /**
   * Draws the preview at @p size for @p route, with the steps from @p selectedBegin to @p selectedEnd highlighted.
   * Clicking a step selects it, and clicking a tile adds the moves that get there before @p insertAt.
   */
  Result draw(const ImVec2& size, const MovementRoute& route, int selectedBegin, int selectedEnd, int insertAt);

private:
  // Where the character is and how it moves, as each step leaves it
  struct State {
    Point position;
    Direction direction{Direction::Down};
    bool through{false};
    std::string characterName;
    int characterIndex{0};
  };
  enum class StepKind {
    None,
    Move,
    Jump,
    Turn,
    Blocked,
    Unknown,
    Wait,
  };
  // What a step does, from the state before it to the state after it
  struct Step {
    int index{0};
    StepKind kind{StepKind::None};
    State before;
    State after;
    // The tile a blocked move tried to go to
    Point target;
  };
  /**
   * The previewed map: its tiles' passage settings, and the events that block characters other than the one moving.
   */
  class World final : public ICharacterWorld {
  public:
    const Map* map{nullptr};
    // The sides of each tile that can be crossed, a bit for each direction, worked out once for the map
    const std::vector<uint8_t>* passage{nullptr};
    std::vector<Point> blockingEvents;
    std::optional<Point> player;
    [[nodiscard]] bool isValid(double x, double y) const override;
    [[nodiscard]] bool isPassable(double x, double y, Direction d) const override;
    [[nodiscard]] bool isCollidedWithCharacters(double x, double y, const GameCharacter& self) const override;
    [[nodiscard]] double playerX() const override { return player ? player->x() : -1; }
    [[nodiscard]] double playerY() const override { return player ? player->y() : -1; }
  };

  /**
   * Puts @p character where the route starts, as the character it moves.
   */
  void setUp(GameCharacter& character) const;
  [[nodiscard]] State stateOf(const GameCharacter& character) const;
  void simulate(const MovementRoute& route);
  void refreshBlockingEvents();
  /**
   * Works out which sides of each tile can be crossed, once the map's tileset has loaded.
   */
  void refreshPassage();
  [[nodiscard]] static uint8_t directionBit(Direction d);
  [[nodiscard]] bool isValid(const Point& point) const;
  [[nodiscard]] std::vector<Direction> findPath(const Point& from, const Point& to, bool through) const;
  [[nodiscard]] float tileSize() const;
  [[nodiscard]] ImVec2 tileCenter(const Point& point) const;
  [[nodiscard]] ImVec2 tileCenter(double x, double y) const;
  [[nodiscard]] const CharacterSheet* sheet(const std::string& characterName);

  void drawBackdrop(ImDrawList* drawList);
  void drawRoute(ImDrawList* drawList, int selectedBegin, int selectedEnd);
  /**
   * The step whose mark on the map is nearest @p point, in screen pixels, if one's close enough to be what's pointed at.
   */
  [[nodiscard]] std::optional<int> stepAt(const ImVec2& point) const;
  // Where a step's mark is drawn, for drawing it hovered and finding what's under the mouse
  [[nodiscard]] float distanceToStep(const Step& step, const ImVec2& point) const;
  void drawHoveredStep(ImDrawList* drawList, const Step& step);
  void drawCharacter(ImDrawList* drawList, const std::string& characterName, int characterIndex, Direction direction, const ImVec2& center, int pattern, float lift, float alpha);
  void drawPlayback(ImDrawList* drawList);
  // What a click on the map does
  enum class Tool {
    // Selects the step clicked, as clicking it in the list does
    Select,
    // Adds the moves that walk to the tile clicked
    WalkTo,
    // Starts the preview from the tile clicked
    SetStart,
  };

  void drawToolbar(const MovementRoute& route);
  void drawToolButton(const char* label, Tool tool, const char* tooltip);
  void drawLegend() const;
  void drawStatus(const MovementRoute& route) const;
  /**
   * Zooms the map's view @p view to @p scale, keeping what's at @p anchor, in pixels from the map's top left, where it
   * is on screen.
   */
  void zoomTo(ImGuiWindow* view, float scale, const ImVec2& anchor);
  void startPlayback(const MovementRoute& route);

  const Map* m_map{nullptr};
  TilemapView m_tilemap{48, 48};
  Character m_character;
  std::optional<Point> m_startOverride;
  std::vector<Step> m_steps;
  // The state before each step, and after the last
  std::vector<State> m_states;
  std::map<std::string, CharacterSheet> m_sheets;
  ImVec2 m_origin;
  float m_scale{1.f};
  bool m_scrollToStart{true};
  // Zooms from the toolbar, made when the map's view is next drawn
  std::optional<float> m_requestedScale;
  bool m_fitRequested{false};
  // The tool a click uses, kept between the dialogs it's opened in
  static inline Tool s_tool{Tool::Select};

  World m_world;
  std::vector<uint8_t> m_passage;
  // The way to the hovered tile, kept until the tile or where it starts from changes
  Point m_pathFrom{-1, -1};
  Point m_pathTo{-1, -1};
  bool m_pathThrough{false};
  std::vector<Direction> m_path;
  // Playback: the character following a copy of the route, frame by frame
  bool m_playing{false};
  GameCharacter m_player;
  MovementRoute m_playRoute;
};
