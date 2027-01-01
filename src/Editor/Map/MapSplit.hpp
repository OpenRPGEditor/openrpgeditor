#pragma once

#include "Database/MapSplit.hpp"
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

namespace editor {
class MapSplit {
public:
  using Json = nlohmann::ordered_json;

  using Rect = rpgm::MapSplit::Rect;

  // Half-open tile bounds. Gaps remain on the original map. Output order
  // follows pieces, including when the user draws rectangles out of order.
  [[nodiscard]] static bool compose(const Json& source, int sourceId, const std::vector<Rect>& pieces, const std::vector<int>& ids, std::vector<Json>& maps, std::string& error,
                                    std::vector<std::string>& warnings, int eventLimit = 0, std::shared_ptr<const rpgm::MapSplitLinks>* origin = nullptr);
};
} // namespace editor
