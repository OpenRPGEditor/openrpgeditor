#pragma once

#include "Editor/Map/DungeonGenerator.hpp"
#include "Editor/Widgets/CheckerboardButton.hpp"
#include "glacier/Glacier.hpp"
#include <cstdint>

namespace editor {
struct MapTiles;

class MapDungeonDialog final : public glacier::Dialog {
public:
  MapDungeonDialog();
  void open(const MapTiles& tiles);
  void layout(glacier::Rect area);
  void handle(const glacier::render::InputEvent& event, glacier::Rect area);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

  [[nodiscard]] bool maze() const {
    return m_maze->isChecked();
  }

  [[nodiscard]] bool margins() const {
    return m_margins->isChecked();
  }

  [[nodiscard]] bool wide() const {
    return m_wide->isChecked();
  }

  [[nodiscard]] DungeonGenerator::Options options(std::uint32_t seed) const;
  [[nodiscard]] int roofTile() const;
  [[nodiscard]] int wallTile() const;
  [[nodiscard]] int floorTile() const;

private:
  struct Sheet {
    CheckerboardButton* button{};
    glacier::Label* missing{};
    glacier::Image image;
    int selected{};
    int hovered{-1};
    int pressed{-1};
    int tileSize{};
    bool wall{};

    void reset(const glacier::Image& source, int size);
    [[nodiscard]] glacier::Rect grid() const;
    [[nodiscard]] int cellAt(glacier::Vec2 point) const;
    void paint(glacier::render::Renderer& renderer, glacier::Color accent) const;
    bool handle(const glacier::render::InputEvent& event);
  };

  glacier::JsonLayout* m_form{};
  glacier::RadioButton* m_rooms{};
  glacier::RadioButton* m_maze{};
  glacier::CheckBox* m_margins{};
  glacier::CheckBox* m_wide{};
  Sheet m_walls;
  Sheet m_floors;
  glacier::Color m_accent{};
  glacier::Widget* m_buttonRow{};
  glacier::DialogButtonBox::Buttons m_footer{};
  glacier::DialogButtonBox m_box;
  bool m_ready{};
};
} // namespace editor
