#include "Editor/Database/DatabasePages.hpp"
#include "Database/Animation.hpp"
#include "Database/Armor.hpp"
#include "Database/Class.hpp"
#include "Database/CommonEvent.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/DatabaseSave.hpp"
#include "Database/Enemy.hpp"
#include "Database/EventCode.hpp"
#include "Database/Globals.hpp"
#include "Database/JsonTransaction.hpp"
#include "Database/ProjectExtensions.hpp"
#include "Database/Skill.hpp"
#include "Database/State.hpp"
#include "Database/Troop.hpp"
#include "Database/TroopPages.hpp"
#include "Database/Weapon.hpp"
#include "Editor/Database/ExtensionFiles.hpp"
#include "Editor/Database/GameConstantExports.hpp"
#include "Editor/Database/ImportMappings.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "glacier/core/Translation.hpp"
#include <filesystem>

#include <algorithm>
#include <array>
#include <charconv>
#include <climits>
#include <cmath>
#include <cstddef>
#include <deque>
#include <format>
#include <fstream>
#include <magic_enum/magic_enum.hpp>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string_view>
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

constexpr std::array<std::string_view, 12> FILES{
    "", rpgm::files::CLASSES,      rpgm::files::SKILLS, "", rpgm::files::WEAPONS, rpgm::files::ARMORS, rpgm::files::ENEMIES, rpgm::files::TROOPS, rpgm::files::STATES, rpgm::files::ANIMATIONS,
    "", rpgm::files::COMMON_EVENTS};

// Use the same field encodings as the file serializers. Build one template per
// expansion, without inheriting plugin fields from a neighbouring record.
Json blankRecord(std::string_view file, bool mz) {
  if (file == rpgm::files::CLASSES) {
    Json row = Class{};
    row["expParams"] = {30, 20, 30, 30};
    return row;
  }

  if (file == rpgm::files::SKILLS) {
    Json row = Skill{};
    row["damage"]["formula"] = "0";
    row["damage"]["variance"] = 20;
    row["repeats"] = 1;
    row.at("scope") = magic_enum::enum_integer(Scope::_1_Enemy);
    row["stypeId"] = 1;
    row["successRate"] = 100;
    if (mz) {
      row["messageType"] = 1;
    }

    return row;
  }

  if (file == rpgm::files::WEAPONS) {
    Json row = Weapon{};
    row["etypeId"] = 1;
    return row;
  }

  if (file == rpgm::files::ARMORS) {
    Json row = Armor{};
    row["etypeId"] = 2;
    return row;
  }

  if (file == rpgm::files::ENEMIES) {
    Json row = Enemy{};
    row["params"] = {100, 0, 10, 10, 10, 10, 10, 10};
    const Json drop{{"kind", 0}, {"dataId", 1}, {"denominator", 1}};
    row["dropItems"] = {drop, drop, drop};
    return row;
  }

  if (file == rpgm::files::STATES) {
    Json row = State{};
    row["chanceByDamage"] = 100;
    row["maxTurns"] = 1;
    row["minTurns"] = 1;
    row["priority"] = 50;
    row["stepsToRemove"] = 100;
    if (mz) {
      row["messageType"] = 1;
    }

    return row;
  }

  if (file == rpgm::files::ANIMATIONS) {
    Animation animation;
    if (mz) {
      animation.setEffect(Animation::Effect{});
    } else {
      animation.setPosition(Position::Center);
      animation.setFrames({{}});
    }

    return animation;
  }

  if (file == rpgm::files::TROOPS) {
    Json row = Troop{};
    row.update(Json{{"pages", Json::array({rpgm::TroopPages::blank()})}});
    return row;
  }

  if (file == rpgm::files::COMMON_EVENTS) {
    const Json end{{"code", magic_enum::enum_integer(EventCode::Event_Dummy)}, {"indent", 0}, {"parameters", Json::array()}};
    Json row = CommonEvent{};
    row["list"] = Json::array({end});
    row["switchId"] = 1;
    return row;
  }

  return nullptr;
}

