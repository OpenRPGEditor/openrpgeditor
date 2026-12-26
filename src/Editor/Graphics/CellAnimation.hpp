#pragma once

#include "glacier/core/Types.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <nlohmann/json_fwd.hpp>
#include <span>
#include <string>
#include <vector>

namespace editor {
// MV and MZ's legacy animations advance one cell frame every four 60 Hz ticks.
class CellAnimation {
public:
  static constexpr int WIDTH = 816;
  static constexpr int HEIGHT = 624;
  static constexpr int TICKS_PER_FRAME = 4;
  bool load(const std::filesystem::path& project, const nlohmann::ordered_json& record);

  [[nodiscard]] int frameCount() const noexcept {
    return static_cast<int>(m_frames.size());
  }

  [[nodiscard]] std::span<const std::uint8_t> render(int index, glacier::Color background, bool mirror = false);

private:
  struct Sheet {
    int width{};
    int height{};
    std::vector<std::uint8_t> pixels;
    bool load(const std::filesystem::path& project, std::string name, int hue);
  };

  struct Cell {
    int pattern;
    int x;
    int y;
    float scale;
    float rotation;
    bool flip;
    int opacity;
    int blend;
  };

  void draw(const Cell& cell, bool mirror);
  std::array<Sheet, 2> m_sheets;
  std::vector<std::vector<Cell>> m_frames;
  int m_anchorY{};
  std::vector<std::uint8_t> m_pixels;
};
} // namespace editor
