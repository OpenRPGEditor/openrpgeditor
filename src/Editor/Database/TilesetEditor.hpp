#pragma once
#include "Database/JsonTransaction.hpp"
#include "Database/TilesetDocument.hpp"
#include "Editor/Database/ActorEditor.hpp"
#include "Editor/Database/DatabasePageEditor.hpp"
#include "Editor/Database/ItemEditor.hpp"
#include "Editor/Database/RecordPanel.hpp"
#include "Editor/Picker/ImagePicker.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/widgets/containers/HeaderedGroupBox.hpp"
#include "glacier/widgets/containers/SideTabBar.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include "TileFlags.hpp"
#include <array>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <vector>

namespace editor {
class TilesetEditor final : public glacier::Widget {
public:
  TilesetEditor();
  void render(glacier::render::Renderer&, const glacier::Theme&) override;
  void setGeometry(const glacier::Rect&) override;
  void handle(glacier::render::Renderer&, const glacier::render::InputEvent&);
  glacier::Signal<bool> finished;
  glacier::Signal<int> battleTestRequested;

  void setGroupedObjects(bool grouped) {
    m_databasePage->setGroupedObjects(grouped);
  }

  void overlayBattleData(std::string_view file, nlohmann::ordered_json& data) const;
  glacier::DialogButtonBox buttons;
  glacier::Signal<> applied;

  [[nodiscard]] bool editingOverlay() const {
    return m_limitPicker.isOpen() || m_systemImages.isOpen();
  }

  [[nodiscard]] int maximum() const {
    return m_tilesets.maximum();
  }

  void checkpoint() {
    m_tilesets.checkpoint();
  }

  [[nodiscard]] bool isModified() const {
    return m_databasePage->pages().isModified() || m_items->isModified() || m_tilesets.isModified() || m_actors->document().isModified();
  }

  ObjectPicker::Commit editNames(bool variables, ObjectPicker::Objects& names) {
    if (!m_databasePage->pages().readNames(variables, names)) {
      return {};
    }

    return [this, variables](const auto& before, const auto& after) {
      if (!m_databasePage->pages().setNames(variables, before, after)) {
        return false;
      }

      if (showingPage() && m_databasePage->pages().file().filename() == "System.json") {
        m_databasePage->refresh();
      }

      return true;
    };
  }

  void updatePluginTabs(const ore::script::PluginUi& owner);
  void removePluginTabs(const ore::script::PluginUi& owner);
  [[nodiscard]] ore::script::PluginUi* activePluginTab() const;
  void showCategory(int category);

  [[nodiscard]] int currentCategory() const noexcept {
    return m_sideTabs.currentIndex();
  }

  [[nodiscard]] bool categoryAvailable(int category) const;

  [[nodiscard]] bool showingPage() const {
    return currentCategory() < std::ssize(m_categories) && !showingItems() && !showingActors() && currentCategory() != TILESETS_CATEGORY;
  }

  void showActors(bool actors) {
    showCategory(actors ? ACTORS_CATEGORY : TILESETS_CATEGORY);
  }

  bool showItems(int id = 0) {
    if (!m_categories[ITEMS_CATEGORY]->isEnabled()) {
      return false;
    }

    showCategory(ITEMS_CATEGORY);
    return !id || m_items->selectItem(id);
  }

  [[nodiscard]] bool showingItems() const {
    return currentCategory() == ITEMS_CATEGORY;
  }

  [[nodiscard]] std::string categoryTitle() const;

  [[nodiscard]] bool showingActors() const {
    return currentCategory() == ACTORS_CATEGORY;
  }

  [[nodiscard]] const std::string& error() const {
    return m_error;
  }

  bool reload();

  void pollPopups() {
    m_kind->pollPopupEvents();
    m_actors->pollPopups();
    m_items->pollPopups();
    m_databasePage->pollPopups();
  }

  void renderPopups(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
    m_kind->renderPopup(renderer, theme);
    m_actors->renderPopups(renderer, theme);
    m_items->renderPopups(renderer, theme);
  }

  void selectMode(Mode mode);
  void selectSet(int index);
  void undo(bool redo = false);

  bool canUndo() const {
    if (activePluginTab() != nullptr) {
      return false;
    }

    if (showingPage()) {
      return m_databasePage->pages().canUndo();
    }

    if (showingItems()) {
      return m_items->canUndo();
    }

    if (showingActors()) {
      return m_actors->document().canUndo();
    }

    return m_tilesets.canUndo();
  }

