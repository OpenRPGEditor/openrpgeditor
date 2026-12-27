#ifndef ORE_CELL_ANIMATION_HPP
#define ORE_CELL_ANIMATION_HPP

#include "glacier/core/Image.hpp"
#include "glacier/core/Types.hpp"

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <span>
#include <vector>

namespace editor {
// MV and MZ's legacy animations advance one cell frame every four 60 Hz ticks.
class CellAnimation {
public:
  struct Target {
    glacier::Image image;
    glacier::Color flash;
    bool hidden{};
    glacier::Color placeholder{};
  };

  static constexpr int WIDTH = 816;
  static constexpr int HEIGHT = 624;
  static constexpr int TICKS_PER_FRAME = 4;
  static constexpr std::size_t LAYER_COUNT = 16;

  // Coordinates are relative to the battler anchor, before preview clipping.
  struct Bounds {
    int left{};
    int top{};
    int right{};
    int bottom{};
    bool operator==(const Bounds&) const = default;
  };

  struct Component {
    int first{};
    int end{};
    Bounds area;
  };

  [[nodiscard]] const Component* component(std::size_t slot) const noexcept;
  bool load(const std::filesystem::path& project, const nlohmann::ordered_json& record);

  [[nodiscard]] int frameCount() const noexcept {
    return static_cast<int>(m_frames.size());
  }

  [[nodiscard]] const std::array<glacier::Image, 2>& sheets() const noexcept {
    return m_sheets;
  }

  // Absolute frame coordinate shared by the renderer and canvas hit testing.
  [[nodiscard]] int anchorY(const Target* target = nullptr) const noexcept;

  // The alternate square color is supplied only by the editing surface.
  [[nodiscard]] std::span<const std::uint8_t> render(int index, glacier::Color background, bool mirror = false, const Target* target = nullptr, std::bitset<LAYER_COUNT> hidden = {},
                                                     std::optional<glacier::Color> checker = std::nullopt, float displayScale = 1.F);

private:
  struct Cell {
    std::size_t slot{};
    int pattern{};
    int x{};
    int y{};
    float scale{};
    float cosine{};
    float sine{};
    bool flip{};
    int opacity{};
    int blend{};
    Bounds area;
  };

  void draw(const Cell& cell, bool mirror, int originY);
  void drawTarget(const Target& target);
  std::array<glacier::Image, 2> m_sheets;
  std::array<std::optional<Component>, LAYER_COUNT> m_components;
  std::vector<std::vector<Cell>> m_frames;
  int m_anchor{};
  std::vector<std::uint8_t> m_pixels;
};
} // namespace editor

#endif
