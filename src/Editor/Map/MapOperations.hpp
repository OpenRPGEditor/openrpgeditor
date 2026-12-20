#pragma once

#include <nlohmann/json.hpp>
#include <optional>
#include <string>

namespace editor {
class MapOperations {
public:
  using Json = nlohmann::ordered_json;

  struct Record {
    Json map;
    Json info;
  };

  [[nodiscard]] static Json create(int width = 17, int height = 13, int tilesetId = 1);
  [[nodiscard]] static Json info(int id, int parentId, int order, std::string name);
  [[nodiscard]] static bool valid(const Json& map);
  [[nodiscard]] static Json resize(const Json& map, int width, int height);
  [[nodiscard]] static Json edit(const Json& original, const Json& properties);
  [[nodiscard]] static Json shift(const Json& map, int dx, int dy);
  [[nodiscard]] static Json clipboard(const Json& map, const Json& info);
  [[nodiscard]] static std::optional<Record> pasted(const Json& payload);
};
} // namespace editor
