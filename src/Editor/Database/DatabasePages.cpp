#include "Editor/Database/DatabasePages.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseField.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/DatabaseGeneration.hpp"
#include "Database/DatabaseRecord.hpp"
#include "Database/DatabaseSave.hpp"
#include "Database/GameConstants.hpp"
#include "Database/JsonFormat.hpp"
#include "Database/JsonTransaction.hpp"
#include "Database/LcfMapping.hpp"
#include "Database/ProjectExtensions.hpp"
#include "Database/RecordNameChange.hpp"
#include "Database/ReferenceCatalogue.hpp"
#include "Database/SearchResult.hpp"
#include "Database/TemplateRecords.hpp"
#include "Editor/Database/DatabaseCategory.hpp"
#include "Editor/Database/ExtensionFiles.hpp"
#include "Editor/Database/GameConstantExports.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "glacier/core/Translation.hpp"
#include <filesystem>

#include <algorithm>
#include <array>
#include <climits>
#include <cstddef>
#include <deque>
#include <format>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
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

constexpr std::array<std::string_view, categoryId(DatabaseCategory::System)> FILES{
    "", rpgm::files::CLASSES,      rpgm::files::SKILLS, "", rpgm::files::WEAPONS, rpgm::files::ARMORS, rpgm::files::ENEMIES, rpgm::files::TROOPS, rpgm::files::STATES, rpgm::files::ANIMATIONS,
    "", rpgm::files::COMMON_EVENTS};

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
    return rpgm::LcfMapping::blank();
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

bool valid(const Json& value, Schema schema) {
  if (schema == Schema::Records) {
    return rpgm::validRecords(value);
  }

  if (!value.is_object()) {
    return false;
  }

  switch (schema) {
  case Schema::System:
    return rpgm::validSystem(value);
  case Schema::Constants:
    return rpgm::validConstants(value);
  case Schema::Mappings:
    return rpgm::LcfMapping::valid(value);
  case Schema::Templates: {
    const auto entries = value.find("templates");
    return entries != value.end() && entries->is_array() && std::ranges::all_of(*entries, rpgm::validTemplate);
  }

  case Schema::Documentation: {
    const auto topics = value.find("docs");
    return topics != value.end() && topics->is_array() && std::ranges::all_of(*topics, rpgm::validTopic);
  }

  case Schema::Locale:
    return rpgm::validLocale(value);
  default:
    return false;
  }
}

struct Change {
  rpgm::FieldPath path;
  Json value;
  std::optional<size_t> targetSize;
  rpgm::FieldPath insertedField;
  std::optional<DatabasePages::RowHistory> rows;
  std::shared_ptr<const CommandHistory> commands;
};

struct Document {
  Schema schema;
  fs::path file;
  rpgm::DatabaseGeneration generation;
  rpgm::DatabaseDocuments::Input input;
  std::optional<Json> draft;
  std::deque<Change> past;
  std::deque<Change> future;
  // Compare only edited rows in large catalogues. The transaction owns their originals.
  std::set<size_t> changedRows;
  bool wholePage{};
  bool liveAddress{};
  std::map<rpgm::FieldPath, std::weak_ptr<bool>> watches;

  void syncName(const Json& row, std::size_t slot) const {
    if (!generation.current()) {
      return;
    }

    if (row.is_null()) {
      rpgm::syncRecordName(file, slot, std::nullopt);
      return;
    }

    const auto name = row.find("name");
    rpgm::syncRecordName(file, slot, name == row.end() ? std::string_view{} : name->get_ref<const std::string&>());
  }

  void syncNames(const Json& rows, std::size_t previous, std::size_t first = 1) const {
    if (!generation.current()) {
      return;
    }

    if (schema == Schema::System) {
      rpgm::syncSystemNames(file, rows);
      return;
    }

    if (schema != Schema::Records || rpgm::activeDocuments(file.parent_path()) == nullptr) {
      return;
    }

    const rpgm::RecordNameBatch batch;
    for (auto slot = first; slot < rows.size(); ++slot) {
      syncName(rows.at(slot), slot);
    }

    for (auto slot = rows.size(); slot < previous; ++slot) {
      rpgm::syncRecordName(file, slot, std::nullopt);
    }
  }

