#ifndef ORE_EDITOR_DATABASE_ICON_SHEET_HPP
#define ORE_EDITOR_DATABASE_ICON_SHEET_HPP
#include "glacier/core/Types.hpp"
#include "glacier/render/RenderTypes.hpp"

#include "glacier/core/Image.hpp"
#include "glacier/util/Math.hpp"
#include <limits>

namespace editor {
// RPG Maker stores icon IDs with a fixed 16-column stride. The PNG can have
// extra padding, missing columns or an incomplete row at the bottom.
class IconSheet {
public:
  static constexpr int STRIDE = 16;
  static constexpr int STANDARD_SIZE = 32;

  IconSheet() = default;

  IconSheet(const glacier::Image& image, int size)
  : m_image(image.withFilter(glacier::render::TextureFilter::Nearest))
  , m_size(size > 0 ? size : STANDARD_SIZE)
  , m_columns(static_cast<int>(glacier::util::min(static_cast<unsigned>(STRIDE), image.width() / static_cast<unsigned>(m_size))))
  , m_rows(static_cast<int>(glacier::util::min(static_cast<unsigned>(std::numeric_limits<int>::max() / STRIDE), image.height() / static_cast<unsigned>(m_size)))) {}

  [[nodiscard]] const glacier::Image& image() const {
    return m_image;
  }

  [[nodiscard]] float previewScale() const {
    return static_cast<float>(STANDARD_SIZE) / static_cast<float>(m_size);
  }

  [[nodiscard]] int columns() const {
    return m_columns;
  }

  [[nodiscard]] int rows() const {
    return m_rows;
  }

  [[nodiscard]] bool contains(int index) const {
    return index >= 0 && index % STRIDE < m_columns && index / STRIDE < m_rows;
  }

  [[nodiscard]] glacier::Rect source(int index) const {
    if (!contains(index)) {
      return {};
    }

    const float width = static_cast<float>(m_size) / static_cast<float>(m_image.width());
    const float height = static_cast<float>(m_size) / static_cast<float>(m_image.height());
    const int row = index / STRIDE;
    return {.x = static_cast<float>(index % STRIDE) * width, .y = static_cast<float>(row) * height, .width = width, .height = height};
  }

  [[nodiscard]] glacier::Rect source() const {
    const auto cell = source(0);
    return {.width = static_cast<float>(m_columns) * cell.width, .height = static_cast<float>(m_rows) * cell.height};
  }

private:
  glacier::Image m_image;
  int m_size{STANDARD_SIZE};
  int m_columns{};
  int m_rows{};
};
} // namespace editor

#endif
