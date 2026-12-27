#pragma once

#include "Database/TileHelper.hpp"
#include "Editor/Map/Checkerboard.hpp"
#include "Editor/Map/MapViewport.hpp"
#include "Editor/Map/RegionDefinitions.hpp"
#include "Editor/Map/RegionTile.hpp"
#include "Editor/Map/RegionTools.hpp"
#include "Editor/Map/Tilemap/MapTiles.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Math.hpp"

namespace editor {
class TilePaletteView final : public glacier::Widget {
public:
  explicit TilePaletteView(const MapTiles& tiles)
  : m_tiles(tiles) {}

  void setGeometry(const glacier::Rect& rect) override {
    Widget::setGeometry(rect);
    layout();
  }

  [[nodiscard]] int rows() const {
    if (m_page != 0) {
      return 32;
    }

    int count = 0;
    for (int i = 0; i < 5; ++i) {
      if (!m_tiles.images[i].isNull()) {
        count += ROWS[i];
      }
    }

    return count;
  }

  [[nodiscard]] int tileAt(int cell) const {
    if (cell < 0 || cell >= rows() * 8) {
      return -1;
    }

    if (m_page == 5) {
      return cell;
    }

    if (m_page > 0) {
      return (m_page - 1) * 256 + cell;
    }

    for (int i = 0; i < 5; ++i) {
      if (m_tiles.images[i].isNull()) {
        continue;
      }

      if (cell < ROWS[i] * 8) {
        return STARTS[i] + cell * (i == 4 ? 1 : 48);
      }

      cell -= ROWS[i] * 8;
    }

    return -1;
  }

  void setRegionTools(RegionTools* controls, const RegionDefinitions* definitions) {
    m_controls = controls;
    m_definitions = definitions;
    layout();
  }

  void selectRegion(int id) {
    if (id < 0 || id > 255) {
      return;
    }

    m_selection[5] = id;
    selectPage(5);
    auto row = (id / 8) * m_size;
    if (row < m_view.offset().y || row + m_size > m_view.offset().y + m_view.view().height) {
      m_view.scrollTo(0, row - (m_view.view().height - m_size) / 2);
    }
  }

  void selectPage(int page) {
    if (page < 0 || page > 5) {
      return;
    }

    showPage(page);
    select(m_selection.at(page));
  }

  void refreshSheets() {
    if (!hasPage(m_page)) {
      selectPage(0);
      return;
    }

    layout();
  }

  void sample(int id) {
    if (id < 0) {
      return;
    }

    // Display the sampled sheet without emitting picked. That signal would
    // replace TilePainter's sampled stack with a single palette tile.
    if (m_page != 5) {
      const int page = id >= TileHelper::TILE_ID_A5 ? 0 : 1 + (id / 256);
      if (page != m_page && page <= 4 && hasPage(page)) {
        showPage(page);
      }
    }

    for (int i = 0; i < rows() * 8; ++i) {
      const int base = tileAt(i);
      if (base == id || (base >= 2048 && id >= base && id < base + 48)) {
        m_selection[m_page] = i;
        m_view.scrollTo(0, (i / 8) * m_size);
        break;
      }
    }
  }

  void handle(const glacier::render::InputEvent& event, glacier::Vec2 pointer) {
    using enum glacier::render::InputEventType;
    if (m_showControls && !m_view.dragging() && m_controls->widget().handleEvent(event)) {
      m_hover = -1;
      return;
    }

    if (m_view.handle(event, pointer)) {
      m_hover = event.type == MouseWheel ? cellAt(pointer) : -1;
      return;
    }

    const glacier::Vec2 pos{event.x, event.y};
    if (event.type == MouseMove || event.type == MouseDown) {
      m_hover = cellAt(pos);
    }

    if (event.type != MouseDown || event.button != 1) {
      return;
    }

    for (int i = 0; i < 6; ++i) {
      if (hasPage(i) && tab(i).contains(pos)) {
        selectPage(i);
        return;
      }
    }

    if (m_hover >= 0) {
      select(m_hover);
    }
  }

  glacier::Signal<int, int> picked;

private:
  static constexpr std::array ROWS{2, 4, 4, 6, 16};
  static constexpr std::array STARTS{2048, 2816, 4352, 5888, 1536};
  const MapTiles& m_tiles;
  MapViewport m_view;
  RegionTools* m_controls{};
  const RegionDefinitions* m_definitions{};
  bool m_showControls{};
  std::array<float, 6> m_scroll{};
  std::array<int, 6> m_selection{0, 1, 0, 0, 0, 0};
  int m_page = 0;
  int m_hover = -1;
  float m_size = 1;

