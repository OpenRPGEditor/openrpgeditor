#pragma once

#include <nlohmann/json_fwd.hpp>
#include <span>

namespace rpgm {
// Edit the original records so unrecognized steps and plugin fields survive.
class MovementSequence {
  using Json = nlohmann::ordered_json;

public:
  explicit MovementSequence(Json& list)
  : m_list(&list) {}

  void ensureEnd();
  [[nodiscard]] static Json path(std::span<const int> moves);
  [[nodiscard]] static bool canInsert(const Json& steps, int maxSwitch);
  [[nodiscard]] bool insert(int before, const Json& steps, int maxSwitch);

  // The half-open selection excludes the final stop record.
  [[nodiscard]] Json copy(int first, int past) const;
  [[nodiscard]] bool erase(int first, int past);
  [[nodiscard]] bool move(int first, int past, int offset);

private:
  [[nodiscard]] bool hasEnd() const;
  [[nodiscard]] bool contains(int first, int past) const;
  Json* m_list;
};
} // namespace rpgm
