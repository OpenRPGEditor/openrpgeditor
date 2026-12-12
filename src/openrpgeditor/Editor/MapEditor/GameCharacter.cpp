#include "Editor/MapEditor/GameCharacter.hpp"

#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/EventCommands/MovementRoute/BlendMode.hpp"
#include "Database/EventCommands/MovementRoute/ChangeImage.hpp"
#include "Database/EventCommands/MovementRoute/ChangeOpacity.hpp"
#include "Database/EventCommands/MovementRoute/Frequency.hpp"
#include "Database/EventCommands/MovementRoute/Jump.hpp"
#include "Database/EventCommands/MovementRoute/Speed.hpp"
#include "Database/EventCommands/MovementRoute/Wait.hpp"
#include "Database/MovementRoute.hpp"
#include "Utils/JavaMath.hpp"

#include <algorithm>

// Game_CharacterBase.update
void GameCharacter::update() {
  if (isStopping()) {
    updateStop();
  }
  if (isJumping()) {
    updateJump();
  } else if (isMoving()) {
    updateMove();
  }
  updateAnimation();
}

void GameCharacter::finishMovement() {
  m_jumpCount = 0;
  m_realX = m_x = m_world ? m_world->roundX(m_x) : m_x;
  m_realY = m_y = m_world ? m_world->roundY(m_y) : m_y;
}

void GameCharacter::locate(const double x, const double y) {
  m_x = m_realX = x;
  m_y = m_realY = y;
  m_jumpCount = 0;
}

void GameCharacter::setDirection(const Direction d) {
  if (!m_directionFix && d != Direction::Retain) {
    m_direction = d;
  }
  resetStopCount();
}

// Game_Event.updateStop and Game_Character.updateStop: a forced route runs every frame, the event's own movement when
// it has stood long enough
void GameCharacter::updateStop() {
  m_stopCount++;
  if (m_moveRouteForcing) {
    updateMoveRoute();
  } else {
    updateSelfMove();
  }
}

void GameCharacter::updateJump() {
  m_jumpCount--;
  m_realX = (m_realX * m_jumpCount + m_x) / (m_jumpCount + 1.0);
  m_realY = (m_realY * m_jumpCount + m_y) / (m_jumpCount + 1.0);
  refreshBushDepth();
  if (m_jumpCount == 0) {
    m_realX = m_x = m_world ? m_world->roundX(m_x) : m_x;
    m_realY = m_y = m_world ? m_world->roundY(m_y) : m_y;
  }
}

void GameCharacter::updateMove() {
  if (m_x < m_realX) {
    m_realX = std::max(m_realX - distancePerFrame(), m_x);
  }
  if (m_x > m_realX) {
    m_realX = std::min(m_realX + distancePerFrame(), m_x);
  }
  if (m_y < m_realY) {
    m_realY = std::max(m_realY - distancePerFrame(), m_y);
  }
  if (m_y > m_realY) {
    m_realY = std::min(m_realY + distancePerFrame(), m_y);
  }
  if (!isMoving()) {
    refreshBushDepth();
  }
}

void GameCharacter::updateAnimation() {
  updateAnimationCount();
  if (m_animationCount >= animationWait()) {
    updatePattern();
    m_animationCount = 0;
  }
}

void GameCharacter::updateAnimationCount() {
  if (isMoving() && hasWalkAnime()) {
    m_animationCount += 1.5f;
  } else if (hasStepAnime() || !isOriginalPattern()) {
    m_animationCount += 1.f;
  }
}

void GameCharacter::updatePattern() {
  if (!hasStepAnime() && m_stopCount > 0) {
    resetPattern();
  } else {
    m_pattern = (m_pattern + 1) % maxPattern();
  }
}

float GameCharacter::animationWait() const { return (9 - realMoveSpeed()) * 3; }

float GameCharacter::realMoveSpeed() const { return static_cast<float>(m_moveSpeed) + (isDashing() ? 1.f : 0.f); }

void GameCharacter::updateSelfMove() {
  if (isNearTheScreen() && checkStop(static_cast<int>(stopCountThreshold()))) {
    switch (m_moveType) {
    case MoveType::Random:
      moveTypeRandom();
      break;
    case MoveType::Approach:
      moveTypeTowardPlayer();
      break;
    case MoveType::Custom:
      moveTypeCustom();
      break;
    default:
      break;
    }
  }
}

