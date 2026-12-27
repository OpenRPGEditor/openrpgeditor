#ifndef ORE_LCF_IMPORT_HPP
#define ORE_LCF_IMPORT_HPP

#include <cstdint>
#include <nlohmann/json.hpp> // IWYU pragma: keep
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

namespace editor {
class LcfImport {
public:
  using Json = nlohmann::ordered_json;

  enum class Mode : std::uint8_t {
    MapEvents,
    Event,
    Page,
    Commands,
    Common,
  };

  // IDs are persistent record IDs. The two page indices are zero-based.
  struct Request {
    Mode mode{Mode::MapEvents};
    bool mz{};
    int sourceMap{};
    int sourceId{};
    int sourcePage{};
    int targetMap{};
    int targetId{};
    int targetPage{};
  };

  // A single undoable field, either a map's events or a common event record.
  struct Change {
    int id{};
    Json before;
    Json after;
    std::vector<std::string> warnings;
    std::string error;

    explicit operator bool() const {
      return error.empty() && !after.is_null();
    }
  };

  // For common events, supply the selected converted record and the target
  // catalogue. Otherwise supply the converted event array and the target map.
  static Change prepare(const Request& request, const Json& source, const Json& target, const Json& mappings);
};
} // namespace editor

#endif
