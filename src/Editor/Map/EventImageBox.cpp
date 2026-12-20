#include "Editor/Map/EventImageBox.hpp"

namespace editor {
using namespace glacier;
using Json = nlohmann::ordered_json;

EventImageBox::EventImageBox(Widget* parent)
: Widget(parent) {
  m_group = emplaceChild<glacier::HeaderedGroupBox>(tr("Image"));
  m_button = m_group->emplaceChild<CheckerboardButton>();
  m_button->clicked.connect([this] {
    if (m_page && !pickerOpen())
      m_editor.openCharacter(m_page->contains("image") ? (*m_page)["image"] : Json::object(), m_tiles);
  });
  m_editor.accepted.connect([this] {
    if (m_page) {
      (*m_page)["image"] = m_editor.image();
      updatePreview(*m_button, EventGraphic::loadImage(m_editor.image()));
    }
  });
  m_translation = translations().changed.connectScoped([this] { m_group->setTitle(tr("Image")); });
}

void EventImageBox::setPage(Json* page) {
  m_editor.setOpen(false);
  m_page = page && page->is_object() ? page : nullptr;
  if (m_page && page->contains("image") && !(*page)["image"].is_object() && !(*page)["image"].is_null())
    m_page = nullptr;
  setEnabled(m_page != nullptr);
  updatePreview(*m_button, m_page ? EventGraphic::load(*page) : EventGraphic{});
}

void EventImageBox::setGeometry(const Rect& rect) {
  Widget::setGeometry(rect);
  m_group->setGeometry(rect);
  m_button->setGeometry(m_group->contentsRect());
}

bool EventImageBox::handle(const render::InputEvent& event) { return m_editor.handle(event); }

void EventImageBox::updatePreview(CheckerboardButton& button, const EventGraphic& graphic) {
  button.setImage(graphic.sheet, graphic.source);
  if (graphic.tileId <= 0) {
    button.setOverlay({});
    return;
  }
  button.setOverlay([this, id = graphic.tileId](render::Renderer& renderer, Rect bounds) {
    if (m_tiles) {
      const float side = util::min(float(m_tiles->tileSize), util::min(bounds.width, bounds.height));
      m_tiles->paint(renderer, {bounds.x + (bounds.width - side) / 2, bounds.y + (bounds.height - side) / 2, side, side}, id, 0);
    } else {
      const auto text = trFormat("Tile {}", id);
      const auto size = renderer.measureText(text);
      renderer.drawText({bounds.x + (bounds.width - size.width) / 2, bounds.y + (bounds.height - size.height) / 2}, text, Color::fromHex(0x282828));
    }
  });
}

void EventImageBox::renderPopups(render::Renderer& renderer, const Theme& theme) { m_editor.render(renderer, theme); }
} // namespace editor