// Game_Character.updateRoutineMove
void GameCharacter::updateMoveRoute() {
  if (m_waitCount > 0) {
    m_waitCount--;
    return;
  }
  setMovementSuccess(true);
  if (m_moveRoute && m_moveRouteIndex >= 0 && m_moveRouteIndex < static_cast<int>(m_moveRoute->list().size())) {
    processMoveCommand(m_moveRoute->list()[m_moveRouteIndex]);
    advanceMoveRouteIndex();
  }
}

void GameCharacter::advanceMoveRouteIndex() {
  if (m_moveRoute && (isMovementSucceeded() || m_moveRoute->skippable())) {
    const int numCommands = static_cast<int>(m_moveRoute->list().size()) - 1;
    m_moveRouteIndex++;
    if (m_moveRoute->repeat() && m_moveRouteIndex >= numCommands) {
      m_moveRouteIndex = 0;
    }
  }
}

void GameCharacter::processRouteEnd() {
  if (m_moveRoute && m_moveRoute->repeat()) {
    m_moveRouteIndex = -1;
  } else if (m_moveRouteForcing) {
    m_moveRouteForcing = false;
    restoreMoveRoute();
  }
}

void GameCharacter::setMoveRoute(MovementRoute* moveRoute) {
  m_moveRoute = moveRoute;
  m_moveRouteIndex = 0;
  m_moveRouteForcing = false;
}

void GameCharacter::forceMoveRoute(MovementRoute* moveRoute) {
  if (!m_originalMoveRoute) {
    memorizeMoveRoute();
  }
  m_moveRoute = moveRoute;
  m_moveRouteIndex = 0;
  m_moveRouteForcing = true;
  m_waitCount = 0;
}

void GameCharacter::memorizeMoveRoute() {
  m_originalMoveRoute = m_moveRoute;
  m_originalMoveRouteIndex = m_moveRouteIndex;
}

void GameCharacter::restoreMoveRoute() {
  m_moveRoute = m_originalMoveRoute;
  m_moveRouteIndex = m_originalMoveRouteIndex;
  m_originalMoveRoute = nullptr;
}

bool GameCharacter::isUndecidedStep(const EventCode code) {
  switch (code) {
  case EventCode::Move_at_Random:
  case EventCode::Move_toward_Player:
  case EventCode::Move_away_from_Player:
  case EventCode::Turn_90_deg_Left_or_Right:
  case EventCode::Turn_at_Random:
  case EventCode::Turn_toward_Player:
  case EventCode::Turn_away_from_Player:
    return true;
  default:
    return false;
  }
}

