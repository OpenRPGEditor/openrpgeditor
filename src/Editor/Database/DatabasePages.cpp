#include "Editor/Database/DatabasePages.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/ProjectExtensions.hpp"
#include "Editor/Database/GameConstantExports.hpp"
#include "Editor/Database/ImportMappings.hpp"
#include "glacier/core/Translation.hpp"
#include "Utils/AtomicFile.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <climits>
#include <cmath>
#include <deque>
#include <format>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <utility>

namespace editor {
namespace {
namespace fs = std::filesystem;
using Json = DatabasePages::Json;
using glacier::tr;
using glacier::trFormat;
enum class Schema {
  Records,
  System,
  Constants,
  Templates,
  Mappings,
  Documentation,
  Locale
};

constexpr std::array files{"", "Classes.json", "Skills.json", "", "Weapons.json", "Armors.json", "Enemies.json", "Troops.json", "States.json", "Animations.json", "", "CommonEvents.json"};

Json emptyPage(Schema schema) {
  auto value = Json::object();
  switch (schema) {
  case Schema::Constants:
    for (const auto& group : constants::groups) {
      value[group.key] = Json::array();
    }

    value["generateJS"] = false;
    break;
  case Schema::Mappings:
    for (const auto& group : imports::groups) {
      value[group.key] = group.catalogue ? Json::array() : Json::object();
    }

    break;
  case Schema::Templates:
    value["templates"] = Json::array();
    break;
  case Schema::Documentation:
    value["docs"] = Json::array({{{"names", Json::array()}, {"texts", Json::array()}}});
    break;
  default:
    break;
  }

  return value;
}

bool stringList(const Json& value) {
  return value.is_array() && std::ranges::all_of(value, [](const Json& field) {
           return field.is_string();
         });
}

bool validRecord(const Json& record, size_t index) {
  if (record.is_null()) {
    return true;
  }

  if (index == 0 || !record.is_object()) {
    return false;
  }

  if (record.contains("id") && (!record["id"].is_number_integer() || record["id"] != index)) {
    return false;
  }

  for (auto* key : {"name", "note", "description"}) {
    if (record.contains(key) && !record[key].is_string()) {
      return false;
    }
  }

  return true;
}

bool valid(const Json& value, Schema schema) {
  if (schema == Schema::Records) {
    if (!value.is_array() || value.empty()) {
      return false;
    }

    for (size_t index = 0; index < value.size(); ++index) {
      if (!validRecord(value[index], index)) {
        return false;
      }
    }

    return true;
  }

  if (!value.is_object()) {
    return false;
  }

  switch (schema) {
  case Schema::System:
    for (auto* key : {"elements", "weaponTypes", "armorTypes", "skillTypes", "equipTypes", "variables", "switches"}) {
      if (value.contains(key) && !stringList(value[key])) {
        return false;
      }
    }

    return (!value.contains("terms") || value["terms"].is_object()) && (!value.contains("gameTitle") || value["gameTitle"].is_string());
  case Schema::Constants:
    for (const auto& group : constants::groups) {
      const auto* key = group.key;
      if (!value.contains(key)) {
        continue;
      }

      if (!value[key].is_array()) {
        return false;
      }

      for (const auto& pair : value[key]) {
        if (!pair.is_array() || pair.size() != 2 || !pair[0].is_number_integer() || !pair[1].is_string()) {
          return false;
        }
      }
    }

    return !value.contains("generateJS") || value["generateJS"].is_boolean();
  case Schema::Mappings:
    for (const auto& group : imports::groups) {
      if (!value.contains(group.key)) {
        continue;
      }

      const auto& entries = value[group.key];
      if (!group.catalogue) {
        if (!entries.is_object() || !std::ranges::all_of(entries, [](const Json& item) {
              return item.is_string();
            })) {
          return false;
        }
      } else {
        if (!entries.is_array()) {
          return false;
        }

        std::set<int> ids;
        for (const auto& pair : entries) {
          if (!pair.is_array() || pair.size() != 2 ||
              !std::ranges::all_of(pair,
                                   [](const Json& id) {
                                     return id.is_number_integer() && id >= 0 && id <= INT_MAX;
                                   }) ||
              !ids.insert(pair[0].get<int>()).second) {
            return false;
          }
        }
      }
    }

    return true;
  case Schema::Templates:
    if (!value.contains("templates") || !value["templates"].is_array()) {
      return false;
    }

    for (const auto& item : value["templates"]) {
      if (!item.is_object()) {
        return false;
      }

      for (auto* key : {"name", "note", "commands"}) {
        if (item.contains(key) && !item[key].is_string()) {
          return false;
        }
      }

      if (item.contains("id") && !item["id"].is_number_integer()) {
        return false;
      }

      if (item.contains("type") && (!item["type"].is_number_integer() || item["type"] < 0 || item["type"] > 3)) {
        return false;
      }

      if (item.contains("parameters") && (!item["parameters"].is_array() || !std::ranges::all_of(item["parameters"], [](const Json& v) {
            return v.is_number_integer();
          }))) {
        return false;
      }
    }

    return true;
  case Schema::Documentation:
    if (!value.contains("docs") || !value["docs"].is_array()) {
      return false;
    }

    for (const auto& entry : value["docs"]) {
      if (!entry.contains("names") || !entry.contains("texts") || !stringList(entry["names"]) || !stringList(entry["texts"]) || entry["names"].size() != entry["texts"].size()) {
        return false;
      }
    }

    return true;
  case Schema::Locale:
    return std::ranges::all_of(value, [](const Json& entry) {
      return entry.is_string();
    });
  default:
    return false;
  }
}

// JSON_NOEXCEPTION makes invalid pointer constructors fatal. Validate escapes
// and array indices before accessing any node, including plugin-supplied keys.
using Path = std::vector<std::string>;

bool parsePointer(std::string_view pointer, Path& path) {
  if (pointer.empty()) {
    return true;
  }

  if (pointer.front() != '/') {
    return false;
  }

  for (size_t i = 0; i < pointer.size(); ++i) {
    const char c = pointer[i];
    if (c == '/') {
      path.emplace_back();
    } else if (c == '~') {
      if (++i == pointer.size() || (pointer[i] != '0' && pointer[i] != '1')) {
        return false;
      }

      path.back() += pointer[i] == '0' ? '~' : '/';
    } else {
      path.back() += c;
    }
  }

  return true;
}

bool storable(const Json& value) {
  if (value.is_number_float()) {
    return std::isfinite(value.get<double>());
  }

  if (value.is_structured()) {
    return std::ranges::all_of(value, storable);
  }

  return !value.is_discarded() && !value.is_binary();
}

struct Change {
  Path path;
  Json value;
};

struct Document {
  Schema schema;
  Json data;
  std::optional<std::string> bytes;
  std::deque<Change> past;
  std::deque<Change> future;
  // A common event database can contain millions of values. A field edit
  // keeps only its record for comparison and the replaced field for undo.
  std::map<size_t, Json> originals;
  std::optional<Json> baseline;

