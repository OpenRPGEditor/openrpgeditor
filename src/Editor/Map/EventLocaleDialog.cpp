#include "Editor/Map/EventLocaleDialog.hpp"

#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/Commands/LocaleKeysPriv.hpp"
#include "Editor/Map/EventLocaleDialog.ui.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/TextEdit.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace editor {
namespace render = glacier::render;
using glacier::Dialog;
using glacier::Rect;
using glacier::tr;
using glacier::trFormat;

EventLocaleDialog::EventLocaleDialog()
: Dialog(tr("Insert Locale Keys"))
, m_form(emplaceChild<glacier::JsonLayout>()) {
  setOpen(false);
  FormBindings fields(*m_form, "EventLocaleDialog");
  if (!fields.load<glacier::generated::EVENT_LOCALE_DIALOG>()) {
    return;
  }

  fields.bind(m_status, "localeStatus");
  fields.bind(m_keys, "localeKeys");
  fields.bind(m_buttonRow, "localeFooter");
  fields.bind(m_ok, "insertKeys");
  fields.bind(m_cancel, "cancelKeys");
  m_ready = fields.valid();
  if (!m_ready) {
    return;
  }

  m_footerHeight = m_buttonRow->minimumSize().height;
  m_keys->textChanged.connect([this](std::string_view) {
    validate();
  });
  m_ok->clicked.connect([this] {
    confirm();
  });
  m_cancel->clicked.connect([this] {
    reject();
  });
  finished.connect([this](glacier::DialogCode) {
    m_insert = {};
  });
}

bool EventLocaleDialog::open(std::optional<std::size_t> required, Insert insert) {
  if (!m_ready || isOpen() || !insert) {
    return false;
  }

  m_insert = std::move(insert);
  m_required = required;
  setTitle(tr("Insert Locale Keys"));
  m_box.refresh();
  m_buttonRow->setFixedHeight(glacier::util::max(m_footerHeight, m_box.metrics().height));
  m_form->handleEvent({.type = render::InputEventType::FocusLost});
  m_keys->setText({});
  m_keys->clearHistory();
  m_keys->setEnabled(m_required.value_or(0) > 0);
  validate();
  setOpen(true);
  if (m_keys->isEnabled()) {
    m_keys->setFocused(true);
  } else {
    m_cancel->setFocused(true);
  }

  return true;
}

void EventLocaleDialog::validate() {
  m_ok->setEnabled(false);
  if (!m_required) {
    m_status->setText(tr("Check the text and choice commands on this page."));
  } else if (*m_required == 0) {
    m_status->setText(tr("No text or choice placeholders were found."));
  } else {
    auto input = m_keys->text();
    std::size_t count = 0;
    while (!input.empty()) {
      ++count;
      if (!localeKeys::valid(localeKeys::takeLine(input))) {
        m_status->setText(trFormat("Invalid locale key on line {}.", count));
        return;
      }
    }

    m_ok->setEnabled(count == *m_required);
    m_status->setText(trFormat("{} / {} keys", count, *m_required));
  }
}

void EventLocaleDialog::confirm() {
  if (!isOpen() || !m_ok->isEnabled() || !m_insert) {
    return;
  }

  const auto error = m_insert(m_keys->text());
  if (!error.empty()) {
    m_status->setText(error);
    m_ok->setFocused(false);
    m_cancel->setFocused(false);
    m_keys->setFocused(true);
    return;
  }

  accept();
}

void EventLocaleDialog::layoutForm(Rect viewport) {
  layoutIn(viewport, {.width = 750, .height = 650});
  m_form->setGeometry(contentsRect().inset({.left = 14, .top = 10, .right = 14, .bottom = 6}));
  m_box.layout(m_buttonRow->geometry(), {m_ok, m_cancel});
}

void EventLocaleDialog::handle(const render::InputEvent& event, Rect viewport) {
  using enum render::InputEventType;
  if (!isOpen()) {
    return;
  }

  layoutForm(viewport);
  if (handleMove(event, viewport)) {
    if (isOpen()) {
      layoutForm(viewport);
    }

    return;
  }

  if (event.type == KeyEscape) {
    reject();
  } else if (event.type == KeyEnter && event.control && m_keys->isFocused()) {
    confirm();
  } else {
    m_form->handleEvent(event);
  }
}

void EventLocaleDialog::render(render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  const auto& metrics = renderer.window().displayMetrics();
  const Rect viewport{.width = metrics.logicalViewportWidth(), .height = metrics.logicalViewportHeight()};
  layoutForm(viewport);
  renderer.drawRectFilled(viewport, glacier::Color::fromHex(0, .3F));
  Dialog::render(renderer, theme);
}
} // namespace editor
