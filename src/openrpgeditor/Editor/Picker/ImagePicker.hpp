#pragma once
#include "Editor/Widgets/CheckerboardButton.hpp"
#include <nlohmann/json.hpp>

namespace editor {
struct MapTiles;
class ImagePicker final : public glacier::Dialog {
public:
  using Loader = std::function<glacier::Image(std::string_view)>;
  ImagePicker();
  // Directory is relative to the project's img/ directory. Loader receives the selected basename.
  void open(std::string directory, std::string selected = {}, Loader loader = {});
  void openCharacter(const nlohmann::ordered_json& image, const MapTiles* tiles = nullptr);
  [[nodiscard]] const std::string& selectedImage() const { return m_selected; }
  [[nodiscard]] const nlohmann::ordered_json& image() const { return m_image; }
  bool handle(const glacier::render::InputEvent& event);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  struct Entry {
    std::string name;
    int tileSheet{-1};
    bool missing{};
  };
  void populate(std::string directory, int tileId);
  void select(int row);
  void choose(int x, int y);
  void translate();
  void updateCaption();
  [[nodiscard]] glacier::Rect sheetRect() const;
  void paintCursor(glacier::render::Renderer& renderer);
  glacier::ListWidget* m_names{};
  CheckerboardButton* m_sheet{};
  CheckerboardButton m_preview;
  glacier::Label* m_caption{};
  glacier::DialogButtonBox m_footer;
  glacier::DialogButtonBox::Buttons m_buttons{};
  std::vector<Entry> m_entries;
  Loader m_loader;
  const MapTiles* m_tiles{};
  std::string m_selected;
  std::string m_originalSelection;
  nlohmann::ordered_json m_image;
  nlohmann::ordered_json m_original;
  int m_columns{1};
  int m_rows{1};
  int m_x{};
  int m_y{};
  int m_tileSheet{-1};
  bool m_character{};
  glacier::Rect m_viewport{};
  glacier::Vec2 m_pointer{};
  glacier::ScopedConnection m_translation;
};
} // namespace editor
