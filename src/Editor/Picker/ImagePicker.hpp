#pragma once
#include "Editor/Picker/MediaDirectory.hpp"
#include "Editor/Widgets/CheckerboardButton.hpp"
#include <nlohmann/json.hpp>

namespace editor {
struct MapTiles;

class ImagePicker final : public glacier::Dialog {
public:
  using Loader = std::function<glacier::Image(std::string_view)>;
  ImagePicker();
  // Directory is relative to the project's img/ directory. Loader receives the relative engine key without an extension.
  void open(std::string directory, std::string selected = {}, Loader loader = {});
  void openPair(std::string directory1, std::string directory2, std::string selected1 = {}, std::string selected2 = {});

  [[nodiscard]] const std::string& selectedImage2() const {
    return m_front.selected;
  }

  void openFace(std::string selected, int index);

  [[nodiscard]] int faceIndex() const {
    return m_faceIndex;
  }

  void openCharacter(const nlohmann::ordered_json& image, const MapTiles* tiles = nullptr);

  [[nodiscard]] const std::string& selectedImage() const {
    return m_back.selected;
  }

  [[nodiscard]] const nlohmann::ordered_json& image() const {
    return m_image;
  }

  bool handle(const glacier::render::InputEvent& event);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  struct Entry {
    std::string name;
    int tileSheet{-1};
    bool missing{};
    bool folder{};
    std::filesystem::path file;
  };

  struct Layer {
    MediaDirectory directory;
    glacier::ListWidget* names{};
    bool missing{};
    std::vector<Entry> entries;
    std::vector<int> visible;
    int active{};
    std::string selected;
    std::string original;
    Loader loader;
  };

  bool loadForm();
  void setup(bool paired);
  void filter(Layer& layer);
  void populate(Layer& layer, const std::string& directory, int tileId = 0);
  void showPicker();
  void rebuild(Layer& layer, int tileId, bool initial);
  bool navigate(Layer& layer, bool up);
  bool folderSelected(const Layer& layer) const;
  void drawFront(glacier::render::Renderer& renderer, glacier::Rect bounds);
  static glacier::Image load(const Layer& layer);
  void select(int row);
  void choose(int x, int y);
  void translate();
  void updateCaption();
  [[nodiscard]] glacier::Rect sheetRect() const;
  void paintCursor(glacier::render::Renderer& renderer);
  glacier::JsonLayout* m_form{};
  glacier::Widget* m_buttonRow{};
  glacier::LineEdit* m_search{};
  glacier::PushButton* m_clear{};
  bool m_filtering{};
  bool m_ready{};
  Layer m_back;
  Layer m_front;
  glacier::Image m_overlay;
  bool m_paired{};
  CheckerboardButton* m_sheet{};
  CheckerboardButton* m_preview{};
  glacier::Label* m_caption{};
  glacier::DialogButtonBox m_footer;
  glacier::DialogButtonBox::Buttons m_buttons{};
  const MapTiles* m_tiles{};
  nlohmann::ordered_json m_image;
  nlohmann::ordered_json m_original;
  int m_columns{1};
  int m_rows{1};
  int m_x{};
  int m_y{};
  int m_tileSheet{-1};
  bool m_character{};
  bool m_face{};
  int m_faceIndex{};
  int m_originalFaceIndex{};
  glacier::Rect m_viewport{};
  glacier::Vec2 m_pointer{};
  glacier::ScopedConnection m_translation;
};
} // namespace editor
