#pragma once

#include "Editor/Graphics/Texture.hpp"

#include <imgui.h>

#include <string>
#include <string_view>

/**
 * @class ParallaxTexture Editor/Graphics/ParallaxTexture.hpp
 * @brief A map's parallax: its image repeated across the map, scrolling as the game scrolls it.
 *
 * The image is drawn as one quad over the map with texture coordinates past 1, which its repeating sampler tiles, and
 * scrolls by moving those coordinates, so nothing is drawn into a texture of its own.
 *
 * It scrolls as RPG Maker's Game_Map does: a looping axis moves by its scroll speed / 4 pixels each of the game's
 * frames, or / 2 for an image whose name starts with "!", which moves with the map. One that doesn't loop only moves
 * with the screen, which the editor's view of the whole map doesn't have, so it stays put.
 */
class ParallaxTexture {
public:
  ParallaxTexture() = default;
  /**
   * @param name The parallax's name in the project, as the map has it
   */
  explicit ParallaxTexture(std::string_view name) { setName(name); }

  [[nodiscard]] const std::string& name() const { return m_name; }
  void setName(std::string_view name);

  /**
   * The scroll speeds, as the map has them, from -32 to 32
   */
  void setScroll(int x, int y);
  void setLoop(bool x, bool y);

  /**
   * Whether it scrolls, as in game preview. It goes back to where it started when it stops.
   */
  [[nodiscard]] bool isScrolling() const { return m_scrolling; }
  void setScrolling(bool scrolling);

  /**
   * Moves it on by @p deltaTime seconds, while it's scrolling.
   */
  void update(float deltaTime);

  /**
   * Draws it over @p min to @p max, at @p scale screen pixels to the image's.
   */
  void draw(ImDrawList* drawList, const ImVec2& min, const ImVec2& max, float scale) const;

  explicit operator bool() const { return static_cast<bool>(m_texture); }

private:
  std::string m_name;
  Texture m_texture;
  // A name starting with "!" moves with the map, twice as fast as one that doesn't
  bool m_zero{false};
  int m_scrollX{0};
  int m_scrollY{0};
  bool m_loopX{false};
  bool m_loopY{false};
  bool m_scrolling{false};
  // How far it's scrolled, in the image's pixels, kept within its size
  ImVec2 m_offset{0.f, 0.f};
};
