#ifndef ORE_EDITOR_DATABASE_ITEM_CONTROLLER_HPP
#define ORE_EDITOR_DATABASE_ITEM_CONTROLLER_HPP

#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseSave.hpp"
#include "Database/ItemDocument.hpp"
#include "glacier/core/Translation.hpp"
#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <memory>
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
    return *m_document;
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

    auto candidate = std::make_shared<rpgm::ItemDocument>();
    if (!candidate->load(input)) {
      error = glacier::tr("Invalid item database.");
      return false;
    }

    m_file = file;
    m_document = std::move(candidate);
    m_past.clear();
    m_future.clear();
    error.clear();
    if (reload) {
      publish(m_file, input);
      syncNames(1);
    }

    return true;
  }

  void checkpoint() {
    m_document->checkpoint();
  }

  void discard() {
    m_document->discard();
    m_past.clear();
    m_future.clear();
    syncNames(1);
  }

  bool update(int slot, const std::string& key, Json value) {
    auto previous = m_document->update(slot, key, std::move(value));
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
    const auto previous = m_document->maximum();
    auto suffix = m_document->resize(maximum, nullptr);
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
      const auto previous = m_document->maximum();
      auto suffix = m_document->resize(change.maximum, std::move(change.data));
      to.push_back({.slot = selected, .data = std::move(suffix), .maximum = previous});
      syncNames(previous + 1);
      return std::min(slot, change.maximum);
    }

    m_document->exchange(slot, change.data);
    to.push_back(std::move(change));
    syncName(slot);
    return slot;
  }

  bool stage(rpgm::DatabaseSave& batch, std::string& error) {
    error.clear();
    const auto input = m_document->input();
    if (!input) {
      error = glacier::tr("No item database loaded.");
      return false;
    }

    if (!m_document->modified()) {
      return true;
    }

    const auto saved = m_document->snapshot();
    if (!saved) {
      error = glacier::tr("Could not write Items.json.");
      return false;
    }

    // A reload may replace the draft before the batch commits. The shared
    // database still needs the exact snapshot written to the original file.
    const auto accept = [file = m_file, draft = std::weak_ptr{m_document}, saved](const std::string&) {
      publish(file, saved);
      if (const auto current = draft.lock()) {
        current->accept(saved);
      }
    };

    if (!batch.stage(m_file, input->source(), saved->source(), accept)) {
      error = glacier::tr("Cannot prepare Items.json. Check for external changes or write errors.");
      return false;
    }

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
    rpgm::syncRecordName(m_file, static_cast<std::size_t>(slot), m_document->name(slot));
  }

  void syncNames(int first) const {
    if (rpgm::activeDocuments(m_file.parent_path()) == nullptr) {
      return;
    }

    for (int slot = first; slot <= m_document->maximum(); ++slot) {
      syncName(slot);
    }
  }

  static void publish(const Path& file, const rpgm::ItemDocument::Input& input) {
    if (auto* documents = rpgm::activeDocuments(file.parent_path())) {
      documents->publish(file, input);
    }
  }

  Path m_file;
  std::shared_ptr<rpgm::ItemDocument> m_document = std::make_shared<rpgm::ItemDocument>();
  std::vector<Change> m_past;
  std::vector<Change> m_future;
};
} // namespace editor

#endif
