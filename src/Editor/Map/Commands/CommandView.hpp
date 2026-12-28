#pragma once
#include "Database/ColorFormatter.hpp"
#include "Editor/Map/Commands/CommandTheme.hpp"
#include "glacier/core/Font.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/containers/WidgetType.hpp"
#include "glacier/widgets/views/RowSelection.hpp"
#include <utility>
#include <vector>

namespace editor {
class FoldButton final : public glacier::PushButton {
public:
  FoldButton(bool collapsed, float side)
  : m_collapsed(collapsed) {
    setFixedSize({side, side});
    setTextAlignment(glacier::Alignment::Center, glacier::Alignment::Center);
  }

protected:
  void paint(glacier::render::Renderer& renderer, const glacier::Theme& theme) override {
    const auto& palette = theme.palette;
    const auto fill = isPressed() ? palette.accent : isHovered() ? palette.surfaceHover : palette.surface;
    renderer.drawRect(geometry(), fill, isHovered() ? palette.accent : palette.border, 2, 1);
    const float span = geometry().width * .25f;
    const auto middle = glacier::util::rectCenter(geometry());
    const auto ink = isPressed() ? theme.palette.accentText : theme.palette.buttonText.value_or(theme.palette.textPrimary);
    renderer.drawLine({middle.x - span, middle.y}, {middle.x + span, middle.y}, ink, 1.5f);
    if (m_collapsed) {
      renderer.drawLine({middle.x, middle.y - span}, {middle.x, middle.y + span}, ink, 1.5f);
    }
  }

private:
  bool m_collapsed;
};

class CommandView final : public glacier::TableView {
public:
  static constexpr glacier::WidgetType DESIGNER_TYPE{.name = "CommandView", .category = "Events", .baseClass = "TableView", .customRendering = true};

  explicit CommandView(glacier::Widget* parent = nullptr)
  : TableView(parent) {
    setFirstColumnWidth(58);
    setPreserveRunColors(true);
    m_fontChange = bindCommandFont([this](const glacier::FontDescriptor& font) {
      setCommandFont(font);
    });
  }

  [[nodiscard]] static glacier::ScopedConnection bindCommandFont(glacier::Signal<const glacier::FontDescriptor&>::Slot apply) {
    apply(defaultCommandFont());
    return s_fontChanged.connectScoped(std::move(apply));
  }

  static void setDefaultCommandFont(const glacier::FontDescriptor& font) {
    s_preferredFont = font;
    s_fontChanged.emit(font);
  }

  [[nodiscard]] static glacier::FontDescriptor defaultCommandFont() {
    auto& fonts = glacier::FontManager::current();
    if (!s_preferredFont.family.empty() && fonts.findFont(s_preferredFont.family, s_preferredFont.weight, s_preferredFont.italic) != nullptr) {
      return s_preferredFont;
    }

    constexpr auto family = "M+ 1m";
    if (fonts.findFont(family) == nullptr) {
      fonts.registerFont({.family = family, .assetPath = ":/assets/fonts/mplus-1m-regular.ttf", .pointSize = 14});
    }

    // Isolated views and designer plugins may run without the editor resource bundle.
    for (const auto* name : {family, "Noto Sans Mono", "DejaVu Sans Mono", "Consolas", "Menlo"}) {
      if (fonts.findFont(name) == nullptr && !fonts.registerSystemFont(name)) {
        continue;
      }

      if (const auto* face = fonts.findFont(name)) {
        auto font = *face;
        font.pointSize = 14;
        font.hinting = glacier::FontHinting::Slight;
        font.supersample = true;
        return font;
      }
    }

    return fonts.defaultFont();
  }

  void setCommandFont(const glacier::FontDescriptor& font) {
    if (!setFont(font)) {
      return;
    }

    const auto digit = glacier::FontManager::current().shape("0", font).totalAdvance;
    m_stepWidth = glacier::util::max(40.f, glacier::util::ceil(5 * digit) + 10);
    m_side = glacier::util::max(12.f, 2 * glacier::util::floor(rowHeight() * .35f));
    m_indent = glacier::util::max(m_side + 4, glacier::util::ceil(3 * digit));
    setFirstColumnWidth(m_stepWidth);
  }

  glacier::Signal<int> foldRequested;

  void reset() {
    clearRows();
    m_rows.clear();
    m_guides.clear();
    m_buttons.clear();
    m_levels.clear();
    m_icons.clear();
    m_ink.clear();
    m_pressed = -1;
  }

  void setModel(const glacier::RowModel auto& model, const std::vector<int>& visible) {
    m_rows.clear();
    for (const int row : visible) {
      m_rows.append(model, row);
    }
  }

  [[nodiscard]] int ownerRow(int visual) const {
    return m_rows.resolve(visual);
  }

