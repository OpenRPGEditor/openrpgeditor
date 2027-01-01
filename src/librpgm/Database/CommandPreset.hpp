#pragma once

#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

class Templates;

namespace rpgm {
// Own the fields used after a template edit or a database reload.
struct CommandPreset {
  std::string name;
  std::string commands;
};

[[nodiscard]] std::vector<CommandPreset> commandPresets(const nlohmann::ordered_json& document);
[[nodiscard]] std::vector<CommandPreset> commandPresets(const Templates& templates);
} // namespace rpgm
