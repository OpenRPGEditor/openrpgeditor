#include "Database/ActorDocument.hpp"
#include <chrono>
#include <fstream>
#include <limits>
#include <nlohmann/json.hpp>

namespace ProjectFiles {
namespace {
using Json = nlohmann::ordered_json;
namespace fs = std::filesystem;

bool read(const fs::path& path, std::string& bytes) {
  std::error_code ec;
  if (!fs::is_regular_file(fs::symlink_status(path, ec)) || ec)
    return false;
  std::ifstream file(path, std::ios::binary | std::ios::ate);
  if (!file || file.tellg() < 0)
    return false;
  bytes.resize(static_cast<size_t>(file.tellg()));
  return bool(file.seekg(0).read(bytes.data(), std::streamsize(bytes.size())));
}

bool valid(const ActorDocument::Record& actor) { return actor.classId > 0 && actor.initialLevel >= 1 && actor.initialLevel <= actor.maxLevel && actor.maxLevel <= 99; }
} // namespace

bool ActorDocument::load(const fs::path& file) {
  m_error = "Could not read Actors.json.";
  std::string bytes;
  if (!read(file, bytes))
    return false;
  m_error = "Invalid actor data in Actors.json.";
  const auto data = Json::parse(bytes, nullptr, false);
  if (!data.is_array())
    return false;
  std::vector<Record> records;
  for (size_t index = 0; index < data.size(); ++index) {
    const auto& entry = data[index];
    if (entry.is_null())
      continue;
    if (!entry.is_object() || !entry.contains("name") || !entry.contains("classId") || !entry.contains("initialLevel"))
      return false;
    for (const char* key : {"name", "nickname", "profile", "note"})
      if (entry.contains(key) && !entry[key].is_string())
        return false;
    for (const char* key : {"classId", "initialLevel", "maxLevel"})
      if (entry.contains(key) && (!entry[key].is_number_integer() || entry[key] < 1 || entry[key] > std::numeric_limits<int>::max()))
        return false;
    Record actor{index,
                 entry.value("name", ""),
                 entry.value("nickname", ""),
                 entry.value("profile", ""),
                 entry.value("note", ""),
                 entry.value("classId", 1),
                 entry.value("initialLevel", 1),
                 entry.value("maxLevel", 99)};
    if (!valid(actor))
      return false;
    records.push_back(std::move(actor));
  }
  m_file = file;
  m_source = std::move(bytes);
  m_saved = std::move(records);
  discard();
  m_error.clear();
  return true;
}

void ActorDocument::discard() {
  m_records = m_saved;
  m_modified = false;
  m_undo.clear();
  m_redo.clear();
}

bool ActorDocument::update(size_t row, Record record) {
  if (row >= m_records.size() || record.index != m_records[row].index || !valid(record))
    return false;
  if (record == m_records[row])
    return true;
  if (m_undo.size() == 256)
    m_undo.erase(m_undo.begin());
  m_undo.push_back({row, std::move(m_records[row])});
  m_records[row] = std::move(record);
  m_modified = m_records != m_saved;
  m_redo.clear();
  return true;
}

int ActorDocument::undo(bool redo) {
  auto& source = redo ? m_redo : m_undo;
  auto& target = redo ? m_undo : m_redo;
  if (source.empty())
    return -1;
  auto& change = source.back();
  const auto row = change.row;
  std::swap(m_records[row], change.previous);
  m_modified = m_records != m_saved;
  target.push_back(std::move(change));
  source.pop_back();
  return int(row);
}

bool ActorDocument::save() {
  m_error.clear();
  if (!isModified())
    return true;
  // Keep null slots, plugin fields, equipment and the original key order.
  auto data = Json::parse(m_source, nullptr, false);
  for (size_t row = 0; row < m_records.size(); ++row) {
    const auto& actor = m_records[row];
    auto& target = data[actor.index];
    const auto patch = [&](const char* key, auto member) {
      if (actor.*member != m_saved[row].*member)
        target[key] = actor.*member;
    };
    patch("name", &Record::name);
    patch("nickname", &Record::nickname);
    patch("note", &Record::note);
    patch("profile", &Record::profile);
    patch("classId", &Record::classId);
    patch("initialLevel", &Record::initialLevel);
    patch("maxLevel", &Record::maxLevel);
  }
  const auto bytes = data.dump(-1, ' ', false, Json::error_handler_t::replace);
  if (Json::parse(bytes, nullptr, false) != data) {
    m_error = "Actor text contains invalid data.";
    return false;
  }
  auto temporary = m_file;
  temporary += ".saving-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
  std::ofstream output(temporary, std::ios::binary | std::ios::noreplace);
  if (!output) {
    m_error = "Cannot create a temporary actor file.";
    return false;
  }
  output << bytes;
  output.close();
  std::string current;
  std::error_code ec;
  if (!output)
    m_error = "Could not write Actors.json.";
  else if (!read(m_file, current) || current != m_source)
    m_error = "Actors.json changed outside the editor. Reload before saving.";
  else if (fs::rename(temporary, m_file, ec); ec)
    m_error = "Could not replace Actors.json.";
  if (!m_error.empty()) {
    fs::remove(temporary, ec);
    return false;
  }
  m_source = bytes;
  m_saved = m_records;
  m_modified = false;
  return true;
}
} // namespace ProjectFiles
