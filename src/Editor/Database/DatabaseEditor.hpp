#pragma once
#include "Database/DatabaseFiles.hpp"
#include "Editor/Database/ActorEditor.hpp"
#include "Editor/Database/DatabaseCategory.hpp"
#include "Editor/Database/DatabasePageEditor.hpp"
#include "Editor/Database/ItemEditor.hpp"
#include "Editor/Database/MapDraftsPriv.hpp"
#include "Editor/Database/StartMaps.hpp"
#include "Editor/Database/TilesetEditor.hpp"
#include "Editor/Map/EventExtensions.hpp"
#include "Editor/Picker/ImagePicker.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "Editor/Scripting/Plugins/CommandRegistration.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/buttons/AbstractButton.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/HeaderedGroupBox.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/SideTabBar.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/ScrollBar.hpp"
#include <array>
#include <filesystem>
#include <iterator>
#include <magic_enum/magic_enum.hpp>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

class SearchResult;

namespace editor {
class DatabaseEditor final : public glacier::Widget {
public:
  DatabaseEditor();

  [[nodiscard]] bool ready() const noexcept {
    return m_ready;
  }

  void render(glacier::render::Renderer&, const glacier::Theme&) override;
  void setGeometry(const glacier::Rect&) override;
  void handle(glacier::render::Renderer&, const glacier::render::InputEvent&);
  glacier::Signal<bool> finished;
  glacier::Signal<int> battleTestRequested;

  void setPluginEditors(ore::script::CommandEditors editors) {
    m_databasePage->setPluginEditors(std::move(editors));
  }

  void setStartMaps(StartMaps maps) {
    m_databasePage->setStartMaps(std::move(maps));
  }

  void setGroupedObjects(bool grouped) {
    m_databasePage->setGroupedObjects(grouped);
  }

  [[nodiscard]] const nlohmann::ordered_json* stagedRecords(std::string_view file, nlohmann::ordered_json& scratch) const;

  void overlayBattleData(std::string_view file, nlohmann::ordered_json& data) const;

  [[nodiscard]] EventExtensions eventExtensions(int mapId);

  [[nodiscard]] const nlohmann::ordered_json* lcfMappings() {
    return m_databasePage->pages().lcfMappings();
  }

  [[nodiscard]] const nlohmann::ordered_json* commonEvents() {
    return m_databasePage->pages().commonEvents();
  }

  bool replaceCommonEvent(int id, const nlohmann::ordered_json& before, const nlohmann::ordered_json& after);

  [[nodiscard]] MapDrafts mapDrafts() {
    const auto& tiles = tilesets().document();
    return {.tilesets = tiles.isModified() ? &tiles : nullptr, .troops = m_databasePage->pages().modifiedDocument(rpgm::files::TROOPS)};
  }

  [[nodiscard]] const nlohmann::ordered_json* stagedSystem() const {
    return m_databasePage->pages().modifiedDocument(rpgm::files::SYSTEM);
  }

  glacier::DialogButtonBox buttons;
  glacier::Signal<> applied;

  [[nodiscard]] bool editingOverlay() const;

  [[nodiscard]] bool canChangeDocument() const {
    return hasActiveDocument() && !editingOverlay() && !(showingPage() && m_databasePage->editingProperty());
  }

  [[nodiscard]] TilesetEditor& tilesets() {
    return *m_tiles;
  }

  [[nodiscard]] bool isModified() const {
    return m_items->hasPendingInput() || m_actors->hasPendingInput() || m_databasePage->hasPendingProperty() || m_databasePage->pages().isModified() || m_items->isModified() ||
           m_tiles->document().isModified() || m_actors->document().isModified();
  }

  ObjectPicker::Commit editNames(bool variables, ObjectPicker::Objects& names) {
    if (!m_databasePage->pages().readNames(variables, names)) {
      return {};
    }

    return [this, variables](const auto& before, const auto& after) {
      if (!m_databasePage->pages().setNames(variables, before, after)) {
        return false;
      }

      if (showingPage() && m_databasePage->pages().file().filename() == rpgm::files::SYSTEM) {
        m_databasePage->refresh();
      }

      return true;
    };
  }

  void updatePluginTabs(const ore::script::PluginUi& owner);
  void removePluginTabs(const ore::script::PluginUi& owner);
  [[nodiscard]] ore::script::PluginUi* activePluginTab() const;
  bool showCategory(int category);
  [[nodiscard]] bool showReference(const SearchResult& result);
  [[nodiscard]] bool showReference(int category, int id, int entry);

  [[nodiscard]] int currentCategory() const noexcept {
    return m_sideTabs.currentIndex();
  }

  [[nodiscard]] bool categoryAvailable(int category) const;

