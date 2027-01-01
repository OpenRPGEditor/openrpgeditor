#include "Editor/Map/EventTemplateSave.hpp"

#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/EventExtensions.hpp"
#include "Editor/Map/EventTemplateSave.ui.hpp"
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
#include "glacier/widgets/display/MultiLineLabel.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include <nlohmann/json.hpp> // IWYU pragma: keep
#include <nlohmann/json_fwd.hpp>
#include <string_view>
#include <utility>

namespace editor {
using glacier::tr;
namespace render = glacier::render;

EventTemplateSave::EventTemplateSave()
: glacier::Dialog(tr("Template Properties"))
, m_form(emplaceChild<glacier::JsonLayout>()) {
  setOpen(false);
  FormBindings fields(*m_form, "EventTemplateSave");
  if (!fields.load<glacier::generated::EVENT_TEMPLATE_SAVE>()) {
    return;
  }

  fields.bind(m_name, "templateName");
  fields.bind(m_status, "status");
  fields.bind(m_footer, "footer");
  fields.bind(m_ok, "ok");
  fields.bind(m_cancel, "cancel");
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
}

bool EventTemplateSave::active() const {
  return m_picker.isOpen() || isOpen();
}

bool EventTemplateSave::open(EventExtensions::TemplateTarget target, const nlohmann::ordered_json& event, bool grouped) {
  if (!m_ready || active() || !event.is_object() || !target.save || !target.names.contains(0)) {
    return false;
  }

  m_picker.setLayoutDirection(layoutDirection());
  m_picker.open(tr("Save as Template"), std::move(target.names), 0, grouped);
  if (!m_picker.isOpen()) {
    return false;
  }

  m_save = [save = std::move(target.save), event](int slot, std::string_view name) {
    return save(slot, name, event);
  };

  return true;
}

void EventTemplateSave::confirm() {
  if (!isOpen()) {
    return;
  }

  const auto error = m_save(m_picker.selectedId(), m_name->text());
  if (!error.empty()) {
    m_status->setText(error);
    return;
  }

  accept();
}

void EventTemplateSave::layoutForm(glacier::Rect viewport) {
  constexpr glacier::Margins padding{.left = 14, .top = 10, .right = 14, .bottom = 8};
  const float height = m_status->text().empty() ? 182.F : glacier::util::max(182.F, m_form->sizeHint().height + TITLE_BAR_HEIGHT + padding.vertical());
  layoutIn(viewport, {.width = 500, .height = height});
  m_form->setGeometry(contentsRect().inset(padding));
  m_buttons.layout(m_footer->geometry(), {m_ok, m_cancel});
}

void EventTemplateSave::handle(const render::InputEvent& event, glacier::Rect viewport) {
  using enum render::InputEventType;
  if (m_picker.isOpen()) {
    m_picker.handle(event);
    if (!m_picker.isOpen() && m_picker.result() == glacier::DialogCode::Accepted) {
      auto name = m_picker.selectedName();
      if (!name) {
        return;
      }

      m_buttons.refresh();
      m_footer->setFixedHeight(m_buttons.metrics().height);
      m_name->setText(std::move(*name));
      m_name->clearHistory();
      m_status->setText({});
      setOpen(true);
      layoutForm(viewport);
      m_name->setFocused(true);
      m_name->selectAll();
    }

    return;
  }

  if (!isOpen()) {
    return;
  }

  layoutForm(viewport);
  if (handleMove(event, viewport)) {
    return;
  }

  const bool editing = m_name->isFocused();
  const bool handled = m_form->handleEvent(event);
  if (event.type == KeyEscape && !handled) {
    reject();
  } else if (event.type == KeyEnter && (editing || !handled)) {
    confirm();
  }
}

void EventTemplateSave::render(render::Renderer& renderer, const glacier::Theme& theme) {
  if (m_picker.isOpen()) {
    m_picker.setLayoutDirection(layoutDirection());
    m_picker.render(renderer, theme);
  } else if (isOpen()) {
    const auto viewport = renderer.currentClipRect();
    layoutForm(viewport);
    renderer.drawRectFilled(viewport, glacier::Color::fromHex(0, .3F));
    glacier::Dialog::render(renderer, theme);
  }
}
} // namespace editor
