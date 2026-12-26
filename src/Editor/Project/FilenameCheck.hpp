#ifndef ORE_FILENAME_CHECK_HPP
#define ORE_FILENAME_CHECK_HPP

#include "Editor/Project/PluginExtensions.hpp"
#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace rpgm {
class DatabaseDocuments;
}

struct Plugin;

namespace editor {
class FilenameCheck {
public:
  struct Issue {
    std::string file;
    std::string pointer;
    std::string current;
    std::string suggested;
    std::string message;
    bool editable{};
    bool rename{};
  };

  FilenameCheck();
  ~FilenameCheck();
  void setProject(std::shared_ptr<rpgm::DatabaseDocuments> documents, bool mz, std::vector<int> ids);
  void setProject(std::shared_ptr<rpgm::DatabaseDocuments> documents, bool mz, std::vector<int> ids, std::span<const Plugin> plugins);
  FilenameCheck(const FilenameCheck&) = delete;
  FilenameCheck& operator=(const FilenameCheck&) = delete;
  FilenameCheck(FilenameCheck&&) = delete;
  FilenameCheck& operator=(FilenameCheck&&) = delete;
  void clear();
  void scanPlugins();
  void addEditorExtension(std::string_view plugin, std::string_view extension);
  [[nodiscard]] const std::vector<PluginExtensions::Candidate>& candidates() const;
  [[nodiscard]] bool registered(std::string_view extension) const;
  [[nodiscard]] bool canRegister(std::string_view extension) const;
  void setRegistered(std::string_view extension, bool enabled);
  void rescan();
  bool update();
  // Apply all unambiguous reference fixes in the selected database document.
  [[nodiscard]] bool applySuggestedReferences(std::size_t row);
  bool apply(std::size_t row, std::string_view replacement);
  [[nodiscard]] const std::vector<Issue>& issues() const;
  [[nodiscard]] std::string_view status() const;
  [[nodiscard]] bool busy() const;
  [[nodiscard]] bool changed() const;

private:
  bool applyReferences(std::size_t row, std::string_view replacement, bool batch);
  struct Impl;
  std::unique_ptr<Impl> m_state;
};
} // namespace editor

#endif