  // Plugin tabs own their state and have no backing database document.
  [[nodiscard]] bool hasActiveDocument() const noexcept {
    const int category = currentCategory();
    return m_ready && category >= 0 && category < std::ssize(m_categories);
  }

  [[nodiscard]] bool showingPage() const {
    return hasActiveDocument() && !showingItems() && !showingActors() && currentCategory() != TILESETS_CATEGORY;
  }

  void showActors(bool actors) {
    showCategory(actors ? ACTORS_CATEGORY : TILESETS_CATEGORY);
  }

  bool showItems(int id = 0) {
    if (!m_ready || !m_categories.at(ITEMS_CATEGORY)->isEnabled()) {
      return false;
    }

    return showCategory(ITEMS_CATEGORY) && (id == 0 || m_items->selectItem(id));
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
    if (!m_ready) {
      return;
    }

    m_tiles->pollPopups();
    m_actors->pollPopups();
    m_items->pollPopups();
    m_databasePage->pollPopups();
  }

  void renderPopups(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
    if (!m_ready) {
      return;
    }

    m_tiles->renderPopups(renderer, theme);
    m_actors->renderPopups(renderer, theme);
    m_items->renderPopups(renderer, theme);
  }

  void undo(bool redo = false);

  [[nodiscard]] bool canUndo() const {
    return canRestore(false);
  }

  [[nodiscard]] bool canRedo() const {
    return canRestore(true);
  }

  void bindDatabase(const std::filesystem::path& file, const nlohmann::ordered_json* events);
  bool save(const std::filesystem::path& file);

  [[nodiscard]] bool checkingReferences() const {
    return m_checkingReferences;
  }

  void cancelReferenceCheck();
  [[nodiscard]] std::string_view name() const;

private:
  [[nodiscard]] bool showReference(int category, int id, int entry, const SearchResult* source);
  [[nodiscard]] glacier::LineEdit* historyInput() const;
  [[nodiscard]] bool canRestore(bool redo) const;

  bool m_ready{};
  TilesetEditor* m_tiles{};
  static constexpr int ACTORS_CATEGORY = categoryId(DatabaseCategory::Actor);
  static constexpr int ITEMS_CATEGORY = categoryId(DatabaseCategory::Item);
  static constexpr int TROOPS_CATEGORY = categoryId(DatabaseCategory::Troop);
  static constexpr int TILESETS_CATEGORY = categoryId(DatabaseCategory::Tileset);

  void commitRecordInput();
  void activateCategory(int category);

  void refreshRecords();
  [[nodiscard]] glacier::PushButton* activeMaximum() const;
  void openMaximum();
  ObjectPicker m_limitPicker;
  [[nodiscard]] bool loadNavigation();
  void createPages();
  [[nodiscard]] bool loadFrame();
  void ensureLayout();
  glacier::ScopedConnection m_translation;
  void layoutControls();
  void updateFormHover(glacier::Vec2 point, bool clear);
  glacier::JsonLayout* m_navigation{};
  glacier::JsonLayout* m_frame{};
  glacier::Widget* m_columns{};
  glacier::Widget* m_navigationArea{};
  glacier::Widget* m_editorArea{};
  glacier::Widget* m_divider{};
  glacier::Widget* m_footerRow{};
  bool m_rtl{};
  glacier::AbstractButton* m_hoveredFormButton{};
  glacier::AbstractButton* m_pressedFormButton{};
  glacier::HeaderedGroupBox* m_filterGroup{};
  glacier::LineEdit* m_filter{};
  glacier::CheckBox* m_byHeader{};
  ItemEditor* m_items{};
  DatabasePageEditor* m_databasePage{};
  ImagePicker m_systemImages;
  ActorEditor* m_actors{};
  std::array<glacier::PushButton*, magic_enum::enum_count<DatabaseCategory>()> m_categories{};
  std::array<glacier::PushButton*, 3> m_footer{};

  struct PluginTab {
    const ore::script::PluginUi* owner;
    std::string id;
    glacier::PushButton* button;
    std::unique_ptr<ore::script::PluginUi> panel;
  };

  std::vector<PluginTab> m_pluginTabs;
  glacier::SideTabBar m_sideTabs;
  glacier::Rect m_view{};
  glacier::ScrollBar m_horizontal{glacier::Orientation::Horizontal};
  glacier::ScrollBar m_vertical;
  glacier::ScrollBar* m_dragBar = nullptr;
  float m_grabOffset = 0;

  std::filesystem::path m_file;
  std::string m_error;
  bool m_checkingReferences{};
  glacier::FocusChain m_focus{*this};
  glacier::Vec2 m_cursor{};
};
} // namespace editor