// Game_Character.processMoveCommand
void GameCharacter::processMoveCommand(const std::shared_ptr<IEventCommand>& command) {
  if (!command) {
    return;
  }
  if (m_skipUndecidedSteps && isUndecidedStep(command->code())) {
    return;
  }
  switch (command->code()) {
  case EventCode::Event_Dummy:
    processRouteEnd();
    break;
  case EventCode::Move_Down:
    moveStraight(Direction::Down);
    break;
  case EventCode::Move_Left:
    moveStraight(Direction::Left);
    break;
  case EventCode::Move_Right:
    moveStraight(Direction::Right);
    break;
  case EventCode::Move_Up:
    moveStraight(Direction::Up);
    break;
  case EventCode::Move_Lower_Left:
    moveDiagonally(Direction::Left, Direction::Down);
    break;
  case EventCode::Move_Lower_Right:
    moveDiagonally(Direction::Right, Direction::Down);
    break;
  case EventCode::Move_Upper_Left:
    moveDiagonally(Direction::Left, Direction::Up);
    break;
  case EventCode::Move_Upper_Right:
    moveDiagonally(Direction::Right, Direction::Up);
    break;
  case EventCode::Move_at_Random:
    moveRandom();
    break;
  case EventCode::Move_toward_Player:
    moveTowardPlayer();
    break;
  case EventCode::Move_away_from_Player:
    moveAwayFromPlayer();
    break;
  case EventCode::_1_Step_Forward:
    moveForward();
    break;
  case EventCode::_1_Step_Backward:
    moveBackward();
    break;
  case EventCode::Jump: {
    const auto jumpCmd = std::static_pointer_cast<MovementJumpCommand>(command);
    jump(jumpCmd->x, jumpCmd->y);
  } break;
  case EventCode::Wait_del_Movement:
    m_waitCount = std::static_pointer_cast<MovementWaitCommand>(command)->duration - 1;
    break;
  case EventCode::Turn_Down:
    setDirection(Direction::Down);
    break;
  case EventCode::Turn_Left:
    setDirection(Direction::Left);
    break;
  case EventCode::Turn_Right:
    setDirection(Direction::Right);
    break;
  case EventCode::Turn_Up:
    setDirection(Direction::Up);
    break;
  case EventCode::Turn_90_deg_Right:
    turnRight90();
    break;
  case EventCode::Turn_90_deg_Left:
    turnLeft90();
    break;
  case EventCode::Turn_180_deg:
    turn180();
    break;
  case EventCode::Turn_90_deg_Left_or_Right:
    turnLeftOrRight90();
    break;
  case EventCode::Turn_at_Random:
    turnRandom();
    break;
  case EventCode::Turn_toward_Player:
    turnTowardPlayer();
    break;
  case EventCode::Turn_away_from_Player:
    turnAwayFromPlayer();
    break;
  case EventCode::Speed:
    setMoveSpeed(std::static_pointer_cast<MovementSpeedCommand>(command)->speed);
    break;
  case EventCode::Frequency:
    setMoveFrequency(std::static_pointer_cast<MovementFrequencyCommand>(command)->frequency);
    break;
  case EventCode::Walking_Animation_ON:
    setWalkAnime(true);
    break;
  case EventCode::Walking_Animation_OFF:
    setWalkAnime(false);
    break;
  case EventCode::Stepping_Animation_ON:
    setStepAnime(true);
    break;
  case EventCode::Stepping_Animation_OFF:
    setStepAnime(false);
    break;
  case EventCode::Direction_Fix_ON:
    setDirectionFix(true);
    break;
  case EventCode::Direction_Fix_OFF:
    setDirectionFix(false);
    break;
  case EventCode::Through_ON:
    setThrough(true);
    break;
  case EventCode::Through_OFF:
    setThrough(false);
    break;
  case EventCode::Transparent_ON:
    setTransparent(true);
    break;
  case EventCode::Transparent_OFF:
    setTransparent(false);
    break;
  case EventCode::Change_Image: {
    const auto imageCmd = std::static_pointer_cast<MovementChangeImageCommand>(command);
    setImage(imageCmd->image, imageCmd->character);
  } break;
  case EventCode::Change_Opacity:
    setOpacity(std::static_pointer_cast<MovementChangeOpacityCommand>(command)->opacity);
    break;
  case EventCode::Change_Blend_Mode:
    setBlendMode(std::static_pointer_cast<MovementChangeBlendModeCommand>(command)->mode);
    break;
  default:
    // Switches, sound effects and scripts change nothing about how the character moves
    break;
  }
}

void GameCharacter::increaseSteps() {
  if (m_world && m_world->isLadder(m_x, m_y)) {
    setDirection(Direction::Up);
  }
  resetStopCount();
  refreshBushDepth();
}

void GameCharacter::refreshBushDepth() {
  if (isNormalPriority() && !isObjectCharacter() && m_world && m_world->isBush(m_x, m_y) && !isJumping()) {
    if (!isMoving()) {
      m_bushDepth = 12;
    }
  } else {
    m_bushDepth = 0;
  }
}

void GameCharacter::straighten() {
  if (hasWalkAnime() || hasStepAnime()) {
    m_pattern = 1;
  }
  m_animationCount = 0;
}

// ImageManager.isObjectCharacter: a "!" among the signs that start the file name
bool GameCharacter::isObjectCharacter() const {
  const auto end = m_characterName.find_first_not_of("!$");
  return m_characterName.substr(0, end).find('!') != std::string::npos;
}

Direction GameCharacter::reverseDir(const Direction d) {
  switch (d) {
  case Direction::Up:
    return Direction::Down;
  case Direction::Down:
    return Direction::Up;
  case Direction::Left:
    return Direction::Right;
  case Direction::Right:
    return Direction::Left;
  default:
    return d;
  }
}

double GameCharacter::xWithDirection(const double x, const Direction d) { return x + (d == Direction::Right ? 1 : d == Direction::Left ? -1 : 0); }
double GameCharacter::yWithDirection(const double y, const Direction d) { return y + (d == Direction::Down ? 1 : d == Direction::Up ? -1 : 0); }
double GameCharacter::roundXWithDirection(const double x, const Direction d) const { return m_world ? m_world->roundX(xWithDirection(x, d)) : xWithDirection(x, d); }
double GameCharacter::roundYWithDirection(const double y, const Direction d) const { return m_world ? m_world->roundY(yWithDirection(y, d)) : yWithDirection(y, d); }

