#ifndef ORE_EDITOR_MAP_TILESET_USAGE_HPP
#define ORE_EDITOR_MAP_TILESET_USAGE_HPP

#include <functional>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace editor {
class MapTreeDocument;
struct Project;
struct MapState;

// Check a destructive catalogue change against both the saved project and
// unsaved map and database edits. Only immutable inputs cross to the worker.
class TilesetUsage {
public:
  using Records = std::function<const nlohmann::ordered_json*(std::string_view, nlohmann::ordered_json&)>;
  TilesetUsage(const Project& project, const MapState& canvas, MapTreeDocument& tree, Records records = {});
  ~TilesetUsage();
  TilesetUsage(const TilesetUsage&) = delete;
  TilesetUsage(TilesetUsage&&) = delete;
  TilesetUsage& operator=(const TilesetUsage&) = delete;
  TilesetUsage& operator=(TilesetUsage&&) = delete;

  // nullopt means the caller should poll again. An empty message permits
  // the change. Every completed check rereads current editor references.
  [[nodiscard]] std::optional<std::string> check(int maximum);
  void cancel();

private:
  struct State;
  std::unique_ptr<State> m_state;
};
} // namespace editor

#endif
