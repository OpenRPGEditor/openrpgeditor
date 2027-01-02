#include "Editor/Map/RegionDefinitions.hpp"
#include "Database/JsonFormat.hpp"

#include "glacier/core/Translation.hpp"
#include <charconv>
#include <format>
#include <fstream>
#include <nlohmann/json.hpp>

namespace editor {
namespace {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;

bool validId(int id) {
  return id > 0 && id <= 255;
}

// Missing metadata is normal. Reject links and unreadable files so an
// inaccessible original is never treated as an empty set of definitions.
bool read(const fs::path& file, std::optional<std::string>& bytes) {
  std::error_code ec;
  const auto parent = fs::symlink_status(file.parent_path(), ec).type();
  if (parent == fs::file_type::not_found) {
    return true;
  }

  if (ec || parent != fs::file_type::directory) {
    return false;
  }

  const auto type = fs::symlink_status(file, ec).type();
  if (type == fs::file_type::not_found) {
    return true;
  }

  if (ec || type != fs::file_type::regular) {
    return false;
  }

  std::ifstream input(file, std::ios::binary | std::ios::ate);
  const auto length = input.tellg();
  if (length < 0) {
    return false;
  }

  bytes.emplace(size_t(length), '\0');
  input.seekg(0);
  return bool(input.read(bytes->data(), length));
}
} // namespace

RegionDefinitions::RegionDefinitions(const RegionDefinitions& other)
: m_current(other.m_current)
, m_saved(other.m_current)
, m_writable(other.m_writable)
, m_error(other.m_error) {}

RegionDefinitions& RegionDefinitions::operator=(const RegionDefinitions& other) {
  if (this != &other) {
    *this = RegionDefinitions(other);
  }

  return *this;
}

const std::string& RegionDefinitions::name(int id) const {
  return (*m_current)[validId(id) ? id : 0].name;
}

std::optional<uint32_t> RegionDefinitions::color(int id) const {
  return validId(id) ? (*m_current)[id].color : std::nullopt;
}

bool RegionDefinitions::setName(int id, std::string name) {
  if (!m_writable || !validId(id) || name.contains('\0') || name == this->name(id)) {
    return false;
  }

  auto next = std::make_shared<Entries>(*m_current);
  (*next)[id].name = std::move(name);
  return change(std::move(next));
}

bool RegionDefinitions::setColor(int id, std::optional<uint32_t> rgb) {
  if (!m_writable || !validId(id) || rgb > 0xffffffu || rgb == color(id)) {
    return false;
  }

  auto next = std::make_shared<Entries>(*m_current);
  (*next)[id].color = rgb;
  return change(std::move(next));
}

bool RegionDefinitions::apply(const RegionDefinitions& edited) {
  return m_writable && edited.m_saved == m_current && edited.isModified() && change(edited.m_current);
}

bool RegionDefinitions::isModified() const {
  return m_current != m_saved && *m_current != *m_saved;
}

bool RegionDefinitions::change(Revision next) {
  if (m_undo.size() == 128) {
    m_undo.pop_front();
  }

  m_undo.push_back(std::move(m_current));
  m_current = std::move(next);
  m_redo.clear();
  return true;
}

bool RegionDefinitions::undo() {
  if (!canUndo()) {
    return false;
  }

  m_redo.push_back(std::move(m_current));
  m_current = std::move(m_undo.back());
  m_undo.pop_back();
  return true;
}

bool RegionDefinitions::redo() {
  if (!canRedo()) {
    return false;
  }

  m_undo.push_back(std::move(m_current));
  m_current = std::move(m_redo.back());
  m_redo.pop_back();
  return true;
}

bool RegionDefinitions::open(const fs::path& file, int mapId) {
  m_file = file;
  m_mapId = mapId;
  m_error = glacier::trFormat("Could not read {}. Region definitions are read-only.", file.filename().string());
  if (mapId <= 0 || !read(file, m_original)) {
    return false;
  }

  if (m_original) {
    const auto data = Json::parse(*m_original, nullptr, false);
    if (!data.is_object() || !data.contains("mapId") || !data["mapId"].is_number_integer() || data["mapId"] != mapId || !data.contains("regions") || !data["regions"].is_object()) {
      return false;
    }

    auto entries = std::make_shared<Entries>();
    for (const auto& [key, value] : data["regions"].items()) {
      int id{};
      const auto end = key.data() + key.size();
      const auto parsed = std::from_chars(key.data(), end, id);
      if (parsed.ec != std::errc{} || parsed.ptr != end || !validId(id) || key.front() == '0' || !value.is_object()) {
        return false;
      }

      auto& region = (*entries)[id];
      if (value.contains("name")) {
        if (!value["name"].is_string()) {
          return false;
        }

        region.name = value["name"].get<std::string>();
      }

      if (value.contains("color")) {
        const auto& rgb = value["color"];
        if (!rgb.is_number_integer() || rgb < 0 || rgb > 0xffffff) {
          return false;
        }

        region.color = rgb.get<uint32_t>();
      }
    }

    m_current = m_saved = std::move(entries);
  }

  m_error.clear();
  m_writable = true;
  return true;
}

bool RegionDefinitions::unchanged() const {
  std::optional<std::string> disk;
  return read(m_file, disk) && disk == m_original;
}

std::unique_ptr<RegionDefinitions::Pending> RegionDefinitions::stage(const fs::path& file, int mapId) {
  if (!m_writable || mapId != m_mapId || m_file != file || !unchanged()) {
    return {};
  }

  auto data = m_original ? Json::parse(*m_original, nullptr, false) : Json{{"mapId", mapId}, {"regions", Json::object()}};
  auto& regions = data["regions"];
  for (int id = 1; id <= 255; ++id) {
    const auto& entry = (*m_current)[id];
    if (entry == (*m_saved)[id]) {
      continue;
    }

    const auto key = std::to_string(id);
    auto& item = regions[key];
    if (item.is_null()) {
      item = Json::object();
    }

    if (entry.name.empty()) {
      item.erase("name");
    } else {
      item["name"] = entry.name;
    }

    if (entry.color) {
      item["color"] = *entry.color;
    } else {
      item.erase("color");
    }

    if (item.empty()) {
      regions.erase(key);
    }
  }

  auto pending = std::make_unique<Pending>(file);
  pending->bytes = data.dump(rpgm::jsonIndent(file), ' ', false, Json::error_handler_t::replace) + "\n";
  if (Json::parse(pending->bytes, nullptr, false) != data || !unchanged() || !pending->output.stage(pending->bytes) || !unchanged()) {
    return {};
  }

  return pending;
}

bool RegionDefinitions::commit(Pending& pending) {
  if (!unchanged() || !pending.output.commit(m_original ? rpgm::AtomicFile::Mode::Replace : rpgm::AtomicFile::Mode::Create)) {
    return false;
  }

  m_original = std::move(pending.bytes);
  m_saved = m_current;
  return true;
}
} // namespace editor