  void selectGroup(int visual) {
    if (visual < 0 || visual >= rowCount()) {
      return;
    }

    // Keep the clicked line under the pointer when its owner is above the viewport.
    const int owner = ownerRow(visual);
    const int first = firstVisibleRow();
    const int last = first + visibleRowCount() - 1;
    setSelectedRow(owner);
    setSelectionRange(owner, m_rows.adjacent(owner, 1) - 1);
    scrollToRow(owner < first && visual >= first && visual <= last ? last : visual);
  }

  [[nodiscard]] int adjacentRow(int direction) const {
    return m_rows.adjacent(selectedRow(), direction);
  }

  void append(std::string step, bool foldable, bool collapsed, int level) {
    m_levels.push_back(glacier::util::clamp(level, 0, 12));
    m_icons.emplace_back();
    m_ink.emplace_back();
    addRow({std::move(step), {}});
    if (foldable) {
      m_buttons.emplace_back(std::make_unique<FoldButton>(collapsed, m_side));
    } else {
      m_buttons.emplace_back();
    }
  }

  void connectRows(int first, int last, int level) {
    if (last > first) {
      m_guides.push_back({first, last, glacier::util::clamp(level, 0, 12)});
    }
  }

  [[nodiscard]] glacier::Rect buttonRect(int row) const {
    const auto r = rowRect(row);
    return {r.x + axis(m_levels[row]) - m_side / 2, r.y + (r.height - m_side) / 2, m_side, m_side};
  }

  [[nodiscard]] const glacier::Image& commandIcon(int row) const {
    return m_icons[row];
  }

  void setCommand(int code, const std::vector<ColorFormatter::Run>& source, glacier::Image icon) {
    auto& ink = m_ink.back();
    ink.code = code;
    ink.operation = CommandTheme::operation(code);
    m_icons.back() = std::move(icon);
    setCommandText(rowCount() - 1, source);
  }

  void setCommandText(int row, const std::vector<ColorFormatter::Run>& source) {
    auto& ink = m_ink.at(row);
    ink.tags.clear();
    auto& runs = ink.runs;
    runs.clear();
    for (const auto& run : source) {
      ink.tags.push_back(run.rgb);
      runs.push_back({run.text, {}});
    }

    if (runs.empty()) {
      setCellRuns(row, 1, runs);
      return;
    }

    // Librpgm emits indentation and a command marker before its formatted runs.
    // Replace the marker with the command icon, keeping the fold column separate.
    auto& prefix = runs.front().text;
    prefix.erase(0, prefix.find_first_not_of(' '));

    if (!m_icons.at(row).isNull() && (prefix.starts_with("◆") || prefix.starts_with("："))) {
      prefix.erase(0, 3);
    }

    runs.front().leadingSpace = axis(m_levels.at(row)) - m_stepWidth - 6 + (m_side / 2) + 4 + m_side + 5;
    setCellRuns(row, 1, runs);
  }