  void showPage(int page) {
    m_scroll.at(m_page) = m_view.view().y - m_view.origin().y;
    m_page = page;
    m_hover = -1;
    layout();
    m_view.scrollTo(0, m_scroll.at(page));
  }

  void select(int cell) {
    const int id = tileAt(cell);
    if (id < 0) {
      return;
    }

    m_selection[m_page] = cell;
    const int layer = m_page == 5 ? 5 : m_page != 0 ? 2 : TileHelper::isTileA2(id) && (id - 2816) / 48 % 8 >= 4 ? 1 : 0;
    picked.emit(layer, id);
  }

  [[nodiscard]] bool hasPage(int index) const {
    return index == 0 || index == 5 || !m_tiles.images[index + 4].isNull();
  }

  glacier::Rect tab(int index) const {
    int count = 0;
    int position = 0;
    for (int page = 0; page < 6; ++page) {
      if (hasPage(page)) {
        ++count;
        if (page < index) {
          ++position;
        }
      }
    }

    const auto g = geometry();
    const float width = glacier::util::min(48.f, g.width / count);
    const float start = g.x + (g.width - count * width) * .5f;
    return {start + position * width, g.bottom() - 30, glacier::util::max(0.f, width - 2), 30};
  }

  int cellAt(glacier::Vec2 pos) const {
    if (!m_view.view().contains(pos)) {
      return -1;
    }

    const auto offset = pos - m_view.origin();
    const int x = int(offset.x / m_size);
    const int y = int(offset.y / m_size);
    return x < 8 && y < rows() ? y * 8 + x : -1;
  }

  void layout() {
    auto frame = geometry();
    frame.height = glacier::util::max(0.F, frame.height - 34);
    const float height = m_page == 5 && m_controls != nullptr ? m_controls->heightForWidth(frame.width) : 0;
    m_showControls = height > 0 && frame.height >= height + 40;
    if (m_showControls) {
      frame.height -= height + 9;
      m_controls->widget().setGeometry({.x = frame.x, .y = frame.bottom() + 5, .width = frame.width, .height = height});
    }

    m_size = glacier::util::max(1.f, std::floor((frame.width - 14) / 8));
    m_view.layout(frame, 8 * m_size, rows() * m_size);
  }

  void paint(glacier::render::Renderer& renderer, const glacier::Theme& theme) override {
    layout();
    const auto& colors = theme.palette;
    const auto origin = m_view.origin();
    renderer.pushClipRect(m_view.view());
    paintCheckerboard(renderer, {origin.x, origin.y, 8 * m_size, rows() * m_size}, m_view.view(), m_page == 5 ? m_size / 2 : 16.f);
    const int first = glacier::util::max(0, int((m_view.view().y - origin.y) / m_size));
    const int last = glacier::util::min(rows(), int((m_view.view().bottom() - origin.y) / m_size) + 1);
    for (int i = first * 8; i < last * 8; ++i) {
      const glacier::Rect box{origin.x + i % 8 * m_size, origin.y + i / 8 * m_size, m_size, m_size};
      const int id = tileAt(i);

      if (m_page == 5) {
        paintRegion(renderer, box, id, true, m_definitions ? m_definitions->color(id) : std::nullopt);
      } else {
        const int shape = TileHelper::isFloorTypeAutotile(id) ? 47 : TileHelper::isWallTypeAutotile(id) ? 15 : TileHelper::isWaterfallTypeAutotile(id) ? 3 : 0;
        m_tiles.paint(renderer, box, id + shape, 0);
      }

      if (i == m_selection[m_page]) {
        renderer.drawRectBorder(box, glacier::Color::fromHex(0), 4, 2);
        renderer.drawRectBorder(box.inset(glacier::Margins::uniform(1)), glacier::Color::fromHex(0xffffff), 2, 1);
      } else if (i == m_hover) {
        renderer.drawRectBorder(box, colors.accent, 2, 3);
      }
    }

    renderer.popClipRect();
    m_view.render(renderer, theme);
    if (m_showControls) {
      m_controls->widget().render(renderer, theme);
    }

    constexpr std::array labels{"A", "B", "C", "D", "E", "R"};
    for (int i = 0; i < 6; ++i) {
      if (!hasPage(i)) {
        continue;
      }

      const auto area = tab(i);
      renderer.drawRect(area, i == m_page ? colors.surfaceActive : colors.surface, i == m_page ? colors.accent : colors.border, 4, 1);
      renderer.drawText(glacier::util::centerTextInRect(area, renderer.measureText(labels[i]), 0, 0), labels[i], colors.textPrimary);
    }
  }
};
} // namespace editor