Json emptyPage(Schema schema) {
  auto value = Json::object();
  switch (schema) {
  case Schema::Constants:
    for (const auto& group : constants::GROUPS) {
      value[group.key] = Json::array();
    }

    value["generateJS"] = false;
    break;
  case Schema::Mappings:
    for (const auto& group : imports::GROUPS) {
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
    for (const auto& group : constants::GROUPS) {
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
    for (const auto& group : imports::GROUPS) {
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
  std::optional<size_t> targetSize;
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
  std::optional<size_t> originalSize;
  std::map<std::size_t, std::weak_ptr<bool>> watches;

  void invalidate(std::optional<std::size_t> slot = std::nullopt) {
    std::erase_if(watches, [slot](const auto& item) {
      if (slot && item.first != *slot) {
        return false;
      }

      if (const auto watch = item.second.lock()) {
        *watch = false;
      }

      return true;
    });
  }

  [[nodiscard]] bool modified() const {
    return baseline.has_value() || originalSize.has_value() || !originals.empty();
  }

  void remember(Change change) {
    constexpr size_t historyLimit = 128;
    if (past.size() == historyLimit) {
      past.pop_front();
    }

    past.push_back(std::move(change));
    future.clear();
  }

  void checkpoint() {
    baseline.reset();
    originalSize.reset();
    originals.clear();
  }

  // A later edit remains undoable relative to what actually reached disk.
  void accept(const rpgm::JsonTransaction& snapshot) {
    bytes = snapshot.source();
    checkpoint();
    if (data != snapshot.value()) {
      baseline = snapshot.value();
    }
  }

  void restoreRows(Json& rows) {
    if (originalSize) {
      rows.get_ref<Json::array_t&>().resize(*originalSize);
      originalSize.reset();
    }

    for (auto& [index, record] : originals) {
      rows.at(index) = std::move(record);
    }

    originals.clear();
  }

  void discard() {
    invalidate();
    if (baseline) {
      data = std::move(*baseline);
    }

    restoreRows(data);
    checkpoint();
    past.clear();
    future.clear();
  }

  // Only retain the removed tail. Undoing a growth removes those same
  // slots, leaving the existing (potentially large) event lists in place.
  void exchangeSize(Change& change) {
    invalidate();
    auto& rows = data.get_ref<Json::array_t&>();
    const auto previous = rows.size();
    const auto size = change.targetSize.value_or(previous);
    change.targetSize = previous;
    const auto saved = originalSize.value_or(previous);
    auto& tail = change.value.get_ref<Json::array_t&>();
    if (size < previous) {
      tail.reserve(previous - size);
      for (auto index = size; index < previous; ++index) {
        if (!baseline && index < saved) {
          originals.try_emplace(index, rows.at(index));
        }

        tail.push_back(std::move(rows.at(index)));
      }

      rows.resize(size);
    } else {
      rows.reserve(size);
      for (auto& item : tail) {
        const auto original = originals.find(rows.size());
        if (original != originals.end() && item == original->second) {
          originals.erase(original);
        }

        rows.push_back(std::move(item));
      }

      tail.clear();
    }

    if (baseline) {
      if (data == *baseline) {
        baseline.reset();
      }
    } else if (size == saved) {
      originalSize.reset();
    } else {
      originalSize = saved;
    }
  }

  bool exchange(Change& change, bool& changed) {
    if (change.targetSize) {
      exchangeSize(change);
      changed = true;
      return true;
    }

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
      if (slot < originalSize.value_or(data.size())) {
        originals.try_emplace(slot, data.at(slot));
      }
    } else if (!baseline) {
      baseline = data;
      restoreRows(*baseline);
    }

    target->swap(change.value);
    const bool accepted = record ? validRecord(data[slot], slot) : valid(data, schema);
    if (!accepted) {
      target->swap(change.value);
    } else if (record) {
      invalidate(slot);
    } else {
      invalidate();
    }

    if (baseline) {
      if (data == *baseline) {
        baseline.reset();
      }
    } else if (const auto original = originals.find(slot); original != originals.end() && data.at(slot) == original->second) {
      originals.erase(original);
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
  std::map<fs::path, std::shared_ptr<Document>> documents;
  Document* current{};
  std::string error;

  template <typename Action>
  auto preserveSelection(Action action) {
    auto previousFile = file;
    const auto previousCategory = category;
    auto* previous = current;
    const auto result = action();
    current = previous;
    file = std::move(previousFile);
    category = previousCategory;
    return result;
  }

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

  bool prepare(const fs::path& path, Schema schema, bool reload) {
    error.clear();
    if (directory.empty()) {
      return fail(tr("Open a project first."));
    }

    if (reload || !documents.contains(path)) {
      Document next{schema};
      if (!safeDirectory(path)) {
        return fail(trFormat("Cannot read {}.", path.filename().string()));
      }

      auto* cache = rpgm::activeDocuments(directory);
      const auto cached = cache != nullptr && !reload ? cache->find(path) : nullptr;
      const auto input = cached ? cached : rpgm::DatabaseDocuments::read(path);
      if (input) {
        next.bytes = input->source();
        next.data = input->value();
      } else {
        std::error_code error;
        const auto type = fs::symlink_status(path, error).type();
        if (type != fs::file_type::not_found) {
          return fail(type == fs::file_type::regular ? trFormat("Invalid data in {}.", path.filename().string()) : trFormat("Cannot read {}.", path.filename().string()));
        }

        if (schema == Schema::Records || schema == Schema::System) {
          return fail(trFormat("Missing {}.", path.filename().string()));
        }

        next.data = emptyPage(schema);
      }

      if (!valid(next.data, schema)) {
        return fail(trFormat("Invalid data in {}.", path.filename().string()));
      }

      if (cache != nullptr && !cached && input) {
        cache->publish(path, input);
      }

      documents.insert_or_assign(path, std::make_shared<Document>(std::move(next)));
    }

    return true;
  }

  bool open(int page, const fs::path& path, Schema schema, bool reload = false) {
    if (!prepare(path, schema, reload)) {
      return false;
    }

    current = documents.at(path).get();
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

bool DatabasePages::hasReference(int category, int id, int entry) {
  if (category < 0 || std::cmp_greater_equal(category, FILES.size()) || id <= 0) {
    return false;
  }

  const auto file = FILES.at(static_cast<std::size_t>(category));
  std::string_view field;
  if (file == rpgm::files::COMMON_EVENTS) {
    field = "list";
  } else if (file == rpgm::files::SKILLS) {
    field = "effects";
  } else if (file == rpgm::files::CLASSES || file == rpgm::files::WEAPONS || file == rpgm::files::ARMORS || file == rpgm::files::ENEMIES || file == rpgm::files::STATES) {
    field = "traits";
  } else {
    return false;
  }

  const auto path = rpgm::files::dataFile(m->directory, file);
  if (!m->prepare(path, Schema::Records, false)) {
    return false;
  }

  const auto& rows = m->documents.at(path)->data;
  if (!rows.is_array() || std::cmp_greater_equal(id, rows.size())) {
    return false;
  }

  const auto& row = rows.at(static_cast<std::size_t>(id));
  const auto key = row.find("id");
  if (!row.is_object() || (key != row.end() && (!key->is_number_integer() || *key != id))) {
    return false;
  }

  if (entry < 0) {
    return file == rpgm::files::COMMON_EVENTS;
  }

  const auto entries = row.find(field);
  return entries != row.end() && entries->is_array() && std::cmp_less(entry, entries->size());
}

bool DatabasePages::select(int category) {
  if (category >= STANDARD_CATEGORIES && !extensionsEnabled()) {
    return m->fail(tr("Project extensions are disabled."));
  }

  if (category >= 0 && size_t(category) < FILES.size() && !FILES[category].empty()) {
    return m->open(category, rpgm::files::dataFile(m->directory, FILES[category]), Schema::Records);
  }

  switch (category) {
  case 12:
  case 13:
  case 14:
    return m->open(category, rpgm::files::dataFile(m->directory, rpgm::files::SYSTEM), Schema::System);
  case CONSTANTS_CATEGORY:
    return m->open(category, rpgm::files::dataFile(m->directory, extensionFiles::CONSTANTS), Schema::Constants);
  case TEMPLATES_CATEGORY:
    return m->open(category, rpgm::files::dataFile(m->directory, extensionFiles::TEMPLATES), Schema::Templates);
  case 17:
    return selectMapping(12) || selectMapping(17);
  case DOCUMENTATION_CATEGORY:
    return m->open(category, m->directory.parent_path() / "oreconfig" / extensionFiles::DOCUMENTATION, Schema::Documentation);
  case LOCALES_CATEGORY:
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
    return m->open(17, m->directory.parent_path() / "oreconfig" / extensionFiles::MAPPINGS, Schema::Mappings);
  }

  if (category == 11) {
    return m->open(17, rpgm::files::dataFile(m->directory, rpgm::files::COMMON_EVENTS), Schema::Records);
  }

  if (category == 12) {
    return m->open(17, rpgm::files::dataFile(m->directory, rpgm::files::SYSTEM), Schema::System);
  }

  return m->fail(tr("Unknown mapping category."));
}

bool DatabasePages::selectLocale(std::string_view language, int mapId) {
  if (!extensionsEnabled()) {
    return m->fail(tr("Project extensions are disabled."));
  }

  if (mapId <= 0 || language.empty() || language.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string_view::npos) {
    return m->fail(tr("Invalid locale or map ID."));
  }

  return m->open(LOCALES_CATEGORY, m->directory.parent_path() / "locales" / language / std::format("Map{:04}.json", mapId), Schema::Locale);
}

std::weak_ptr<const DatabasePages::Json> DatabasePages::watchLocale(std::string_view language, int mapId) {
  return m->preserveSelection([&] -> std::weak_ptr<const Json> {
    if (!selectLocale(language, mapId)) {
      return {};
    }

    return std::shared_ptr<const Json>(m->documents.at(m->file), &document());
  });
}

const DatabasePages::Json* DatabasePages::localeDocument(std::string_view language, int mapId) {
  return watchLocale(language, mapId).lock().get();
}

const DatabasePages::Json* DatabasePages::lcfMappings() {
  if (!extensionsEnabled()) {
    static const Json empty = Json::object();
    return &empty;
  }

  return m->preserveSelection([&] {
    return selectMapping(MAPPINGS_CATEGORY) ? &document() : nullptr;
  });
}

const DatabasePages::Json* DatabasePages::commonEvents() {
  return m->preserveSelection([&] {
    return select(COMMON_EVENTS_CATEGORY) ? &document() : nullptr;
  });
}

bool DatabasePages::replaceCommonEvent(int id, const Json& before, const Json& after) {
  return m->preserveSelection([&] {
    if (!select(COMMON_EVENTS_CATEGORY)) {
      return false;
    }

    const auto& records = document();
    if (id <= 0 || static_cast<std::size_t>(id) >= records.size() || !records.at(id).is_object() || records.at(id) != before) {
      return m->fail(tr("The destination common event has changed. Review the import again."));
    }

    if (!after.contains("id") || after.at("id") != id || !after.contains("list") || !after.at("list").is_array()) {
      return m->fail(tr("Invalid common event."));
    }

    return set(std::format("/{}", id), after);
  });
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

DatabasePages::RecordWatch DatabasePages::watchRecord(std::string_view pointer) const {
  auto* const page = m->current;
  if (page == nullptr || page->schema != Schema::Records || !pointer.starts_with('/') || pointer.size() < 2 || pointer.at(1) == '0') {
    return {};
  }

  std::size_t slot{};
  const auto* const end = pointer.data() + pointer.size();
  const auto parsed = std::from_chars(pointer.data() + 1, end, slot);
  if (parsed.ec != std::errc{} || parsed.ptr != end || slot >= page->data.size() || !page->data.at(slot).is_object()) {
    return {};
  }

  return watchSlot(slot);
}

DatabasePages::RecordWatch DatabasePages::watchField(const Json::json_pointer& field) const {
  if (m->current == nullptr || !document().contains(field)) {
    return {};
  }

  if (m->current->schema != Schema::Records) {
    return watchSlot(0);
  }

  const auto pointer = field.to_string();
  return watchRecord(std::string_view(pointer).substr(0, pointer.find('/', 1)));
}

DatabasePages::RecordWatch DatabasePages::watchDocumentation() const {
  if (m->current == nullptr || m->current->schema != Schema::Documentation) {
    return {};
  }

  return watchSlot(0);
}

DatabasePages::RecordWatch DatabasePages::watchSystem() const {
  if (m->current == nullptr || m->current->schema != Schema::System) {
    return {};
  }

  return watchSlot(0);
}

DatabasePages::RecordWatch DatabasePages::watchSlot(std::size_t slot) const {
  auto* const page = m->current;
  std::erase_if(page->watches, [](const auto& item) {
    return item.second.expired();
  });

  auto& entry = page->watches.try_emplace(slot).first->second;
  auto unchanged = entry.lock();
  if (!unchanged) {
    unchanged = std::make_shared<bool>(true);
    entry = unchanged;
  }

  return {.document = m->documents.at(m->file), .unchanged = std::move(unchanged)};
}

bool DatabasePages::set(std::string_view pointer, Json value) {
  m->error.clear();
  if (m->category >= STANDARD_CATEGORIES && !extensionsEnabled()) {
    return m->fail(tr("Project extensions are disabled."));
  }

  Change change{.path = {}, .value = std::move(value), .targetSize = std::nullopt};
  bool changed = false;
  if (!m->current || !parsePointer(pointer, change.path) || !storable(change.value) || !m->current->exchange(change, changed)) {
    return m->fail(tr("Invalid database field or value."));
  }

  if (!changed) {
    return true;
  }

  m->current->remember(std::move(change));
  return true;
}

int DatabasePages::maximum() const {
  if (m->current == nullptr || m->current->schema != Schema::Records || m->category >= STANDARD_CATEGORIES || document().empty() || document().size() - 1 > INT_MAX) {
    return -1;
  }

  return static_cast<int>(document().size() - 1);
}

bool DatabasePages::setMaximum(int count, bool mz) {
  m->error.clear();
  const int previous = maximum();
  if (previous < 0 || count < 1) {
    return m->fail(tr("Invalid database record count."));
  }

  if (count == previous) {
    return true;
  }

  Change change{.path = {}, .value = Json::array(), .targetSize = static_cast<size_t>(count) + 1};
  if (count > previous) {
    const auto file = m->file.filename().string();
    if (count > ObjectLimits(m->directory).records(file)) {
      return m->fail(tr("This exceeds the project’s object limit."));
    }

    auto row = blankRecord(file, mz);
    if (row.is_null()) {
      return m->fail(tr("Unknown database category."));
    }

    auto& tail = change.value.get_ref<Json::array_t&>();
    tail.reserve(static_cast<size_t>(count - previous));
    for (int index = previous; index < count; ++index) {
      row["id"] = index + 1;
      tail.push_back(row);
    }
  }

  m->current->exchangeSize(change);
  m->current->remember(std::move(change));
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
  return it != m->documents.end() && it->second->modified() ? &it->second->data : nullptr;
}

bool DatabasePages::currentModified() const {
  return m->current && m->current->modified();
}

bool DatabasePages::isModified() const {
  return std::ranges::any_of(m->documents, [](const auto& pair) {
    return pair.second->modified();
  });
}

bool DatabasePages::readNames(bool variables, Names& labels) {
  const auto path = rpgm::files::dataFile(m->directory, rpgm::files::SYSTEM);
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

  const auto& document = m->documents.at(path)->data;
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
  const auto found = m->documents.find(rpgm::files::dataFile(m->directory, rpgm::files::SYSTEM));
  if (found == m->documents.end() || after.empty() || after.begin()->first != 1 || after.rbegin()->first != int(after.size())) {
    return false;
  }

  const auto key = variables ? "variables" : "switches";
  if (after.size() > before.size() && after.size() > static_cast<size_t>(ObjectLimits(m->directory).maximum(key))) {
    return m->fail(tr("This exceeds the project’s object limit."));
  }

  const auto names = found->second->data.find(key);
  if (names == found->second->data.end() || names->size() != before.size() + 1) {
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

  auto* current = std::exchange(m->current, found->second.get());
  const bool ok = set(variables ? "/variables" : "/switches", std::move(updated));
  m->current = current;
  return ok;
}

bool DatabasePages::reload() {
  return m->current && m->open(m->category, m->file, m->current->schema, true);
}

void DatabasePages::discard() {
  for (auto& [path, page] : m->documents) {
    page->discard();
  }

  m->error.clear();
}

const DatabasePages::Json* DatabasePages::editedCatalogue(std::string_view kind) const {
  if (kind == "elements" && !m->directory.empty()) {
    const auto system = m->documents.find(rpgm::files::dataFile(m->directory, rpgm::files::SYSTEM));
    return system == m->documents.end() ? nullptr : &system->second->data;
  }

  const auto group = std::ranges::find(constants::GROUPS, kind, &constants::Group::key);
  if (group == constants::GROUPS.end() || m->directory.empty()) {
    return nullptr;
  }

  const auto entry = m->documents.find(rpgm::files::dataFile(m->directory, group->file));
  return entry == m->documents.end() ? nullptr : &entry->second->data;
}

std::map<int, std::string> DatabasePages::constantNames(std::string_view key) const {
  std::map<int, std::string> names;
  const auto group = std::ranges::find(constants::GROUPS, key, &constants::Group::key);
  if (group == constants::GROUPS.end() || m->directory.empty()) {
    return names;
  }

  const auto path = rpgm::files::dataFile(m->directory, group->file);
  if (!m->safeDirectory(path)) {
    return names;
  }

  const auto doc = m->documents.find(path);
  const auto input = doc == m->documents.end() ? rpgm::databaseInput(path) : nullptr;
  if (doc == m->documents.end() && !input) {
    return names;
  }

  const auto& value = input ? input->value() : doc->second->data;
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
  for (const auto& group : constants::GROUPS) {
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

bool DatabasePages::stageConstants(rpgm::DatabaseSave& batch) {
  if (!extensionsEnabled()) {
    return m->fail(tr("Project extensions are disabled."));
  }

  m->error.clear();
  const auto doc = m->documents.find(rpgm::files::dataFile(m->directory, extensionFiles::CONSTANTS));
  if (doc == m->documents.end() || !validateExports(doc->second->data)) {
    return m->fail(tr("Check for duplicate IDs, duplicate aliases or invalid constants."));
  }

  const auto& data = doc->second->data;
  const auto path = m->directory.parent_path() / "js" / extensionFiles::SCRIPT;
  if (!m->safeDirectory(path)) {
    return m->fail(tr("Invalid directory for Constants.js."));
  }

  std::string script = "// Generated by OpenRPGEditor\n// DO NOT MODIFY!\n";
  for (const auto& group : constants::GROUPS) {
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

  std::error_code error;
  fs::create_directories(path.parent_path(), error);
  std::optional<std::string> original;
  if (error || !readBytes(path, original) || !batch.stage(path, std::move(original), std::move(script))) {
    return m->fail(tr("Cannot prepare Constants.js. Check for external changes or write errors."));
  }

  return true;
}

bool DatabasePages::generateConstants() {
  rpgm::DatabaseSave batch;
  if (!stageConstants(batch)) {
    return false;
  }

  if (!batch.commit()) {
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
  rpgm::DatabaseSave batch;
  if (!stagePages(batch, onlyConstants)) {
    return false;
  }

  if (!batch.commit()) {
    return m->fail(trFormat("Cannot replace {}. Check for external changes or write errors.", batch.failedFile().filename().string()));
  }

  return true;
}

bool DatabasePages::stage(rpgm::DatabaseSave& batch) {
  return stagePages(batch, false);
}

bool DatabasePages::stagePages(rpgm::DatabaseSave& batch, bool onlyConstants) {
  m->error.clear();
  for (const auto& [path, draft] : m->documents) {
    const auto& page = *draft;
    if (!page.modified() || (onlyConstants && page.schema != Schema::Constants)) {
      continue;
    }

    if (page.schema != Schema::Records && page.schema != Schema::System && !extensionsEnabled()) {
      return m->fail(tr("Project extensions are disabled."));
    }

    if (!m->safeDirectory(path)) {
      return m->fail(trFormat("Invalid directory for {}.", path.filename().string()));
    }

    if (page.schema == Schema::Constants) {
      if (!validateExports(page.data)) {
        return m->fail(tr("Check for duplicate IDs, duplicate aliases or invalid constants."));
      }

      if (page.data.value("generateJS", false) && !stageConstants(batch)) {
        return false;
      }
    }

    std::error_code error;
    fs::create_directories(path.parent_path(), error);
    auto bytes = page.data.dump(2, ' ', false, Json::error_handler_t::replace);
    auto data = Json::parse(bytes, nullptr, false);
    if (error || data != page.data) {
      return m->fail(trFormat("Cannot prepare {}. Check for external changes or write errors.", path.filename().string()));
    }

    const auto saved = std::make_shared<const rpgm::JsonTransaction>(std::move(data), std::move(bytes));
    // Reloading or changing projects replaces the draft, even at the same path.
    const auto accept = [directory = m->directory, path, saved, pending = std::weak_ptr{draft}](const std::string&) {
      if (auto* inputs = rpgm::activeDocuments(directory)) {
        inputs->publish(path, saved);
      }

      if (const auto current = pending.lock()) {
        current->accept(*saved);
      }
    };

    if (!batch.stage(path, page.bytes, saved->source(), accept)) {
      return m->fail(trFormat("Cannot prepare {}. Check for external changes or write errors.", path.filename().string()));
    }
  }

  return true;
}
} // namespace editor
