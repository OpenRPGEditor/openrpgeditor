#include "Editor/Map/EventImageBox.hpp"

#if ORE_COMPILE_LAYOUTS
#include "Editor/Map/EventImageBox.ui.hpp"
#else
#include "glacier/core/Resource.hpp"
#endif
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif

namespace editor {
using Json = nlohmann::ordered_json;

EventImageBox::EventImageBox(glacier::Widget* parent)
: glacier::Widget(parent) {
  setEnabled(false);
  m_form = emplaceChild<glacier::JsonLayout>();
  m_form->factory().registerType<CheckerboardButton>("CheckerboardButton", "Images", "PushButton");
  glacier::DiagnosticBag diagnostics;
#if ORE_COMPILE_LAYOUTS
  const bool loaded = m_form->load(glacier::generated::EVENT_IMAGE_BOX, diagnostics);
#else
  const auto bytes = glacier::Resource::read(":/assets/layouts/EventImageBox.json");
  const bool loaded = bytes && m_form->load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics);
#endif
  if (!loaded) {
    diagnostics.error("{}", glacier::tr("Could not load the event image form"));
    return;
  }
#if ORE_LIVE_LAYOUTS
  LiveLayouts::track(*m_form, "EventImageBox");
#endif

  m_button = dynamic_cast<CheckerboardButton*>(m_form->widget("imageButton"));
  if (!m_button) {
    return;
  }

  m_button->setSizePolicy(glacier::SizePolicy::ignored());
  m_button->clicked.connect([this] {
    if (m_page && !pickerOpen()) {
      m_editor.openCharacter(m_page->contains("image") ? (*m_page)["image"] : Json::object(), m_tiles);
    }
  });

  m_editor.accepted.connect([this] {
    if (m_page) {
      (*m_page)["image"] = m_editor.image();
      updatePreview(*m_button, EventGraphic::loadImage(m_editor.image()));
    }
  });
}

void EventImageBox::setPage(Json* page) {
  if (!m_button) {
    return;
  }

  m_editor.setOpen(false);
  m_page = page && page->is_object() ? page : nullptr;
  if (m_page && page->contains("image") && !(*page)["image"].is_object() && !(*page)["image"].is_null()) {
    m_page = nullptr;
  }

  setEnabled(m_page != nullptr);
  updatePreview(*m_button, m_page ? EventGraphic::load(*page) : EventGraphic{});
}

void EventImageBox::setGeometry(const glacier::Rect& rect) {
  glacier::Widget::setGeometry(rect);
  m_form->setGeometry(rect);
}

bool EventImageBox::handle(const glacier::render::InputEvent& event) {
  return m_editor.handle(event);
}

void EventImageBox::updatePreview(CheckerboardButton& button, const EventGraphic& graphic) {
  button.setImage(graphic.sheet, graphic.source);
  if (graphic.tileId <= 0) {
    button.setOverlay({});
    return;
  }

  button.setOverlay([this, id = graphic.tileId](glacier::render::Renderer& renderer, glacier::Rect bounds) {
    if (m_tiles) {
      const float side = glacier::util::min(float(m_tiles->tileSize), glacier::util::min(bounds.width, bounds.height));
      m_tiles->paint(renderer, {bounds.x + (bounds.width - side) / 2, bounds.y + (bounds.height - side) / 2, side, side}, id, 0);
    } else {
      const auto text = glacier::trFormat("Tile {}", id);
      const auto size = renderer.measureText(text);
      renderer.drawText({bounds.x + (bounds.width - size.width) / 2, bounds.y + (bounds.height - size.height) / 2}, text, glacier::Color::fromHex(0x282828));
    }
  });
}

void EventImageBox::renderPopups(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  m_editor.render(renderer, theme);
}
} // namespace editor
