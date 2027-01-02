#include "Database/Locales.hpp"
#include "Database/JsonFormat.hpp"
#include "Database/ProjectExtensions.hpp"
#include "Utils/AtomicFile.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

void to_json(nlohmann::ordered_json& j, const std::pair<std::string, std::string>& templ) {
  j = {
      {{templ.first, templ.second}},
  };
}

void from_json(const nlohmann::ordered_json& j, std::unordered_map<std::string, std::string>& templ) {
  for (const auto& element : j) {
    // Each element is a JSON object with one key-value pair
    for (auto& el : element.items()) {
      // templ.insert(std::make_pair(el.key(), el.value()));
      //  templ.emplace_back(el.key(), el.value().dump());
    }
  }
}

bool rpgm::validLocale(const nlohmann::ordered_json& document) {
  return document.is_object() && std::ranges::all_of(document, [](const nlohmann::ordered_json& value) {
           return value.is_string();
         });
}

std::vector<std::pair<std::string, std::string>> Locales::load(const std::filesystem::path& path) {
  std::ifstream file(path);
  if (!file) {
    return {};
  }

  auto data = nlohmann::ordered_json::parse(file, nullptr, false);
  if (!rpgm::validLocale(data)) {
    return {};
  }

  std::vector<std::pair<std::string, std::string>> entries;
  entries.reserve(data.size());
  for (const auto& [key, value] : data.items()) {
    entries.emplace_back(key, std::move(value.get_ref<std::string&>()));
  }

  return entries;
}

void Locales::loadMap(const std::filesystem::path& path) {
  m_currentPath = path;
  locales = load(path);
}

bool Locales::serialize(const std::filesystem::path& path) const {
  auto data = nlohmann::ordered_json::object();
  for (const auto& [key, text] : locales) {
    data[key] = text;
  }

  return rpgm::writeFileAtomic(path, data.dump(rpgm::jsonIndent(path), ' ', false, nlohmann::ordered_json::error_handler_t::replace));
}

void Locales::saveCurrentLocale() {
  serialize(m_currentPath);
}