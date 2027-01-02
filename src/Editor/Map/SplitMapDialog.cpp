#include "Editor/Map/SplitMapDialog.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/MapTreeDocument.hpp"
#include "Editor/Map/SplitMapDialog.ui.hpp"
#include "Editor/Project/Project.hpp"
#include "glacier/core/Cursor.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/SizePolicy.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include <cmath>
#include <format>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace editor {
namespace render = glacier::render;
using glacier::tr;
using glacier::trFormat;

namespace {
constexpr int ACCEPT = magic_enum::enum_integer(glacier::DialogRole::Accept);
constexpr int REJECT = magic_enum::enum_integer(glacier::DialogRole::Reject);
constexpr int LEFT_BUTTON = 1;
constexpr int RIGHT_BUTTON = 3;
constexpr float HANDLE = 6.F;
} // namespace

SplitMapDialog::SplitMapDialog()
: Dialog(tr("Split Map"))
, m_form(emplaceChild<glacier::JsonLayout>()) {
  setOpen(false);
  FormBindings bindings(*m_form, "SplitMapDialog");
  if (!bindings.load<glacier::generated::SPLIT_MAP_DIALOG>()) {
    return;
  }

  bindings.bind(m_cuts, "cuts");
  bindings.bind(m_grid, "grid");
  bindings.bind(m_boxes, "boxes");
  bindings.bind(m_fit, "fit");
  bindings.bind(m_reset, "reset");
  bindings.bind(m_vertical, "vertical");
  bindings.bind(m_horizontal, "horizontal");
  bindings.bind(m_columns, "columns");
  bindings.bind(m_rows, "rows");
  bindings.bind(m_preview, "preview");
  bindings.bind(m_summary, "summary");
  bindings.bind(m_warnings, "warnings");
  bindings.bind(m_status, "status");
  bindings.bind(m_footer, "footer");
  bindings.bind(m_buttons.at(ACCEPT), "ok");
  bindings.bind(m_buttons.at(REJECT), "cancel");
  m_ready = bindings.valid();
  if (!m_ready) {
    return;
  }

  for (auto* button : {m_cuts, m_grid, m_boxes, m_vertical, m_horizontal}) {
    button->setCheckable(true);
  }

  m_preview->setSizePolicy(glacier::SizePolicy::ignored());
  m_status->setSizePolicy(glacier::SizePolicy::ignored());
  m_cuts->clicked.connect([this] {
    select(Mode::Cuts);
  });
  m_grid->clicked.connect([this] {
    select(Mode::Grid);
  });
  m_boxes->clicked.connect([this] {
    select(Mode::Boxes);
  });
  m_vertical->clicked.connect([this] {
    axis(true);
  });
  m_horizontal->clicked.connect([this] {
    axis(false);
  });
  m_fit->clicked.connect([this] {
    m_canvas.reset();
    place();
  });
  m_reset->clicked.connect([this] {
    reset();
  });
  for (auto* spin : {m_columns, m_rows}) {
    spin->valueChanged.connect([this](int) {
      if (isOpen()) {
        update();
      }
    });
  }

  m_buttons.at(ACCEPT)->clicked.connect([this] {
    confirm();
  });
  m_buttons.at(REJECT)->clicked.connect([this] {
    reject();
  });
  finished.connect([this](glacier::DialogCode) {
    m_split.cancelDrag();
    m_image.reset();
    m_tiles = {};
  });
}

bool SplitMapDialog::open(MapTreeDocument& document, int id) {
  if (!m_ready || isOpen()) {
    return false;
  }

  MapState state;
  if (!document.load(state, id)) {
    return false;
  }

  m_width = state.source().at("width").get<int>();
  m_height = state.source().at("height").get<int>();
  if (m_width == 1 && m_height == 1) {
    return false;
  }

  m_bounds = {.width = m_width, .height = m_height};
  m_tiles = std::move(state.tiles);
  m_image.emplace(m_tiles, m_width, m_height, state.source().at("data").get<std::vector<int>>());
  m_canvas.reset();
  m_form->handleEvent({.type = render::InputEventType::FocusLost});
  m_pointer = {.x = -1, .y = -1};
  m_columns->setRange(1, m_width);
  m_rows->setRange(1, m_height);
  m_split.open(m_width, m_height);
  m_columns->setValue((m_width + 1) / 2);
  m_rows->setValue((m_height + 1) / 2);
  m_verticalAxis = m_width >= m_height;
  select(Mode::Cuts);
  setOpen(true);
  return true;
}

