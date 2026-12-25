#pragma once

#include "Utils/AtomicFile.hpp"
#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>

namespace editor {
// The engine stores the region ID in the sixth map layer. Names and colors
// are editor data only. ID zero erases a region and has no definition.
class RegionDefinitions {
public:
  RegionDefinitions() = default;
  // A dialog edits a private draft. Apply requires the same source revision,
  // so an old dialog cannot update another map or overwrite a newer edit.
  RegionDefinitions(const RegionDefinitions& other);
  RegionDefinitions& operator=(const RegionDefinitions& other);
  RegionDefinitions(RegionDefinitions&&) noexcept = default;
  RegionDefinitions& operator=(RegionDefinitions&&) noexcept = default;

  [[nodiscard]] bool writable() const {
    return m_writable;
  }

  [[nodiscard]] const std::string& error() const {
    return m_error;
  }

  [[nodiscard]] const std::string& name(int id) const;
  [[nodiscard]] std::optional<uint32_t> color(int id) const;
  bool setName(int id, std::string name);
  bool setColor(int id, std::optional<uint32_t> rgb);
  bool apply(const RegionDefinitions& edited);
  [[nodiscard]] bool isModified() const;

  [[nodiscard]] bool canUndo() const {
    return !m_undo.empty();
  }

  [[nodiscard]] bool canRedo() const {
    return !m_redo.empty();
  }

  bool undo();
  bool redo();

private:
  friend struct MapState;
  friend class MapTreeDocument;

  struct Region {
    std::string name;
    std::optional<uint32_t> color;
    bool operator==(const Region&) const = default;
  };

  using Entries = std::array<Region, 256>;
  using Revision = std::shared_ptr<const Entries>;
  bool change(Revision next);
  bool open(const std::filesystem::path& file, int mapId);

  struct Pending {
    explicit Pending(const std::filesystem::path& file)
    : output(file) {}

    rpgm::AtomicFile output;
    std::string bytes;
  };

  std::unique_ptr<Pending> stage(const std::filesystem::path& file, int mapId);
  bool unchanged() const;
  bool commit(Pending& pending);

  Revision m_current = std::make_shared<Entries>();
  Revision m_saved = m_current;
  std::deque<Revision> m_undo;
  std::deque<Revision> m_redo;
  std::filesystem::path m_file;
  std::optional<std::string> m_original;
  int m_mapId{};
  bool m_writable{};
  std::string m_error;
};
} // namespace editor
