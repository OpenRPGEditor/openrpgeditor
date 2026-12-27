#if !ORE_COMPILE_LAYOUTS
#include "glacier/core/Resource.hpp"
#endif

#include "Editor/App/EditorExit.hpp"
#include "Editor/App/NoticeDialog.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif
#include "glacier/core/Image.hpp"
#include "glacier/core/Translation.hpp"
#include <chrono>
#include <functional>
#include <string>
#include <thread>
#include <utility>

#if ORE_COMPILE_LAYOUTS
#include "Editor/App/Notice.ui.hpp"
#endif

namespace editor {

NoticeDialog::NoticeDialog()
: glacier::Dialog("OpenRPGEditor") {
  setOpen(false);
  m_form = emplaceChild<glacier::JsonLayout>();
  m_ok = emplaceChild<glacier::PushButton>();
  m_cancel = emplaceChild<glacier::PushButton>();
  m_discard = emplaceChild<glacier::PushButton>();
  m_ok->setObjectName("ok");
  m_cancel->setObjectName("cancel");
  m_discard->setObjectName("discard");
  glacier::DiagnosticBag diagnostics;
#if ORE_COMPILE_LAYOUTS
  const bool loaded = m_form->load(glacier::generated::NOTICE, diagnostics);
#else
  const auto bytes = glacier::Resource::read(":/assets/layouts/Notice.json");
  const bool loaded = bytes && m_form->load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics);
#endif
#if ORE_LIVE_LAYOUTS
  LiveLayouts::track(*m_form, "Notice");
#endif
  if (!loaded) {
    diagnostics.error("{}", glacier::tr("The notice layout could not be loaded"));
  }
}

void NoticeDialog::show(std::string title, const std::string& summary, const std::string& detail, std::function<void()> confirm, glacier::Image icon, std::string confirmText) {
  m_icon = std::move(icon);
  if (confirm && confirmText.empty()) {
    confirmText = glacier::tr("Regenerate");
  }

  m_ok->setText(confirm ? std::move(confirmText) : glacier::tr("OK"));
  m_cancel->setText(glacier::tr("Cancel"));
  m_cancel->setVisible(bool(confirm));
  m_onDiscard = {};
  m_discard->setVisible(false);
  m_discard->setHovered(false);
  m_confirm = std::move(confirm);
  m_cancel->setFocused(false);
  m_ok->setFocused(false);
  m_cancel->setHovered(false);
  m_ok->setHovered(false);
  setTitle(std::move(title));
  m_form->setValue("summary", summary);
  m_form->setValue("detail", detail);
  setOpen(true);
}

void NoticeDialog::askToResetPage(int pageNumber, std::function<void()> reset) {
  show(glacier::tr("Reset Page"), glacier::trFormat("Reset event page {}?", pageNumber), glacier::tr("This clears the page’s conditions, image, movement and commands."), std::move(reset), {},
       glacier::tr("Reset"));
}

void NoticeDialog::askToPlayTest(std::string_view project, std::string_view runtime, std::function<void()> launch) {
  show(glacier::tr("Play Test"), glacier::trFormat("Play the saved version of {}?", project),
       glacier::trFormat("Only run trusted projects and runtimes. This runs the saved game scripts and plugins with local debugging enabled. Unsaved edits are excluded.\n\nNW.js executable\n{}",
                         runtime),
       std::move(launch), {}, glacier::tr("Run Test"));
  m_cancel->setFocused(true);
}

void NoticeDialog::askToTestBattle(int troopId, std::string_view runtime, std::function<void()> launch) {
  show(glacier::tr("Battle Test"), glacier::trFormat("Test troop {:04} with NW.js?", troopId),
       glacier::trFormat("Only run trusted projects and runtimes. This runs the project’s scripts and plugins. Unsaved database edits will be included in a temporary copy.\n\nNW.js executable\n{}",
                         runtime),
       std::move(launch), {}, glacier::tr("Run Test"));
  m_cancel->setFocused(true);
}

void NoticeDialog::askToEnableExtensions(std::function<void()> enable) {
  show(glacier::tr("Enable ORE features?"), glacier::tr("Enable optional features and reopen this project?"), glacier::tr("This creates an oreconfig folder in the project."), std::move(enable), {},
       glacier::tr("Enable"));
}

