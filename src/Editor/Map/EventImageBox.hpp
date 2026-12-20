#pragma once
#include "Editor/Map/EventGraphic.hpp"
#include "Editor/Picker/ImagePicker.hpp"
#include "Editor/Widgets/CheckerboardButton.hpp"
#include "glacier/widgets/containers/HeaderedGroupBox.hpp"

namespace editor {
class EventImageBox final : public glacier::Widget {
public:
  explicit EventImageBox(glacier::Widget* parent = nullptr);
  void setPage(nlohmann::ordered_json* page);
  void setTiles(const MapTiles* tiles) { m_tiles = tiles; }
  [[nodiscard]] bool pickerOpen() const { return m_editor.isOpen(); }
  bool handle(const glacier::render::InputEvent& event);
  void renderPopups(glacier::render::Renderer& renderer, const glacier::Theme& theme);
  void setGeometry(const glacier::Rect& rect) override;
  [[nodiscard]] glacier::Size sizeHint() const override { return {144, 166}; }

private:
  void updatePreview(CheckerboardButton& button, const EventGraphic& graphic);
  CheckerboardButton* m_button{};
  glacier::HeaderedGroupBox* m_group{};
  nlohmann::ordered_json* m_page{};
  const MapTiles* m_tiles{};
  ImagePicker m_editor;
  glacier::ScopedConnection m_translation;
};
} // namespace editor
