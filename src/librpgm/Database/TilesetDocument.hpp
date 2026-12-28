#pragma once

#include "Utils/SignalSlot.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace ProjectFiles {
class TilesetDocument {
public:
  struct Record {
    bool operator==(const Record&) const = default;

    [[nodiscard]] int referenceId() const;

    std::string name;
    std::string note;
    int kind = 1;
    int index{};
    std::array<std::string, 9> sheets{};
    std::vector<std::uint16_t> flags;

  private:
    friend class TilesetDocument;
    size_t storedFlags{};
    std::shared_ptr<const nlohmann::ordered_json> layout;
    void trimFlags();
    [[nodiscard]] nlohmann::ordered_json record() const;
  };

  class Snapshot {
    friend class TilesetDocument;

    explicit Snapshot(const TilesetDocument& source)
    : m_records(source.m_records)
    , m_limit(source.m_limit) {}

    std::vector<Record> m_records;
    int m_limit;
  };

  [[nodiscard]] Snapshot snapshot() const {
    return Snapshot(*this);
  }

  void checkpoint(Snapshot saved);

  // An absent ID means the set of records may have changed.
  rpgmutils::signal<void(std::optional<int>)> namesChanged;

  bool load(const nlohmann::ordered_json& data);
  void overlay(nlohmann::ordered_json& data) const;
  void checkpoint();
  void discard();

  [[nodiscard]] const std::vector<Record>& records() const {
    return m_records;
  }

  [[nodiscard]] int maximum() const {
    return m_limit;
  }

  [[nodiscard]] int savedMaximum() const {
    return m_savedLimit;
  }

  [[nodiscard]] bool canResize() const {
    return m_canResize;
  }

  [[nodiscard]] bool isModified() const {
    return m_modified;
  }

  [[nodiscard]] bool canUndo() const {
    return !m_undo.empty();
  }

  [[nodiscard]] bool canRedo() const {
    return !m_redo.empty();
  }

  [[nodiscard]] std::uint16_t flag(size_t row, int id) const;
  void setName(size_t row, std::string_view name);
  void setNote(size_t row, std::string_view note);
  void setKind(size_t row, int kind);
  void setSheet(size_t row, size_t slot, std::string_view name);
  void setFlags(size_t row, int base, int count, std::uint16_t value);

  // A resize may hide the selected row. Return the restored row, or -1
  // when the caller does not need to change its selection.
  int setMaximum(int limit, int selected);

  struct Selection {
    int row = -1;
    int sheet = -1;
  };

  Selection undo(int selected, bool redo = false);

private:
  struct NameChange {
    size_t row;
    std::string previous;
  };

  struct KindChange {
    size_t row;
    int previous;
  };

  struct FlagChange {
    size_t row;
    int base;
    std::vector<std::uint16_t> previous;
  };

  struct SheetChange {
    size_t row;
    size_t slot;
    std::string previous;
  };

  struct Resize {
    int limit;
    int selected;
    std::vector<Record> tail;
  };

  using Change = std::variant<FlagChange, SheetChange, NameChange, KindChange, Resize>;
  int swapSize(Resize& change, int selected);
  void remember(Change change);
  void changed();

  std::vector<Record> m_records;
  std::vector<Record> m_checkpoint;
  std::vector<Change> m_undo;
  std::vector<Change> m_redo;
  int m_limit{};
  int m_savedLimit{};
  bool m_modified{};
  bool m_canResize{};
};
} // namespace ProjectFiles
