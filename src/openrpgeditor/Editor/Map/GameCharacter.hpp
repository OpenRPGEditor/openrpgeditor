#pragma once

#include "Database/Globals.hpp"

#include <cmath>
#include <memory>
#include <string>

class MovementRoute;
struct IEventCommand;
class GameCharacter;

/**
 * The map a GameCharacter moves on: what it can pass, who else is there, and where the player is.
 */
class ICharacterWorld {
public:
  virtual ~ICharacterWorld() = default;

  [[nodiscard]] virtual bool isValid(double x, double y) const = 0;
  /**
   * Whether the tile at @p x, @p y can be left or entered in @p d, from its tiles' passage settings.
   */
  [[nodiscard]] virtual bool isPassable(double x, double y, Direction d) const = 0;
  /**
   * Whether a character other than @p self that blocks characters is at @p x, @p y.
   */
  [[nodiscard]] virtual bool isCollidedWithCharacters(double x, double y, const GameCharacter& self) const = 0;
  // Coordinates wrapped around maps that loop
  [[nodiscard]] virtual double roundX(double x) const { return x; }
  [[nodiscard]] virtual double roundY(double y) const { return y; }
  // The distance between two coordinates, the short way round on maps that loop
  [[nodiscard]] virtual double deltaX(double x1, double x2) const { return x1 - x2; }
  [[nodiscard]] virtual double deltaY(double y1, double y2) const { return y1 - y2; }
  [[nodiscard]] virtual double playerX() const = 0;
  [[nodiscard]] virtual double playerY() const = 0;
  [[nodiscard]] virtual bool isLadder(double x, double y) const { return false; }
  [[nodiscard]] virtual bool isBush(double x, double y) const { return false; }
};

/**
 * How a character moves, ported from the game's Game_CharacterBase and Game_Character so the editor moves characters
 * as the game does: its position, how it walks and jumps between tiles, its walking animation, and its movement route.
 *
 * The map is reached through an ICharacterWorld, so the same character can move in the map editor and in previews.
 */
class GameCharacter {
public:
  virtual ~GameCharacter() = default;

  void setWorld(const ICharacterWorld* world) { m_world = world; }

  /**
   * Advances the character a frame, at the game's 60 frames a second.
   */
  void update();
  /**
   * Runs a step of a movement route at once, as the game does when it reaches it.
   */
  void processMoveCommand(const std::shared_ptr<IEventCommand>& command);
  /**
   * Finishes the move or jump the character is in, putting it on the tile it's going to.
   */
  void finishMovement();

  void locate(double x, double y);
  [[nodiscard]] double x() const { return m_x; }
  [[nodiscard]] double y() const { return m_y; }
  [[nodiscard]] double realX() const { return m_realX; }
  [[nodiscard]] double realY() const { return m_realY; }

  [[nodiscard]] Direction direction() const { return m_direction; }
  void setDirection(Direction d);
  [[nodiscard]] bool directionFix() const { return m_directionFix; }
  void setDirectionFix(const bool fix) { m_directionFix = fix; }

  [[nodiscard]] bool isThrough() const { return m_through; }
  void setThrough(const bool through) { m_through = through; }
  [[nodiscard]] bool isDashing() const { return m_isDashing; }
  void setDashing(const bool dashing) { m_isDashing = dashing; }
  [[nodiscard]] bool transparent() const { return m_transparent; }
  void setTransparent(const bool transparent) { m_transparent = transparent; }
  [[nodiscard]] int opacity() const { return m_opacity; }
  void setOpacity(const int opacity) { m_opacity = opacity; }
  [[nodiscard]] Blend blendMode() const { return m_blendMode; }
  void setBlendMode(const Blend blend) { m_blendMode = blend; }
  [[nodiscard]] EventPriority priorityType() const { return m_priorityType; }
  void setPriorityType(const EventPriority priority) { m_priorityType = priority; }
  [[nodiscard]] bool isNormalPriority() const { return m_priorityType == EventPriority::Same_as_characters; }

  // The image the character is drawn with, which a route can change
  [[nodiscard]] const std::string& characterName() const { return m_characterName; }
  [[nodiscard]] int characterIndex() const { return m_characterIndex; }
  void setImage(const std::string& characterName, const int characterIndex) {
    m_characterName = characterName;
    m_characterIndex = characterIndex;
  }

  [[nodiscard]] bool hasWalkAnime() const { return m_walkAnime; }
  void setWalkAnime(const bool walkAnime) { m_walkAnime = walkAnime; }
  [[nodiscard]] bool hasStepAnime() const { return m_stepAnime; }
  void setStepAnime(const bool step) { m_stepAnime = step; }
  [[nodiscard]] int pattern() const { return m_pattern < 3 ? m_pattern : 1; }
  void setPattern(const int pattern) { m_pattern = pattern; }
  void setOriginalPattern(const int pattern) { m_originalPattern = pattern; }
  [[nodiscard]] bool isOriginalPattern() const { return m_pattern == m_originalPattern; }
  static constexpr int maxPattern() { return 4; }

  [[nodiscard]] int moveSpeed() const { return static_cast<int>(m_moveSpeed); }
  void setMoveSpeed(const double speed) { m_moveSpeed = speed; }
  [[nodiscard]] int moveFrequency() const { return static_cast<int>(m_moveFrequency); }
  void setMoveFrequency(const double frequency) { m_moveFrequency = frequency; }
  void setMoveType(const MoveType moveType) { m_moveType = moveType; }

