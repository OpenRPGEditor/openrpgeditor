#ifndef ORE_TILE_PAINTER_HPP
#define ORE_TILE_PAINTER_HPP

#include "Database/TilePainter.hpp"
#include "Editor/Map/MapDocument.hpp"

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace editor {
// MV and MZ share four tile planes and one plane of quarter-tile shadows.
// The region document has its own tools and history.
class TilePainter {
public:
  enum class Mode : std::uint8_t {
    Automatic,
    Layer1,
    Layer2,
    Layer3,
    Layer4,
  };

  static constexpr std::uint16_t ERASE = 0xffff;

  explicit TilePainter(std::array<MapDocument, 5>& layers);
  void reset();
  void setMode(Mode mode);

  [[nodiscard]] Mode mode() const {
    return m_mode;
  }

  [[nodiscard]] std::optional<int> selectedLayer() const;
  void setWorld(bool world);
  void setBrush(int tile);

  [[nodiscard]] int brush() const {
    return m_brush;
  }

  // The displayed ID and the sampled planes are retained across layer changes.
  int sample(int index);

  // Live previews update the underlying documents. Exact painting (Shift)
  // retains the selected shape and never changes neighboring cells.
  bool begin(int index, MapDocument::Tool tool, bool exact = false);
  bool drag(int index);
  bool beginShadow(int quarterX, int quarterY, bool erase = false);
  bool dragShadow(int quarterX, int quarterY);

  using TileStack = std::array<int, ::TilePainter::skShadowLayer>;

  // A script reads raw brush placements before the stroke joins neighboring autotiles.
  void previewBrush(TileStack& tiles, int tile) const;

  struct Write {
    int index{};
    std::optional<int> layer;
    int value{};
    unsigned shadowMask{0xfU};
  };

  void bindRegions(MapDocument& regions);
  bool applyWrites(const std::vector<Write>& writes, const MapDocument::Stroke& regions, std::string label, bool exact, bool regionMode);
  [[nodiscard]] bool canRestoreRegion(bool forward) const;
  void restoreRegion(bool forward);
  bool stamp(const MapDocument::Stroke& cells, std::string label, bool exact = false);
  [[nodiscard]] bool editing() const;
  bool commit();
  bool cancel();

  [[nodiscard]] bool canUndo() const;
  [[nodiscard]] bool canRedo() const;
  [[nodiscard]] std::string_view undoText() const;
  [[nodiscard]] std::string_view redoText() const;
  bool undo();
  bool redo();
  [[nodiscard]] bool isModified() const;
  void checkpoint();

private:
  struct Change {
    int key;
    std::uint16_t before;
    std::uint16_t after;
  };

  struct Gesture {
    std::vector<Change> changes;
    std::string label;
    std::uint64_t link{};
  };

  using History = std::deque<Gesture>;
  [[nodiscard]] bool current() const;
  bool ready();
  void write(int layer, int index, int tile);
  void publish();
  void restorePreview();
  bool restore(History& from, History& to, bool forward);
  void paint(int index, int tile, bool erase, std::optional<int> layer = std::nullopt);
  [[nodiscard]] bool paired(const History& history, bool forward) const;
  void placeBrush(int tile, bool erase, bool sampled, const auto& read, const auto& set) const;
  void reshape();
  void fill(int first);
  void rectangle(int last);
  void line(int last);
  [[nodiscard]] bool validQuarter(int tileX, int tileY) const;

  std::reference_wrapper<std::array<MapDocument, 5>> m_layers;
  std::array<std::uint64_t, 5> m_revisions{};
  int m_width{}, m_height{}, m_count{};
  Mode m_mode{Mode::Automatic};
  bool m_world{};
  int m_brush{-1};
  bool m_sampled{};
  Mode m_sampleMode{};
  std::array<int, 4> m_sample{};

  MapDocument::Tool m_tool{};
  bool m_exact{}, m_shadow{};
  int m_anchor{-1}, m_last{-1};
  unsigned m_changed{};
  // Reusable lookup tables. A stroke stores only changed cells in history,
  // even if the pointer crosses the same tile or its neighbors many times.
  std::vector<int> m_slots;
  std::vector<std::uint8_t> m_marks;
  std::vector<int> m_updates;
  MapDocument* m_regions{};
  Gesture m_preview;
  History m_undo, m_redo;
};
} // namespace editor

#endif