bool GameCharacter::isMapPassable(const double x, const double y, const Direction d) const {
  const double x2 = roundXWithDirection(x, d);
  const double y2 = roundYWithDirection(y, d);
  return m_world->isPassable(x, y, d) && m_world->isPassable(x2, y2, reverseDir(d));
}

bool GameCharacter::canPass(const double x, const double y, const Direction d) const {
  if (!m_world) {
    return false;
  }
  const double x2 = roundXWithDirection(x, d);
  const double y2 = roundYWithDirection(y, d);
  if (!m_world->isValid(x2, y2)) {
    return false;
  }
  if (isThrough()) {
    return true;
  }
  if (!isMapPassable(x, y, d)) {
    return false;
  }
  return !m_world->isCollidedWithCharacters(x2, y2, *this);
}

bool GameCharacter::canPassDiagonally(const double x, const double y, const Direction horz, const Direction vert) const {
  const double x2 = roundXWithDirection(x, horz);
  const double y2 = roundYWithDirection(y, vert);
  if (canPass(x, y, vert) && canPass(x, y2, horz)) {
    return true;
  }
  return canPass(x, y, horz) && canPass(x2, y, vert);
}

double GameCharacter::deltaXFrom(const double x) const { return m_world ? m_world->deltaX(m_x, x) : m_x - x; }
double GameCharacter::deltaYFrom(const double y) const { return m_world ? m_world->deltaY(m_y, y) : m_y - y; }

bool GameCharacter::isNearThePlayer() const {
  if (!m_world) {
    return false;
  }
  return std::abs(deltaXFrom(m_world->playerX())) + std::abs(deltaYFrom(m_world->playerY())) < 20;
}

void GameCharacter::moveTypeRandom() {
  switch (Math::randomInt(6)) {
  case 0:
  case 1:
    moveRandom();
    break;
  case 2:
  case 3:
  case 4:
    moveForward();
    break;
  case 5:
    resetStopCount();
    break;
  default:
    break;
  }
}

void GameCharacter::moveTypeTowardPlayer() {
  if (isNearThePlayer()) {
    switch (Math::randomInt(6)) {
    case 0:
    case 1:
    case 2:
    case 3:
      moveTowardPlayer();
      break;
    case 4:
      moveRandom();
      break;
    case 5:
      moveForward();
      break;
    default:
      break;
    }
  } else {
    moveRandom();
  }
}

void GameCharacter::moveRandom() {
  if (const auto d = static_cast<Direction>(2 + Math::randomInt(4) * 2); canPass(m_x, m_y, d)) {
    moveStraight(d);
  }
}

void GameCharacter::moveBackward() {
  const auto lastDirectionFix = directionFix();
  setDirectionFix(true);
  moveStraight(reverseDir(m_direction));
  setDirectionFix(lastDirectionFix);
}

void GameCharacter::moveStraight(const Direction d) {
  setMovementSuccess(canPass(m_x, m_y, d));
  if (isMovementSucceeded()) {
    setDirection(d);
    m_x = roundXWithDirection(m_x, d);
    m_y = roundYWithDirection(m_y, d);
    m_realX = xWithDirection(m_x, reverseDir(d));
    m_realY = yWithDirection(m_y, reverseDir(d));
    increaseSteps();
  } else {
    setDirection(d);
  }
}

void GameCharacter::moveDiagonally(const Direction horz, const Direction vert) {
  setMovementSuccess(canPassDiagonally(m_x, m_y, horz, vert));
  if (isMovementSucceeded()) {
    m_x = roundXWithDirection(m_x, horz);
    m_y = roundYWithDirection(m_y, vert);
    m_realX = xWithDirection(m_x, reverseDir(horz));
    m_realY = yWithDirection(m_y, reverseDir(vert));
    increaseSteps();
  }
  if (m_direction == reverseDir(horz)) {
    setDirection(horz);
  }
  if (m_direction == reverseDir(vert)) {
    setDirection(vert);
  }
}

