#include "Editor/Map/MapShiftDialog.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/MapShiftDialog.ui.hpp"

namespace editor {
using namespace glacier;

MapShiftDialog::MapShiftDialog()
: Dialog(tr("Shift Map")) {
  setOpen(false);
  m_form = emplaceChild<JsonLayout>();
  FormBindings bindings(*m_form, "MapShiftDialog");
  if (!bindings.load<generated::MapShiftDialog>())
    return;
  bindings.bind(m_x, "x");
  bindings.bind(m_y, "y");
  bindings.bind(m_footer[0], "ok");
  bindings.bind(m_footer[1], "cancel");
  m_ready = bindings.valid();
  if (!m_ready)
    return;
  m_footer[0]->clicked.connect([this] { accept(); });
  m_footer[1]->clicked.connect([this] { reject(); });
}

void MapShiftDialog::open(int width, int height) {
  if (!m_ready || width <= 0 || height <= 0)
    return;
  setTitle(tr("Shift Map"));
  m_form->handleEvent({.type = render::InputEventType::FocusLost});
  m_x->setRange(1 - width, width - 1);
  m_y->setRange(1 - height, height - 1);
  m_x->setValue(0);
  m_y->setValue(0);
  m_x->setFocused(true);
  setOpen(true);
}

void MapShiftDialog::layout(Rect area) {
  if (!isOpen())
    return;
  layoutIn(area, {256, 164});
  const auto bounds = geometry();
  m_form->setGeometry(bounds);
  m_box.layout({bounds.x + 10, bounds.bottom() - 44, bounds.width - 20, 40}, m_footer);
}

void MapShiftDialog::handle(const render::InputEvent& event, Rect area) {
  using enum render::InputEventType;
  if (!isOpen() || handleMove(event, area))
    return;
  if (event.type == KeyEscape)
    reject();
  else if (!m_form->handleEvent(event) && event.type == KeyEnter)
    accept();
}

void MapShiftDialog::render(render::Renderer& renderer, const Theme& theme) {
  if (!isOpen())
    return;
  renderer.drawRectFilled(renderer.currentClipRect(), Color::fromHex(0, .38f));
  Dialog::render(renderer, theme);
}
} // namespace editor
