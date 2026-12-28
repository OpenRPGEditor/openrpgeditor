#include "Editor/Map/MapPresetStore.hpp"
#include "Editor/Map/MapOperations.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "glacier/core/SettingsManager.hpp"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <png.h>
#include <string_view>

namespace editor {
namespace {
namespace fs = std::filesystem;
using Json = MapPresetStore::Json;
constexpr size_t MAXIMUM_MAP_SIZE = 64 * 1024 * 1024;
constexpr size_t MAXIMUM_PREVIEW_SIZE = 16 * 1024 * 1024;

// Directory names are opaque. User captions and paths in imported metadata
// never participate in file lookup.
bool validId(std::string_view id) {
  return id.starts_with("map-") && id.size() > 4 && id.size() <= 24 && id.find_first_not_of("0123456789", 4) == id.npos;
}

bool regular(const fs::path& file) {
  std::error_code ec;
  return fs::is_regular_file(fs::symlink_status(file, ec));
}

std::string read(const fs::path& file, size_t limit) {
  if (!regular(file)) {
    return {};
  }

  std::error_code ec;
  const auto size = fs::file_size(file, ec);
  if (ec || !size || size > limit) {
    return {};
  }

  std::ifstream in(file, std::ios::binary);
  std::string bytes(size, '\0');
  if (!in.read(bytes.data(), bytes.size()) || in.peek() != std::ifstream::traits_type::eof() || in.bad()) {
    return {};
  }

  return bytes;
}

bool write(const fs::path& file, std::string_view bytes) {
  std::ofstream stream(file, std::ios::binary);
  stream.write(bytes.data(), bytes.size());
  stream.close();
  return bool(stream);
}

std::optional<MapPresetStore::Entry> metadata(const fs::path& folder, const std::string& id) {
  std::error_code ec;
  if (!fs::is_directory(fs::symlink_status(folder, ec)) || !regular(folder / "map.json") || !regular(folder / "preview.png")) {
    return {};
  }

  const auto json = Json::parse(read(folder / "metadata.json", 16384), nullptr, false);
  if (!json.is_object() || !json.contains("version") || json["version"] != 1) {
    return {};
  }

  for (auto key : {"name", "format"}) {
    if (!json.contains(key) || !json[key].is_string()) {
      return {};
    }
  }

  for (const std::string_view key : {"width", "height", "tilesetId"}) {
    const auto value = json.find(key);
    const int maximum = key == "tilesetId" ? ObjectLimits::UNLIMITED : 9999;
    if (value == json.end() || !value->is_number_integer() || *value < 1 || *value > maximum) {
      return {};
    }
  }

  if (json.contains("description") && !json["description"].is_string()) {
    return {};
  }

  if (json["format"] != "MV" && json["format"] != "MZ") {
    return {};
  }

  MapPresetStore::Entry entry{
      id, json["name"].get<std::string>(), json.value("description", ""), json["width"].get<int>(), json["height"].get<int>(), json["tilesetId"].get<int>(), json["format"] == "MZ"};
  if (!MapPresetStore::validName(entry.name) || !MapPresetStore::validDescription(entry.description)) {
    return {};
  }

  return entry;
}

bool singleLine(std::string_view text) {
  return std::ranges::none_of(text, [](unsigned char c) {
    return c < 32 || c == 127;
  });
}
} // namespace

MapPresetStore::MapPresetStore()
: MapPresetStore(glacier::SettingsManager("OpenRPGEditor", "OpenRPGEditor").configDirectory()) {}

MapPresetStore::MapPresetStore(fs::path configDirectory)
: m_config(std::move(configDirectory)) {}

fs::path MapPresetStore::directory(bool create) const {
  if (m_config.empty()) {
    return {};
  }

  std::error_code ec;
  if (create) {
    fs::create_directories(m_config, ec);
  }

  if (ec || !fs::is_directory(m_config, ec)) {
    return {};
  }

  auto path = m_config;
  for (auto child : {"presets", "maps"}) {
    path /= child;
    if (create) {
      fs::create_directory(path, ec);
    }

    if (ec || !fs::is_directory(fs::symlink_status(path, ec))) {
      return {};
    }
  }

  return path;
}

bool MapPresetStore::validName(std::string_view name) {
  return name.size() <= 256 && name.find_first_not_of(' ') != name.npos && singleLine(name);
}

bool MapPresetStore::validDescription(std::string_view text) {
  return text.size() <= 2048 && singleLine(text);
}

glacier::Image MapPresetStore::preview(std::span<const uint8_t> bytes) {
  if (bytes.empty() || bytes.size() > MAXIMUM_PREVIEW_SIZE) {
    return {};
  }

  png_image png{};
  png.version = PNG_IMAGE_VERSION;
  const auto cleanup = std::unique_ptr<png_image, decltype(&png_image_free)>(&png, png_image_free);
  if (!png_image_begin_read_from_memory(&png, bytes.data(), bytes.size()) || png.width > 4096 || png.height > 4096) {
    return {};
  }

  png.format = PNG_FORMAT_RGBA;
  std::vector<uint8_t> pixels(PNG_IMAGE_SIZE(png));
  if (!png_image_finish_read(&png, nullptr, pixels.data(), 0, nullptr)) {
    return {};
  }

  return glacier::Image::fromRGBA8(png.width, png.height, pixels);
}

std::vector<MapPresetStore::Entry> MapPresetStore::entries() const {
  std::vector<Entry> result;
  const auto root = directory(false);
  if (root.empty()) {
    return result;
  }

  std::error_code ec;
  for (fs::directory_iterator it(root, ec); !ec && it != fs::directory_iterator{}; it.increment(ec)) {
    const auto name = it->path().filename().u8string();
    const std::string id(name.begin(), name.end());
    if (!validId(id)) {
      continue;
    }

    if (auto item = metadata(it->path(), id)) {
      result.push_back(std::move(*item));
    }
  }

  std::ranges::sort(result, [](const Entry& a, const Entry& b) {
    return a.name == b.name ? a.id > b.id : a.name < b.name;
  });

  return result;
}

std::optional<MapPresetStore::Contents> MapPresetStore::load(const Entry& entry) const {
  const auto root = directory(false);
  if (root.empty() || !validId(entry.id)) {
    return {};
  }

  const auto folder = root / entry.id;
  if (metadata(folder, entry.id) != entry) {
    return {};
  }

  auto map = Json::parse(read(folder / "map.json", MAXIMUM_MAP_SIZE), nullptr, false);
  if (!MapOperations::valid(map) || map["width"] != entry.width || map["height"] != entry.height || map["tilesetId"] != entry.tilesetId) {
    return {};
  }

  const auto bytes = read(folder / "preview.png", MAXIMUM_PREVIEW_SIZE);
  auto image = preview({reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size()});
  if (image.isNull()) {
    return {};
  }

  return Contents{std::move(map), std::move(image)};
}

bool MapPresetStore::save(const Json& map, std::string_view name, std::string_view description, bool mz, std::span<const uint8_t> png) const {
  if (!validName(name) || !validDescription(description) || !MapOperations::valid(map) || preview(png).isNull()) {
    return false;
  }

  Json info{{"version", 1}, {"name", name}, {"format", mz ? "MZ" : "MV"}, {"width", map["width"]}, {"height", map["height"]}, {"tilesetId", map["tilesetId"]}};
  if (!description.empty()) {
    info["description"] = description;
  }

  const auto data = map.dump(-1, ' ', false, Json::error_handler_t::replace);
  const auto attributes = info.dump(2, ' ', false, Json::error_handler_t::replace);
  if (data.size() > MAXIMUM_MAP_SIZE || Json::parse(data, nullptr, false) != map || Json::parse(attributes, nullptr, false) != info) {
    return false;
  }

  const auto root = directory(true);
  if (root.empty()) {
    return false;
  }

  // A single sibling rename publishes all three files. A process interrupted
  // during staging leaves no visible preset and never replaces another save.
  auto stamp = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
  for (int attempt = 0; attempt < 64; ++attempt) {
    std::error_code ec;
    const auto id = "map-" + std::to_string(stamp + attempt);
    const auto stage = root / (".pending-" + id);
    const auto target = root / id;
    if (!fs::create_directory(stage, ec)) {
      if (ec) {
        return false;
      }

      continue;
    }

    if (fs::symlink_status(target, ec).type() != fs::file_type::not_found) {
      fs::remove(stage, ec);
      continue;
    }

    if (write(stage / "map.json", data) && write(stage / "metadata.json", attributes) && write(stage / "preview.png", {reinterpret_cast<const char*>(png.data()), png.size()})) {
      fs::rename(stage, target, ec);
      if (!ec) {
        return true;
      }
    }

    fs::remove_all(stage, ec);
    return false;
  }

  return false;
}
} // namespace editor
