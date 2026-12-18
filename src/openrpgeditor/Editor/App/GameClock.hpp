#pragma once

/**
 * @class GameClock Editor/App/GameClock.hpp
 * @brief The game's frames, which its logic runs on: a fixed 60 a second, whatever the editor's frame rate.
 *
 * RPG Maker MV and MZ step events and characters once per game frame, 60 times a second, catching up on frames the
 * display missed but by no more than a quarter of a second's worth at once (SceneManager.updateMain). Anything in the
 * editor that runs game logic, such as events moving in game preview or a movement route played back, steps it
 * GameClock::frames() times a frame, so it moves at the game's speed on any display.
 */
class GameClock {
public:
  /**
   * How many game frames have passed since the editor's last frame. The same for every caller in a frame.
   */
  [[nodiscard]] static int frames();

  // The game's frame rate
  static constexpr double FramesPerSecond = 60.0;
  // The most time one of the editor's frames catches up on, as the game has it
  static constexpr double MaxCatchUp = 0.25;
};
