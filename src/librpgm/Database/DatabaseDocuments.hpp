#pragma once
#include "Database/JsonTransaction.hpp"

#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <string_view>

struct Database;

namespace rpgm {
// Lossless inputs for the typed serializers and editors. Retain original
// bytes for conflict detection and fields belonging to engine plugins.
class DatabaseDocuments {
public:
  using Json = nlohmann::ordered_json;
  using Path = std::filesystem::path;
  using Input = std::shared_ptr<const JsonTransaction>;

  explicit DatabaseDocuments(Path directory)
  : m_directory(directory.lexically_normal()) {}

  [[nodiscard]] Input find(const Path& file) const {
    auto it = m_files.find(file.lexically_normal());
    return it == m_files.end() ? nullptr : it->second;
  }

  [[nodiscard]] static Input read(const Path& file) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(file, ec)) || ec) {
      return {};
    }

    auto next = std::make_shared<JsonTransaction>();
    if (!next->read(file, [](const Json& value) {
          return value.is_array() || value.is_object();
        })) {
      return {};
    }

    return next;
  }

  [[nodiscard]] Input open(const Path& file) {
    if (auto existing = find(file)) {
      return existing;
    }

    auto next = read(file);
    if (next) {
      publish(file, next);
    }

    return next;
  }

  void publish(const Path& file, Input next) {
    if (next) {
      m_files.insert_or_assign(file.lexically_normal(), std::move(next));
    }
  }

  // A successful reload can confirm that an optional file was deleted.
  // Existing readers keep their snapshot until they release it.
  void forgetDeleted(const Path& file) {
    m_files.erase(file.lexically_normal());
  }

  [[nodiscard]] const Json& value(const Path& file) {
    static const Json missing;
    const auto input = open(file);
    return input ? input->value() : missing;
  }

  [[nodiscard]] const Path& directory() const {
    return m_directory;
  }

private:
  Path m_directory;
  std::map<Path, Input> m_files;
};

// The project owner attaches a candidate only after validation. A failed
// open must leave the previous database and its pending work intact.
std::shared_ptr<Database> openDatabase(const std::shared_ptr<DatabaseDocuments>& documents, const std::filesystem::path& marker, bool mz, const nlohmann::ordered_json* events);
DatabaseDocuments* activeDocuments(const std::filesystem::path& directory);
// The editor owns the undo history. Keep the typed records used by command
// labels and object pickers in step without creating a second edit.
// A missing slot is distinct from a present record with an empty name.
void syncRecordName(const std::filesystem::path& file, std::size_t slot, std::optional<std::string_view> name);

inline DatabaseDocuments::Input databaseInput(const std::filesystem::path& file, bool reload = false) {
  if (!reload) {
    if (auto* documents = activeDocuments(file.parent_path())) {
      return documents->open(file);
    }
  }

  return DatabaseDocuments::read(file);
}

inline nlohmann::ordered_json databaseValue(const std::filesystem::path& file) {
  const auto input = databaseInput(file);
  return input ? input->value() : nlohmann::ordered_json{};
}

inline void commitDocument(const std::filesystem::path& file, const nlohmann::ordered_json& value, const std::string& source) {
  if (auto* documents = activeDocuments(file.parent_path())) {
    documents->publish(file, std::make_shared<JsonTransaction>(value, source));
  }
}
} // namespace rpgm