  void invalidate(const rpgm::FieldPath& path = {}) {
    std::erase_if(watches, [&path](const auto& item) {
      // An edit affects either direction of containment. A sibling stays valid.
      const auto& watched = item.first;
      const auto mismatch = std::ranges::mismatch(path, watched);
      if (mismatch.in1 != path.end() && mismatch.in2 != watched.end()) {
        return false;
      }

      if (const auto watch = item.second.lock()) {
        *watch = false;
      }

      return true;
    });
  }

  [[nodiscard]] const Json& value() const {
    return draft ? *draft : input->value();
  }

  // Live bindings retain the root address through edits, undo and save.
  const Json& pin() {
    liveAddress = true;
    return writable();
  }

  Json& writable() {
    if (!draft) {
      draft.emplace(input->value());
    }

    return *draft;
  }

  [[nodiscard]] bool modified() const {
    return wholePage || !changedRows.empty() || value().size() != input->value().size();
  }

  void compareRow(size_t slot) {
    const auto& saved = input->value();
    if (slot < saved.size() && (slot >= value().size() || value().at(slot) != saved.at(slot))) {
      changedRows.insert(slot);
    } else {
      changedRows.erase(slot);
    }
  }

  void releaseCleanDraft() {
    const auto& saved = input->value();
    if (wholePage ? value() == saved : changedRows.empty() && value().size() == saved.size()) {
      if (!liveAddress) {
        draft.reset();
      }

      wholePage = false;
    }
  }

  void remember(Change change) {
    constexpr size_t historyLimit = 128;
    if (past.size() == historyLimit) {
      past.pop_front();
    }

    past.push_back(std::move(change));
    future.clear();
  }

  // Edits made while the transaction was pending remain relative to what reached disk.
  void accept(rpgm::DatabaseDocuments::Input snapshot) {
    wholePage = value() != snapshot->value();
    if (wholePage) {
      writable();
    } else if (!liveAddress) {
      draft.reset();
    }

    input = std::move(snapshot);
    changedRows.clear();
  }

  void restoreNames() const {
    if ((schema != Schema::Records && schema != Schema::System) || !generation.current()) {
      return;
    }

    const auto& saved = input->value();
    if (wholePage) {
      syncNames(saved, value().size());
      return;
    }

    const rpgm::RecordNameBatch batch;
    for (auto slot = saved.size(); slot < value().size(); ++slot) {
      rpgm::syncRecordName(file, slot, std::nullopt);
    }

    for (const auto slot : changedRows) {
      syncName(saved.at(slot), slot);
    }
  }

  void discard() {
    restoreNames();
    invalidate();
    if (liveAddress) {
      writable() = input->value();
    } else {
      draft.reset();
    }

    wholePage = false;
    changedRows.clear();
    past.clear();
    future.clear();
  }

  // Only retain the removed tail. Undoing a growth removes those same
  // slots, leaving the existing (potentially large) event lists in place.
  void exchangeSize(Change& change) {
    invalidate();
    auto& data = writable();
    auto& rows = data.get_ref<Json::array_t&>();
    const auto previous = rows.size();
    const auto size = change.targetSize.value_or(previous);
    change.targetSize = previous;
    auto& tail = change.value.get_ref<Json::array_t&>();
    if (size < previous) {
      tail.reserve(previous - size);
      for (auto index = size; index < previous; ++index) {
        tail.push_back(std::move(rows.at(index)));
      }

      rows.resize(size);
    } else {
      rows.reserve(size);
      for (auto& item : tail) {
        rows.push_back(std::move(item));
      }

      tail.clear();
    }

    syncNames(data, previous, previous);
    if (!wholePage) {
      for (auto slot = std::min(size, previous); slot < std::max(size, previous); ++slot) {
        compareRow(slot);
      }
    }

    releaseCleanDraft();
  }

  bool exchange(Change& change, bool& changed) {
    if (change.targetSize) {
      exchangeSize(change);
      changed = true;
      return true;
    }

    if (!draft) {
      const auto* field = rpgm::databaseField(value(), change.path);
      if (field != nullptr && *field == change.value) {
        changed = false;
        return true;
      }
    }

    const bool accepted = apply(change, changed);
    releaseCleanDraft();
    return accepted;
  }

