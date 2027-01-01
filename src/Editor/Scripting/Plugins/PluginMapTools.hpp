#pragma once

#include "Database/TilePainter.hpp"

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

class asIScriptContext;
class asIScriptEngine;
class asIScriptObject;

namespace ore::script {

class PluginMapTools {
public:
  using Cell = TilePainter::Cell;
  enum class Phase {
    Begin,
    Move,
    End,
    Cancel,
    Hover
  };

  struct Tool {
    std::string id;
    std::string name;
    std::string description;
    std::string icon;
    std::string undoText;
    bool needsSelection{true};
    bool usesQuarters{};
  };

  struct Stroke {
    int x{}, y{};
    int startX{}, startY{};
    int previousX{}, previousY{};
    int quarterX{}, quarterY{}, startQuarterX{}, startQuarterY{}, previousQuarterX{}, previousQuarterY{};
    int mapWidth{}, mapHeight{};
    AutotileUpdater::Read readTile;
    std::function<bool(int index, int layer, int value, unsigned mask)> writeTile;
    int selectionWidth{1}, selectionHeight{1};
    bool hasSelection{};
    bool regionMode{};
    std::optional<int> tileLayer;
    int region{};

    // The host commits edits only after the entire callback has succeeded.
    std::vector<Cell> preview;
    std::vector<Cell> paint;
    std::vector<Cell> erase;
    // One bit per accepted cell preserves the order of overlapping script calls.
    std::vector<bool> eraseOrder;

    template <typename Visitor>
    void visitEdits(const Visitor& visit) const {
      std::size_t painted = 0;
      std::size_t erased = 0;
      for (const bool removing : eraseOrder) {
        const auto& cell = removing ? erase.at(erased++) : paint.at(painted++);
        visit(cell, removing);
      }
    }

    int previewX{}, previewY{};
    int originX{}, originY{};
    bool paintPreview{};
    void clearResults();
  };

  PluginMapTools() = default;
  PluginMapTools(const PluginMapTools&) = delete;
  PluginMapTools& operator=(const PluginMapTools&) = delete;
  ~PluginMapTools();

  bool bind(asIScriptEngine* engine);
  void clear();
  [[nodiscard]] std::vector<std::string> ids() const;
  bool describe(asIScriptContext* context, std::string_view id, Tool& tool) const;
  bool invoke(asIScriptContext* context, std::string_view id, Phase phase, Stroke& stroke) const;

private:
  void addMapTool(const std::string& id, asIScriptObject* tool);
  asIScriptObject* find(std::string_view id) const;

  std::vector<std::pair<std::string, asIScriptObject*>> m_tools;
};

} // namespace ore::script
