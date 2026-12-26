#include "Database/ActorDocument.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Utils/AtomicFile.hpp"
#include <algorithm>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <limits>
#include <nlohmann/json.hpp>
#include <optional>
#include <utility>
#include <vector>

namespace ProjectFiles {
namespace {
using Json = nlohmann::ordered_json;
namespace fs = std::filesystem;

bool read(const fs::path& path, std::string& bytes) {
  std::error_code ec;
  if (!fs::is_regular_file(fs::symlink_status(path, ec)) || ec) {
    return false;
  }

  std::ifstream file(path, std::ios::binary | std::ios::ate);
  if (!file || file.tellg() < 0) {
    return false;
  }

  bytes.resize(static_cast<size_t>(file.tellg()));
  return bool(file.seekg(0).read(bytes.data(), std::streamsize(bytes.size())));
}

bool valid(const ActorDocument::Record& actor) {
  return actor.classId > 0 && actor.initialLevel >= 1 && actor.initialLevel <= actor.maxLevel && actor.maxLevel <= 99;
}

bool integer(const Json& value, int minimum = 0, int maximum = std::numeric_limits<int>::max()) {
  if (value.is_number_unsigned()) {
    return value.get<uint64_t>() >= uint64_t(minimum) && value.get<uint64_t>() <= uint64_t(maximum);
  }

  return value.is_number_integer() && value >= minimum && value <= maximum;
}

bool validTraits(const Json& traits) {
  if (!traits.is_array()) {
    return false;
  }

  for (const auto& trait : traits) {
    if (!trait.is_object() || !trait.contains("code") || !integer(trait["code"]) || !trait.contains("dataId") || !integer(trait["dataId"]) || !trait.contains("value") || !trait["value"].is_number()) {
      return false;
    }
  }

  return true;
}

// Clipboard data can come from any application. Reject malformed built-in
// fields before replacing any rows, leaving plugin-defined fields untouched.
bool transferable(const Json& entry) {
  if (!entry.is_object() || (entry.contains("id") && !integer(entry["id"]))) {
    return false;
  }

  for (const auto* key : {"faceName", "characterName", "battlerName"}) {
    if (entry.contains(key) && !entry[key].is_string()) {
      return false;
    }
  }

  for (const auto* key : {"faceIndex", "characterIndex"}) {
    if (entry.contains(key) && !integer(entry[key], 0, 7)) {
      return false;
    }
  }

  if (entry.contains("equips")) {
    const auto& equips = entry["equips"];
    if (!equips.is_array() || !std::ranges::all_of(equips, [](const Json& item) {
          return integer(item);
        })) {
      return false;
    }
  }

  return !entry.contains("traits") || validTraits(entry["traits"]);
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
  return graphic == Face ? "faceIndex" : graphic == Character ? "characterIndex" : nullptr;
}
} // namespace

std::string ActorDocument::Record::image(Graphic graphic) const {
  const auto* key = imageKey(graphic);
  if (key && original.contains(key) && original[key].is_string()) {
    return original[key].get<std::string>();
  }

  return {};
}

int ActorDocument::Record::imageIndex(Graphic graphic) const {
  const auto* key = indexKey(graphic);
  return key && original.contains(key) && integer(original[key], 0, 7) ? original[key].get<int>() : 0;
}

int ActorDocument::Record::equipment(size_t slot) const {
  if (!original.contains("equips")) {
    return 0;
  }

  const auto& equipment = original["equips"];
  return equipment.is_array() && slot < equipment.size() && integer(equipment[slot]) ? equipment[slot].get<int>() : 0;
}

const Json& ActorDocument::Record::traits() const {
  static const auto empty = Json::array();
  return original.contains("traits") && original["traits"].is_array() ? original["traits"] : empty;
}

bool ActorDocument::setImage(size_t row, Graphic graphic, std::string name, int index) {
  const auto* key = imageKey(graphic);
  const auto* slot = indexKey(graphic);
  if (row >= m_records.size() || !key || index < 0 || index > 7 || (!slot && index != 0)) {
    return false;
  }

  if (name.empty()) {
    index = 0;
  }

  auto actor = m_records[row];
  if (actor.image(graphic) == name && actor.imageIndex(graphic) == index) {
    return true;
  }

  actor.original[key] = std::move(name);
  if (slot) {
    actor.original[slot] = index;
  }

  replace(row, {std::move(actor)});
  return true;
}

bool ActorDocument::setEquipment(size_t row, size_t slot, int id, size_t slotCount) {
  if (row >= m_records.size() || id < 0 || slot >= slotCount) {
    return false;
  }

  auto actor = m_records[row];
  if (actor.equipment(slot) == id) {
    return true;
  }

  auto& equipment = actor.original["equips"];
  if (equipment.is_null()) {
    equipment = Json::array();
  }

  if (!equipment.is_array()) {
    return false;
  }

  while (equipment.size() <= slot) {
    equipment.push_back(0);
  }

  equipment[slot] = id;
  replace(row, {std::move(actor)});
  return true;
}

bool ActorDocument::setTraits(size_t row, Json traits) {
  if (row >= m_records.size() || !validTraits(traits)) {
    return false;
  }

  auto actor = m_records[row];
  if (actor.traits() == traits) {
    return true;
  }

  actor.original["traits"] = std::move(traits);
  replace(row, {std::move(actor)});
  return true;
}

bool ActorDocument::decode(const Json& entry, size_t index, Record& actor) {
  if (!entry.is_object() || !entry.contains("name") || !entry.contains("classId") || !entry.contains("initialLevel")) {
    return false;
  }

  for (const char* key : {"name", "nickname", "profile", "note"}) {
    if (entry.contains(key) && !entry[key].is_string()) {
      return false;
    }
  }

  for (const char* key : {"classId", "initialLevel", "maxLevel"}) {
    if (entry.contains(key) && !integer(entry[key], 1)) {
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
  entry["name"] = actor.name;
  entry["classId"] = actor.classId;
  entry["initialLevel"] = actor.initialLevel;
  if (entry.contains("nickname") || !actor.nickname.empty()) {
    entry["nickname"] = actor.nickname;
  }

  if (entry.contains("note") || !actor.note.empty()) {
    entry["note"] = actor.note;
  }

  if (entry.contains("profile") || !actor.profile.empty()) {
    entry["profile"] = actor.profile;
  }

  if (entry.contains("maxLevel") || actor.maxLevel != 99) {
    entry["maxLevel"] = actor.maxLevel;
  }

  return entry;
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
    const auto& entry = data[index];
    if (entry.is_null()) {
      continue;
    }

    Record actor;
    if (!decode(entry, index, actor)) {
      return false;
    }

    records.push_back(std::move(actor));
  }

  m_file = file;
  m_source = input->source();
  if (reload) {
    if (auto* documents = rpgm::activeDocuments(file.parent_path())) {
      documents->publish(file, input);
    }
  }

  m_savedMaximum = data.empty() ? 0 : static_cast<int>(data.size() - 1);
  m_saved = std::move(records);
  reset(reload);
  m_error.clear();
  return true;
}

void ActorDocument::discard() {
  reset(m_modified);
}

void ActorDocument::reset(bool syncNames) {
  m_maximum = m_savedMaximum;
  m_records = m_saved;
  if (syncNames) {
    for (const auto& actor : m_records) {
      rpgm::syncRecordName(m_file, actor.index, actor.name);
    }
  }

  m_modified = false;
  m_undo.clear();
  m_redo.clear();
}

bool ActorDocument::update(size_t row, Record record) {
  if (row >= m_records.size() || record.index != m_records[row].index || !valid(record)) {
    return false;
  }

  // Typed edits must retain every field this editor does not expose.
  record.original = m_records[row].original;
  if (record != m_records[row]) {
    std::vector<Record> replacement;
    replacement.push_back(std::move(record));
    replace(row, std::move(replacement));
  }

  return true;
}

Json ActorDocument::copy(size_t row) const {
  if (row >= m_records.size()) {
    return {};
  }

  auto entry = encode(m_records[row]);
  entry["id"] = m_records[row].index;
  return Json::array({std::move(entry)});
}

bool ActorDocument::paste(size_t row, const Json& actors) {
  if (!actors.is_array() || actors.empty() || row >= m_records.size() || actors.size() > m_records.size() - row) {
    return false;
  }

  std::vector<Record> replacements;
  replacements.reserve(actors.size());
  for (const auto& source : actors) {
    const auto& current = m_records[row + replacements.size()];
    Record actor;
    if (current.index != m_records[row].index + replacements.size() || !transferable(source) || !decode(source, current.index, actor)) {
      return false;
    }

    actor.original["id"] = current.index;
    // Copy normalizes the id and captures unsaved edits. Preserve the
    // original snapshot when pasting back over the same actor.
    auto existing = encode(current);
    existing["id"] = current.index;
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

  if (count == m_maximum) {
    return true;
  }

  // A sparse file's last ID can exceed its number of visible actors.
  const auto first = std::ranges::upper_bound(m_records, static_cast<size_t>(count), {}, &Record::index);
  Change change{.row = static_cast<size_t>(first - m_records.begin()), .previous = {}, .maximum = count};
  if (count > m_maximum) {
    change.previous.reserve(static_cast<size_t>(count - m_maximum));
    for (int slot = m_maximum; slot < count; ++slot) {
      auto& actor = change.previous.emplace_back();
      actor.index = static_cast<size_t>(slot) + 1;
      actor.original = blankActor();
      actor.original.emplace("id", actor.index);
    }
  }

  apply(std::move(change));
  return true;
}

void ActorDocument::exchange(Change& change) {
  if (change.maximum.has_value()) {
    // Only the tail moves between the document and the history entry.
    if (*change.maximum < m_maximum) {
      const auto first = m_records.begin() + static_cast<std::ptrdiff_t>(change.row);
      change.previous.assign(std::make_move_iterator(first), std::make_move_iterator(m_records.end()));
      m_records.erase(first, m_records.end());
    } else {
      m_records.insert(m_records.end(), std::make_move_iterator(change.previous.begin()), std::make_move_iterator(change.previous.end()));
      change.previous.clear();
    }

    std::swap(m_maximum, *change.maximum);
  } else {
    auto current = m_records.begin() + static_cast<std::ptrdiff_t>(change.row);
    for (auto& previous : change.previous) {
      auto& actor = *current++;
      std::swap(previous, actor);
      if (previous.name != actor.name) {
        rpgm::syncRecordName(m_file, actor.index, actor.name);
      }
    }
  }

  m_modified = m_maximum != m_savedMaximum || m_records != m_saved;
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
  const auto first = m_records.begin() + static_cast<std::ptrdiff_t>(row);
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
  const auto row = m_records.empty() ? 0 : std::min(change.row, m_records.size() - 1);
  target.push_back(std::move(change));
  source.pop_back();
  return static_cast<int>(row);
}

void ActorDocument::overlay(Json& data) const {
  if (!m_modified || !data.is_array()) {
    return;
  }

  // Undo can restore holes in a range that was filled and saved since.
  auto& slots = data.get_ref<Json::array_t&>();
  slots.clear();
  slots.resize(static_cast<size_t>(m_maximum) + 1);
  for (const auto& actor : m_records) {
    slots.at(actor.index) = encode(actor);
  }
}

bool ActorDocument::save() {
  m_error.clear();
  if (!isModified()) {
    return true;
  }

  // Keep null slots, plugin fields, equipment and the original key order.
  auto data = Json::parse(m_source, nullptr, false);
  overlay(data);

  const auto bytes = data.dump(-1, ' ', false, Json::error_handler_t::replace);
  if (Json::parse(bytes, nullptr, false) != data) {
    m_error = "Actor text contains invalid data.";
    return false;
  }

  rpgm::AtomicFile output(m_file);
  std::string current;
  if (!read(m_file, current) || current != m_source) {
    m_error = "Actors.json changed outside the editor. Reload before saving.";
  } else if (!output.stage(bytes)) {
    m_error = "Could not write Actors.json.";
  } else if (!read(m_file, current) || current != m_source) {
    m_error = "Actors.json changed outside the editor. Reload before saving.";
  } else if (!output.commit()) {
    m_error = "Could not replace Actors.json.";
  }

  if (!m_error.empty()) {
    return false;
  }

  rpgm::commitDocument(m_file, data, bytes);
  m_source = bytes;
  m_savedMaximum = m_maximum;
  m_saved = m_records;
  m_modified = false;
  return true;
}
} // namespace ProjectFiles