  [[nodiscard]] bool isMoving() const { return m_x != m_realX || m_y != m_realY; }
  [[nodiscard]] bool isJumping() const { return m_jumpCount > 0; }
  [[nodiscard]] bool isStopping() const { return !isMoving() && !isJumping(); }
  [[nodiscard]] double jumpHeight() const { return (m_jumpPeak * m_jumpPeak - std::pow(std::abs(m_jumpCount - m_jumpPeak), 2)) / 2; }
  [[nodiscard]] bool isMovementSucceeded() const { return m_movementSuccess; }
  [[nodiscard]] int waitCount() const { return m_waitCount; }

  // Movement routes
  void setMoveRoute(MovementRoute* moveRoute);
  void forceMoveRoute(MovementRoute* moveRoute);
  [[nodiscard]] bool isMoveRouteForcing() const { return m_moveRouteForcing; }
  [[nodiscard]] int moveRouteIndex() const { return m_moveRouteIndex; }
  /**
   * Treats the route steps whose outcome is only decided in the game, moving or turning at random or relative to the
   * player, as steps that do nothing, for previews that can't know them.
   */
  void setSkipUndecidedSteps(const bool skip) { m_skipUndecidedSteps = skip; }
  [[nodiscard]] static bool isUndecidedStep(EventCode code);

  static Direction reverseDir(Direction d);
  [[nodiscard]] static double xWithDirection(double x, Direction d);
  [[nodiscard]] static double yWithDirection(double y, Direction d);
  [[nodiscard]] double roundXWithDirection(double x, Direction d) const;
  [[nodiscard]] double roundYWithDirection(double y, Direction d) const;

  [[nodiscard]] bool canPass(double x, double y, Direction d) const;
  [[nodiscard]] bool canPassDiagonally(double x, double y, Direction horz, Direction vert) const;

protected:
  /**
   * Whether the character is close enough to the screen to move on its own, which the game checks so off-screen
   * events stay put.
   */
  [[nodiscard]] virtual bool isNearTheScreen() const { return true; }

  [[nodiscard]] const ICharacterWorld* world() const { return m_world; }

  void updateStop();
  void updateJump();
  void updateMove();
  void updateAnimation();
  void updateAnimationCount();
  void updatePattern();
  void updateSelfMove();
  void updateMoveRoute();
  void advanceMoveRouteIndex();
  void processRouteEnd();
  void memorizeMoveRoute();
  void restoreMoveRoute();

  [[nodiscard]] float animationWait() const;
  [[nodiscard]] float realMoveSpeed() const;
  [[nodiscard]] double distancePerFrame() const { return std::pow(2, realMoveSpeed()) / 256; }
  void resetPattern() { setPattern(1); }
  void resetStopCount() { m_stopCount = 0; }
  [[nodiscard]] bool checkStop(const int threshold) const { return m_stopCount > threshold; }
  [[nodiscard]] double stopCountThreshold() const { return 30 * (5 - moveFrequency()); }
  void setMovementSuccess(const bool success) { m_movementSuccess = success; }
  void increaseSteps();
  void refreshBushDepth();
  void straighten();

  [[nodiscard]] bool isObjectCharacter() const;
  [[nodiscard]] bool isMapPassable(double x, double y, Direction d) const;
  [[nodiscard]] bool isNearThePlayer() const;
  [[nodiscard]] double deltaXFrom(double x) const;
  [[nodiscard]] double deltaYFrom(double y) const;

  void moveTypeRandom();
  void moveTypeTowardPlayer();
  void moveTypeCustom() { updateMoveRoute(); }

  void moveRandom();
  void moveForward() { moveStraight(m_direction); }
  void moveBackward();
  void moveStraight(Direction d);
  void moveDiagonally(Direction horz, Direction vert);
  void moveTowardCharacter(double x, double y);
  void moveAwayFromCharacter(double x, double y);
  void moveTowardPlayer();
  void moveAwayFromPlayer();
  void jump(double x, double y);

  void turnRight90();
  void turnLeft90();
  void turn180() { setDirection(reverseDir(m_direction)); }
  void turnLeftOrRight90();
  void turnRandom();
  void turnTowardCharacter(double x, double y);
  void turnAwayFromCharacter(double x, double y);
  void turnTowardPlayer();
  void turnAwayFromPlayer();

  double m_x{0};
  double m_y{0};
  double m_realX{0};
  double m_realY{0};
  Direction m_direction{Direction::Down};
  int m_pattern{1};
  int m_originalPattern{1};
  MoveType m_moveType{MoveType::Fixed};

private:
  const ICharacterWorld* m_world{nullptr};
  std::string m_characterName;
  int m_characterIndex{0};
  bool m_isDashing{false};
  double m_moveSpeed{4};
  double m_moveFrequency{6};
  float m_animationCount{0};
  int m_stopCount{0};
  bool m_through{false};
  bool m_movementSuccess{true};
  int m_waitCount{0};
  bool m_walkAnime{true};
  bool m_stepAnime{false};
  bool m_directionFix{false};
  bool m_transparent{false};
  int m_opacity{255};
  Blend m_blendMode{Blend::Normal};
  EventPriority m_priorityType{EventPriority::Same_as_characters};
  MovementRoute* m_moveRoute{nullptr};
  int m_moveRouteIndex{0};
  bool m_moveRouteForcing{false};
  MovementRoute* m_originalMoveRoute{nullptr};
  int m_originalMoveRouteIndex{0};
  int m_jumpPeak{0};
  int m_jumpCount{0};
  int m_bushDepth{0};
  bool m_skipUndecidedSteps{false};
};
