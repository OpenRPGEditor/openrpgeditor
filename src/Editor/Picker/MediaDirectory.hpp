#pragma once

#include "glacier/core/Image.hpp"
#include "glacier/widgets/views/ListWidget.hpp"
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace editor {
// Paths are relative to one RPG Maker category. A file's engine key omits
// the extension, while its path retains the actual codec and filename.
class MediaDirectory {
public:
  enum class Type {
    Image,
    Audio,
    Effect,
  };

  struct Entry {
    std::string label;
    std::string key;
    std::filesystem::path path;
    bool folder{};
  };

  void open(const std::filesystem::path& root, std::string_view category, std::string_view selected, Type type);

  [[nodiscard]] const std::vector<Entry>& entries() const {
    return m_entries;
  }

  void addFolder(glacier::ListWidget& list, std::string label);
  void tintFolders(glacier::ListWidget& list, glacier::Color color);
  [[nodiscard]] bool enter(std::string_view label);
  [[nodiscard]] bool available(const std::filesystem::path& file) const;

  [[nodiscard]] const std::string& prefix() const {
    return m_prefix;
  }

private:
  [[nodiscard]] bool directory(std::string_view prefix) const;
  void scan();
  std::filesystem::path m_root;
  std::string m_category;
  std::string m_prefix;
  std::vector<Entry> m_entries;
  Type m_type{};
  glacier::Image m_icon;
  std::optional<glacier::Color> m_tint;
};
} // namespace editor