void SplitMapDialog::select(Mode mode) {
  m_mode = mode;
  m_cuts->setChecked(mode == Mode::Cuts);
  m_grid->setChecked(mode == Mode::Grid);
  m_boxes->setChecked(mode == Mode::Boxes);
  m_columns->setEnabled(mode == Mode::Grid);
  m_rows->setEnabled(mode == Mode::Grid);
  m_vertical->setEnabled(mode == Mode::Cuts && m_width > 1);
  m_horizontal->setEnabled(mode == Mode::Cuts && m_height > 1);
  axis(m_verticalAxis);
  update();
}

void SplitMapDialog::axis(bool vertical) {
  m_verticalAxis = vertical;
  m_vertical->setChecked(m_mode == Mode::Cuts && vertical);
  m_horizontal->setChecked(m_mode == Mode::Cuts && !vertical);
}

void SplitMapDialog::reset() {
  if (m_mode == Mode::Cuts) {
    m_split.resetCuts();
    axis(m_width >= m_height);
  } else if (m_mode == Mode::Grid) {
    m_columns->setValue((m_width + 1) / 2);
    m_rows->setValue((m_height + 1) / 2);
  } else {
    m_split.clearBoxes();
  }

  update();
}

void SplitMapDialog::message(const std::string& text) {
  m_status->setText(text);
  m_status->setToolTip(text);
}

void SplitMapDialog::update() {
  m_warning.clear();
  m_warnings->setVisible(false);
  m_warnings->setText({});
  m_split.rebuild(m_mode, m_columns->previewValue(), m_rows->previewValue());

  using enum Mode;
  if (m_mode == Boxes) {
    message(tr("Drag to draw pieces. Right-click to remove. The original map keeps any gaps."));
  } else if (m_mode == Grid) {
    message(tr("Set the size in tiles. Edge pieces shrink to fit. The original map stays intact."));
  } else {
    message(tr("Click to add a cut. Drag to move it. Right-click to remove. The original map stays intact."));
  }

  const auto count = m_split.pieces().size();
  const bool excessive = count > SplitMapController::BATCH_SIZE;
  if (excessive) {
    message(trFormat("Create at most {} maps per split. Increase the piece size or remove cuts.", SplitMapController::BATCH_SIZE));
  }

  m_summary->setText(excessive ? tr("Too many pieces") : trFormat("{} pieces", count));
  m_buttons.at(ACCEPT)->setEnabled(!excessive && count >= 2);
}

void SplitMapDialog::syncGrid() {
  if (m_mode == Mode::Grid && m_split.gridChanged(m_columns->previewValue(), m_rows->previewValue())) {
    update();
  }
}

void SplitMapDialog::confirm() {
  syncGrid();
  if (!m_buttons.at(ACCEPT)->isEnabled()) {
    return;
  }

  std::string detail;
  if (m_validator && !m_validator(m_split.pieces(), detail)) {
    update();
    message(detail);
    return;
  }

  if (!detail.empty() && detail != m_warning) {
    m_warning = detail;
    const auto line = m_warning.find('\n');
    m_warnings->setVisible(line != std::string::npos);
    if (line != std::string::npos) {
      m_warnings->setText(m_warning.substr(line + 1));
    }

    message(trFormat("Press OK again to continue. {}", m_warning.substr(0, line)));
    return;
  }

  accept();
}

void SplitMapDialog::layout(glacier::Rect area) {
  if (isOpen()) {
    layoutIn(area, {.width = 796, .height = 584});
    place();
  }
}

void SplitMapDialog::place() {
  m_form->setGeometry(contentsRect().inset(glacier::Margins::uniform(10)));
  m_box.layout(m_footer->geometry(), m_buttons);
  m_canvas.layout(m_preview->geometry(), m_bounds);
}