  bool modified() const {
    return baseline.has_value() || !originals.empty();
  }

  void checkpoint() {
    baseline.reset();
    originals.clear();
  }

  void discard() {
    if (baseline) {
      data = std::move(*baseline);
    }

    for (auto& [index, record] : originals) {
      data[index] = std::move(record);
    }

    checkpoint();
    past.clear();
    future.clear();
  }

  bool exchange(Change& change, bool& changed) {
    auto* target = &data;
    size_t slot = 0;
    for (size_t i = 0; i < change.path.size(); ++i) {
      const auto& key = change.path[i];
      const bool last = i + 1 == change.path.size();
      if (target->is_array()) {
        if (last && key == "-") {
          auto next = *target;
          next.push_back(std::move(change.value));
          change.value = std::move(next);
          change.path.pop_back();
          break;
        }

        size_t index{};
        const auto end = key.data() + key.size();
        const auto result = std::from_chars(key.data(), end, index);
        if (key.empty() || (key.size() > 1 && key.front() == '0') || result.ec != std::errc{} || result.ptr != end || index >= target->size()) {
          return false;
        }

        if (!i) {
          slot = index;
        }

        target = &(*target)[index];
      } else if (target->is_object()) {
        if (!target->contains(key)) {
          if (!last) {
            return false;
          }

          auto next = *target;
          next[key] = std::move(change.value);
          change.value = std::move(next);
          change.path.pop_back();
          break;
        }

        target = &(*target)[key];
      } else {
        return false;
      }
    }

    changed = *target != change.value;
    if (!changed) {
      return true;
    }

    const bool record = schema == Schema::Records && !change.path.empty();
    if (record && !baseline) {
      originals.try_emplace(slot, data[slot]);
    } else if (!baseline) {
      baseline = data;
      for (auto& [index, item] : originals) {
        (*baseline)[index] = std::move(item);
      }

      originals.clear();
    }

    target->swap(change.value);
    const bool accepted = record ? validRecord(data[slot], slot) : valid(data, schema);
    if (!accepted) {
      target->swap(change.value);
    }

    if (baseline) {
      if (data == *baseline) {
        baseline.reset();
      }
    } else if (data[slot] == originals.at(slot)) {
      originals.erase(slot);
    }

    return accepted;
  }
};

bool readBytes(const fs::path& path, std::optional<std::string>& bytes) {
  std::error_code ec;
  const auto type = fs::symlink_status(path, ec).type();
  if (type == fs::file_type::not_found) {
    bytes.reset();
    return true;
  }

  if (ec || type != fs::file_type::regular) {
    return false;
  }

  std::ifstream input(path, std::ios::binary | std::ios::ate);
  const auto length = input.tellg();
  if (length < 0) {
    return false;
  }

  bytes.emplace(size_t(length), '\0');
  return bool(input.seekg(0).read(bytes->data(), length));
}
} // namespace

struct DatabasePages::State {
  fs::path directory;
  fs::path file;
  int category{-1};
  std::map<fs::path, Document> documents;
  Document* current{};
  std::string error;

