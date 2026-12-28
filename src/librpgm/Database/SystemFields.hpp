#pragma once

#include "Database/DatabaseField.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace rpgm {
[[nodiscard]] nlohmann::ordered_json defaultTerms(bool mz);

// Type IDs are one-based. Slot zero is reserved by the engine.
class SystemTypeList {
  using Json = nlohmann::ordered_json;

public:
  static constexpr std::array KEYS{"elements", "skillTypes", "weaponTypes", "armorTypes", "equipTypes"};

  SystemTypeList(const Json& system, std::string_view key)
  : m_minimum(key == "equipTypes" ? 1 : 0) {
    if (!system.is_object() || !std::ranges::contains(KEYS, key)) {
      return;
    }

    // Blank projects omit these arrays. Only an explicit resize should create one.
    static const Json::array_t empty;
    const auto list = system.find(key);
    m_entries = list == system.end() ? &empty : list->get_ptr<const Json::array_t*>();
  }

  SystemTypeList(Json&&, std::string_view) = delete;

  [[nodiscard]] bool available() const {
    return m_entries != nullptr;
  }

  [[nodiscard]] int minimum() const {
    return m_minimum;
  }

  [[nodiscard]] std::size_t maximum() const {
    return available() && !m_entries->empty() ? m_entries->size() - 1 : 0;
  }

  [[nodiscard]] const std::string* name(std::size_t id) const {
    if (id == 0 || id > maximum()) {
      return nullptr;
    }

    return m_entries->at(id).get_ptr<const std::string*>();
  }

  [[nodiscard]] bool removesData(std::size_t limit) const {
    if (limit >= maximum()) {
      return false;
    }

    return std::ranges::any_of(std::span{*m_entries}.subspan(limit + 1), [](const Json& entry) {
      return !entry.is_null() && (!entry.is_string() || !entry.get_ref<const std::string&>().empty());
    });
  }

  [[nodiscard]] std::optional<Json> resized(int limit) const {
    if (!available() || limit < minimum()) {
      return std::nullopt;
    }

    auto entries = *m_entries;
    entries.resize(static_cast<std::size_t>(limit) + 1, "");
    return Json(std::move(entries));
  }

private:
  const Json::array_t* m_entries{};
  int m_minimum;
};

// A blank System record omits empty strings. Missing term slots are unavailable.
[[nodiscard]] inline std::optional<std::string> systemText(const nlohmann::ordered_json& system, std::string_view path) {
  if (!system.is_object()) {
    return std::nullopt;
  }

  const bool general = path == "/gameTitle" || path == "/currencyUnit";
  if (!general && !path.starts_with("/terms/basic/") && !path.starts_with("/terms/params/") && !path.starts_with("/terms/commands/")) {
    return std::nullopt;
  }

  const auto* value = databaseField(system, path);
  if (value == nullptr && general) {
    return std::string{};
  }

  if (value == nullptr || !value->is_string()) {
    return std::nullopt;
  }

  return value->get<std::string>();
}

[[nodiscard]] inline const nlohmann::ordered_json& defaultSystemOptions(bool mz) {
  using Json = nlohmann::ordered_json;
  static const Json mv{
      {"optDisplayTp", true},
      {"optDrawTitle", true},
      {"optExtraExp", false},
      {"optFloorDeath", false},
      {"optFollowers", true},
      {"optSideView", false},
      {"optSlipDeath", false},
      {"optTransparent", false},
      // Item, Skill, Equip, Status, Formation, Save.
      {"menuCommands", Json::array({true, true, true, true, true, true})},
  };
  static const Json extended = [] {
    auto options = mv;
    options.emplace("optAutosave", true);
    options.emplace("optKeyItemsNumber", false);
    options.emplace("optSplashScreen", false);
    options.emplace("optMessageSkip", false);
    // Item, Weapon, Armor, Key Item.
    options.emplace("itemCategories", Json::array({true, true, true, true}));
    return options;
  }();

  return mz ? extended : mv;
}

[[nodiscard]] inline std::optional<bool> systemFlag(const nlohmann::ordered_json& system, std::string_view path) {
  const auto* value = databaseField(system, path);
  if (value == nullptr || !value->is_boolean()) {
    return std::nullopt;
  }

  return value->get<bool>();
}

struct SystemOption {
  bool enabled;
  std::string path;
  nlohmann::ordered_json toggled;
};

[[nodiscard]] inline std::optional<SystemOption> systemOption(const nlohmann::ordered_json& system, std::string_view path, bool mz) {
  const auto& defaults = defaultSystemOptions(mz);
  const auto initial = systemFlag(defaults, path);
  if (!initial || !system.is_object()) {
    return std::nullopt;
  }

  const auto separator = path.find('/', 1);
  const auto key = path.substr(1, separator - 1);
  const auto stored = system.find(key);
  if (stored != system.end()) {
    if (stored->is_array() != (separator != std::string_view::npos)) {
      return std::nullopt;
    }

    const auto flag = systemFlag(system, path);
    if (!flag) {
      return std::nullopt;
    }

    return SystemOption{.enabled = *flag, .path = std::string(path), .toggled = !*flag};
  }

  // Omitted scalar options are falsy in both engines, even when a new project starts with them on.
  if (separator == std::string_view::npos) {
    return SystemOption{.enabled = false, .path = std::string(path), .toggled = true};
  }

  // Create an absent list in one edit so undo restores the original omission.
  auto group = defaults.at(key);
  const auto slot = fieldIndex(path.substr(separator + 1), group.size());
  if (!slot) {
    return std::nullopt;
  }

  group.at(*slot) = !*initial;
  return SystemOption{.enabled = *initial, .path = std::string(path.substr(0, separator)), .toggled = std::move(group)};
}
} // namespace rpgm
