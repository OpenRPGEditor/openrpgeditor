#include "Database/ActorDocument.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseSave.hpp"
#include "Database/JsonFormat.hpp"
#include "Database/JsonTransaction.hpp"
#include "Database/RecordNameChange.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ProjectFiles {
namespace {
using Json = nlohmann::ordered_json;
namespace fs = std::filesystem;

bool valid(const ActorDocument::Record& actor) {
  return actor.classId > 0 && actor.initialLevel >= 1 && actor.initialLevel <= actor.maxLevel && actor.maxLevel <= 99;
}

bool integer(const Json& value, int minimum = 0, int maximum = std::numeric_limits<int>::max()) {
  if (value.is_number_unsigned()) {
    return std::in_range<int>(value.get<std::uint64_t>()) && value.get<int>() >= minimum && value.get<int>() <= maximum;
  }

  return value.is_number_integer() && value >= minimum && value <= maximum;
}

bool validTraits(const Json& traits) {
  if (!traits.is_array()) {
    return false;
  }

  return std::ranges::all_of(traits, [](const Json& trait) {
    return trait.is_object() && trait.contains("code") && integer(trait.at("code")) && trait.contains("dataId") && integer(trait.at("dataId")) && trait.contains("value") &&
           trait.at("value").is_number();
  });
}

// Preserve the original member order when writing optional fields.
Json& field(Json& entry, const char* key) {
  return *entry.emplace(key, nullptr).first;
}

// Clipboard data can come from any application. Reject malformed built-in
// fields before replacing any rows, leaving plugin-defined fields untouched.
bool transferable(const Json& entry) {
  if (!entry.is_object() || (entry.contains("id") && !integer(entry.at("id")))) {
    return false;
  }

  for (const auto* key : {"faceName", "characterName", "battlerName"}) {
    if (entry.contains(key) && !entry.at(key).is_string()) {
      return false;
    }
  }

  for (const auto* key : {"faceIndex", "characterIndex"}) {
    if (entry.contains(key) && !integer(entry.at(key), 0, 7)) {
      return false;
    }
  }

  if (entry.contains("equips")) {
    const auto& equips = entry.at("equips");
    if (!equips.is_array() || !std::ranges::all_of(equips, [](const Json& item) {
          return integer(item);
        })) {
      return false;
    }
  }

  return !entry.contains("traits") || validTraits(entry.at("traits"));
}

const char* imageKey(ActorDocument::Graphic graphic) {
  using enum ActorDocument::Graphic;
  switch (graphic) {
  case Face:
    return "faceName";
  case Character:
    return "characterName";
  case Battler:
    return "battlerName";
  }

  return nullptr;
}

const char* indexKey(ActorDocument::Graphic graphic) {
  using enum ActorDocument::Graphic;
  if (graphic == Face) {
    return "faceIndex";
  }

  return graphic == Character ? "characterIndex" : nullptr;
}
} // namespace

std::string ActorDocument::Record::image(Graphic graphic) const {
  const auto* key = imageKey(graphic);
  if (key != nullptr && original.contains(key) && original.at(key).is_string()) {
    return original.at(key).get<std::string>();
  }

  return {};
}

int ActorDocument::Record::imageIndex(Graphic graphic) const {
  const auto* key = indexKey(graphic);
  return key != nullptr && original.contains(key) && integer(original.at(key), 0, 7) ? original.at(key).get<int>() : 0;
}

int ActorDocument::Record::equipment(size_t slot) const {
  if (!original.contains("equips")) {
    return 0;
  }

  const auto& equipment = original.at("equips");
  return equipment.is_array() && slot < equipment.size() && integer(equipment.at(slot)) ? equipment.at(slot).get<int>() : 0;
}

const Json& ActorDocument::Record::traits() const {
  static const auto empty = Json::array();
  return original.contains("traits") && original.at("traits").is_array() ? original.at("traits") : empty;
}

bool ActorDocument::setImage(size_t row, Graphic graphic, std::string name, int index) {
  const auto* key = imageKey(graphic);
  const auto* slot = indexKey(graphic);
  if (row >= m_draft->records.size() || key == nullptr || index < 0 || index > 7 || (slot == nullptr && index != 0)) {
    return false;
  }

  if (name.empty()) {
    index = 0;
  }

  auto actor = m_draft->records.at(row);
  if (actor.image(graphic) == name && actor.imageIndex(graphic) == index) {
    return true;
  }

  field(actor.original, key) = std::move(name);
  if (slot != nullptr) {
    field(actor.original, slot) = index;
  }

  replace(row, {std::move(actor)});
  return true;
}