void GameCharacter::moveTowardCharacter(const double x, const double y) {
  const double sx = deltaXFrom(x);
  const double sy = deltaYFrom(y);
  if (std::abs(sx) > std::abs(sy)) {
    moveStraight(sx > 0 ? Direction::Left : Direction::Right);
    if (!isMovementSucceeded() && sy != 0) {
      moveStraight(sy > 0 ? Direction::Up : Direction::Down);
    }
  } else if (sy != 0) {
    moveStraight(sy > 0 ? Direction::Up : Direction::Down);
    if (!isMovementSucceeded() && sx != 0) {
      moveStraight(sx > 0 ? Direction::Left : Direction::Right);
    }
  }
}

void GameCharacter::moveAwayFromCharacter(const double x, const double y) {
  const double sx = deltaXFrom(x);
  const double sy = deltaYFrom(y);
  if (std::abs(sx) > std::abs(sy)) {
    moveStraight(sx > 0 ? Direction::Right : Direction::Left);
    if (!isMovementSucceeded() && sy != 0) {
      moveStraight(sy > 0 ? Direction::Down : Direction::Up);
    }
  } else if (sy != 0) {
    moveStraight(sy > 0 ? Direction::Down : Direction::Up);
    if (!isMovementSucceeded() && sx != 0) {
      moveStraight(sx > 0 ? Direction::Right : Direction::Left);
    }
  }
}

void GameCharacter::moveTowardPlayer() {
  if (m_world) {
    moveTowardCharacter(m_world->playerX(), m_world->playerY());
  }
}

void GameCharacter::moveAwayFromPlayer() {
  if (m_world) {
    moveAwayFromCharacter(m_world->playerX(), m_world->playerY());
  }
}

// Game_CharacterBase.jump: faces the way it jumps along the longer axis, and is in the air longer the farther it goes
void GameCharacter::jump(const double x, const double y) {
  if (std::abs(x) > std::abs(y)) {
    if (x != 0) {
      setDirection(x < 0 ? Direction::Left : Direction::Right);
    }
  } else if (y != 0) {
    setDirection(y < 0 ? Direction::Up : Direction::Down);
  }
  m_x += x;
  m_y += y;
  const int distance = static_cast<int>(std::round(std::sqrt(x * x + y * y)));
  m_jumpPeak = 10 + distance - static_cast<int>(m_moveSpeed);
  m_jumpCount = m_jumpPeak * 2;
  resetStopCount();
  straighten();
}

void GameCharacter::turnRight90() {
  switch (m_direction) {
  case Direction::Down:
    setDirection(Direction::Left);
    break;
  case Direction::Left:
    setDirection(Direction::Up);
    break;
  case Direction::Right:
    setDirection(Direction::Down);
    break;
  case Direction::Up:
    setDirection(Direction::Right);
    break;
  default:
    break;
  }
}

void GameCharacter::turnLeft90() {
  switch (m_direction) {
  case Direction::Down:
    setDirection(Direction::Right);
    break;
  case Direction::Left:
    setDirection(Direction::Down);
    break;
  case Direction::Right:
    setDirection(Direction::Up);
    break;
  case Direction::Up:
    setDirection(Direction::Left);
    break;
  default:
    break;
  }
}

void GameCharacter::turnLeftOrRight90() {
  if (Math::randomInt(2) == 0) {
    turnRight90();
  } else {
    turnLeft90();
  }
}

void GameCharacter::turnRandom() { setDirection(static_cast<Direction>(2 + Math::randomInt(4) * 2)); }

// Game_Character.turnTowardCharacter: a positive delta means the other character is to the left or above
void GameCharacter::turnTowardCharacter(const double x, const double y) {
  const double sx = deltaXFrom(x);
  const double sy = deltaYFrom(y);
  if (std::abs(sx) > std::abs(sy)) {
    setDirection(sx > 0 ? Direction::Left : Direction::Right);
  } else if (sy != 0) {
    setDirection(sy > 0 ? Direction::Up : Direction::Down);
  }
}

void GameCharacter::turnAwayFromCharacter(const double x, const double y) {
  const double sx = deltaXFrom(x);
  const double sy = deltaYFrom(y);
  if (std::abs(sx) > std::abs(sy)) {
    setDirection(sx > 0 ? Direction::Right : Direction::Left);
  } else if (sy != 0) {
    setDirection(sy > 0 ? Direction::Down : Direction::Up);
  }
}

void GameCharacter::turnTowardPlayer() {
  if (m_world) {
    turnTowardCharacter(m_world->playerX(), m_world->playerY());
  }
}

void GameCharacter::turnAwayFromPlayer() {
  if (m_world) {
    turnAwayFromCharacter(m_world->playerX(), m_world->playerY());
  }
}
