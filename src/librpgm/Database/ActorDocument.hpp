#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace ProjectFiles {
class ActorDocument {
public:
  struct Record {
    size_t index{};
    std::string name, nickname, profile, note;
    int classId = 1, initialLevel = 1, maxLevel = 99;
    bool operator==(const Record&) const = default;
  };

  bool load(const std::filesystem::path& file);
  bool save();
  void discard();
  [[nodiscard]] const std::vector<Record>& records() const { return m_records; }
  [[nodiscard]] bool isModified() const { return m_records != m_saved; }
  [[nodiscard]] bool canUndo() const { return !m_undo.empty(); }
  [[nodiscard]] bool canRedo() const { return !m_redo.empty(); }
  [[nodiscard]] const std::string& error() const { return m_error; }
  bool update(size_t row, Record record);
  // Return the affected row so a view can follow changes across selections.
  int undo(bool redo = false);

private:
  struct Change {
    size_t row;
    Record previous;
  };
  std::filesystem::path m_file;
  std::string m_source, m_error;
  std::vector<Record> m_records, m_saved;
  std::vector<Change> m_undo, m_redo;
};
} // namespace ProjectFiles
