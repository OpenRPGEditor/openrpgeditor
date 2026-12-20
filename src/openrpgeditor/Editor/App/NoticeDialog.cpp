#include "Editor/App/NoticeDialog.hpp"
#include "glacier/core/Translation.hpp"

#if ORE_COMPILE_LAYOUTS
#include "Editor/Forms/Notice.hpp"
#endif

namespace editor {
using namespace glacier;

NoticeDialog::NoticeDialog()
: Dialog("OpenRPGEditor") {
  setOpen(false);
  m_form = emplaceChild<JsonLayout>();
  m_ok = emplaceChild<PushButton>();
  m_cancel = emplaceChild<PushButton>();
  DiagnosticBag diagnostics;
#if ORE_COMPILE_LAYOUTS
  const bool loaded = m_form->load(generated::Notice, diagnostics);
#else
  const auto bytes = Resource::read(":/assets/layouts/Notice.json");
  const bool loaded = bytes && m_form->load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics);
#endif
  if (!loaded)
    diagnostics.error("{}", tr("The notice layout could not be loaded"));
}

void NoticeDialog::show(std::string title, std::string summary, std::string detail, std::function<void()> confirm) {
  m_ok->setText(confirm ? tr("Regenerate") : tr("OK"));
  m_cancel->setText(tr("Cancel"));
  m_cancel->setVisible(bool(confirm));
  m_confirm = std::move(confirm);
  m_cancel->setHovered(false);
  m_ok->setHovered(false);
  setTitle(std::move(title));
  m_form->setValue("summary", summary);
  m_form->setValue("detail", detail);
  setOpen(true);
}

void NoticeDialog::handle(const render::InputEvent& event, Rect viewport) {
  using enum render::InputEventType;
  if (event.type == KeyEscape) {
    reject();
    return;
  }
  if (handleMove(event, viewport))
    return;
  const bool hit = m_ok->geometry().contains({event.x, event.y});
  const bool cancel = m_cancel->isVisible() && m_cancel->geometry().contains({event.x, event.y});
  if (event.type == MouseMove) {
    m_ok->setHovered(hit);
    m_cancel->setHovered(cancel);
  }
  if (event.type == MouseDown && event.button == 1 && cancel) {
    reject();
    return;
  }
  if (event.type == KeyEnter || (event.type == MouseDown && event.button == 1 && hit)) {
    auto confirm = std::move(m_confirm);
    accept();
    if (confirm)
      confirm();
  }
}

void NoticeDialog::render(render::Renderer& renderer, const Theme& theme) {
  if (!isOpen())
    return;
  const auto& metrics = renderer.window().displayMetrics();
  const Rect viewport{0, 0, metrics.logicalViewportWidth(), metrics.logicalViewportHeight()};
  layoutIn(viewport, {util::max(450.f, m_form->sizeHint().width + 48.f), 168});
  const auto area = contentsRect().inset(Margins::uniform(14));
  m_form->setGeometry({area.x, area.y, area.width, area.height - 40});
  m_footer.layout({area.x, area.bottom() - 34, area.width, 34}, {m_ok, m_cancel->isVisible() ? m_cancel : nullptr, nullptr});
  renderer.drawRectFilled(viewport, Color::fromHex(0, .3f));
  Dialog::render(renderer, theme);
}
} // namespace editor
