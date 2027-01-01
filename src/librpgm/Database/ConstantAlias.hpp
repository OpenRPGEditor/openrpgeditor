#pragma once

#include "Database/GameConstants.hpp"
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string_view>

namespace rpgm {
[[nodiscard]] GameConstants::EditResult checkAlias(const nlohmann::ordered_json& group, int id, std::optional<std::string_view> original, std::string_view replacement);
} // namespace rpgm
