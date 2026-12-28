#include "Database/ProjectExtensions.hpp"
#include "Database/GameConstants.hpp"
#include "Database/Template.hpp"
#include <algorithm>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <utility>

namespace rpgm {
namespace {
using Json = nlohmann::ordered_json;

bool fitsInt(const Json& value) {
  if (value.is_number_unsigned()) {
    return std::in_range<int>(value.get<Json::number_unsigned_t>());
  }

  return value.is_number_integer() && std::in_range<int>(value.get<Json::number_integer_t>());
}
} // namespace

bool validConstants(const Json& object) {
  if (!object.is_object()) {
    return false;
  }

  static const Json known = GameConstants{};
  for (const auto& [key, value] : object.items()) {
    if (!known.contains(key)) {
      continue;
    }

    if (key == "generateJS") {
      if (!value.is_boolean()) {
        return false;
      }

      continue;
    }

    if (!value.is_array()) {
      return false;
    }

    for (const auto& pair : value) {
      if (!pair.is_array() || pair.size() != 2 || !fitsInt(pair.at(0)) || !pair.at(1).is_string()) {
        return false;
      }
    }
  }

  return true;
}

bool validTemplate(const Json& entry) {
  if (!entry.is_object()) {
    return false;
  }

  for (const auto* key : {"name", "note", "commands"}) {
    const auto field = entry.find(key);
    if (field != entry.end() && !field->is_string()) {
      return false;
    }
  }

  const auto id = entry.find("id");
  if (id != entry.end() && !fitsInt(*id)) {
    return false;
  }

  const auto type = entry.find("type");
  if (type != entry.end() && (!fitsInt(*type) || !magic_enum::enum_contains<Template::TemplateType>(type->get<int>()))) {
    return false;
  }

  const auto parameters = entry.find("parameters");
  return parameters == entry.end() || (parameters->is_array() && std::ranges::all_of(*parameters, fitsInt));
}

bool validTopic(const Json& topic) {
  const auto names = topic.find("names");
  const auto texts = topic.find("texts");
  if (names == topic.end() || texts == topic.end() || !names->is_array() || !texts->is_array() || names->size() != texts->size()) {
    return false;
  }

  const auto isString = [](const Json& value) {
    return value.is_string();
  };

  return std::ranges::all_of(*names, isString) && std::ranges::all_of(*texts, isString);
}
} // namespace rpgm
