#include "Editor/Map/MapShiftDialog.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/MapShiftDialog.ui.hpp"

#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/input/SpinBox.hpp"

namespace editor {

MapShiftDialog::MapShiftDialog()
: glacier::Dialog(glacier::tr("Shift Map")) {
  setOpen(false);
  m_form = emplaceChild<glacier::JsonLayout>();
  FormBindings bindings(*m_form, "MapShiftDialog");
  if (!bindings.load<glacier::generated::MAP_SHIFT_DIALOG>()) {
    return;
  }

  bindings.bind(m_buttonRow, "footer");
  bindings.bind(m_x, "x");
  bindings.bind(m_y, "y");
  bindings.bind(m_footer[0], "ok");
  bindings.bind(m_footer[1], "cancel");
  m_ready = bindings.valid();
  if (!m_ready) {
    return;
  }

  m_footer[0]->clicked.connect([this] {
    accept();
  });

  m_footer[1]->clicked.connect([this] {
    reject();
  });
}

void MapShiftDialog::open(int width, int height) {
  if (!m_ready || width <= 0 || height <= 0) {
    return;
  }

  setTitle(glacier::tr("Shift Map"));
  m_form->handleEvent({.type = glacier::render::InputEventType::FocusLost});
  m_x->setRange(1 - width, width - 1);
  m_y->setRange(1 - height, height - 1);
  m_x->setValue(0);
  m_y->setValue(0);
  m_x->setFocused(true);
  setOpen(true);
}

void MapShiftDialog::layout(glacier::Rect area) {
  if (!isOpen()) {
    return;
  }

  layoutIn(area, {256, 164});
  placeControls();
}

void MapShiftDialog::placeControls() {
  m_rtl = isRightToLeft();
  m_form->setGeometry(contentsRect().inset({.left = 10, .top = 8, .right = 10, .bottom = 4}));
  m_box.layout(m_buttonRow->geometry(), m_footer);
}

void MapShiftDialog::handle(const glacier::render::InputEvent& event, glacier::Rect area) {
  using enum glacier::render::InputEventType;
  if (!isOpen()) {
    return;
  }

  if (handleMove(event, area)) {
    placeControls();
    return;
  }

  if (m_rtl != isRightToLeft()) {
    placeControls();
  }

  const bool offset = m_x->isFocused() || m_y->isFocused();

  const bool handled = m_form->handleEvent(event);

  if (event.type == KeyEscape && !handled) {
    reject();
  } else if (event.type == KeyEnter && (!handled || offset)) {
    accept();
  }
}

void MapShiftDialog::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  if (m_rtl != isRightToLeft()) {
    placeControls();
  }

  renderer.drawRectFilled(renderer.currentClipRect(), glacier::Color::fromHex(0, .38f));
  glacier::Dialog::render(renderer, theme);
}
} // namespace editor
