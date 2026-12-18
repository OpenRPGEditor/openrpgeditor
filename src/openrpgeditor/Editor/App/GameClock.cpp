#include "Editor/App/GameClock.hpp"

#include <imgui.h>

#include <algorithm>

int GameClock::frames() {
  // Advanced once in each of the editor's frames, by its first caller, keeping what's left of a game frame for the next
  static int lastFrame = -1;
  static double accumulated = 0.0;
  static int frames = 0;
  if (const int frame = ImGui::GetFrameCount(); frame != lastFrame) {
    lastFrame = frame;
    accumulated += std::clamp(static_cast<double>(ImGui::GetIO().DeltaTime), 0.0, MaxCatchUp) * FramesPerSecond;
    frames = static_cast<int>(accumulated);
    accumulated -= frames;
  }
  return frames;
}