  bool canRedo() const {
    if (activePluginTab() != nullptr) {
      return false;
    }

    if (showingPage()) {
      return m_databasePage->pages().canRedo();
    }

    if (showingItems()) {
      return m_items->canRedo();
    }

    if (showingActors()) {
      return m_actors->document().canRedo();
    }

    return m_tilesets.canRedo();
  }

  bool loadTilesets(const std::filesystem::path& file, const std::filesystem::path& directory, const rpgm::JsonTransaction* snapshot = nullptr);
  void bindDatabase(const std::filesystem::path& file, const nlohmann::ordered_json* events);

  const std::filesystem::path& directory() const {
    return m_directory;
  }

  bool save(const std::filesystem::path& file);
  [[nodiscard]] std::string_view name() const;

  [[nodiscard]] int setCount() const {
    return static_cast<int>(m_tilesets.records().size());
  }

  [[nodiscard]] std::uint16_t flag(int id) const {
    return m_tilesets.flag(static_cast<size_t>(m_selected), id);
  }

  [[nodiscard]] glacier::Rect grid() const {
    return m_grid;
  }

  void edit(int id, bool reverse, int direction);

protected:
  void paint(glacier::render::Renderer&, const glacier::Theme&) override;

private:
  static constexpr int ACTORS_CATEGORY = 0;
  static constexpr int ITEMS_CATEGORY = 3;
  static constexpr int TROOPS_CATEGORY = 7;
  static constexpr int TILESETS_CATEGORY = 10;

  void activateCategory(int category);

  void refreshRecords();
  [[nodiscard]] glacier::PushButton* activeMaximum() const;
  void openMaximum();
  void resizeSets(int limit);
  ObjectPicker m_limitPicker;
  ProjectFiles::TilesetDocument m_tilesets;

  void retranslate();
  glacier::ScopedConnection m_translation;
  void layoutControls();
  void selectPage(int page);
  void changeScroll(int rows);
  int tileAt(int x, int y) const;
  glacier::Rect m_grid{};
  float m_cell = 0;
  int m_selected = 0;
  int m_page = 0;
  int m_row = 0;
  int m_hover = -1;
  Mode m_mode = Mode::Passage;
  glacier::Image m_atlas;
  std::array<glacier::Image, 9> m_sheets;

  struct PaletteRow {
    int sheet;
    int row;
  };

  std::vector<PaletteRow> m_rows;
  glacier::HeaderedGroupBox* m_filterGroup;
  glacier::HeaderedGroupBox* m_general;
  glacier::HeaderedGroupBox* m_images;
  glacier::HeaderedGroupBox* m_flags;
  glacier::HeaderedGroupBox* m_noteGroup;
  glacier::LineEdit* m_filter;
  glacier::LineEdit* m_name;
  glacier::LineEdit* m_note;
  glacier::ComboBox* m_kind;
  glacier::CheckBox* m_byHeader;
  RecordPanel* m_column{};
  glacier::TableView* m_records{};

  ItemEditor* m_items;
  DatabasePageEditor* m_databasePage;
  ImagePicker m_systemImages;
  ActorEditor* m_actors;
  glacier::PushButton* m_maximum;
  std::array<glacier::PushButton*, 20> m_categories{};
  std::array<glacier::PushButton*, 3> m_footer{};
  std::array<glacier::PushButton*, 9> m_slots{};
  std::array<glacier::Label*, 11> m_captions{};
  std::vector<int> m_visibleSets;

  struct PluginTab {
    const ore::script::PluginUi* owner;
    std::string id;
    glacier::PushButton* button;
    std::unique_ptr<ore::script::PluginUi> panel;
  };

  std::vector<PluginTab> m_pluginTabs;
  glacier::SideTabBar m_sideTabs;
  bool m_updating = false;
  glacier::Rect m_view{};
  glacier::ScrollBar m_horizontal{glacier::Orientation::Horizontal};
  glacier::ScrollBar m_vertical;
  glacier::ScrollBar* m_dragBar = nullptr;
  float m_grabOffset = 0;

  std::filesystem::path m_directory;
  std::filesystem::path m_file;
  std::string m_source;
  std::string m_error;

  std::array<glacier::PushButton*, 7> m_modes{};
  std::array<glacier::PushButton*, 5> m_pages{};
  glacier::FocusChain m_focus{*this};
  glacier::Vec2 m_cursor{};
};
} // namespace editor
