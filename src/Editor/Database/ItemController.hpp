#ifndef ORE_EDITOR_DATABASE_ITEM_CONTROLLER_HPP
#define ORE_EDITOR_DATABASE_ITEM_CONTROLLER_HPP

#include "Database/DatabaseDocuments.hpp"
#include "Database/DocumentSource.hpp"
#include "Database/ItemDocument.hpp"
#include "glacier/core/Translation.hpp"
#include "Utils/AtomicFile.hpp"
#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace editor {
class ItemController {
public:
  using Json = rpgm::ItemDocument::Json;
  using Path = std::filesystem::path;

  [[nodiscard]] const rpgm::ItemDocument& document() const {
    return m_document;
  }

  [[nodiscard]] const Path& file() const {
    return m_file;
  }

  [[nodiscard]] bool canUndo() const {
    return !m_past.empty();
  }

  [[nodiscard]] bool canRedo() const {
    return !m_future.empty();
  }

  bool load(const Path& file, bool reload, std::string& error) {
    const auto input = rpgm::databaseInput(file, reload);
    if (!input) {
      error = glacier::tr("Cannot read Items.json.");
      return false;
    }

    if (!m_document.load(input)) {
      error = glacier::tr("Invalid item database.");
      return false;
    }

    m_file = file;
    m_past.clear();
    m_future.clear();
    error.clear();
    if (reload) {
      publish(input);
      syncNames(1);
    }

    return true;
  }

  void checkpoint() {
    m_document.checkpoint();
  }

  void discard() {
    m_document.discard();
    m_past.clear();
    m_future.clear();
    syncNames(1);
  }

  bool update(int slot, const std::string& key, Json value) {
    auto previous = m_document.update(slot, key, std::move(value));
    if (previous.is_null()) {
      return false;
    }

    remember({.slot = slot, .data = std::move(previous)});
    if (key == "name") {
      syncName(slot);
    }

    return true;
  }

  bool resize(int maximum, int selected) {
    const auto previous = m_document.maximum();
    auto suffix = m_document.resize(maximum, nullptr);
    if (suffix.is_null()) {
      return false;
    }

    remember({.slot = selected, .data = std::move(suffix), .maximum = previous});
    syncNames(previous + 1);
    return true;
  }

  [[nodiscard]] std::optional<int> undo(bool redo, int selected) {
    auto& from = redo ? m_future : m_past;
    if (from.empty()) {
      return std::nullopt;
    }

    auto& to = redo ? m_past : m_future;
    auto change = std::move(from.back());
    from.pop_back();
    const auto slot = change.slot;
    if (change.maximum >= 0) {
      const auto previous = m_document.maximum();
      auto suffix = m_document.resize(change.maximum, std::move(change.data));
      to.push_back({.slot = selected, .data = std::move(suffix), .maximum = previous});
      syncNames(previous + 1);
      return std::min(slot, change.maximum);
    }

    m_document.exchange(slot, change.data);
    to.push_back(std::move(change));
    syncName(slot);
    return slot;
  }

  bool save(std::string& error) {
    error.clear();
    const auto& input = m_document.input();
    if (!input) {
      error = glacier::tr("No item database loaded.");
      return false;
    }

    if (!m_document.modified()) {
      return true;
    }

    if (!rpgm::matchesSource(m_file, input->source())) {
      error = glacier::tr("Items.json changed outside the editor. Reload before saving.");
      return false;
    }

    const auto saved = m_document.snapshot();
    rpgm::AtomicFile output(m_file);
    if (!saved || !output.stage(saved->source())) {
      error = glacier::tr("Could not write Items.json.");
      return false;
    }

    if (!rpgm::matchesSource(m_file, input->source())) {
      error = glacier::tr("Items.json changed outside the editor. Reload before saving.");
      return false;
    }

    if (!output.commit()) {
      error = glacier::tr("Could not replace Items.json.");
      return false;
    }

    m_document.accept(saved);
    publish(saved);
    return true;
  }

private:
  struct Change {
    int slot;
    Json data;
    int maximum{-1};
  };

  void remember(Change change) {
    constexpr std::size_t historyLimit = 256;
    if (m_past.size() >= historyLimit) {
      m_past.erase(m_past.begin());
    }

    m_past.push_back(std::move(change));
    m_future.clear();
  }

  void syncName(int slot) const {
    rpgm::syncRecordName(m_file, static_cast<std::size_t>(slot), m_document.name(slot));
  }

  void syncNames(int first) const {
    if (rpgm::activeDocuments(m_file.parent_path()) == nullptr) {
      return;
    }

    for (int slot = first; slot <= m_document.maximum(); ++slot) {
      syncName(slot);
    }
  }

  void publish(const rpgm::ItemDocument::Input& input) const {
    if (auto* documents = rpgm::activeDocuments(m_file.parent_path())) {
      documents->publish(m_file, input);
    }
  }

  Path m_file;
  rpgm::ItemDocument m_document;
  std::vector<Change> m_past;
  std::vector<Change> m_future;
};
} // namespace editor

#endif
