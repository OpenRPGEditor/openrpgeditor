#pragma once
#include "Editor/Map/MapPresetStore.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/widgets/core/Widget.hpp"

namespace editor {
class SaveMapPresetDialog final : public glacier::Dialog {
public:
  explicit SaveMapPresetDialog(MapPresetStore store = {});
  [[nodiscard]] bool open(const nlohmann::ordered_json& map, std::string name, bool mz, std::vector<uint8_t> png);
  void layout(glacier::Rect area);
  void handle(const glacier::render::InputEvent& event, glacier::Rect area);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  void placeControls();
  void validate();
  void confirm();
  MapPresetStore m_store;
  glacier::JsonLayout* m_form{};
  glacier::Widget* m_buttonRow{};
  glacier::LineEdit* m_name{};
  glacier::LineEdit* m_description{};
  glacier::Label* m_status{};
  glacier::Label* m_details{};
  glacier::Widget* m_preview{};
  glacier::DialogButtonBox::Buttons m_footer{};
  glacier::DialogButtonBox m_box;
  glacier::Image m_image;
  nlohmann::ordered_json m_map;
  std::vector<uint8_t> m_png;
  bool m_mz{};
  bool m_rtl{};
  bool m_ready{};
};
} // namespace editor
