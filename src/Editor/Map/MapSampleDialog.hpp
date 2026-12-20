#pragma once

#include "Database/DatabaseDocuments.hpp"
#include "glacier/Glacier.hpp"

namespace editor {
class MapSampleDialog final : public glacier::Dialog {
public:
  MapSampleDialog();
  void open(const std::filesystem::path& makerRoot);
  void layout(glacier::Rect area);
  void handle(const glacier::render::InputEvent& event, glacier::Rect area);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;
  [[nodiscard]] const nlohmann::ordered_json& map() const;
  [[nodiscard]] std::string name() const;

private:
  void browse(const std::filesystem::path& root);
  void select(int row);
  void confirm();

  glacier::JsonLayout* m_form{};
  glacier::ListWidget* m_list{};
  glacier::Label* m_preview{};
  glacier::Label* m_caption{};
  glacier::PushButton* m_browse{};
  glacier::DialogButtonBox::Buttons m_footer{};
  glacier::DialogButtonBox m_box;
  glacier::FileDialog m_picker;
  glacier::Vec2 m_pointer{};
  glacier::Image m_image;
  std::filesystem::path m_folder;
  std::vector<std::filesystem::path> m_files;
  rpgm::DatabaseDocuments::Input m_selected;
  bool m_ready{};
  bool m_chooseFolder{};
};
} // namespace editor
