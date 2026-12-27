#include "Editor/Map/Commands/PluginCommandDialog.hpp"

#include "Editor/App/FormBindings.hpp"
#include "Editor/App/ModifiedTitle.hpp"
#include "Editor/Map/Commands/PluginCommandDialog.ui.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"

#include "Editor/Map/Commands/PluginCommandController.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/Layout.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/display/Label.hpp"

namespace editor {
namespace render = glacier::render;
namespace util = glacier::util;
using glacier::FocusChain;
using glacier::Rect;
using glacier::tr;

PluginCommandDialog::PluginCommandDialog()
: Dialog(tr("Plugin Command"))
, m_shell(emplaceChild<glacier::JsonLayout>()) {
  setOpen(false);
  FormBindings bindings(*m_shell, "PluginCommandDialog");
  if (!bindings.load<glacier::generated::PLUGIN_COMMAND_DIALOG>()) {
    return;
  }

  bindings.bind(m_body, "commandContent");
  bindings.bind(m_status, "commandValidation");
  bindings.bind(m_buttonRow, "commandFooter");
  bindings.bind(m_standard, "standardEditor");
  bindings.bind(m_buttons.at(0), "applyCommand");
  bindings.bind(m_buttons.at(1), "cancelCommand");
  if (!bindings.valid() || m_body->layout() == nullptr || m_shell->rootWidget()->layout() == nullptr) {
    return;
  }

  // The plugin owns its fields and bindings. The shell allocates their space
  // while the dialog keeps the live panel across command and language changes.
  m_form = emplaceChild<ore::script::PluginUi>();
  m_body->layout()->addWidget(m_form);
  m_footerHeight = m_buttonRow->minimumSize().height;
  m_buttons.at(0)->clicked.connect([this] {
    save();
  });
  m_buttons.at(1)->clicked.connect([this] {
    reject();
  });
  m_standard->clicked.connect([this] {
    showStandardEditor();
  });
  m_translation = glacier::translations().changed.connectScoped([this] {
    setTitle(tr("Plugin Command"));
  });
  finished.connect([this](glacier::DialogCode) {
    m_shell->handleEvent({.type = render::InputEventType::FocusLost});
    m_form->handleEvent({.type = render::InputEventType::FocusLost});
  });
  m_ready = true;
}

bool PluginCommandDialog::open(const Json& command, const OpenEditor& openEditor) {
  using enum render::InputEventType;
  if (!m_ready || isOpen() || !m_controller.open(command, openEditor, *m_form)) {
    return false;
  }

  setTitle(tr("Plugin Command"));
  m_status->setVisible(false);
  m_footer.refresh();
  m_buttonRow->setFixedHeight(util::max(m_footerHeight, m_footer.metrics().height));
  setOpen(true);
  m_shell->handleEvent({.type = FocusLost});
  if (!FocusChain(m_form->view()).handleEvent({.type = KeyTab})) {
    FocusChain(*m_shell).handleEvent({.type = KeyTab});
  }

  return true;
}

void PluginCommandDialog::placeControls() {
  m_rtl = isRightToLeft();
  m_shell->setGeometry(contentsRect());
  m_footer.layout(m_buttonRow->geometry(), m_buttons, {m_standard});
}

void PluginCommandDialog::handle(const render::InputEvent& event, Rect viewport) {
  using enum render::InputEventType;
  if (!isOpen()) {
    return;
  }

  if (event.type == KeyEscape) {
    reject();
    return;
  }

  if (handleMove(event, viewport)) {
    placeControls();
    return;
  }

  if (m_rtl != isRightToLeft()) {
    placeControls();
  }

  if (event.type == KeyTab) {
    FocusChain(*this).handleEvent(event);
    return;
  }

  if (event.type == MouseDown && event.button == 1 && m_buttonRow->geometry().contains({.x = event.x, .y = event.y})) {
    m_form->handleEvent({.type = FocusLost});
  }

  const bool handled = m_shell->handleEvent(event);
  if (event.type == MouseMove || event.type == MouseLeave || event.type == FocusLost) {
    m_form->handleEvent(event);
    return;
  }

  if (!handled && isOpen() && !m_form->handleEvent(event) && event.type == KeyEnter) {
    save();
  }
}

void PluginCommandDialog::render(render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  const auto& metrics = renderer.window().displayMetrics();
  const Rect viewport{.width = metrics.logicalViewportWidth(), .height = metrics.logicalViewportHeight()};
  const auto size = m_form->view().sizeHint();
  const auto shell = m_shell->sizeHint();
  const auto buttons = m_footer.metrics();
  const auto width = util::max(buttons.width, util::max(m_buttons.at(0)->sizeHint().width, m_buttons.at(1)->sizeHint().width));
  const auto actions = m_standard->sizeHint().width + (2 * (buttons.spacing + width));
  const auto padding = m_shell->rootWidget()->layout()->margins().horizontal();
  const auto content = util::max(actions, util::max(size.width, 400.F));
  const auto height = shell.height - m_body->sizeHint().height + util::max(size.height, 40.F);
  layoutIn(viewport, {.width = util::max(shell.width, content + padding), .height = TITLE_BAR_HEIGHT + height});
  placeControls();
  renderer.drawRectFilled(viewport, glacier::Color::fromHex(0, .3F));
  setModifiedTitle(*this, m_controller.modified(*m_form));
  Dialog::render(renderer, theme);
}

void PluginCommandDialog::showStandardEditor() {
  m_returning = true;
  reject();
  m_returning = false;
  standardRequested.emit();
}

void PluginCommandDialog::save() {
  using enum PluginCommandController::Result;
  switch (m_controller.apply(*m_form)) {
  case Accepted:
    accept();
    break;
  case Invalid:
    m_status->setVisible(true);

    if (FocusChain fields(m_form->view()); fields.current() == nullptr && !fields.tabStops().empty()) {
      if (auto* action = FocusChain(*m_shell).current()) {
        action->setFocused(false);
      }

      fields.handleEvent({.type = render::InputEventType::KeyTab});
    }

    break;
  case StandardEditor:
    showStandardEditor();
    break;
  }
}
} // namespace editor
