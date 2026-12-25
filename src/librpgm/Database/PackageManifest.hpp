#pragma once

#include <filesystem>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>

namespace ProjectFiles {

class PackageManifest {
public:
  // Pass the path to package.json. Missing files start as an empty object.
  [[nodiscard]] bool open(const std::filesystem::path& packageFile);
  // Only call after the user confirms recovery of a validated project.
  [[nodiscard]] bool regenerate(std::string_view title, bool mz, int width, int height);

  [[nodiscard]] bool malformed() const noexcept {
    return m_malformed;
  }

  [[nodiscard]] bool exists() const noexcept {
    return m_original.has_value();
  }

  [[nodiscard]] const nlohmann::ordered_json& document() const noexcept {
    return m_document;
  }

  [[nodiscard]] const std::string& error() const noexcept {
    return m_error;
  }

  // Edit a copy of document() to keep extensions and the original key order.
  [[nodiscard]] bool validate(const nlohmann::ordered_json& candidate);
  [[nodiscard]] bool save(const nlohmann::ordered_json& candidate);

private:
  std::filesystem::path m_path;
  std::optional<std::string> m_original;
  nlohmann::ordered_json m_document = nlohmann::ordered_json::object();
  bool m_malformed{};
  std::string m_error;
};

} // namespace ProjectFiles
