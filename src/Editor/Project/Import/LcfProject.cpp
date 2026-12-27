#include "Editor/Project/Import/LcfProject.hpp"

#include "Editor/Scripting/Import/Converter.hpp"
#include "glacier/core/Resource.hpp"
#include "glacier/core/Translation.hpp"

#include <filesystem>
#include <format>
#include <limits>
#include <map>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace editor {
namespace {
namespace fs = std::filesystem;
namespace script = ore::script;
using glacier::tr;
using glacier::trFormat;

// liblcf writes numeric IDs as XML attributes and other fields as text.
int recordId(const script::Json& record) {
  const auto id = record.find("id");
  return id != record.end() && id->is_number_integer() && *id > 0 && *id <= std::numeric_limits<int>::max() ? id->get<int>() : 0;
}

bool regularFile(const fs::path& path) {
  std::error_code error;
  return fs::is_regular_file(fs::symlink_status(path, error));
}

std::string filename(const fs::path& path) {
  const auto name = path.filename().u8string();
  std::string result;
  for (const auto letter : name) {
    if (letter > 127) {
      return {};
    }

    result += static_cast<char>(letter >= 'A' && letter <= 'Z' ? letter + 'a' - 'A' : letter);
  }

  return result;
}
} // namespace

bool LcfProject::fail(std::string reason) {
  m_error = std::move(reason);
  return false;
}

bool LcfProject::open(const fs::path& directory, bool is2003, std::string_view encoding) {
  LcfProject next;
  const bool loaded = next.load(directory, is2003, encoding);
  if (loaded) {
    *this = std::move(next);
    return true;
  }

  *this = {};
  return fail(std::move(next.m_error));
}

bool LcfProject::load(const fs::path& directory, bool is2003, std::string_view encoding) {
  if (encoding.size() > 63 || encoding.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.") != std::string_view::npos) {
    return fail(tr("Enter a character encoding such as Shift_JIS, or leave it blank for automatic detection."));
  }

  std::map<std::string, fs::path> files;
  std::error_code error;
  for (fs::directory_iterator entry(directory, error), end; entry != end && !error; entry.increment(error)) {
    const auto& path = entry->path();
    const auto name = filename(path);
    if (name != "rpg_rt.ldb" && name != "rpg_rt.lmt" && !(name.starts_with("map") && name.ends_with(".lmu"))) {
      continue;
    }

    if (regularFile(path) && !files.emplace(name, path).second) {
      return fail(trFormat("More than one file matches {}.", name));
    }
  }

  if (error || !files.contains("rpg_rt.ldb") || !files.contains("rpg_rt.lmt")) {
    return fail(tr("Choose a folder containing RPG_RT.ldb and RPG_RT.lmt."));
  }

  const auto hooks = glacier::Resource::read(":/assets/scripts/import/lcf.as");
  if (!hooks || hooks->empty()) {
    return fail(tr("The editor's LCF conversion script is missing."));
  }

  m_script.assign(hooks->begin(), hooks->end());
  m_is2003 = is2003;
  auto database = script::readLcf(files.at("rpg_rt.ldb"), encoding, is2003, &m_encoding);
  if (!database) {
    return fail(trFormat("Could not open RPG_RT.ldb. {}", database.error));
  }

  const auto tree = script::readLcf(files.at("rpg_rt.lmt"), m_encoding, is2003);
  const auto maps = tree.data.find("maps");
  if (!tree || maps == tree.data.end() || !maps->is_array()) {
    return fail(trFormat("Could not open RPG_RT.lmt. {}", tree.error));
  }

  for (const auto& item : *maps) {
    const int id = recordId(item);
    if (id == 0 || !item.contains("type") || item.at("type") != "1") {
      continue;
    }

    if (!m_maps.emplace(id, item.value("name", "")).second) {
      return fail(trFormat("Duplicate source map ID {}.", id));
    }

    if (const auto file = files.find(std::format("map{:04}.lmu", id)); file != files.end()) {
      m_files.emplace(id, file->second);
    }
  }

  const auto records = database.data.find("commonevents");
  if (records != database.data.end() && records->is_array()) {
    for (auto& item : *records) {
      const int id = recordId(item);
      if (id == 0 || !m_names.emplace(id, item.value("name", "")).second) {
        return fail(tr("Invalid or duplicate common event ID."));
      }

      m_records.emplace(id, std::move(item));
    }
  }

  if (m_maps.empty() && m_names.empty()) {
    return fail(tr("This project has no maps or common events."));
  }

  return true;
}

bool LcfProject::selectMap(int id) {
  m_events = {};
  m_error.clear();
  const auto file = m_files.find(id);
  if (file == m_files.end() || !regularFile(file->second)) {
    return fail(trFormat("Source map {} is missing.", id));
  }

  const auto converted = script::convert(file->second, m_script, m_encoding, m_is2003);
  const auto events = converted.data.find("events");
  if (!converted || events == converted.data.end() || !events->is_array()) {
    return fail(trFormat("Could not convert map {}. {}", id, converted.error));
  }

  m_events = *events;
  return true;
}

bool LcfProject::selectCommon(int id) {
  m_common = {};
  m_error.clear();
  const auto record = m_records.find(id);
  if (record == m_records.end()) {
    return fail(trFormat("Common event {} is missing.", id));
  }

  // Run each selection in a fresh session. Message options and portraits
  // from the previous event must never carry over to this event.
  const auto converted = script::convertLcf(record->second, m_script, m_is2003);
  const auto commands = converted.data.find("event_commands");
  if (!converted || commands == converted.data.end() || !commands->is_array()) {
    return fail(trFormat("Could not convert common event {}. {}", id, converted.error));
  }

  m_common = converted.data;
  return true;
}
} // namespace editor
