#ifndef ORE_EDITOR_MAP_REFERENCE_SEARCH_SOURCE_HPP
#define ORE_EDITOR_MAP_REFERENCE_SEARCH_SOURCE_HPP

#include "Database/Globals.hpp"
#include "Database/SearchResult.hpp"
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>

namespace editor {
struct Project;
struct MapState;

// The editor owns the project, canvas and staged map callback for the lifetime
// of the dialog. Only immutable paths and managed inputs cross threads.
class ReferenceSearchSource {
public:
  using Json = nlohmann::ordered_json;
  using StagedMap = std::function<const Json*(int)>;
  // Return a borrowed edit view, or fill the supplied scratch value for an
  // editor backed by typed records. No borrowed pointers survive the call.
  using StagedDatabase = std::function<const Json*(std::string_view, Json&)>;

  enum class Progress : std::uint8_t {
    Working,
    Complete,
    Changed,
  };

  ReferenceSearchSource(const Project& project, const MapState& canvas, StagedMap staged, StagedDatabase database = {});
  ~ReferenceSearchSource();
  ReferenceSearchSource(const ReferenceSearchSource&) = delete;
  ReferenceSearchSource(ReferenceSearchSource&&) = delete;
  ReferenceSearchSource& operator=(const ReferenceSearchSource&) = delete;
  ReferenceSearchSource& operator=(ReferenceSearchSource&&) = delete;

  [[nodiscard]] int currentMap() const;
  [[nodiscard]] std::string mapName(int id) const;
  [[nodiscard]] int mapCount() const;
  void addNames(SearchType type, std::map<int, std::string>& names) const;
  [[nodiscard]] std::shared_ptr<ReferenceSearchData> begin(SearchType type);
  [[nodiscard]] Progress advance();
  [[nodiscard]] int completed() const;
  [[nodiscard]] int skipped() const;
  [[nodiscard]] bool missingCommonEvents() const;
  [[nodiscard]] bool isCurrent(const SearchResult& result) const;
  void cancel();
  void clear();

private:
  struct State;
  const Project& m_project;
  const MapState& m_canvas;
  StagedMap m_staged;
  StagedDatabase m_database;
  std::unique_ptr<State> m_state;
};
} // namespace editor

#endif
