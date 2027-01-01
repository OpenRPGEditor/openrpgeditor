#pragma once

#include "Editor/Map/RegionDefinitions.hpp"
#include "glacier/Glacier.hpp"
#include <cstdint>
#include <optional>

namespace editor {
struct MapState;

class RegionEditor final : public glacier::Dialog {
public:
  RegionEditor();
  bool open(MapState& map, int selectedRegion);

  [[nodiscard]] int selectedRegion() const {
    return m_selected;
  }

  void layout(glacier::Rect area);
  void handle(glacier::render::Renderer&, const glacier::render::InputEvent& event, glacier::Rect area);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;
  glacier::Signal<int, int> jumpRequested;

private:
  struct Usage {
    int count{};
    int first{-1};
  };

  bool setup();
  void refreshUsage();
  void updateCount();
  void filter(bool selectFirst = true);
  void select(int row);
  [[nodiscard]] std::optional<std::uint32_t> inputColor() const;
  void updateColor();
  void refresh();
  void commit(bool jump);
  [[nodiscard]] glacier::Color color(int id) const;
  glacier::JsonLayout* m_form{};
  glacier::TableView* m_table{};
  glacier::LineEdit* m_filter{};
  glacier::LineEdit* m_name{};
  glacier::CheckBox* m_used{};
  glacier::CheckBox* m_custom{};
  glacier::Label* m_count{};
  glacier::Label* m_status{};
  glacier::Widget* m_sample{};
  std::optional<glacier::Color> m_preview;
  glacier::PushButton* m_clear{};
  glacier::PushButton* m_reset{};
  glacier::PushButton* m_jump{};
  std::array<glacier::SpinBox*, 3> m_rgb{};
  glacier::DialogButtonBox m_box;
  glacier::DialogButtonBox::Buttons m_footer{};
  glacier::ScopedConnection m_translation;
  glacier::Vec2 m_pointer{};
  MapState* m_map{};
  std::filesystem::path m_path;
  RegionDefinitions m_draft;
  std::array<Usage, 256> m_usage{};
  std::uint64_t m_revision{};
  std::array<glacier::Image, 256> m_icons{};
  std::vector<int> m_ids;
  int m_selected{};
  bool m_ready{}, m_loading{};
};
} // namespace editor
