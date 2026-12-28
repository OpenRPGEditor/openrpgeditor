#ifndef ORE_MAP_MAP_SPLIT_HPP
#define ORE_MAP_MAP_SPLIT_HPP

#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

namespace editor {
class MapSplit {
public:
  using Json = nlohmann::ordered_json;

  struct Rect {
    int x{}, y{}, width{}, height{};

    bool operator==(const Rect&) const = default;
  };

  // Half-open tile bounds. Gaps remain on the original map. Output order
  // follows pieces, including when the user draws rectangles out of order.
  [[nodiscard]] static bool compose(const Json& source, int sourceId, const std::vector<Rect>& pieces, const std::vector<int>& ids, std::vector<Json>& maps, std::string& error,
                                    std::vector<std::string>& warnings);
};
} // namespace editor

#endif