bool ActorDocument::setEquipment(size_t row, size_t slot, int id, size_t slotCount) {
  if (row >= m_draft->records.size() || id < 0 || slot >= slotCount) {
    return false;
  }

  auto actor = m_draft->records.at(row);
  if (actor.equipment(slot) == id) {
    return true;
  }

  auto& equipment = field(actor.original, "equips");
  if (equipment.is_null()) {
    equipment = Json::array();
  }

  if (!equipment.is_array()) {
    return false;
  }

  while (equipment.size() <= slot) {
    equipment.push_back(0);
  }

  equipment.at(slot) = id;
  replace(row, {std::move(actor)});
  return true;
}

bool ActorDocument::setTraits(size_t row, Json traits) {
  if (row >= m_draft->records.size() || !validTraits(traits)) {
    return false;
  }

  auto actor = m_draft->records.at(row);
  if (actor.traits() == traits) {
    return true;
  }

  field(actor.original, "traits") = std::move(traits);
  replace(row, {std::move(actor)});
  return true;
}

bool ActorDocument::decode(const Json& entry, size_t index, Record& actor) {
  if (!entry.is_object() || !entry.contains("name") || !entry.contains("classId") || !entry.contains("initialLevel")) {
    return false;
  }

  for (const char* key : {"name", "nickname", "profile", "note"}) {
    if (entry.contains(key) && !entry.at(key).is_string()) {
      return false;
    }
  }

  for (const char* key : {"classId", "initialLevel", "maxLevel"}) {
    if (entry.contains(key) && !integer(entry.at(key), 1)) {
      return false;
    }
  }

  actor.index = index;
  actor.name = entry.value("name", "");
  actor.nickname = entry.value("nickname", "");
  actor.profile = entry.value("profile", "");
  actor.note = entry.value("note", "");
  actor.classId = entry.value("classId", 1);
  actor.initialLevel = entry.value("initialLevel", 1);
  actor.maxLevel = entry.value("maxLevel", 99);
  actor.original = entry;
  return valid(actor);
}

Json ActorDocument::encode(const Record& actor) {
  auto entry = actor.original;
  field(entry, "name") = actor.name;
  field(entry, "classId") = actor.classId;
  field(entry, "initialLevel") = actor.initialLevel;
  if (entry.contains("nickname") || !actor.nickname.empty()) {
    field(entry, "nickname") = actor.nickname;
  }

  if (entry.contains("note") || !actor.note.empty()) {
    field(entry, "note") = actor.note;
  }

  if (entry.contains("profile") || !actor.profile.empty()) {
    field(entry, "profile") = actor.profile;
  }

  if (entry.contains("maxLevel") || actor.maxLevel != 99) {
    field(entry, "maxLevel") = actor.maxLevel;
  }

  return entry;
}

ActorDocument::ActorDocument(const ActorDocument& other)
: m_file(other.m_file)
, m_error(other.m_error)
, m_draft(std::make_shared<Draft>(*other.m_draft))
, m_undo(other.m_undo)
, m_redo(other.m_redo) {}

ActorDocument& ActorDocument::operator=(const ActorDocument& other) {
  if (this != &other) {
    *this = ActorDocument(other);
  }

  return *this;
}

bool ActorDocument::load(const fs::path& file, bool reload) {
  m_error = "Could not read Actors.json.";
  const auto input = rpgm::databaseInput(file, reload);
  if (!input) {
    return false;
  }

  m_error = "Invalid actor data in Actors.json.";
  const auto& data = input->value();
  if (!data.is_array() || (!data.empty() && !std::in_range<int>(data.size() - 1))) {
    return false;
  }

  std::vector<Record> records;
  for (size_t index = 0; index < data.size(); ++index) {
    const auto& entry = data.at(index);
    if (entry.is_null()) {
      continue;
    }

    Record actor;
    if (!decode(entry, index, actor)) {
      return false;
    }

    records.push_back(std::move(actor));
  }

  const int previous = m_file == file && m_draft->generation.current() ? maximum() : 0;
  m_file = file;
  m_draft = std::make_shared<Draft>();
  m_draft->input = input;
  if (reload) {
    if (auto* documents = rpgm::activeDocuments(file.parent_path())) {
      documents->publish(file, input);
    }
  }

  m_draft->savedMaximum = data.empty() ? 0 : static_cast<int>(data.size() - 1);
  m_draft->saved = std::move(records);
  reset(reload ? std::optional{previous} : std::nullopt);
  m_error.clear();
  return true;
}

void ActorDocument::discard() {
  reset(m_draft->modified ? std::optional{maximum()} : std::nullopt);
}

