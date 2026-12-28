#include "Database/LcfMapping.hpp"
#include "Database/JsonInteger.hpp"
#include <algorithm>
#include <array>
#include <functional>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <string_view>
#include <utility>

namespace rpgm {
namespace {
constexpr std::array GROUPS{
    LcfMapping::VARIABLES, LcfMapping::SWITCHES, LcfMapping::COMMON_EVENTS, LcfMapping::ACTORS, LcfMapping::STATES, LcfMapping::IMAGES, LcfMapping::SOUNDS, LcfMapping::CHARACTERS,
};

const LcfMapping::Group* findGroup(std::string_view key) {
  for (const auto& group : GROUPS) {
    if (group.key == key) {
      return &group;
    }
  }

  return nullptr;
}

bool validPair(const LcfMapping::Json& pair) {
  return pair.is_array() && pair.size() == 2 && std::ranges::all_of(pair, [](const auto& id) {
           return fitsInt(id) && id >= 0;
         });
}

bool validGroup(const LcfMapping::Json& entries, LcfMapping::Group group) {
  if (group.catalogue == nullptr) {
    return entries.is_object() && std::ranges::all_of(entries, [](const auto& name) {
             return name.is_string();
           });
  }

  if (!entries.is_array()) {
    return false;
  }

  std::set<int> sources;
  for (const auto& pair : entries) {
    if (!validPair(pair) || !sources.insert(pair.at(0).get<int>()).second) {
      return false;
    }
  }

  return true;
}
} // namespace

LcfMapping::Json LcfMapping::blank() {
  auto document = Json::object();
  for (const auto& group : GROUPS) {
    document.emplace(group.key, group.catalogue == nullptr ? Json::object() : Json::array());
  }

  return document;
}

bool LcfMapping::valid(const Json& document) {
  if (!document.is_object()) {
    return false;
  }

  return std::ranges::all_of(GROUPS, [&document](const Group& group) {
    const auto entries = document.find(group.key);
    return entries == document.end() || validGroup(*entries, group);
  });
}

void LcfMapping::visit(const Json& document, std::string_view key, const std::function<void(Entry)>& append) {
  const auto* group = findGroup(key);
  const auto entries = document.find(key);
  if (group == nullptr || entries == document.end() || !append) {
    return;
  }

  if (group->catalogue == nullptr) {
    if (!entries->is_object()) {
      return;
    }

    for (const auto& [name, target] : entries->items()) {
      if (target.is_string()) {
        append(Entry{.sourceName = name, .targetName = target.get<std::string>()});
      }
    }

    return;
  }

  if (entries->is_array()) {
    for (const auto& pair : *entries) {
      if (validPair(pair)) {
        append(Entry{.sourceId = pair.at(0).get<int>(), .targetId = pair.at(1).get<int>(), .sourceName = {}, .targetName = {}});
      }
    }
  }
}

LcfMapping::Result LcfMapping::edit(const Json& document, std::string_view key, const Entry* original, const Entry* replacement, Json& updated) {
  const auto* group = findGroup(key);
  if (!document.is_object() || group == nullptr || (original == nullptr && replacement == nullptr)) {
    return Result::Invalid;
  }

  const bool files = group->catalogue == nullptr;
  if (!files && replacement != nullptr && (replacement->sourceId < 0 || replacement->targetId < 0)) {
    return Result::Invalid;
  }

  const auto current = document.find(key);
  if (current != document.end() && (files ? !current->is_object() : !current->is_array())) {
    return Result::Invalid;
  }

  Json entries;
  if (current == document.end()) {
    entries = files ? Json::object() : Json::array();
  } else {
    entries = *current;
  }

  const auto result = files ? editFiles(entries, original, replacement) : editIds(entries, original, replacement);
  if (result == Result::Applied) {
    updated = std::move(entries);
  }

  return result;
}

LcfMapping::Result LcfMapping::editIds(Json& entries, const Entry* original, const Entry* replacement) {
  // An import can reorder the rows while the editor still displays the old order.
  auto found = entries.end();
  for (auto row = entries.begin(); row != entries.end(); ++row) {
    if (!validPair(*row)) {
      return Result::Invalid;
    }

    if (original != nullptr && row->at(0) == original->sourceId) {
      found = row;
    } else if (replacement != nullptr && row->at(0) == replacement->sourceId) {
      return Result::DuplicateId;
    }
  }

  if (original != nullptr && (found == entries.end() || found->at(1) != original->targetId)) {
    return Result::Stale;
  }

  if (replacement == nullptr) {
    entries.erase(found);
  } else {
    auto pair = Json::array({replacement->sourceId, replacement->targetId});
    if (found == entries.end()) {
      entries.push_back(std::move(pair));
    } else {
      *found = std::move(pair);
    }
  }

  return Result::Applied;
}

LcfMapping::Result LcfMapping::editFiles(Json& entries, const Entry* original, const Entry* replacement) {
  if (original != nullptr) {
    const auto found = entries.find(original->sourceName);
    if (found == entries.end() || *found != original->targetName) {
      return Result::Stale;
    }

    if (replacement != nullptr && original->sourceName == replacement->sourceName) {
      *found = replacement->targetName;
      return Result::Applied;
    }

    entries.erase(found);
  }

  if (replacement != nullptr) {
    if (replacement->sourceName.empty() || entries.contains(replacement->sourceName)) {
      return Result::InvalidName;
    }

    entries.emplace(replacement->sourceName, replacement->targetName);
  }

  return Result::Applied;
}
} // namespace rpgm