  bool apply(Change& change, bool& changed) {
    auto& data = writable();
    auto* target = &data;
    size_t slot = 0;
    for (std::size_t depth = 0; depth < change.path.size(); ++depth) {
      const auto& key = change.path.at(depth);
      const bool last = depth + 1 == change.path.size();
      if (target->is_array()) {
        if (last && key == "-") {
          auto next = *target;
          next.push_back(std::move(change.value));
          change.value = std::move(next);
          change.path.pop_back();
          break;
        }

        const auto index = rpgm::fieldIndex(key, target->size());
        if (!index) {
          return false;
        }

        if (depth == 0) {
          slot = *index;
        }

        target = &target->at(*index);
      } else if (target->is_object()) {
        if (!target->contains(key)) {
          if (!last) {
            return false;
          }

          auto next = *target;
          // Undo swaps the containing object, but only the new field changed.
          change.insertedField = change.path;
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
    target->swap(change.value);
    const bool accepted = record ? rpgm::validRecord(data.at(slot), slot) : valid(data, schema);
    if (!accepted) {
      target->swap(change.value);
    } else {
      invalidate(change.insertedField.empty() ? change.path : change.insertedField);
    }

    if (accepted && record) {
      if (change.path.size() == 1 || (change.path.size() == 2 && change.path.back() == "name")) {
        syncName(data.at(slot), slot);
      }
    } else if (accepted && (schema != Schema::System || change.path.empty() || change.path.front() == "switches" || change.path.front() == "variables")) {
      syncNames(data, change.value.size());
    }

    if (accepted && record && !wholePage) {
      compareRow(slot);
    } else if (accepted) {
      changedRows.clear();
      wholePage = true;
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
  DraftNames drafts;
  fs::path directory;
  fs::path file;
  int category{-1};
  std::map<fs::path, std::shared_ptr<Document>> documents;
  Document* current{};
  std::string error;

  void invalidateWatches() const {
    const rpgm::RecordNameBatch batch;
    // Readers may retain a snapshot after the editor closes or changes project.
    for (const auto& [path, page] : documents) {
      page->invalidate();
      page->restoreNames();
    }
  }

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

  bool edit(Document* target, std::string_view pointer, Json value, std::optional<RowHistory> rows = {}, std::shared_ptr<const CommandHistory> commands = {}) {
    auto path = rpgm::fieldPath(pointer);
    if (target == nullptr || !path || !rpgm::storableField(value)) {
      return fail(tr("Invalid database field or value."));
    }

    Change change{.path = std::move(*path), .value = std::move(value), .targetSize = std::nullopt, .rows = rows, .commands = std::move(commands)};
    bool changed = false;
    if (!target->exchange(change, changed)) {
      return fail(tr("Invalid database field or value."));
    }

    if (!changed) {
      return true;
    }

    target->remember(std::move(change));
    return true;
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
      Document next{.schema = schema, .file = path};
      if (!safeDirectory(path)) {
        return fail(trFormat("Cannot read {}.", path.filename().string()));
      }

      auto* cache = rpgm::activeDocuments(directory);
      const auto cached = cache != nullptr && !reload ? cache->find(path) : nullptr;
      const auto input = cached ? cached : rpgm::DatabaseDocuments::read(path);
      if (input) {
        next.input = input;
      } else {
        std::error_code error;
        const auto type = fs::symlink_status(path, error).type();
        if (type != fs::file_type::not_found) {
          return fail(type == fs::file_type::regular ? trFormat("Invalid data in {}.", path.filename().string()) : trFormat("Cannot read {}.", path.filename().string()));
        }

        if (schema == Schema::Records || schema == Schema::System) {
          return fail(trFormat("Missing {}.", path.filename().string()));
        }

        next.input = std::make_shared<const rpgm::JsonTransaction>(emptyPage(schema), std::string{});
      }

      if (!valid(next.value(), schema)) {
        return fail(trFormat("Invalid data in {}.", path.filename().string()));
      }

      if (cache != nullptr && !cached) {
        if (input) {
          cache->publish(path, input);
        } else if (reload) {
          cache->forgetDeleted(path);
        }
      }

      if (schema == Schema::Locale || schema == Schema::Templates || schema == Schema::Mappings || schema == Schema::Constants) {
        next.pin();
      }

      // Leave pending edits valid when reading or validating a replacement fails.
      const auto previous = documents.find(path);
      if (previous != documents.end()) {
        previous->second->invalidate();
      }

      if (reload) {
        next.syncNames(next.value(), previous == documents.end() ? 0 : previous->second->value().size());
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

DatabasePages::~DatabasePages() {
  m->invalidateWatches();
}

void DatabasePages::setDirectory(const fs::path& data, DraftNames drafts) {
  m->invalidateWatches();
  m = std::make_unique<State>();
  m->drafts = std::move(drafts);
  m->directory = data.lexically_normal();
  if (!m->directory.has_filename()) {
    m->directory = m->directory.parent_path();
  }
}

bool DatabasePages::extensionsEnabled() const {
  return rpgm::projectExtensionsEnabled(m->directory.parent_path());
}

std::optional<int> DatabasePages::troopSlot(const SearchResult& result) {
  const auto path = rpgm::files::dataFile(m->directory, rpgm::files::TROOPS);
  if (!m->prepare(path, Schema::Records, false)) {
    return std::nullopt;
  }

  return result.troopSlot(m->documents.at(path)->value());
}

bool DatabasePages::hasReference(int category, int id, int entry, int learningSkill) {
  if (category < 0 || std::cmp_greater_equal(category, FILES.size()) || id <= 0) {
    return false;
  }

  const auto file = FILES.at(static_cast<std::size_t>(category));
  if (file != rpgm::files::COMMON_EVENTS && rpgm::references::findCatalogue(file, &rpgm::references::Catalogue::file) == nullptr) {
    return false;
  }

  const auto path = rpgm::files::dataFile(m->directory, file);
  return m->prepare(path, Schema::Records, false) && rpgm::references::hasEntry(m->documents.at(path)->value(), file, id, entry, learningSkill);
}

bool DatabasePages::select(int category) {
  if (category >= STANDARD_CATEGORIES && !extensionsEnabled()) {
    return m->fail(tr("Project extensions are disabled."));
  }

  if (category >= 0 && std::cmp_less(category, FILES.size()) && !FILES.at(static_cast<std::size_t>(category)).empty()) {
    return m->open(category, rpgm::files::dataFile(m->directory, FILES.at(static_cast<std::size_t>(category))), Schema::Records);
  }

  switch (category) {
  case categoryId(DatabaseCategory::System):
  case categoryId(DatabaseCategory::Types):
  case categoryId(DatabaseCategory::Terms):
    return m->open(category, rpgm::files::dataFile(m->directory, rpgm::files::SYSTEM), Schema::System);
  case CONSTANTS_CATEGORY:
    return m->open(category, rpgm::files::dataFile(m->directory, extensionFiles::CONSTANTS), Schema::Constants);
  case TEMPLATES_CATEGORY:
    return m->open(category, rpgm::files::dataFile(m->directory, extensionFiles::TEMPLATES), Schema::Templates);
  case MAPPINGS_CATEGORY:
    return selectMapping(categoryId(DatabaseCategory::System)) || selectMapping(MAPPINGS_CATEGORY);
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

  if (category == MAPPINGS_CATEGORY) {
    return m->open(MAPPINGS_CATEGORY, m->directory.parent_path() / "oreconfig" / extensionFiles::MAPPINGS, Schema::Mappings);
  }

  if (category == COMMON_EVENTS_CATEGORY) {
    return m->open(MAPPINGS_CATEGORY, rpgm::files::dataFile(m->directory, rpgm::files::COMMON_EVENTS), Schema::Records);
  }

  if (category == categoryId(DatabaseCategory::System)) {
    return m->open(MAPPINGS_CATEGORY, rpgm::files::dataFile(m->directory, rpgm::files::SYSTEM), Schema::System);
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
    return select(COMMON_EVENTS_CATEGORY) ? &m->current->pin() : nullptr;
  });
}

DatabasePages::EventTemplates DatabasePages::eventTemplates() {
  return m->preserveSelection([&] {
    EventTemplates choices;
    if (!select(TEMPLATES_CATEGORY)) {
      return choices;
    }

    const auto& records = document().at("templates");
    if (std::cmp_greater(records.size(), INT_MAX)) {
      m->fail(tr("Too many templates."));
      return choices;
    }

    choices.count = records.size();
    choices.watch = watchPath({});
    for (int index = 0; std::cmp_less(index, choices.count); ++index) {
      const int slot = index + 1;
      if (const auto name = rpgm::TemplateRecords::eventName(records, slot)) {
        choices.names.emplace(slot, *name);
      }
    }

    return choices;
  });
}

bool DatabasePages::selectEventTemplate(const EventTemplates& choices, int slot) {
  if (!select(TEMPLATES_CATEGORY)) {
    return false;
  }

  if (!choices.watch.valid() || choices.watch.document.lock() != m->documents.at(m->file)) {
    return m->fail(tr("The template list has changed. Choose a template again."));
  }

  if (slot == 0) {
    return true;
  }

  const auto& records = document().at("templates");
  if (!rpgm::TemplateRecords::eventName(records, slot)) {
    return m->fail(tr("Invalid event template."));
  }

  return true;
}

DatabasePages::Json DatabasePages::readEventTemplate(const EventTemplates& choices, int slot) {
  return m->preserveSelection([&] -> Json {
    if (slot == 0 || !selectEventTemplate(choices, slot)) {
      return nullptr;
    }

    auto event = rpgm::TemplateRecords::readEvent(document().at("templates"), slot);
    if (event.is_null()) {
      m->fail(tr("Invalid event template."));
    }

    return event;
  });
}

bool DatabasePages::saveEventTemplate(const EventTemplates& choices, int slot, std::string_view name, const Json& event) {
  return m->preserveSelection([&] {
    if (!selectEventTemplate(choices, slot)) {
      return false;
    }

    const auto& records = document().at("templates");
    if (slot == 0 && std::cmp_greater_equal(records.size(), INT_MAX)) {
      return m->fail(tr("Too many templates."));
    }

    auto item = rpgm::TemplateRecords::eventRecord(records, slot, name, event);
    if (item.is_null()) {
      return m->fail(tr("Invalid event template."));
    }

    return set(slot == 0 ? "/templates/-" : std::format("/templates/{}", slot - 1), std::move(item));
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
  return m->current != nullptr ? m->current->value() : empty;
}

const std::string& DatabasePages::error() const {
  return m->error;
}

DatabasePages::RecordWatch DatabasePages::watchRecord(std::string_view pointer) const {
  auto* const page = m->current;
  constexpr std::string_view prefix = "/templates/";
  if (page != nullptr && page->schema == Schema::Templates && pointer.starts_with(prefix)) {
    const auto& items = page->value().at("templates");
    const auto index = rpgm::fieldIndex(pointer.substr(prefix.size()), items.size());
    return index && items.at(*index).is_object() ? watchPath({"templates", std::to_string(*index)}) : RecordWatch{};
  }

  if (page == nullptr || page->schema != Schema::Records || !pointer.starts_with('/')) {
    return {};
  }

  const auto slot = rpgm::fieldIndex(pointer.substr(1), page->value().size());
  if (!slot || *slot == 0 || !page->value().at(*slot).is_object()) {
    return {};
  }

  return watchPath({std::to_string(*slot)});
}

DatabasePages::RecordWatch DatabasePages::watchList(std::string_view pointer) const {
  auto path = rpgm::fieldPath(pointer);
  if (m->current == nullptr || !path) {
    return {};
  }

  const bool recordList = m->current->schema == Schema::Records && path->size() >= 2;
  const bool systemList = m->current->schema == Schema::System && path->size() == 1;
  if (!recordList && !systemList) {
    return {};
  }

  const auto* list = rpgm::databaseField(document(), *path);
  if (list == nullptr || !list->is_array()) {
    return {};
  }

  return watchPath(std::move(*path));
}

DatabasePages::RecordWatch DatabasePages::watchField(const Json::json_pointer& field) const {
  const auto pointer = field.to_string();
  if (m->current == nullptr || rpgm::databaseField(document(), pointer) == nullptr) {
    return {};
  }

  if (m->current->schema != Schema::Records) {
    return watchPath({});
  }

  return watchRecord(std::string_view(pointer).substr(0, pointer.find('/', 1)));
}

DatabasePages::RecordWatch DatabasePages::watchDocumentation() const {
  if (m->current == nullptr || m->current->schema != Schema::Documentation) {
    return {};
  }

  return watchPath({});
}

DatabasePages::RecordWatch DatabasePages::watchSystem() const {
  if (m->current == nullptr || m->current->schema != Schema::System) {
    return {};
  }

  return watchPath({});
}

DatabasePages::RecordWatch DatabasePages::watchPath(rpgm::FieldPath path) const {
  auto* const page = m->current;
  std::erase_if(page->watches, [](const auto& item) {
    return item.second.expired();
  });

  auto& entry = page->watches.try_emplace(std::move(path)).first->second;
  auto unchanged = entry.lock();
  if (!unchanged) {
    unchanged = std::make_shared<bool>(true);
    entry = unchanged;
  }

  return {.document = m->documents.at(m->file), .unchanged = std::move(unchanged)};
}

bool DatabasePages::set(std::string_view pointer, Json value) {
  return set(pointer, std::move(value), {});
}

bool DatabasePages::set(std::string_view pointer, Json value, std::optional<RowHistory> rows) {
  return set(pointer, std::move(value), rows, {});
}

bool DatabasePages::set(std::string_view pointer, Json value, std::optional<RowHistory> rows, std::shared_ptr<const CommandHistory> commands) {
  m->error.clear();
  if (m->category >= STANDARD_CATEGORIES && !extensionsEnabled()) {
    return m->fail(tr("Project extensions are disabled."));
  }

  return m->edit(m->current, pointer, std::move(value), rows, std::move(commands));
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

    auto row = rpgm::blankRecord(file, mz);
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
  return undo(redo, nullptr);
}

bool DatabasePages::undo(bool redo, RestoredRow* restored) {
  if (restored != nullptr) {
    *restored = {};
  }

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

  const auto& change = from.back();
  if (restored != nullptr) {
    restored->commands = change.commands;
  }

  if (restored != nullptr && change.rows) {
    restored->path = change.path;
    restored->row = redo ? change.rows->after : change.rows->before;
  }

  to.push_back(std::move(from.back()));
  from.pop_back();
  return true;
}

const DatabasePages::Json* DatabasePages::modifiedDocument(std::string_view file) const {
  const auto it = m->documents.find(m->directory / file);
  return it != m->documents.end() && it->second->modified() ? &it->second->value() : nullptr;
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
  if (!m->prepare(path, Schema::System, false)) {
    return false;
  }

  return rpgm::readSystemNames(m->documents.at(path)->value(), variables ? "variables" : "switches", labels);
}

bool DatabasePages::setNames(bool variables, const Names& before, const Names& after) {
  m->error.clear();
  const auto found = m->documents.find(rpgm::files::dataFile(m->directory, rpgm::files::SYSTEM));
  if (found == m->documents.end()) {
    return false;
  }

  const auto key = variables ? "variables" : "switches";
  if (after.size() > before.size() && after.size() > static_cast<size_t>(ObjectLimits(m->directory).maximum(key))) {
    return m->fail(tr("This exceeds the project’s object limit."));
  }

  auto updated = rpgm::replaceSystemNames(found->second->value(), key, before, after);
  return updated && m->edit(found->second.get(), variables ? "/variables" : "/switches", std::move(*updated));
}

bool DatabasePages::reload() {
  return m->current && m->open(m->category, m->file, m->current->schema, true);
}

void DatabasePages::discard() {
  const rpgm::RecordNameBatch batch;
  for (auto& [path, page] : m->documents) {
    page->discard();
  }

  m->error.clear();
}

const DatabasePages::Json* DatabasePages::editedCatalogue(std::string_view kind) const {
  if (kind == "elements" && !m->directory.empty()) {
    const auto system = m->documents.find(rpgm::files::dataFile(m->directory, rpgm::files::SYSTEM));
    return system == m->documents.end() ? nullptr : &system->second->value();
  }

  const auto group = std::ranges::find(constants::GROUPS, kind, &constants::Group::key);
  if (group == constants::GROUPS.end() || m->directory.empty()) {
    return nullptr;
  }

  const auto entry = m->documents.find(rpgm::files::dataFile(m->directory, group->file));
  return entry == m->documents.end() ? nullptr : &entry->second->value();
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

  if (m->drafts) {
    if (auto draft = m->drafts(path)) {
      return std::move(*draft);
    }
  }

  const auto doc = m->documents.find(path);
  const auto input = doc == m->documents.end() ? rpgm::databaseInput(path) : nullptr;
  if (doc == m->documents.end() && !input) {
    return names;
  }

  const auto& value = input ? input->value() : doc->second->value();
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

    return names;
  }

  return rpgm::catalogueNames(value);
}

bool DatabasePages::stageConstants(rpgm::DatabaseSave& batch) {
  if (!extensionsEnabled()) {
    return m->fail(tr("Project extensions are disabled."));
  }

  m->error.clear();
  const auto doc = m->documents.find(rpgm::files::dataFile(m->directory, extensionFiles::CONSTANTS));
  if (doc == m->documents.end() || !::GameConstants::validExports(doc->second->value())) {
    return m->fail(tr("Check for duplicate IDs, duplicate aliases or invalid constants."));
  }

  const auto& data = doc->second->value();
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
  return saveImpl(SaveScope::All);
}

bool DatabasePages::saveConstants() {
  return saveImpl(SaveScope::Constants);
}

bool DatabasePages::saveTemplates() {
  return saveImpl(SaveScope::Templates);
}

bool DatabasePages::saveImpl(SaveScope scope) {
  rpgm::DatabaseSave batch;
  if (!stagePages(batch, scope)) {
    return false;
  }

  if (!batch.commit()) {
    return m->fail(trFormat("Cannot replace {}. Check for external changes or write errors.", batch.failedFile().filename().string()));
  }

  return true;
}

bool DatabasePages::stage(rpgm::DatabaseSave& batch) {
  return stagePages(batch, SaveScope::All);
}

bool DatabasePages::stagePages(rpgm::DatabaseSave& batch, SaveScope scope) {
  m->error.clear();
  for (const auto& [path, draft] : m->documents) {
    const auto& page = *draft;
    if (!page.modified() || (scope == SaveScope::Constants && page.schema != Schema::Constants) || (scope == SaveScope::Templates && page.schema != Schema::Templates)) {
      continue;
    }

    if (page.schema != Schema::Records && page.schema != Schema::System && !extensionsEnabled()) {
      return m->fail(tr("Project extensions are disabled."));
    }

    if (!m->safeDirectory(path)) {
      return m->fail(trFormat("Invalid directory for {}.", path.filename().string()));
    }

    if (page.schema == Schema::Constants) {
      if (!::GameConstants::validExports(page.value())) {
        return m->fail(tr("Check for duplicate IDs, duplicate aliases or invalid constants."));
      }

      if (page.value().value("generateJS", false) && !stageConstants(batch)) {
        return false;
      }
    }

    std::error_code error;
    fs::create_directories(path.parent_path(), error);
    auto bytes = page.value().dump(rpgm::jsonIndent(path), ' ', false, Json::error_handler_t::replace);
    auto data = Json::parse(bytes, nullptr, false);
    if (error || data != page.value()) {
      return m->fail(trFormat("Cannot prepare {}. Check for external changes or write errors.", path.filename().string()));
    }

    const auto saved = std::make_shared<const rpgm::JsonTransaction>(std::move(data), std::move(bytes));
    // Reloading or changing projects replaces the draft, even at the same path.
    const auto accept = [directory = m->directory, path, saved, pending = std::weak_ptr{draft}](const std::string&) {
      if (auto* inputs = rpgm::activeDocuments(directory)) {
        inputs->publish(path, saved);
      }

      if (const auto current = pending.lock()) {
        current->accept(saved);
      }
    };

    std::optional<std::string> original;
    if (!page.input->source().empty()) {
      original = page.input->source();
    }

    if (!batch.stage(path, std::move(original), saved->source(), accept)) {
      return m->fail(trFormat("Cannot prepare {}. Check for external changes or write errors.", path.filename().string()));
    }
  }

  return true;
}
} // namespace editor
