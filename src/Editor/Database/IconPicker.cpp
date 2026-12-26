#include "Editor/Database/IconPicker.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Database/IconPicker.ui.hpp"
#include "Editor/Map/Checkerboard.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/SizePolicy.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include <utility>

namespace editor {
namespace render = glacier::render;
namespace util = glacier::util;
using glacier::Dialog;
using glacier::Margins;
using glacier::Rect;
using glacier::Theme;
using glacier::tr;
using glacier::trFormat;
using glacier::Vec2;

namespace {
constexpr float MARGIN = 4;
constexpr float GUTTER = 10;
} // namespace

class IconPicker::Grid final : public glacier::Widget {
public:
  explicit Grid(const IconPicker& picker)
  : m_picker(picker) {}

  [[nodiscard]] glacier::Size sizeHint() const override {
    return {.height = (m_picker.cellSize() * static_cast<float>(m_picker.m_sheet.rows())) + (2 * MARGIN)};
  }

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override {
    m_picker.paintGrid(renderer, theme);
  }

private:
  const IconPicker& m_picker;
};

IconPicker::IconPicker()
: Dialog(tr("Select an Icon"))
, m_form(emplaceChild<glacier::JsonLayout>()) {
  setOpen(false);
  FormBindings bindings(*m_form, "IconPicker");
  if (!bindings.load<glacier::generated::ICON_PICKER>()) {
    return;
  }

  bindings.bind(m_area, "icons");
  bindings.bind(m_missing, "missing");
  bindings.bind(m_buttonRow, "footer");
  bindings.bind(m_index, "index");
  bindings.bind(m_footer.at(0), "ok");
  bindings.bind(m_footer.at(1), "cancel");
  m_ready = bindings.valid();
  if (!m_ready) {
    return;
  }

  m_missing->setSizePolicy(glacier::SizePolicy::ignored());
  m_area->setContentWidget(m_area->emplaceChild<Grid>(*this));
  m_footer.at(0)->clicked.connect([this] {
    accept();
  });
  m_footer.at(1)->clicked.connect([this] {
    reject();
  });
  m_translation = glacier::translations().changed.connectScoped([this] {
    translate();
  });
}

void IconPicker::translate() {
  setTitle(tr("Select an Icon"));
  m_index->setText(m_selected >= 0 ? trFormat("Icon {}", m_selected) : std::string{});
}

void IconPicker::open(IconSheet sheet, int current) {
  if (!m_ready) {
    return;
  }

  m_pointer = {};
  m_form->handleEvent({.type = render::InputEventType::FocusLost});
  m_sheet = std::move(sheet);
  const bool loaded = m_sheet.contains(0);
  m_area->setVisible(loaded);
  m_missing->setVisible(!loaded);
  m_index->setVisible(loaded);
  m_footer.at(0)->setEnabled(loaded);
  m_footer.at(1)->setFocused(!loaded);
  m_area->setFocused(loaded);
  m_area->setScrollOffsetY(0);
  m_selected = loaded ? 0 : -1;
  if (m_sheet.contains(current)) {
    m_selected = current;
  }

  translate();
  setOpen(true);
  reveal();
}

float IconPicker::cellSize() const {
  // Keep the same scale when a scrollbar appears, including for an incomplete sheet.
  const float available = util::max(0.F, m_area->geometry().width - GUTTER - (2 * MARGIN));
  return util::min(static_cast<float>(IconSheet::STANDARD_SIZE), util::floor(available / IconSheet::STRIDE));
}

Rect IconPicker::grid() const {
  const auto content = m_area->contentWidget()->geometry();
  const float cell = cellSize();
  const float width = cell * static_cast<float>(m_sheet.columns());
  return {.x = content.x + util::floor((content.width - width) / 2), .y = content.y + MARGIN, .width = width, .height = cell * static_cast<float>(m_sheet.rows())};
}

int IconPicker::hit(Vec2 point) const {
  const auto bounds = grid();
  const float cell = cellSize();
  if (cell <= 0 || !m_area->geometry().contains(point) || !bounds.contains(point)) {
    return -1;
  }

  const int column = static_cast<int>((point.x - bounds.x) / cell);
  const int row = static_cast<int>((point.y - bounds.y) / cell);
  return column < m_sheet.columns() && row < m_sheet.rows() ? (row * IconSheet::STRIDE) + column : -1;
}

void IconPicker::reveal() {
  const float cell = cellSize();
  if (m_selected < 0 || cell <= 0) {
    return;
  }

  const int row = m_selected / IconSheet::STRIDE;
  const float top = static_cast<float>(row) * cell;
  const float bottom = top + cell + (2 * MARGIN);
  const float offset = m_area->scrollOffsetY();
  const float height = m_area->geometry().height;
  if (offset > top) {
    m_area->setScrollOffsetY(top);
  } else if (offset + height < bottom) {
    m_area->setScrollOffsetY(bottom - height);
  }
}

void IconPicker::select(int index) {
  if (m_sheet.contains(index) && m_selected != index) {
    m_selected = index;
    translate();
  }

  reveal();
}

void IconPicker::layout(Rect area) {
  if (!isOpen() || !m_ready) {
    return;
  }

  m_viewport = area;
  const auto before = geometry().size();
  layoutIn(area, {.width = 550, .height = 500});
  placeControls();
  if (geometry().size() != before) {
    reveal();
  }
}

void IconPicker::placeControls() {
  if (m_rtl != isRightToLeft()) {
    m_rtl = isRightToLeft();
    m_pointer = {};
  }

  m_form->setGeometry(contentsRect().inset({.left = 10, .top = 8, .right = 10, .bottom = 4}));
  m_box.layout(m_buttonRow->geometry(), m_footer, {m_index});
}

void IconPicker::handle(const render::InputEvent& event) {
  if (!isOpen() || !m_ready) {
    return;
  }

  using enum render::InputEventType;
  if (m_rtl != isRightToLeft()) {
    placeControls();
  }

  if (handleMove(event, m_viewport)) {
    placeControls();
    return;
  }

  m_pointer.update(event);
  if (event.type == KeyEscape) {
    if (!m_area->handleScrollBarEvent(event)) {
      reject();
    }

    return;
  }

  if (m_area->isFocused() && m_selected >= 0) {
    // Arrow keys follow physical pixels, including in a right-to-left dialog.
    const int column = m_selected % IconSheet::STRIDE;
    switch (event.type) {
    case KeyLeft:
      if (column > 0) {
        select(m_selected - 1);
      }

      return;
    case KeyRight:
      if (column + 1 < m_sheet.columns()) {
        select(m_selected + 1);
      }

      return;
    case KeyUp:
      select(m_selected - IconSheet::STRIDE);
      return;
    case KeyDown:
      select(m_selected + IconSheet::STRIDE);
      return;
    case KeyHome:
      select(0);
      return;
    case KeyEnd:
      select(((m_sheet.rows() - 1) * IconSheet::STRIDE) + m_sheet.columns() - 1);
      return;
    case KeyEnter:
    case KeySpace:
      accept();
      return;
    default:
      break;
    }
  }

  if (m_form->handleEvent(event) || event.type != MouseDown || event.button != 1 || !m_area->isVisible()) {
    return;
  }

  const int index = hit({.x = event.x, .y = event.y});
  if (index >= 0) {
    m_area->setFocused(true);
    select(index);
    if (event.clicks >= 2) {
      accept();
    }
  }
}

void IconPicker::paintGrid(render::Renderer& renderer, const Theme& theme) const {
  const auto bounds = grid();
  const float cell = cellSize();
  if (cell <= 0 || m_selected < 0) {
    return;
  }

  paintCheckerboard(renderer, bounds, m_area->geometry());
  renderer.drawImageRegion(bounds, m_sheet.image(), m_sheet.source());
  const auto frame = [&](int index) {
    const int row = index / IconSheet::STRIDE;
    return Rect{.x = bounds.x + (static_cast<float>(index % IconSheet::STRIDE) * cell), .y = bounds.y + (static_cast<float>(row) * cell), .width = cell, .height = cell};
  };
  const auto& colors = theme.palette;
  const int hovered = hit(m_pointer.position);
  if (hovered >= 0 && hovered != m_selected && !m_area->isPressed()) {
    renderer.drawRectBorder(frame(hovered), colors.hoverBorder.value_or(colors.accentHover), 2);
  }

  const auto selected = frame(m_selected);
  renderer.drawRectBorder(selected, colors.focusBorder.value_or(colors.accent), 3);
  renderer.drawRectBorder(selected.inset(Margins::uniform(1)), colors.accentText, 1);
}

void IconPicker::render(render::Renderer& renderer, const Theme& theme) {
  if (!isOpen() || !m_ready) {
    return;
  }

  if (m_rtl != isRightToLeft()) {
    placeControls();
  }

  renderer.drawRectFilled(renderer.currentClipRect(), glacier::Color::fromHex(0, .3f));
  Dialog::render(renderer, theme);
}
} // namespace editor