  bool handleFold(const glacier::render::InputEvent& event) {
    using enum glacier::render::InputEventType;
    const bool cancelled = event.type == FocusLost || event.type == MouseLeave || event.type == KeyEscape;
    const bool interrupted = (event.type == MouseMove && event.leftButtonHeld == false) || (event.type == MouseDown && event.button == 1);
    if (m_pressed >= 0 && (cancelled || interrupted)) {
      m_buttons.at(m_pressed)->setPressed(false);
      m_pressed = -1;
    }

    if (cancelled) {
      m_pointer = {.x = -1, .y = -1};
      return false;
    }

    if (event.type != MouseDown && event.type != MouseUp && event.type != MouseMove) {
      return false;
    }

    const glacier::Vec2 point{.x = event.x, .y = event.y};
    const int row = rowAt(point);
    if (event.type == MouseDown && event.button == 1 && row >= 0) {
      if (const int owner = guideAt(point); owner >= 0 && (!m_buttons.at(row) || !buttonRect(row).contains(point))) {
        if (event.clicks == 2) {
          foldRequested.emit(owner);
        }

        return true;
      }
    }

    const bool hit = row >= 0 && m_buttons.at(row) && buttonRect(row).contains(point);
    if (event.type == MouseMove) {
      m_pointer = point;
      if (m_pressed >= 0) {
        m_buttons.at(m_pressed)->setPressed(row == m_pressed && hit);
      }

      return false;
    }

    if (event.button != 1) {
      return false;
    }

    if (event.type == MouseDown && hit) {
      m_pressed = row;
      m_buttons.at(row)->setPressed(true);
      return true;
    }

    if (event.type == MouseUp && m_pressed >= 0) {
      const int pressed = std::exchange(m_pressed, -1);
      m_buttons.at(pressed)->setPressed(false);
      if (hit && row == pressed) {
        m_buttons.at(row)->click();
        foldRequested.emit(row);
      }

      return true;
    }

    return false;
  }

protected:
  void paint(glacier::render::Renderer& renderer, const glacier::Theme& theme) override {
    // Theme and object styles can change while a page is open. Update only
    // visible rows without rebuilding the document, selection or folds.
    const int end = glacier::util::min(rowCount(), firstVisibleRow() + visibleRowCount() + 1);
    for (int row = firstVisibleRow(); row < end; ++row) {
      auto& ink = m_ink[row];
      bool changed = false;
      for (size_t i = 0; i < ink.runs.size(); ++i) {
        const auto color = CommandTheme::resolve(*this, theme, ink.operation, ink.code, ink.tags[i]);
        if (ink.runs[i].color != color) {
          ink.runs[i].color = color;
          changed = true;
        }
      }

      if (changed) {
        setCellRuns(row, 1, ink.runs);
      }
    }

    glacier::TableView::paint(renderer, theme);
    const auto bounds = geometry();
    const int first = firstVisibleRow();
    const float top = rowRect(first).y;
    if (top >= bounds.bottom()) {
      return;
    }

    renderer.pushClipRect({bounds.x, top, bounds.width, bounds.bottom() - top});
    const int hovered = guideAt(m_pointer);

    const int last = glacier::util::min(rowCount(), first + visibleRowCount() + 1);
    for (const auto& guide : m_guides) {
      if (guide.last < first || guide.first >= last) {
        continue;
      }

      const auto color = hovered == guide.first ? theme.palette.textPrimary : theme.palette.textDisabled;
      const float x = bounds.x + axis(guide.level);
      const float start = glacier::util::rectCenter(rowRect(guide.first)).y;
      const float end = glacier::util::rectCenter(rowRect(guide.last)).y;
      const float target = m_buttons[guide.last] ? glacier::util::rectCenter(buttonRect(guide.last)).x : x + m_side / 2 + 2;
      renderer.drawLine({x + m_side / 2 + 2, start}, {x + 5, start}, color, 1.5f);
      renderer.drawBezier({x + 5, start}, {x + 2.24f, start}, {x, start + 2.24f}, {x, start + 5}, color, 1.5f);
      renderer.drawLine({x, start + 5}, {x, end - 5}, color, 1.5f);
      renderer.drawBezier({x, end - 5}, {x, end - 2.24f}, {x + 2.24f, end}, {x + 5, end}, color, 1.5f);
      if (target > x + 5) {
        renderer.drawLine({x + 5, end}, {target, end}, color, 1.5f);
      }
    }

    for (int row = first; row < last; ++row) {
      const auto fold = buttonRect(row);
      renderer.drawImage({fold.right() + 4, fold.y, m_side, m_side}, m_icons[row]);
      if (auto& button = m_buttons[row]) {
        button->setGeometry(buttonRect(row));
        button->setHovered(hoveredRow() == row && buttonRect(row).contains(m_pointer));
        button->render(renderer, theme);
      }
    }

    renderer.popClipRect();
  }

private:
  inline static glacier::FontDescriptor s_preferredFont{.family = {}};
  inline static glacier::Signal<const glacier::FontDescriptor&> s_fontChanged;
  glacier::ScopedConnection m_fontChange;

  int guideAt(glacier::Vec2 point) const {
    if (rowAt(point) < 0) {
      return -1;
    }

    const float px = point.x - geometry().x;
    if (px < axis(0) - 8) {
      return -1;
    }

    for (const auto& g : m_guides) {
      const float x = axis(g.level);
      const float y = glacier::util::rectCenter(rowRect(g.first)).y;
      const float end = glacier::util::rectCenter(rowRect(g.last)).y;
      const float dy = point.y - y;
      const float remaining = end - point.y;
      if (dy < -3 || remaining < -3 || px < x - 3) {
        continue;
      }

      if (((dy <= 3 || remaining <= 3) && px <= x + m_side / 2 + 2) || px <= x + 2.5f) {
        return g.first;
      }
    }

    return -1;
  }

  std::vector<int> m_levels;

  struct CommandInk {
    int code{};
    std::string operation;
    std::vector<std::optional<std::uint32_t>> tags;
    std::vector<TextRun> runs;
  };

  std::vector<CommandInk> m_ink;
  std::vector<glacier::Image> m_icons;

  float axis(int level) const {
    return m_stepWidth + 5 + m_side / 2 + m_indent * level;
  }

  float m_stepWidth = 58;
  float m_side = 16;
  float m_indent = 27;

  struct Guide {
    int first;
    int last;
    int level;
  };

  std::vector<Guide> m_guides;
  std::vector<std::unique_ptr<glacier::PushButton>> m_buttons;
  glacier::RowSelection m_rows;
  int m_pressed = -1;
  glacier::Vec2 m_pointer{};
};
} // namespace editor
