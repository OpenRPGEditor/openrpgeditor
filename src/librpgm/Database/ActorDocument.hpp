#pragma once

#include <cstddef>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace ProjectFiles {
class ActorDocument {
public:
  enum class Graphic {
    Face,
    Character,
    Battler
  };

  struct Record {
    size_t index{};
    std::string name;
    std::string nickname;
    std::string profile;
    std::string note;
    int classId = 1;
    int initialLevel = 1;
    int maxLevel = 99;
    [[nodiscard]] std::string image(Graphic graphic) const;
    [[nodiscard]] int imageIndex(Graphic graphic) const;
    [[nodiscard]] int equipment(size_t slot) const;
    [[nodiscard]] const nlohmann::ordered_json& traits() const;
    bool operator==(const Record&) const = default;

  private:
    friend class ActorDocument;
    // Keep the complete source, including extension keys and their order,
    // with the row when it moves between the document and undo history.
    nlohmann::ordered_json original;
  };

  bool load(const std::filesystem::path& file, bool reload = false);
  bool save();
  void discard();

  [[nodiscard]] const std::vector<Record>& records() const {
    return m_records;
  }

  [[nodiscard]] bool isModified() const {
    return m_modified;
  }

  [[nodiscard]] bool isRecordModified(size_t row) const {
    const auto offset = static_cast<std::ptrdiff_t>(row);
    return m_modified && row < m_records.size() && (row >= m_saved.size() || *(m_records.begin() + offset) != *(m_saved.begin() + offset));
  }

  [[nodiscard]] bool canUndo() const {
    return !m_undo.empty();
  }

  [[nodiscard]] bool canRedo() const {
    return !m_redo.empty();
  }

  [[nodiscard]] const std::string& error() const {
    return m_error;
  }

  [[nodiscard]] int maximum() const {
    return m_maximum;
  }

  bool setMaximum(int count);
  void overlay(nlohmann::ordered_json& data) const;
  bool update(size_t row, Record record);
  bool setImage(size_t row, Graphic graphic, std::string name, int index = 0);
  bool setEquipment(size_t row, size_t slot, int id, size_t slotCount);
  bool setTraits(size_t row, nlohmann::ordered_json traits);
  [[nodiscard]] nlohmann::ordered_json copy(size_t row) const;
  bool paste(size_t row, const nlohmann::ordered_json& actors);
  bool clear(size_t row);
  // Return the affected row so a view can follow changes across selections.
  int undo(bool redo = false);

private:
  struct Change {
    size_t row;
    std::vector<Record> previous;
    std::optional<int> maximum;
  };

  static bool decode(const nlohmann::ordered_json& entry, size_t index, Record& actor);
  static nlohmann::ordered_json encode(const Record& actor);
  void reset(bool syncNames);
  void exchange(Change& change);
  void apply(Change change);
  void replace(size_t row, std::vector<Record> records);
  std::filesystem::path m_file;
  std::string m_source;
  std::string m_error;
  std::vector<Record> m_records;
  std::vector<Record> m_saved;
  int m_maximum{};
  int m_savedMaximum{};
  bool m_modified{};
  std::vector<Change> m_undo;
  std::vector<Change> m_redo;
};
} // namespace ProjectFiles