void ActorDocument::reset(std::optional<int> previous) {
  m_draft->maximum = m_draft->savedMaximum;
  m_draft->records = m_draft->saved;
  m_draft->modified = false;
  m_undo.clear();
  m_redo.clear();
  if (previous) {
    syncNames(1, *previous);
  }
}

void ActorDocument::syncNames(std::size_t first, int previous) const {
  if (!m_draft->generation.current() || rpgm::activeDocuments(m_file.parent_path()) == nullptr) {
    return;
  }

  // The visible rows omit holes. A restored hole must retire its draft name.
  const rpgm::RecordNameBatch batch;
  auto actor = std::ranges::lower_bound(records(), first, {}, &Record::index);
  const auto last = static_cast<std::size_t>(std::max(previous, maximum()));
  for (auto slot = first; slot <= last; ++slot) {
    if (actor != records().end() && actor->index == slot) {
      rpgm::syncRecordName(m_file, slot, actor->name);
      ++actor;
    } else {
      rpgm::syncRecordName(m_file, slot, std::nullopt);
    }
  }
}

bool ActorDocument::update(size_t row, Record record) {
  if (row >= m_draft->records.size() || record.index != m_draft->records.at(row).index || !valid(record)) {
    return false;
  }

  // Typed edits must retain every field this editor does not expose.
  record.original = m_draft->records.at(row).original;
  if (record != m_draft->records.at(row)) {
    std::vector<Record> replacement;
    replacement.push_back(std::move(record));
    replace(row, std::move(replacement));
  }

  return true;
}

Json ActorDocument::copy(size_t row) const {
  if (row >= m_draft->records.size()) {
    return {};
  }

  auto entry = encode(m_draft->records.at(row));
  field(entry, "id") = m_draft->records.at(row).index;
  return Json::array({std::move(entry)});
}

bool ActorDocument::paste(size_t row, const Json& actors) {
  if (!actors.is_array() || actors.empty() || row >= m_draft->records.size() || actors.size() > m_draft->records.size() - row) {
    return false;
  }

  std::vector<Record> replacements;
  replacements.reserve(actors.size());
  for (const auto& source : actors) {
    const auto& current = m_draft->records.at(row + replacements.size());
    Record actor;
    if (current.index != m_draft->records.at(row).index + replacements.size() || !transferable(source) || !decode(source, current.index, actor)) {
      return false;
    }

    field(actor.original, "id") = current.index;
    // Copy normalizes the id and captures unsaved edits. Preserve the
    // original snapshot when pasting back over the same actor.
    auto existing = encode(current);
    field(existing, "id") = current.index;
    if (actor.original == existing) {
      replacements.push_back(current);
    } else {
      replacements.push_back(std::move(actor));
    }
  }

  replace(row, std::move(replacements));
  return true;
}

namespace {
const Json& blankActor() {
  static const Json fields = {
      {"name", ""},          {"nickname", ""},      {"classId", 1},   {"initialLevel", 1}, {"maxLevel", 99},    {"profile", ""},           {"note", ""},
      {"characterName", ""}, {"characterIndex", 0}, {"faceName", ""}, {"faceIndex", 0},    {"battlerName", ""}, {"equips", Json::array()}, {"traits", Json::array()},
  };
  return fields;
}
} // namespace

bool ActorDocument::clear(size_t row) {
  return paste(row, Json::array({blankActor()}));
}

bool ActorDocument::setMaximum(int count) {
  if (count < 1 || m_file.empty()) {
    return false;
  }

  if (count == m_draft->maximum) {
    return true;
  }

  // A sparse file's last ID can exceed its number of visible actors.
  const auto first = std::ranges::upper_bound(m_draft->records, static_cast<size_t>(count), {}, &Record::index);
  Change change{.row = static_cast<size_t>(first - m_draft->records.begin()), .previous = {}, .maximum = count};
  if (count > m_draft->maximum) {
    change.previous.reserve(static_cast<size_t>(count - m_draft->maximum));
    for (int slot = m_draft->maximum; slot < count; ++slot) {
      auto& actor = change.previous.emplace_back();
      actor.index = static_cast<size_t>(slot) + 1;
      actor.original = blankActor();
      field(actor.original, "id") = actor.index;
    }
  }

  apply(std::move(change));
  return true;
}

