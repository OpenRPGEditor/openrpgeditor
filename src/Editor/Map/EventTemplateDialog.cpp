#include "Editor/Map/EventTemplateDialog.hpp"

#include "Database/Globals.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/EventTemplateDialog.ui.hpp"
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
#include "glacier/widgets/display/MultiLineLabel.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/SpinBox.hpp"

#include <string>
#include <utility>

namespace editor {
namespace render = glacier::render;
using glacier::tr;

EventTemplateDialog::EventTemplateDialog()
: glacier::Dialog(tr("Template Properties"))
, m_form(emplaceChild<glacier::JsonLayout>()) {
  setOpen(false);
  FormBindings fields(*m_form, "EventTemplateDialog");
  if (!fields.load<glacier::generated::EVENT_TEMPLATE_DIALOG>()) {
    return;
  }

  fields.bind(m_slot, "slot");
  fields.bind(m_name, "name");
  fields.bind(m_note, "note");
  fields.bind(m_direction, "direction");
  fields.bind(m_status, "status");
  fields.bind(m_footer, "footer");
  fields.bind(m_ok, "ok");
  fields.bind(m_cancel, "cancel");
  const auto bindDirection = [&](const char* key, Direction direction) {
    glacier::PushButton* button{};
    fields.bind(button, key);
    if (button != nullptr) {
      button->clicked.connect([this, direction] {
        face(direction);
      });
    }
  };

  bindDirection("left", Direction::Left);
  bindDirection("up", Direction::Up);
  bindDirection("right", Direction::Right);
  bindDirection("down", Direction::Down);
  m_ready = fields.valid();
  if (!m_ready) {
    return;
  }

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

bool EventTemplateDialog::open(Properties defaults, int maximum, Insert insert) {
  if (!m_ready || isOpen() || !insert || defaults.slot < 1 || defaults.slot > maximum) {
    return false;
  }

  setTitle(tr("Template Properties"));
  m_box.refresh();
  m_footer->setFixedHeight(m_box.metrics().height);
  m_form->handleEvent({.type = render::InputEventType::FocusLost});
  m_insert = std::move(insert);
  m_slot->setRange(1, maximum);
  m_slot->setValue(defaults.slot);
  m_name->setText(std::move(defaults.name));
  m_name->clearHistory();
  m_note->setText(std::move(defaults.note));
  m_note->clearHistory();
  face(defaults.direction);
  m_status->setText({});
  setOpen(true);
  m_slot->setFocused(true);
  return true;
}

void EventTemplateDialog::face(Direction direction) {
  switch (direction) {
  case Direction::Left:
    m_direction->setText("←");
    break;
  case Direction::Right:
    m_direction->setText("→");
    break;
  case Direction::Up:
    m_direction->setText("↑");
    break;
  default:
    direction = Direction::Down;
    m_direction->setText("↓");
    break;
  }

  m_facing = direction;
}

void EventTemplateDialog::confirm() {
  if (!isOpen() || !m_insert) {
    return;
  }

  const auto error = m_insert({.slot = m_slot->value(), .name = std::string(m_name->text()), .note = std::string(m_note->text()), .direction = m_facing});
  if (!error.empty()) {
    m_status->setText(error);
    return;
  }

  accept();
}

void EventTemplateDialog::layoutForm(glacier::Rect viewport) {
  constexpr glacier::Margins padding{.left = 14, .top = 10, .right = 14, .bottom = 8};
  const float height = m_status->text().empty() ? 364.F : glacier::util::max(364.F, m_form->sizeHint().height + TITLE_BAR_HEIGHT + padding.vertical());
  layoutIn(viewport, {.width = 388, .height = height});
  m_form->setGeometry(contentsRect().inset(padding));
  m_box.layout(m_footer->geometry(), {m_ok, m_cancel});
}

void EventTemplateDialog::handle(const render::InputEvent& event, glacier::Rect viewport) {
  using enum render::InputEventType;
  if (!isOpen()) {
    return;
  }

  layoutForm(viewport);
  if (handleMove(event, viewport)) {
    return;
  }

  const bool editing = m_slot->isFocused() || m_name->isFocused() || m_note->isFocused();
  const bool handled = m_form->handleEvent(event);
  if (event.type == KeyEscape && !handled) {
    reject();
  } else if (event.type == KeyEnter && (editing || !handled)) {
    confirm();
  }
}

void EventTemplateDialog::render(render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  const auto viewport = renderer.currentClipRect();
  layoutForm(viewport);
  renderer.drawRectFilled(viewport, glacier::Color::fromHex(0, .3F));
  glacier::Dialog::render(renderer, theme);
}
} // namespace editor
