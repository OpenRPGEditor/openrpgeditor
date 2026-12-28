#include "Editor/App/NoticeDialog.hpp"
#include "Editor/App/AboutDisclaimer.ui.hpp"
#include "Editor/App/AboutLicense.ui.hpp"
#include "Editor/App/ButtonInput.hpp"
#include "Editor/App/EditorExit.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/App/Notice.ui.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/VBoxLayout.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/display/MultiLineLabel.hpp"
#include <chrono>
#include <functional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace editor {
namespace {
glacier::MultiLineLabel* addDocument(glacier::TabWidget& tabs, bool (FormBindings::*load)(), std::string_view formName, std::string_view field, std::string title) {
  auto* page = tabs.emplaceChild<glacier::JsonLayout>();
  FormBindings fields(*page, formName);
  glacier::MultiLineLabel* label = nullptr;
  if ((fields.*load)()) {
    fields.bind(label, field);
  }

  if (label == nullptr || label->text().empty()) {
    page->setVisible(false);
    label = tabs.emplaceChild<glacier::MultiLineLabel>(glacier::tr("This document is unavailable. Check the editor resources."));
    tabs.addTab(label, std::move(title));
  } else {
    tabs.addTab(page, std::move(title));
  }

  return label;
}
} // namespace

NoticeDialog::NoticeDialog()
: Dialog("OpenRPGEditor") {
  setOpen(false);
  auto* form = emplaceChild<glacier::JsonLayout>();
  m_frame = form;
  FormBindings fields(*form, "Notice");
  if (fields.load<glacier::generated::NOTICE>()) {
    fields.bind(m_summary, "summary");
    fields.bind(m_detail, "detail");
    fields.bind(m_documents, "documents");
    fields.bind(m_iconSlot, "icon");
    fields.bind(m_buttonRow, "footer");
    fields.bind(m_ok, "ok");
    fields.bind(m_cancel, "cancel");
    fields.bind(m_discard, "discard");
  }

  if (!fields.valid()) {
    fallback();
  }

  m_ok->clicked.connect([this] {
    const auto confirm = std::move(m_confirm);
    accept();
    if (confirm) {
      confirm();
    }
  });

  m_cancel->clicked.connect([this] {
    reject();
  });
  m_discard->clicked.connect([this] {
    const auto discard = std::move(m_onDiscard);
    reject();
    if (discard) {
      discard();
    }
  });
}

void NoticeDialog::fallback() {
  // An incomplete external layout must still let the user read a recovery
  // warning, decline an action, or save before closing the application.
  m_frame->setVisible(false);
  m_iconSlot = nullptr;
  m_frame = emplaceChild<glacier::Widget>();
  auto* column = m_frame->setLayout<glacier::VBoxLayout>();
  column->setMargins({});
  m_summary = m_frame->emplaceChild<glacier::MultiLineLabel>();
  m_detail = m_frame->emplaceChild<glacier::MultiLineLabel>();
  for (auto* label : {m_summary, m_detail}) {
    label->setScrollable(true);
    column->addWidget(label);
  }

  m_documents = m_frame->emplaceChild<glacier::TabWidget>();
  column->addWidget(m_documents);
  m_buttonRow = m_frame->emplaceChild<glacier::Widget>();
  m_buttonRow->setFixedHeight(34);
  column->addWidget(m_buttonRow);
  m_ok = m_buttonRow->emplaceChild<glacier::PushButton>();
  m_discard = m_buttonRow->emplaceChild<glacier::PushButton>();
  m_cancel = m_buttonRow->emplaceChild<glacier::PushButton>();
}

void NoticeDialog::show(std::string title, std::string summary, std::string detail, std::function<void()> confirm, glacier::Image icon, std::string confirmText) {
  m_icon = std::move(icon);
  if (confirm && confirmText.empty()) {
    confirmText = glacier::tr("Regenerate");
  }

  m_ok->setText(confirm ? std::move(confirmText) : glacier::tr("OK"));
  m_cancel->setText(glacier::tr("Cancel"));
  m_cancel->setVisible(static_cast<bool>(confirm));
  m_onDiscard = {};
  m_discard->setVisible(false);
  m_documents->setVisible(false);
  m_documents->setFocused(false);
  if (m_documents->count() > 0) {
    for (auto* page : {m_disclaimer, m_license}) {
      page->setFocused(false);
      page->setHovered(false);
    }
  }

  m_confirm = std::move(confirm);
  for (auto* button : {m_ok, m_cancel, m_discard}) {
    button->setHovered(false);
    button->setPressed(false);
    button->setFocused(false);
  }

  for (auto* label : {m_summary, m_detail}) {
    label->setHovered(false);
    label->setFocused(false);
    // Reopening the same warning must start at its first line.
    label->setText({});
  }

  if (m_iconSlot != nullptr) {
    m_iconSlot->setVisible(!m_icon.isNull());
  }

  setTitle(std::move(title));
  m_summary->setText(std::move(summary));
  m_detail->setVisible(!detail.empty());
  m_detail->setText(std::move(detail));
  setOpen(true);
}