void ActorDocument::exchange(Change& change) {
  if (change.maximum.has_value()) {
    // Only the tail moves between the document and the history entry.
    if (*change.maximum < m_draft->maximum) {
      const auto first = m_draft->records.begin() + static_cast<std::ptrdiff_t>(change.row);
      change.previous.assign(std::make_move_iterator(first), std::make_move_iterator(m_draft->records.end()));
      m_draft->records.erase(first, m_draft->records.end());
    } else {
      m_draft->records.insert(m_draft->records.end(), std::make_move_iterator(change.previous.begin()), std::make_move_iterator(change.previous.end()));
      change.previous.clear();
    }

    std::swap(m_draft->maximum, *change.maximum);
  } else {
    auto current = m_draft->records.begin() + static_cast<std::ptrdiff_t>(change.row);
    for (auto& previous : change.previous) {
      auto& actor = *current++;
      std::swap(previous, actor);
      if (previous.name != actor.name && m_draft->generation.current()) {
        rpgm::syncRecordName(m_file, actor.index, actor.name);
      }
    }
  }

  m_draft->refresh();
  if (change.maximum) {
    const auto first = static_cast<std::size_t>(std::min(*change.maximum, maximum())) + 1;
    syncNames(first, *change.maximum);
  }
}

void ActorDocument::apply(Change change) {
  constexpr size_t historyLimit = 256;
  if (m_undo.size() == historyLimit) {
    m_undo.erase(m_undo.begin());
  }

  exchange(change);
  m_undo.push_back(std::move(change));
  m_redo.clear();
}

void ActorDocument::replace(size_t row, std::vector<Record> records) {
  const auto first = m_draft->records.begin() + static_cast<std::ptrdiff_t>(row);
  if (!std::equal(records.begin(), records.end(), first)) {
    apply({.row = row, .previous = std::move(records), .maximum = std::nullopt});
  }
}

int ActorDocument::undo(bool redo) {
  auto& source = redo ? m_redo : m_undo;
  auto& target = redo ? m_undo : m_redo;
  if (source.empty()) {
    return -1;
  }

  auto& change = source.back();
  exchange(change);
  const auto row = m_draft->records.empty() ? 0 : std::min(change.row, m_draft->records.size() - 1);
  target.push_back(std::move(change));
  source.pop_back();
  return static_cast<int>(row);
}

Json ActorDocument::referenceRows() const {
  auto rows = Json::array();
  rows.get_ref<Json::array_t&>().resize(static_cast<std::size_t>(maximum()) + 1);
  for (const auto& actor : records()) {
    rows.at(actor.index) = {{"id", actor.index}, {"name", actor.name}, {"traits", actor.traits()}};
  }

  return rows;
}

void ActorDocument::overlay(Json& data) const {
  if (!m_draft->modified || !data.is_array()) {
    return;
  }

  // Undo can restore holes in a range that was filled and saved since.
  auto& slots = data.get_ref<Json::array_t&>();
  slots.clear();
  slots.resize(static_cast<size_t>(m_draft->maximum) + 1);
  for (const auto& actor : m_draft->records) {
    data.at(actor.index) = encode(actor);
  }
}

bool ActorDocument::stage(rpgm::DatabaseSave& batch) {
  m_error.clear();
  if (!isModified()) {
    return true;
  }

  // Keep null slots, plugin fields, equipment and the original key order.
  auto data = Json::array();
  overlay(data);

  auto bytes = data.dump(rpgm::jsonIndent(m_file), ' ', false, Json::error_handler_t::replace);
  if (Json::parse(bytes, nullptr, false) != data) {
    m_error = "Actor text contains invalid data.";
    return false;
  }

  // Only the draft that produced these bytes can adopt the new baseline.
  auto accept = [file = m_file, draft = std::weak_ptr{m_draft}, data = std::move(data), rows = m_draft->records, limit = m_draft->maximum](std::string saved) mutable {
    auto input = std::make_shared<rpgm::JsonTransaction>(std::move(data), std::move(saved));
    if (auto* documents = rpgm::activeDocuments(file.parent_path())) {
      documents->publish(file, input);
    }

    if (const auto current = draft.lock()) {
      current->input = std::move(input);
      current->savedMaximum = limit;
      current->saved = std::move(rows);
      current->refresh();
    }
  };

  if (!batch.stage(m_file, m_draft->input->source(), std::move(bytes), std::move(accept))) {
    m_error = "Cannot prepare Actors.json. Check for external changes or write errors.";
    return false;
  }

  return true;
}

bool ActorDocument::save() {
  rpgm::DatabaseSave batch;
  if (!stage(batch)) {
    return false;
  }

  if (!batch.commit()) {
    m_error = "Cannot replace Actors.json. Check for external changes or write errors.";
    return false;
  }

  return true;
}
} // namespace ProjectFiles