bool NoticeDialog::exec(glacier::render::Renderer& renderer, const glacier::Theme& theme, ExitOverlay* exit) {
  while (isOpen()) {
    if (!renderer.window().isOpen()) {
      return false;
    }

    const auto metrics = renderer.window().displayMetrics();
    const glacier::Rect viewport{0, 0, metrics.logicalViewportWidth(), metrics.logicalViewportHeight()};
    renderer.beginFrame(theme);
    render(renderer, theme);
    if (exit != nullptr) {
      exit->render(renderer, theme);
    }

    renderer.endFrame();
    glacier::render::InputEvent event;
    while (isOpen() && renderer.window().pollEvent(event)) {
      if (exit != nullptr && exit->handle(event, viewport)) {
        if (exit->confirmed()) {
          return false;
        }

        continue;
      }

      if (event.type == glacier::render::InputEventType::Quit) {
        return false;
      }

      handle(event, viewport);
    }

    if (isOpen()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
  }

  return true;
}

void NoticeDialog::askToRecover(std::string file, std::function<void()> recover, std::function<void()> discard) {
  show(glacier::tr("Recover Project Data"), glacier::trFormat("Recover the completed save for {}?", file), glacier::tr("Discard keeps the original. Later leaves both copies untouched."),
       std::move(recover), {}, glacier::tr("Recover"));
  m_cancel->setText(glacier::tr("Later"));
  m_discard->setText(glacier::tr("Discard"));
  m_discard->setVisible(true);
  m_onDiscard = std::move(discard);
}

void NoticeDialog::askToSave(std::string project, std::function<void()> save, std::function<void()> discard, bool warnDrafts) {
  const auto detail =
      warnDrafts ? glacier::tr("Save keeps applied project edits only. Unsaved dialog and tool changes will be lost.") : glacier::tr("If you discard these changes, they will be lost.");
  show(glacier::tr("Unsaved Changes"), glacier::trFormat("Save changes to {}?", project), detail, std::move(save), {}, glacier::tr("Save"));
  m_discard->setText(glacier::tr("Discard"));
  m_discard->setVisible(true);
  m_onDiscard = std::move(discard);
}

void NoticeDialog::handle(const glacier::render::InputEvent& event, glacier::Rect viewport) {
  using enum glacier::render::InputEventType;
  if (event.type == KeyEscape) {
    reject();
    return;
  }

  if (handleMove(event, viewport)) {
    return;
  }

  const bool discard = m_discard->isVisible() && m_discard->geometry().contains({event.x, event.y});
  if (event.type == MouseDown && event.button == 1 && discard) {
    auto action = std::move(m_onDiscard);
    reject();
    if (action) {
      action();
    }

    return;
  }

  const bool hit = m_ok->geometry().contains({event.x, event.y});
  const bool cancel = m_cancel->isVisible() && m_cancel->geometry().contains({event.x, event.y});
  if (event.type == MouseMove) {
    m_discard->setHovered(discard);
    m_ok->setHovered(hit);
    m_cancel->setHovered(cancel);
  }

  if (event.type == KeyTab && m_cancel->isVisible() && !m_discard->isVisible()) {
    m_cancel->setFocused(!m_cancel->isFocused());
    m_ok->setFocused(!m_cancel->isFocused());
    return;
  }

  if ((event.type == KeyEnter && m_cancel->isFocused()) || (event.type == MouseDown && event.button == 1 && cancel)) {
    reject();
    return;
  }

  if (event.type == KeyEnter || (event.type == MouseDown && event.button == 1 && hit)) {
    auto confirm = std::move(m_confirm);
    accept();
    if (confirm) {
      confirm();
    }
  }
}

void NoticeDialog::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  const auto& metrics = renderer.window().displayMetrics();
  const glacier::Rect viewport{0, 0, metrics.logicalViewportWidth(), metrics.logicalViewportHeight()};
  const float inset = m_icon.isNull() ? 0.f : 90.f;
  layoutIn(viewport, {.width = glacier::util::max(450.F, m_form->sizeHint().width + 48.F) + inset, .height = glacier::util::max(168.F, m_form->sizeHint().height + 112.F)});
  const auto area = contentsRect().inset(glacier::Margins::uniform(14));
  m_form->setGeometry({area.x + inset, area.y, area.width - inset, area.height - 40});
  m_footer.layout({area.x, area.bottom() - 34, area.width, 34}, {m_ok, m_cancel->isVisible() ? m_cancel : nullptr, m_discard->isVisible() ? m_discard : nullptr});
  renderer.drawRectFilled(viewport, glacier::Color::fromHex(0, .3f));
  glacier::Dialog::render(renderer, theme);
  if (!m_icon.isNull()) {
    renderer.drawImage({area.x, area.y, 76, 76}, m_icon);
  }
}
} // namespace editor