SplitMapDialog::Point SplitMapDialog::point(bool rounded) const {
  const auto local = m_pointer - m_canvas.origin();
  const float shift = rounded ? .5F : 0.F;
  return {.x = static_cast<int>(std::floor((local.x / m_canvas.tile()) + shift)), .y = static_cast<int>(std::floor((local.y / m_canvas.tile()) + shift))};
}

bool SplitMapDialog::inside() const {
  if (!m_canvas.view().contains(m_pointer) || m_canvas.tile() <= 0) {
    return false;
  }

  const auto tile = point(false);
  return tile.x >= 0 && tile.x < m_width && tile.y >= 0 && tile.y < m_height;
}

int SplitMapDialog::closest(bool vertical) const {
  const auto delta = m_pointer - m_canvas.origin();
  const auto& cuts = m_split.cuts(vertical);
  float distance = HANDLE;
  int best = 0;
  for (const auto cut : cuts) {
    if (cut == 0 || cut == (vertical ? m_width : m_height)) {
      continue;
    }

    const float gap = std::abs((vertical ? delta.x : delta.y) - (static_cast<float>(cut) * m_canvas.tile()));
    if (gap <= distance) {
      distance = gap;
      best = cut;
    }
  }

  return best;
}

void SplitMapDialog::press(int button) {
  if (m_mode == Mode::Grid || !inside() || (button != LEFT_BUTTON && button != RIGHT_BUTTON)) {
    return;
  }

  bool vertical = m_verticalAxis;
  int cut = 0;
  if (m_mode == Mode::Cuts) {
    cut = closest(vertical);
    if (cut == 0 && closest(!vertical) != 0) {
      vertical = !vertical;
      cut = closest(vertical);
    }
  }

  const auto action = button == RIGHT_BUTTON ? SplitMapController::Action::Remove : SplitMapController::Action::Place;
  m_split.press(action, point(m_mode == Mode::Cuts), vertical, cut);
  update();
}

void SplitMapDialog::handle(const render::InputEvent& event, glacier::Rect area) {
  using enum render::InputEventType;
  if (!isOpen()) {
    return;
  }

  if (event.type == MouseMove || event.type == MouseDown || event.type == MouseUp) {
    m_pointer = {.x = event.x, .y = event.y};
  }

  if (event.type == MouseLeave || event.type == FocusLost) {
    m_pointer = {.x = -1, .y = -1};
  }

  if (m_split.gesture()) {
    if (event.type == KeyEscape || event.type == FocusLost || (event.type == MouseMove && event.leftButtonHeld == false)) {
      m_split.cancelDrag();
      update();
    } else if (event.type == MouseMove || (event.type == MouseUp && event.button == LEFT_BUTTON)) {
      m_split.drag(point(m_mode == Mode::Cuts));
      const bool conflict = event.type == MouseUp && !m_split.finishDrag();
      update();
      if (conflict) {
        message(tr("Rectangles cannot overlap."));
      }
    }

    return;
  }

  if (m_canvas.handle(event, m_pointer, m_preview->geometry(), m_bounds, m_tiles.tileSize)) {
    return;
  }

  if (handleMove(event, area)) {
    place();
    return;
  }

  if (event.type == MouseDown && m_canvas.view().contains(m_pointer)) {
    glacier::FocusChain(*m_form).handleEvent(event);
    press(event.button);
    return;
  }

  const bool handled = m_form->handleEvent(event);
  if (handled && isOpen()) {
    syncGrid();
  }

  if (!handled && event.type == KeyEscape) {
    reject();
  } else if (!handled && event.type == KeyEnter) {
    confirm();
  }
}

