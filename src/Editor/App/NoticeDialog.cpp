#include "Editor/App/NoticeDialog.hpp"
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif
#include "glacier/core/Translation.hpp"
#include <chrono>
#include <thread>

#if ORE_COMPILE_LAYOUTS
#include "Editor/App/Notice.ui.hpp"
#endif

namespace editor {
using namespace glacier;

NoticeDialog::NoticeDialog()
: Dialog("OpenRPGEditor") {
  setOpen(false);
  m_form = emplaceChild<JsonLayout>();
  m_ok = emplaceChild<PushButton>();
  m_cancel = emplaceChild<PushButton>();
  m_discard = emplaceChild<PushButton>();
  DiagnosticBag diagnostics;
#if ORE_COMPILE_LAYOUTS
  const bool loaded = m_form->load(generated::Notice, diagnostics);
#else
  const auto bytes = Resource::read(":/assets/layouts/Notice.json");
  const bool loaded = bytes && m_form->load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics);
#endif
#if ORE_LIVE_LAYOUTS
  LiveLayouts::track(*m_form, "Notice");
#endif
  if (!loaded)
    diagnostics.error("{}", tr("The notice layout could not be loaded"));
}

void NoticeDialog::show(std::string title, std::string summary, std::string detail, std::function<void()> confirm, Image icon) {
  m_icon = std::move(icon);
  m_ok->setText(confirm ? tr("Regenerate") : tr("OK"));
  m_cancel->setText(tr("Cancel"));
  m_cancel->setVisible(bool(confirm));
  m_onDiscard = {};
  m_discard->setVisible(false);
  m_discard->setHovered(false);
  m_confirm = std::move(confirm);
  m_cancel->setHovered(false);
  m_ok->setHovered(false);
  setTitle(std::move(title));
  m_form->setValue("summary", summary);
  m_form->setValue("detail", detail);
  setOpen(true);
}

void NoticeDialog::askToEnableExtensions(std::function<void()> enable) {
  show(tr("Enable ORE features?"), tr("Enable optional features and reopen this project?"), tr("This creates an oreconfig folder in the project."), std::move(enable));
  m_ok->setText(tr("Enable"));
}

void NoticeDialog::askToMerge(std::string file, std::function<void()> current, std::function<void()> previous) {
  show(tr("Merge project settings"), trFormat("Which copy of {} should ORE use?", file), tr("The other copy will be saved beside it as a .bak file."), std::move(current));
  m_ok->setText(tr("Use oreconfig"));
  m_discard->setText(tr("Use editor"));
  m_discard->setVisible(true);
  m_onDiscard = std::move(previous);
}

bool NoticeDialog::exec(render::Renderer& renderer, const Theme& theme) {
  while (isOpen()) {
    if (!renderer.window().isOpen())
      return false;
    const auto metrics = renderer.window().displayMetrics();
    const Rect viewport{0, 0, metrics.logicalViewportWidth(), metrics.logicalViewportHeight()};
    renderer.beginFrame(theme);
    render(renderer, theme);
    renderer.endFrame();
    render::InputEvent event;
    while (isOpen() && renderer.window().pollEvent(event)) {
      if (event.type == render::InputEventType::Quit)
        return false;
      handle(event, viewport);
    }
    if (isOpen())
      std::this_thread::sleep_for(std::chrono::milliseconds(16));
  }
  return true;
}

void NoticeDialog::askToRecover(std::string file, std::function<void()> recover, std::function<void()> discard) {
  show(tr("Recover Project Data"), trFormat("Recover the completed save for {}?", file), tr("Discard keeps the original. Later leaves both copies untouched."), std::move(recover));
  m_ok->setText(tr("Recover"));
  m_cancel->setText(tr("Later"));
  m_discard->setText(tr("Discard"));
  m_discard->setVisible(true);
  m_onDiscard = std::move(discard);
}

void NoticeDialog::askToSave(std::string project, std::function<void()> save, std::function<void()> discard) {
  show(tr("Unsaved Changes"), trFormat("Save changes to {}?", project), tr("If you discard these changes, they will be lost."), std::move(save));
  m_ok->setText(tr("Save"));
  m_discard->setText(tr("Discard"));
  m_discard->setVisible(true);
  m_onDiscard = std::move(discard);
}

void NoticeDialog::handle(const render::InputEvent& event, Rect viewport) {
  using enum render::InputEventType;
  if (event.type == KeyEscape) {
    reject();
    return;
  }
  if (handleMove(event, viewport))
    return;
  const bool discard = m_discard->isVisible() && m_discard->geometry().contains({event.x, event.y});
  if (event.type == MouseDown && event.button == 1 && discard) {
    auto action = std::move(m_onDiscard);
    reject();
    if (action)
      action();
    return;
  }
  const bool hit = m_ok->geometry().contains({event.x, event.y});
  const bool cancel = m_cancel->isVisible() && m_cancel->geometry().contains({event.x, event.y});
  if (event.type == MouseMove) {
    m_discard->setHovered(discard);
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
  const float inset = m_icon.isNull() ? 0.f : 90.f;
  layoutIn(viewport, {util::max(450.f, m_form->sizeHint().width + 48.f) + inset, 168});
  const auto area = contentsRect().inset(Margins::uniform(14));
  m_form->setGeometry({area.x + inset, area.y, area.width - inset, area.height - 40});
  m_footer.layout({area.x, area.bottom() - 34, area.width, 34}, {m_ok, m_cancel->isVisible() ? m_cancel : nullptr, m_discard->isVisible() ? m_discard : nullptr});
  renderer.drawRectFilled(viewport, Color::fromHex(0, .3f));
  Dialog::render(renderer, theme);
  if (!m_icon.isNull())
    renderer.drawImage({area.x, area.y, 76, 76}, m_icon);
}
} // namespace editor
