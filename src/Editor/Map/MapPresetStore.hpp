#pragma once
#include "glacier/core/Image.hpp"
#include <filesystem>
#include <nlohmann/json.hpp>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace editor {
class MapPresetStore {
public:
  using Json = nlohmann::ordered_json;

  struct Entry {
    std::string id;
    std::string name;
    std::string description;
    int width{};
    int height{};
    int tilesetId{};
    bool mz{};
    bool operator==(const Entry&) const = default;
  };

  struct Contents {
    Json map;
    glacier::Image preview;
  };

  MapPresetStore();
  explicit MapPresetStore(std::filesystem::path configDirectory);
  [[nodiscard]] std::vector<Entry> entries() const;
  [[nodiscard]] std::optional<Contents> load(const Entry& entry) const;
  [[nodiscard]] bool save(const Json& map, std::string_view name, std::string_view description, bool mz, std::span<const uint8_t> png) const;
  [[nodiscard]] static glacier::Image preview(std::span<const uint8_t> png);
  [[nodiscard]] static bool validName(std::string_view name);
  [[nodiscard]] static bool validDescription(std::string_view text);

private:
  [[nodiscard]] std::filesystem::path directory(bool create) const;
  std::filesystem::path m_config;
};
} // namespace editor
