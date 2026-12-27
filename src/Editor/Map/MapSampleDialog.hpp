#pragma once

#include "Editor/App/ViewInput.hpp"

#include "Database/DatabaseDocuments.hpp"
#include "Editor/Map/MapPresetStore.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/core/Widget.hpp"

namespace editor {
class MapSampleDialog final : public glacier::Dialog {
public:
  explicit MapSampleDialog(MapPresetStore store = {});
  void open(const std::filesystem::path& makerRoot = {});
  [[nodiscard]] bool loadSampleNames(const std::filesystem::path& index);
  void layout(glacier::Rect area);
  void handle(const glacier::render::InputEvent& event, glacier::Rect area, glacier::render::RenderWindow* owner = nullptr);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;
  [[nodiscard]] const nlohmann::ordered_json& map() const;
  [[nodiscard]] std::string name() const;

private:
  void placeControls();
  void openPicker(glacier::render::RenderWindow* owner);
  void browse(const std::filesystem::path& root);
  void select(int row);
  void confirm();

  MapPresetStore m_store;
  std::vector<MapPresetStore::Entry> m_entries;
  std::optional<MapPresetStore::Contents> m_preset;
  glacier::PushButton* m_library{};
  glacier::PushButton* m_names{};
  glacier::Label* m_description{};
  glacier::JsonLayout* m_form{};
  glacier::Widget* m_buttonRow{};
  glacier::ListWidget* m_list{};
  glacier::Label* m_preview{};
  glacier::Label* m_caption{};
  glacier::PushButton* m_browse{};
  glacier::DialogButtonBox::Buttons m_footer{};
  glacier::DialogButtonBox m_box;
  glacier::FileDialog m_picker;
  ViewPointer m_pointer;
  glacier::Image m_image;
  std::filesystem::path m_folder;
  std::vector<std::filesystem::path> m_files;
  rpgm::DatabaseDocuments::Input m_selected;
  bool m_rtl{};
  bool m_ready{};
  enum class Browse {
    None,
    Folder,
    Names
  };

  Browse m_request{};
  bool m_selectingNames{};
  bool m_showingLibrary{};
};
} // namespace editor
