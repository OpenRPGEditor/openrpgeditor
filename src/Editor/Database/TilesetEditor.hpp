#pragma once
#include "Database/DatabaseSave.hpp"
#include "Database/TilesetDocument.hpp"
#include "Editor/Database/RecordFilter.hpp"
#include "Editor/Database/RecordPanel.hpp"
#include "Editor/Database/TileMarkerGlow.hpp"
#include "Editor/Database/TilesetController.hpp"
#include "Editor/Database/TilesetViewport.hpp"
#include "Editor/Picker/ImagePicker.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/TextEdit.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include "TileFlags.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace editor {
class TilesetEditor final : public glacier::Widget {
public:
  TilesetEditor();

  [[nodiscard]] bool ready() const noexcept {
    return m_ready;
  }

  [[nodiscard]] int maximum() const {
    return document().maximum();
  }

  [[nodiscard]] bool isModified() const {
    return document().isModified();
  }

  [[nodiscard]] bool canUndo() const {
    return editingNote() ? m_note->canUndo() : document().canUndo();
  }

  [[nodiscard]] bool canRedo() const {
    return editingNote() ? m_note->canRedo() : document().canRedo();
  }

  [[nodiscard]] bool editingOverlay() const {
    return m_sheetPicker.isOpen();
  }

  [[nodiscard]] glacier::Widget* widgetAt(glacier::Vec2 point) const {
    return m_ready ? m_recordForm->widgetAt(point) : nullptr;
  }

  void activate(bool active);
  void closePicker();

  void renderOverlay(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
    m_sheetPicker.render(renderer, theme);
  }

  glacier::Signal<> selectionChanging;

  void setGeometry(const glacier::Rect&) override;
  void handle(glacier::render::Renderer& renderer, const glacier::render::InputEvent& event, glacier::Vec2 cursor);
  bool handleScrollBar(const glacier::render::InputEvent& event);
  bool handleView(const glacier::render::InputEvent& event, glacier::Vec2 cursor);

  [[nodiscard]] int zoomPercent() const {
    return m_viewport.percent();
  }

  void clearHover();
  void filter(std::string_view text, bool header);
  void discard();
  void resizeSets(int limit);
  [[nodiscard]] std::optional<std::string> checkMaximum(int limit) const;

  ObjectPicker::CheckMaximum checkTilesetLimit;
  std::function<void()> cancelTilesetCheck;

  [[nodiscard]] RecordPanel* recordPanel() const {
    return m_column;
  }

  [[nodiscard]] const ProjectFiles::TilesetDocument& document() const {
    return m_controller.document();
  }

  [[nodiscard]] int selectedId() const {
    return hasSelection() ? selectedRecord().index : 0;
  }

  [[nodiscard]] bool loadedFrom(const std::filesystem::path& file) const {
    return m_controller.loadedFrom(file);
  }

  [[nodiscard]] bool loaded() const {
    return m_controller.loaded();
  }

  bool stage(rpgm::DatabaseSave& batch, std::string& error);

  bool handlePopup(const glacier::render::InputEvent& event) {
    return m_ready && m_kind->isPopupVisible() && m_kind->handlePopupEvent(event);
  }

  void hidePopup() {
    m_viewport.cancelDrag();
    if (m_ready) {
      m_kind->hidePopup();
    }
  }

  void pollPopups() {
    if (m_ready) {
      m_kind->pollPopupEvents();
    }
  }

  void renderPopups(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
    if (m_ready) {
      m_kind->renderPopup(renderer, theme);
    }
  }

  void selectMode(Mode mode);
  void selectSet(int index);
  void undo(bool redo = false);
  bool loadTilesets(const std::filesystem::path& file, const std::filesystem::path& directory, TilesetController::Input input);
  bool reload();

  const std::filesystem::path& directory() const {
    return m_directory;
  }

  [[nodiscard]] std::string_view name() const;

  [[nodiscard]] int setCount() const {
    return static_cast<int>(m_controller.document().records().size());
  }

  [[nodiscard]] std::uint16_t flag(int id) const {
    return hasSelection() ? m_controller.document().flag(static_cast<size_t>(m_selected), id) : 0;
  }

  [[nodiscard]] glacier::Rect grid() const {
    return m_viewport.grid();
  }

  void edit(int id, bool reverse, int direction);

protected:
  void paint(glacier::render::Renderer&, const glacier::Theme&) override;

private:
  [[nodiscard]] bool loadForms();

  [[nodiscard]] bool editingNote() const {
    return m_ready && hasSelection() && m_note->isFocused();
  }

  [[nodiscard]] const ProjectFiles::TilesetDocument::Record& selectedRecord() const {
    return document().records().at(static_cast<size_t>(m_selected));
  }

  void chooseSheet(int slot);
  void updateSheets(int slot = -1);
  void layoutRecord(glacier::Rect area);

  [[nodiscard]] bool hasSelection() const {
    return m_filter.slot() >= 0 && m_filter.slot() < setCount();
  }

  [[nodiscard]] std::string recordLabel(int index) const;
  void refreshRecords(int preferred, bool force);
  void showSelection();
  void refreshDocument();
  TilesetController m_controller;
  void retranslate();
  glacier::ScopedConnection m_translation;
  void selectPage(int page);
  void changeScroll(int rows);
  int tileAt(int x, int y) const;
  glacier::Rect m_grid{};
  float m_cell = 0;
  int m_selected = 0;
  int m_page = 0;
  TilesetViewport m_viewport;
  std::optional<glacier::Vec2> m_hover;
  Mode m_mode = Mode::Passage;
  glacier::Image m_atlas;
  TileMarkerGlow m_glow;
  std::array<glacier::Image, 9> m_sheets;

  struct PaletteRow {
    int sheet;
    int row;
  };

  std::vector<PaletteRow> m_rows;
  bool m_ready{};
  glacier::JsonLayout* m_recordForm{};
  glacier::Widget* m_fields{};
  glacier::Widget* m_palette{};
  glacier::Widget* m_options{};
  glacier::Widget* m_gridArea{};
  glacier::Widget* m_tabs{};
  glacier::LineEdit* m_name{};
  glacier::TextEdit* m_note{};
  glacier::ComboBox* m_kind{};
  RecordPanel* m_column{};
  glacier::TableView* m_records{};
  glacier::PushButton* m_maximum{};
  ImagePicker m_sheetPicker;
  int m_sheetSlot{-1};
  std::array<std::string, 5> m_sheetLabels;
  std::array<glacier::PushButton*, 9> m_slots{};
  std::array<glacier::Label*, 11> m_captions{};
  RecordFilter m_filter;
  bool m_updating = false;
  std::filesystem::path m_directory;
  std::array<glacier::PushButton*, 7> m_modes{};
  std::array<glacier::PushButton*, 5> m_pages{};
};
} // namespace editor