  bool fail(std::string message) {
    error = std::move(message);
    return false;
  }

  bool safeDirectory(const fs::path& path) const {
    const auto project = directory.parent_path();
    for (auto folder = path.parent_path(); folder != project; folder = folder.parent_path()) {
      std::error_code ec;
      const auto kind = fs::symlink_status(folder, ec).type();
      if (kind != fs::file_type::not_found && (ec || kind != fs::file_type::directory)) {
        return false;
      }

      if (folder.empty() || folder == folder.parent_path()) {
        return false;
      }
    }

    return true;
  }

  bool open(int page, const fs::path& path, Schema schema, bool reload = false) {
    error.clear();
    if (directory.empty()) {
      return fail(tr("Open a project first."));
    }

    auto found = documents.find(path);
    if (reload || found == documents.end()) {
      Document next{schema};
      if (!safeDirectory(path)) {
        return fail(trFormat("Cannot read {}.", path.filename().string()));
      }

      auto* documents = rpgm::activeDocuments(directory);
      const auto input = documents && !reload ? documents->find(path) : nullptr;
      if (input) {
        next.bytes = input->source();
        next.data = input->value();
      } else if (!readBytes(path, next.bytes)) {
        return fail(trFormat("Cannot read {}.", path.filename().string()));
      } else if (next.bytes) {
        next.data = Json::parse(*next.bytes, nullptr, false);
      } else if (schema == Schema::Records || schema == Schema::System) {
        return fail(trFormat("Missing {}.", path.filename().string()));
      } else {
        next.data = emptyPage(schema);
      }

      if (!valid(next.data, schema)) {
        return fail(trFormat("Invalid data in {}.", path.filename().string()));
      }

      if (documents && !input && next.bytes) {
        documents->publish(path, std::make_shared<rpgm::JsonTransaction>(next.data, *next.bytes));
      }

      found = this->documents.insert_or_assign(path, std::move(next)).first;
    }

    current = &found->second;
    category = page;
    file = path;
    return true;
  }
};

DatabasePages::DatabasePages()
: m(std::make_unique<State>()) {}

DatabasePages::~DatabasePages() = default;

void DatabasePages::setDirectory(const fs::path& data) {
  m = std::make_unique<State>();
  m->directory = data.lexically_normal();
  if (!m->directory.has_filename()) {
    m->directory = m->directory.parent_path();
  }
}

bool DatabasePages::extensionsEnabled() const {
  return rpgm::projectExtensionsEnabled(m->directory.parent_path());
}

bool DatabasePages::select(int category) {
  if (category >= standardCategories && !extensionsEnabled()) {
    return m->fail(tr("Project extensions are disabled."));
  }

  if (category >= 0 && size_t(category) < files.size() && *files[category]) {
    return m->open(category, m->directory / files[category], Schema::Records);
  }

  switch (category) {
  case 12:
  case 13:
  case 14:
    return m->open(category, m->directory / "System.json", Schema::System);
  case 15:
    return m->open(category, m->directory / "Constants.json", Schema::Constants);
  case 16:
    return m->open(category, m->directory / "Templates.json", Schema::Templates);
  case 17:
    return selectMapping(12) || selectMapping(17);
  case 18:
    return m->open(category, m->directory.parent_path() / "oreconfig" / "Documentation.json", Schema::Documentation);
  case 19:
    return selectLocale("en", 1);
  default:
    return m->fail(tr("Unknown database category."));
  }
}

bool DatabasePages::selectMapping(int category) {
  if (!extensionsEnabled()) {
    return m->fail(tr("Project extensions are disabled."));
  }

  if (category == 17) {
    return m->open(17, m->directory.parent_path() / "oreconfig" / "LCFMapping.json", Schema::Mappings);
  }

  if (category == 11) {
    return m->open(17, m->directory / "CommonEvents.json", Schema::Records);
  }

  if (category == 12) {
    return m->open(17, m->directory / "System.json", Schema::System);
  }

  return m->fail(tr("Unknown mapping category."));
}

bool DatabasePages::selectLocale(std::string_view language, int mapId) {
  if (!extensionsEnabled()) {
    return m->fail(tr("Project extensions are disabled."));
  }

  if (mapId <= 0 || mapId > 9999 || language.empty() || language.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != language.npos) {
    return m->fail(tr("Invalid locale or map ID."));
  }

  return m->open(19, m->directory.parent_path() / "locales" / language / std::format("Map{:04}.json", mapId), Schema::Locale);
}

const DatabasePages::Json* DatabasePages::localeDocument(std::string_view language, int mapId) {
  const auto previousFile = m->file;
  const int previousCategory = m->category;
  auto* previous = m->current;
  if (!selectLocale(language, mapId)) {
    return nullptr;
  }

  const auto* result = &m->current->data;
  m->current = previous;
  m->file = previousFile;
  m->category = previousCategory;
  return result;
}

int DatabasePages::category() const {
  return m->category;
}

const fs::path& DatabasePages::file() const {
  return m->file;
}

const Json& DatabasePages::document() const {
  static const Json empty;
  return m->current ? m->current->data : empty;
}

const std::string& DatabasePages::error() const {
  return m->error;
}

bool DatabasePages::set(std::string_view pointer, Json value) {
  m->error.clear();
  if (m->category >= standardCategories && !extensionsEnabled()) {
    return m->fail(tr("Project extensions are disabled."));
  }

  Change change{{}, std::move(value)};
  bool changed = false;
  if (!m->current || !parsePointer(pointer, change.path) || !storable(change.value) || !m->current->exchange(change, changed)) {
    return m->fail(tr("Invalid database field or value."));
  }

  if (!changed) {
    return true;
  }

  auto& page = *m->current;
  if (page.past.size() == 128) {
    page.past.pop_front();
  }

  page.past.push_back(std::move(change));
  page.future.clear();
  return true;
}

bool DatabasePages::canUndo() const {
  return m->current && !m->current->past.empty();
}

bool DatabasePages::canRedo() const {
  return m->current && !m->current->future.empty();
}

bool DatabasePages::undo(bool redo) {
  m->error.clear();
  if (redo ? !canRedo() : !canUndo()) {
    return false;
  }

  auto& page = *m->current;
  auto& from = redo ? page.future : page.past;
  auto& to = redo ? page.past : page.future;
  bool changed = false;
  if (!page.exchange(from.back(), changed)) {
    return false;
  }

  to.push_back(std::move(from.back()));
  from.pop_back();
  return true;
}

const DatabasePages::Json* DatabasePages::modifiedDocument(std::string_view file) const {
  const auto it = m->documents.find(m->directory / file);
  return it != m->documents.end() && it->second.modified() ? &it->second.data : nullptr;
}

bool DatabasePages::currentModified() const {
  return m->current && m->current->modified();
}

bool DatabasePages::isModified() const {
  return std::ranges::any_of(m->documents, [](const auto& pair) {
    return pair.second.modified();
  });
}

bool DatabasePages::readNames(bool variables, Names& labels) {
  const auto path = m->directory / "System.json";
  if (!m->documents.contains(path)) {
    const auto file = m->file;
    const auto category = m->category;
    auto* current = m->current;
    if (!m->open(12, path, Schema::System)) {
      return false;
    }

    m->file = file;
    m->category = category;
    m->current = current;
  }

  const auto& document = m->documents.at(path).data;
  const auto names = document.find(variables ? "variables" : "switches");
  if (names == document.end() || names->empty()) {
    return false;
  }

  labels.clear();
  for (size_t id = 1; id < names->size(); ++id) {
    labels.emplace_hint(labels.end(), int(id), (*names)[id].get<std::string>());
  }

  return true;
}

bool DatabasePages::setNames(bool variables, const Names& before, const Names& after) {
  const auto found = m->documents.find(m->directory / "System.json");
  if (found == m->documents.end() || after.empty() || after.begin()->first != 1 || after.rbegin()->first != int(after.size())) {
    return false;
  }

  const auto key = variables ? "variables" : "switches";
  const auto names = found->second.data.find(key);
  if (names == found->second.data.end() || names->size() != before.size() + 1) {
    return false;
  }

  for (const auto& [id, name] : before) {
    if (id <= 0 || size_t(id) >= names->size() || (*names)[id] != name) {
      return false;
    }
  }

  Json updated = Json::array({(*names)[0]});
  for (const auto& [id, name] : after) {
    updated.push_back(name);
  }

  auto* current = std::exchange(m->current, &found->second);
  const bool ok = set(variables ? "/variables" : "/switches", std::move(updated));
  m->current = current;
  return ok;
}

bool DatabasePages::reload() {
  return m->current && m->open(m->category, m->file, m->current->schema, true);
}

void DatabasePages::discard() {
  for (auto& [path, page] : m->documents) {
    page.discard();
  }

  m->error.clear();
}

const DatabasePages::Json* DatabasePages::editedCatalogue(std::string_view kind) const {
  const auto group = std::ranges::find(constants::groups, kind, &constants::Group::key);
  if (group == constants::groups.end() || m->directory.empty()) {
    return nullptr;
  }

  auto it = m->documents.find(m->directory / group->file);
  return it == m->documents.end() ? nullptr : &it->second.data;
}

std::map<int, std::string> DatabasePages::constantNames(std::string_view key) const {
  std::map<int, std::string> names;
  const auto group = std::ranges::find(constants::groups, key, &constants::Group::key);
  if (group == constants::groups.end() || m->directory.empty()) {
    return names;
  }

  const auto path = m->directory / group->file;
  if (!m->safeDirectory(path)) {
    return names;
  }

  const auto doc = m->documents.find(path);
  const auto input = doc == m->documents.end() ? rpgm::databaseInput(path) : nullptr;
  if (doc == m->documents.end() && !input) {
    return names;
  }

  const auto& value = input ? input->value() : doc->second.data;
  if (key == "variables" || key == "switches") {
    if (!value.contains(key) || !value[key].is_array()) {
      return names;
    }

    const auto& list = value[key];
    for (size_t i = 1; i < list.size(); ++i) {
      if (list[i].is_string()) {
        names.emplace(i, list[i].get<std::string>());
      }
    }
  } else if (value.is_array()) {
    for (const auto& item : value) {
      if (!item.contains("id") || !item["id"].is_number_integer() || item["id"] < 1 || item["id"] > INT_MAX) {
        continue;
      }

      names.emplace(item["id"].get<int>(), item.contains("name") && item["name"].is_string() ? item["name"].get<std::string>() : "");
    }
  }

  return names;
}

namespace {
bool validateExports(const Json& data) {
  for (const auto& group : constants::groups) {
    if (!data.contains(group.key)) {
      continue;
    }

    std::set<int> ids;
    std::set<std::string> aliases;
    for (const auto& pair : data[group.key]) {
      const auto& alias = pair[1].get_ref<const std::string&>();
      if (pair[0] < 1 || pair[0] > INT_MAX || !constants::validAlias(alias) || !ids.insert(pair[0].get<int>()).second || !aliases.insert(alias).second) {
        return false;
      }
    }
  }

  return true;
}
} // namespace

bool DatabasePages::generateConstants() {
  if (!extensionsEnabled()) {
    return m->fail(tr("Project extensions are disabled."));
  }

  m->error.clear();
  const auto doc = m->documents.find(m->directory / "Constants.json");
  if (doc == m->documents.end() || !validateExports(doc->second.data)) {
    return m->fail(tr("Check for duplicate IDs, duplicate aliases or invalid constants."));
  }

  const auto& data = doc->second.data;
  const auto path = m->directory.parent_path() / "js" / "Constants.js";
  if (!m->safeDirectory(path)) {
    return m->fail(tr("Invalid directory for Constants.js."));
  }

  std::string script = "// Generated by OpenRPGEditor\n// DO NOT MODIFY!\n";
  for (const auto& group : constants::groups) {
    std::string title = group.title;
    for (auto& c : title) {
      if (c >= 'a' && c <= 'z') {
        c -= 'a' - 'A';
      }
    }

    script += std::format("\n/* {:-^43} */\n", title);
    if (!data.contains(group.key) || data[group.key].empty()) {
      continue;
    }

    auto names = constantNames(group.key);
    for (const auto& pair : data[group.key]) {
      const int id = pair[0].get<int>();
      const auto symbol = group.prefix + pair[1].get<std::string>();
      auto name = names[id];
      for (auto& c : name) {
        if (c == '\n' || c == '\r' || c == 0) {
          c = ' ';
        }
      }

      for (size_t pos = 0; (pos = name.find("*/", pos)) != name.npos; pos += 3) {
        name.insert(pos + 1, " ");
      }

      script += std::format("\n/*\n * @name {}\n * @summary Exported {} \"{}\" ({})\n * @readonly\n */\nconst {} = {};\n", symbol, group.singular, name, id, symbol, id);
    }
  }

  std::error_code ec;
  fs::create_directories(path.parent_path(), ec);
  if (ec || !rpgm::writeFileAtomic(path, script)) {
    return m->fail(tr("Cannot save Constants.js."));
  }

  return true;
}

bool DatabasePages::save() {
  return saveImpl(false);
}

bool DatabasePages::saveConstants() {
  return saveImpl(true);
}

bool DatabasePages::saveImpl(bool onlyConstants) {
  struct Pending {
    Document& page;
    fs::path path;
    std::string bytes;
    rpgm::AtomicFile output;

    Pending(Document& doc, const fs::path& file)
    : page(doc)
    , path(file)
    , bytes(doc.data.dump(2, ' ', false, Json::error_handler_t::replace))
    , output(file) {}
  };

  m->error.clear();
  std::deque<Pending> prepared;
  for (auto& [path, page] : m->documents) {
    if (!page.modified() || (onlyConstants && page.schema != Schema::Constants)) {
      continue;
    }

    if (page.schema != Schema::Records && page.schema != Schema::System && !extensionsEnabled()) {
      return m->fail(tr("Project extensions are disabled."));
    }

    std::error_code ec;
    if (!m->safeDirectory(path)) {
      return m->fail(trFormat("Invalid directory for {}.", path.filename().string()));
    }

    fs::create_directories(path.parent_path(), ec);
    auto& pending = prepared.emplace_back(page, path);
    if (ec || !pending.output.stage(pending.bytes)) {
      return m->fail(trFormat("Cannot prepare {} for saving.", path.filename().string()));
    }

    std::optional<std::string> disk;
    if (!readBytes(path, disk) || disk != page.bytes) {
      return m->fail(trFormat("{} changed outside the editor. Reload before saving.", path.filename().string()));
    }
  }

  for (auto& pending : prepared) {
    if (pending.page.schema == Schema::Constants && !validateExports(pending.page.data)) {
      return m->fail(tr("Check for duplicate IDs, duplicate aliases or invalid constants."));
    }
  }

  for (auto& pending : prepared) {
    if (pending.page.schema == Schema::Constants && pending.page.data.value("generateJS", false) && !generateConstants()) {
      return false;
    }

    if (!pending.output.commit(pending.page.bytes ? rpgm::AtomicFile::Mode::Replace : rpgm::AtomicFile::Mode::Create)) {
      return m->fail(trFormat("Cannot save {}.", pending.path.filename().string()));
    }

    if (auto* inputs = rpgm::activeDocuments(m->directory)) {
      inputs->publish(pending.path, std::make_shared<rpgm::JsonTransaction>(pending.page.data, pending.bytes));
    }

    pending.page.bytes = std::move(pending.bytes);
    pending.page.checkpoint();
  }

  return true;
}
} // namespace editor