void SplitMapDialog::render(render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen() || !m_image) {
    return;
  }

  const auto& palette = theme.palette;
  renderer.drawRectFilled(renderer.currentClipRect(), glacier::Color::fromHex(0, .38F));
  Dialog::render(renderer, theme);
  const auto area = m_canvas.view();
  const float scale = m_canvas.tile();
  if (scale <= 0 || area.width <= 0 || area.height <= 0) {
    return;
  }

  const auto origin = m_canvas.origin();
  const glacier::Rect map{.x = origin.x, .y = origin.y, .width = static_cast<float>(m_width) * scale, .height = static_cast<float>(m_height) * scale};
  renderer.drawRect(area, palette.base, palette.border, theme.metrics.cornerRadius, theme.metrics.borderWidth);
  renderer.pushClipRect(area.inset(glacier::Margins::uniform(theme.metrics.borderWidth)));
  if (!m_image) {
    renderer.popClipRect();
    return;
  }
  m_image->draw(renderer, m_tiles, map, area, scale, 1);
  const bool hover = inside() && m_mode != Mode::Grid;
  const int column = hover && m_mode == Mode::Cuts ? closest(true) : 0;
  const int row = hover && m_mode == Mode::Cuts ? closest(false) : 0;
  if (hover || m_split.gesture()) {
    using Shape = glacier::Cursor::Shape;
    auto shape = Shape::Crosshair;
    if (m_mode == Mode::Cuts && (m_split.gesture() || column != 0 || row != 0)) {
      const bool vertical = m_split.gesture() ? m_split.gesture()->vertical : column != 0;
      shape = vertical ? Shape::ResizeHorizontal : Shape::ResizeVertical;
    }

    renderer.requestCursor(shape);
  }

  int part = 0;
  for (const auto& piece : m_split.pieces()) {
    ++part;
    const glacier::Rect block{
        .x = origin.x + (static_cast<float>(piece.x) * scale),
        .y = origin.y + (static_cast<float>(piece.y) * scale),
        .width = static_cast<float>(piece.width) * scale,
        .height = static_cast<float>(piece.height) * scale,
    };
    if (block.right() <= area.x || block.bottom() <= area.y || block.x >= area.right() || block.y >= area.bottom()) {
      continue;
    }

    const bool selected = block.contains(m_pointer) && hover;
    const auto edge = selected ? palette.accentHover : palette.accent;
    if (block.width >= 4 && block.height >= 4) {
      renderer.drawRectBorder(block, palette.textPrimary, 2);
      renderer.drawRectBorder(block, edge, 1);
    }

    const auto label = std::format("{}   {} × {}", part, piece.width, piece.height);
    const auto size = renderer.measureText(label);
    if (block.width >= size.width + 18 && block.height >= size.height + 16) {
      const glacier::Rect badge{.x = block.x + 5, .y = block.y + 5, .width = size.width + 10, .height = size.height + 6};
      renderer.drawRectFilled(badge, selected ? palette.accent : palette.surface, 3);
      renderer.drawCenteredText(badge, label, selected ? palette.accentText : palette.textPrimary);
    }
  }

  if (m_mode == Mode::Cuts) {
    const auto line = [&](bool vertical, int cut) {
      const bool grabbed = m_split.gesture() && m_split.gesture()->vertical == vertical && m_split.gesture()->current == cut;
      const bool active = grabbed || (vertical ? column : row) == cut;
      const float at = (vertical ? map.x : map.y) + (static_cast<float>(cut) * scale);
      const glacier::Vec2 start = vertical ? glacier::Vec2{.x = at, .y = map.y} : glacier::Vec2{.x = map.x, .y = at};
      const glacier::Vec2 end = vertical ? glacier::Vec2{.x = at, .y = map.bottom()} : glacier::Vec2{.x = map.right(), .y = at};
      renderer.drawLine(start, end, palette.surface, active ? 5 : 3);
      renderer.drawLine(start, end, active ? palette.accentHover : palette.textPrimary, grabbed ? 3 : 1);
    };
    for (const int cut : m_split.cuts(true)) {
      if (cut > 0 && cut < m_width) {
        line(true, cut);
      }
    }

    for (const int cut : m_split.cuts(false)) {
      if (cut > 0 && cut < m_height) {
        line(false, cut);
      }
    }
  }

  renderer.popClipRect();
  m_canvas.render(renderer, theme);
}
} // namespace editor