void NoticeDialog::showAbout(glacier::Image icon) {
  show(glacier::tr("About OpenRPGEditor"), glacier::tr("OpenRPGEditor"), glacier::tr("A map and database editor for RPG Maker MV and MZ built with GlacierUI."), {}, std::move(icon));
  if (m_documents->count() == 0) {
    m_disclaimer = addDocument(*m_documents, &FormBindings::load<glacier::generated::ABOUT_DISCLAIMER>, "AboutDisclaimer", "disclaimer", glacier::tr("Disclaimer"));
    m_license = addDocument(*m_documents, &FormBindings::load<glacier::generated::ABOUT_LICENSE>, "AboutLicense", "license", glacier::tr("License"));
  } else {
    for (auto* page : {m_disclaimer, m_license}) {
      page->setFocused(true);
      page->handleEvent({.type = glacier::render::InputEventType::KeyHome});
      page->setFocused(false);
    }
  }

  m_documents->setCurrentIndex(0);
  m_documents->setVisible(true);
  m_documents->setFocused(true);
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
    const glacier::Rect viewport{.x = 0, .y = 0, .width = metrics.logicalViewportWidth(), .height = metrics.logicalViewportHeight()};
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
  if (!isOpen()) {
    return;
  }

  if (event.type == KeyEscape) {
    reject();
    return;
  }

  if (handleMove(event, viewport)) {
    return;
  }

  glacier::FocusChain focus(*this);
  if (event.type == MouseDown && event.button == 1 && focus.handleEvent(event)) {
    return;
  }

  if (m_documents->isVisible() && (event.type == MouseDown || event.type == MouseMove || event.type == MouseUp || event.type == MouseLeave || event.type == FocusLost) &&
      m_documents->handleEvent(event)) {
    return;
  }

  for (auto* button : {m_ok, m_cancel, m_discard}) {
    if (handleButton(*button, event)) {
      return;
    }
  }

  if (event.type != MouseDown && !focus.handleEvent(event) && event.type == KeyEnter) {
    m_ok->click();
  }
}

void NoticeDialog::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  const auto& metrics = renderer.window().displayMetrics();
  const glacier::Rect viewport{.x = 0, .y = 0, .width = metrics.logicalViewportWidth(), .height = metrics.logicalViewportHeight()};
  const auto padding = glacier::Margins::uniform(14);
  const float inset = m_iconSlot != nullptr && m_iconSlot->isVisible() ? m_iconSlot->minimumSize().width + 14 : 0;
  const float textWidth = glacier::util::max(glacier::measureDefaultText(m_summary->text()).width, glacier::measureDefaultText(m_detail->text()).width);
  const auto buttons = m_footer.metrics();
  float buttonWidth = buttons.width;
  int count = 0;
  for (const auto* button : {m_ok, m_cancel, m_discard}) {
    if (button->isVisible()) {
      buttonWidth = glacier::util::max(buttonWidth, button->sizeHint().width);
      ++count;
    }
  }

  const float footerWidth = (static_cast<float>(count) * buttonWidth) + (static_cast<float>(count - 1) * buttons.spacing) + padding.horizontal();
  const float width = glacier::util::max(footerWidth, glacier::util::max(450.F, textWidth + 72) + inset);

  // Measure wrapping at the actual viewport width before sizing the body.
  // Very long explanations scroll independently of the action buttons.
  layoutIn(viewport, {.width = width, .height = glacier::util::max(168.F, geometry().height)});
  m_frame->setGeometry(contentsRect().inset(padding));
  const float height = glacier::util::max(168.F, m_frame->sizeHint().height + TITLE_BAR_HEIGHT + padding.vertical());
  if (glacier::util::min(height, viewport.height) != geometry().height) {
    layoutIn(viewport, {.width = width, .height = height});
    m_frame->setGeometry(contentsRect().inset(padding));
  }

  m_footer.layout(m_buttonRow->geometry(), {m_ok, m_cancel, m_discard});
  renderer.drawRectFilled(viewport, glacier::Color::fromHex(0, .3F));
  Dialog::render(renderer, theme);
  if (m_iconSlot != nullptr && m_iconSlot->isVisible()) {
    renderer.drawImage(m_iconSlot->geometry(), m_icon);
  }
}
} // namespace editor
