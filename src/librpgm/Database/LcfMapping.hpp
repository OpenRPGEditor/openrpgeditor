#pragma once

#include <cstdint>
#include <functional>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>

namespace rpgm {
class LcfMapping {
public:
  using Json = nlohmann::ordered_json;

  struct Group {
    const char* key;
    const char* catalogue;
  };

  static constexpr Group VARIABLES{.key = "variable_mapping", .catalogue = "variables"};
  static constexpr Group SWITCHES{.key = "switch_mapping", .catalogue = "switches"};
  static constexpr Group COMMON_EVENTS{.key = "common_mapping", .catalogue = "commonEvents"};
  static constexpr Group ACTORS{.key = "actor_mapping", .catalogue = "actors"};
  static constexpr Group STATES{.key = "state_mapping", .catalogue = "states"};
  static constexpr Group IMAGES{.key = "image_mapping", .catalogue = nullptr};
  static constexpr Group SOUNDS{.key = "sound_mapping", .catalogue = nullptr};
  static constexpr Group CHARACTERS{.key = "characterName_mapping", .catalogue = nullptr};

  struct Entry {
    int sourceId{1};
    int targetId{};
    std::string sourceName;
    std::string targetName;
  };

  enum class Result : std::uint8_t {
    Applied,
    DuplicateId,
    InvalidName,
    Stale,
    Invalid,
  };

  [[nodiscard]] static Json blank();
  [[nodiscard]] static bool valid(const Json& document);

  static void visit(const Json& document, std::string_view key, const std::function<void(Entry)>& append);

  // Return only the changed group, keeping the source document intact for undo.
  [[nodiscard]] static Result edit(const Json& document, std::string_view key, const Entry* original, const Entry* replacement, Json& updated);

private:
  [[nodiscard]] static Result editIds(Json& entries, const Entry* original, const Entry* replacement);
  [[nodiscard]] static Result editFiles(Json& entries, const Entry* original, const Entry* replacement);
};
} // namespace rpgm
