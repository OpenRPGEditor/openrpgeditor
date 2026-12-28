#include "Database/ProjectExtensions.hpp"
#include "Database/ConstantAlias.hpp"
#include "Database/GameConstants.hpp"
#include "Database/JsonInteger.hpp"
#include "Database/Template.hpp"
#include <algorithm>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <set>
#include <string>
#include <string_view>

namespace {
using Json = nlohmann::ordered_json;

bool validAlias(std::string_view alias) {
  return !alias.empty() && alias.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_$") == std::string_view::npos;
}

bool validPair(const Json& pair) {
  return pair.is_array() && pair.size() == 2 && rpgm::fitsInt(pair.at(0)) && pair.at(1).is_string();
}

// Keep incomplete drafts readable so users can repair them before export.
bool checkConstants(const Json& object, bool exporting) {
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

    if (!exporting) {
      if (!std::ranges::all_of(value, validPair)) {
        return false;
      }

      continue;
    }

    std::set<int> ids;
    std::set<std::string_view> aliases;
    for (const auto& pair : value) {
      if (!validPair(pair)) {
        return false;
      }

      const auto id = pair.at(0).get<int>();
      const auto& alias = pair.at(1).get_ref<const std::string&>();
      if (id < 1 || !validAlias(alias) || !ids.insert(id).second || !aliases.insert(alias).second) {
        return false;
      }
    }
  }

  return true;
}

} // namespace

bool GameConstants::validExports(const Json& document) {
  return checkConstants(document, true);
}

namespace {
GameConstants::EditResult inspectAlias(const Json& group, int id, std::optional<std::string_view> original, std::optional<std::string_view> replacement, Json::const_iterator& selected) {
  using EditResult = GameConstants::EditResult;
  if (!group.is_array() || (!original && !replacement)) {
    return EditResult::Failed;
  }

  bool duplicate = false;
  for (auto row = group.begin(); row != group.end(); ++row) {
    if (!validPair(*row)) {
      return EditResult::Failed;
    }

    const bool sameId = row->at(0) == id;
    const auto& alias = row->at(1).get_ref<const std::string&>();
    if (selected == group.end() && original && sameId && alias == *original) {
      selected = row;
    } else if (sameId || (replacement && alias == *replacement)) {
      duplicate = true;
    }
  }

  if (original && selected == group.end()) {
    return EditResult::Stale;
  }

  if (!replacement) {
    return EditResult::Applied;
  }

  if (!validAlias(*replacement)) {
    return EditResult::Invalid;
  }

  if (duplicate) {
    return EditResult::Duplicate;
  }

  return EditResult::Applied;
}
} // namespace

GameConstants::EditResult rpgm::checkAlias(const Json& group, int id, std::optional<std::string_view> original, std::string_view replacement) {
  auto selected = group.cend();
  return inspectAlias(group, id, original, replacement, selected);
}

GameConstants::EditResult GameConstants::editAlias(Json& group, int id, std::optional<std::string_view> original, std::optional<std::string_view> replacement) {
  auto selected = group.cend();
  const auto result = inspectAlias(group, id, original, replacement, selected);
  if (result != EditResult::Applied) {
    return result;
  }

  if (!replacement) {
    group.erase(selected);
  } else if (original) {
    group.at(static_cast<Json::size_type>(selected - group.cbegin())).at(1) = std::string(*replacement);
  } else {
    group.push_back(Json::array({id, std::string(*replacement)}));
  }

  return EditResult::Applied;
}

namespace rpgm {
bool validConstants(const Json& object) {
  return checkConstants(object, false);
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
