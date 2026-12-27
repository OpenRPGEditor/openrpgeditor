#include "Editor/Database/LocaleCatalog.hpp"
#include "Database/Database.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/MapInfos.hpp"
#include "Editor/Database/ExtensionFiles.hpp"
#include "glacier/core/Translation.hpp"
#include <charconv>
#include <cstddef>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace editor {
namespace {
namespace fs = std::filesystem;
using Json = rpgm::DatabaseDocuments::Json;

std::string label(const Json& object, std::string_view key) {
  const auto it = object.find(key);
  return it != object.end() && it->is_string() ? it->get<std::string>() : std::string{};
}

const Database* activeDatabase(const fs::path& project) {
  const auto* database = Database::instance();
  if (database == nullptr || database->basePath.lexically_normal() != project) {
    return nullptr;
  }

  return database;
}
} // namespace

bool LocaleCatalog::open(const fs::path& project) {
  if (m_generation.current() && project == m_project && !m_languages.empty()) {
    return false;
  }

  m_generation = {};
  m_project = project;
  m_languages.clear();
  m_files.clear();
  const auto input = rpgm::DatabaseDocuments::read(m_project / "locales" / extensionFiles::LOCALES);
  static const Json noCatalog;
  const auto& catalog = input ? input->value() : noCatalog;
  const auto languages = catalog.find("locales");
  std::map<std::string, std::string> labels;
  const auto valid = [](std::string_view code) {
    return !code.empty() && code.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == std::string_view::npos;
  };

  if (languages != catalog.end() && languages->is_object()) {
    for (const auto& [code, data] : languages->items()) {
      if (valid(code)) {
        labels[code] = label(data, "description");
      }
    }
  }

  std::error_code ec;
  for (fs::directory_iterator it(m_project / "locales", ec); !ec && it != fs::directory_iterator{}; it.increment(ec)) {
    const auto code = it->path().filename().string();
    if (valid(code) && fs::is_directory(it->symlink_status(ec))) {
      labels.try_emplace(code);
    }
  }

  if (labels.empty()) {
    labels.emplace("en", glacier::tr("English"));
  }

  auto preferred = label(catalog, "defaultLocale");
  if (!labels.contains(preferred)) {
    preferred = labels.contains("en") ? "en" : labels.begin()->first;
  }

  m_languages.push_back({.code = preferred, .description = labels.at(preferred)});
  for (const auto& [code, name] : labels) {
    if (code != preferred) {
      m_languages.push_back({.code = code, .description = name});
    }
  }

  for (const auto& language : m_languages) {
    ec.clear();
    if (!fs::is_directory(fs::symlink_status(m_project / "locales" / language.code, ec))) {
      continue;
    }

    for (fs::directory_iterator it(m_project / "locales" / language.code, ec); !ec && it != fs::directory_iterator{}; it.increment(ec)) {
      if (!fs::is_regular_file(it->symlink_status(ec))) {
        continue;
      }

      const auto file = it->path().filename().string();
      if (file.size() < 12 || (file.size() > 12 && file.at(3) == '0') || !file.starts_with("Map") || !file.ends_with(".json")) {
        continue;
      }

      int id{};
      const auto [end, error] = std::from_chars(file.data() + 3, file.data() + file.size() - 5, id);
      if (error == std::errc{} && end == file.data() + file.size() - 5 && id > 0) {
        m_files.try_emplace(id);
      }
    }
  }

  // A detached form can be opened without an active project database.
  if (activeDatabase(project) == nullptr) {
    const auto mapNames = rpgm::databaseInput(m_project / rpgm::files::projectRelative(rpgm::files::MAP_INFOS));
    static const Json empty;
    const auto& info = mapNames ? mapNames->value() : empty;
    if (info.is_array()) {
      for (std::size_t i = 1; i < info.size() && std::in_range<int>(i); ++i) {
        if (info.at(i).is_object()) {
          m_files[static_cast<int>(i)] = label(info.at(i), "name");
        }
      }
    }
  }

  return true;
}

std::map<int, std::string> LocaleCatalog::maps() const {
  auto maps = m_files;
  if (const auto* database = activeDatabase(m_project); database != nullptr && database->mapInfos) {
    for (const auto& entry : database->mapInfos->mapInfos()) {
      if (entry && entry->id() > 0) {
        maps.insert_or_assign(entry->id(), entry->name());
      }
    }
  }

  if (maps.empty()) {
    maps.emplace(1, "");
  }

  return maps;
}
} // namespace editor
