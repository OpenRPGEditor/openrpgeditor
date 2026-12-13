#pragma once
#include "Database/Tilesets.hpp"
#include "Editor/Database/DBCommonEventsTab.hpp"
#include "Editor/Widgets/ImagePicker.hpp"
#include "Editor/Database/RecordListBox.hpp"
#include "Editor/Database/IDBEditorTab.hpp"
#include "Editor/Graphics/TileMarker.hpp"
#include "Editor/Map/Tilemap/TilePalette.hpp"

#include <array>
#include <string>

#include "orei18n.hpp"

class DBTilesetsTab final : public IDBCoreEditorTab<DBTilesetsTab> {
public:
  void draw() override;
  [[nodiscard]] bool hasPropertiesPanel() const override { return true; }

  std::string objectName(const int index) const override { return m_tilesets->tileset(index)->name(); }
  int getCount() const override { return m_tilesets->count(); }

  [[nodiscard]] std::string tabName() const override { return tr("Tilesets"); }
  [[nodiscard]] std::optional<UndoRecord> undoRecord() const override;

  bool isExperimental() const override { return true; }

  bool isReady() const override { return !!Database::instance()->tilesets; }
  bool isInitialized() const override { return m_tilesets; }

  void initialize() override {
    if (!isReady()) {
      return;
    }

    m_tilesets = &Database::instance()->tilesets.value();
    m_selectedTileset = m_tilesets->tileset(1);
    m_tileMarker.emplace(TileFlags::None, 1, 256, 320);
  }

private:
  void drawGeneralSettings();
  void drawImages();
  void drawViewer();
  void drawFlags();
  [[nodiscard]] int paletteTileId(int x, int y) const;
  [[nodiscard]] static int flagTileId(int tileId);
  void applyFlag(int tileId, bool reverse, TileFlags direction);
  void drawFlagMarker(ImDrawList* drawList, const ImVec2& cellMin, float cellSize, int tileId, bool hovered);
  void toggleTileState(int tileIndex, bool reverse, TileFlags subTileFlag = TileFlags::None);

  Tilesets* m_tilesets{};
  Tileset* m_selectedTileset{};
  RecordListBox m_tilesetList{trNOOP("Tilesets"), "##orpg_tilesets_list"};
  int m_selectedTileTab{0};
  int m_pickerSelection{};
  int m_flagSelection{0};

  std::optional<ImagePicker> m_imagePicker;
  std::optional<TileMarker> m_tileMarker;
  TilePalette m_palette;
  std::array<std::string, 9> m_paletteNames;
  Tileset::Mode m_paletteMode{};

  static constexpr ImVec4 kDefaultTint{1.0f, 1.0f, 1.0f, 0.70f};
  static constexpr ImVec4 kHoveredTint{1.0f, 1.0f, 1.0f, 1.0f};
};
