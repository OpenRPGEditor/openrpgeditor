#ifndef ORE_EDITOR_DATABASE_ITEM_CONTROLLER_HPP
#define ORE_EDITOR_DATABASE_ITEM_CONTROLLER_HPP

#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/DatabaseGeneration.hpp"
#include "Database/DatabaseSave.hpp"
#include "Database/ItemDocument.hpp"
#include "Database/ItemFields.hpp"
#include "Database/RecordNameChange.hpp"
#include "Editor/Database/RecordFilter.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "glacier/core/Translation.hpp"
#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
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

  [[nodiscard]] std::string label(int slot) const {
    return std::format("{:04}: {}", document().id(slot), document().name(slot));
  }

  [[nodiscard]] int slot() const {
    return m_filter.slot();
  }

  [[nodiscard]] int preferred() const {
    return m_filter.preferred();
  }

  bool select(int row) {
    const int previous = slot();
    const bool selected = m_filter.select(row);
    if (previous != slot()) {
      cancelIcon();
    }

    return selected;
  }

  [[nodiscard]] int animation() const {
    return rpgm::ItemFields(document(), slot()).number("animationId");
  }

  bool setAnimation(int id) {
    return slot() >= 0 && id >= -1 && id != animation() && update(slot(), "animationId", id);
  }

  [[nodiscard]] std::optional<int> beginIcon(int size) {
    cancelIcon();
    const rpgm::ItemFields fields(document(), slot());
    if (!fields.valid()) {
      return std::nullopt;
    }

    m_icon = IconEdit{.slot = slot(), .original = fields.number("iconIndex"), .size = size};
    return m_icon->original;
  }

  void cancelIcon() {
    m_icon.reset();
  }

  bool acceptIcon(int index, int size) {
    const auto edit = std::exchange(m_icon, std::nullopt);
    if (!edit || index < 0 || slot() != edit->slot || size != edit->size) {
      return false;
    }

    const rpgm::ItemFields fields(document(), slot());
    if (!fields.valid() || fields.number("iconIndex") != edit->original || index == edit->original) {
      return false;
    }

    return update(slot(), "iconIndex", index);
  }

  bool filter(std::string_view query, bool nameOnly) {
    return m_filter.setQuery(query, nameOnly);
  }

  template <class AddRow>
  int rebuild(int preferred, AddRow addRow) {
    cancelIcon();
    m_filter.begin(preferred);
    const auto& data = document();
    const int maximum = data.maximum();
    for (int index = 0; index < maximum; ++index) {
      const int item = index + 1;
      if (!rpgm::ItemFields(data, item).valid()) {
        continue;
      }

      auto title = label(item);
      if (m_filter.append(item, data.name(item), title)) {
        addRow(std::move(title));
      }
    }

    return m_filter.row();
  }

  [[nodiscard]] bool hasEffectReference(int id, int effect) const {
    if (id <= 0 || effect < 0) {
      return false;
    }

    if (matches(id, id, effect)) {
      return true;
    }

    // Imported item IDs may differ from their slots.
    const int count = document().maximum();
    for (int index = 0; index < count; ++index) {
      if (matches(index + 1, id, effect)) {
        return true;
      }
    }

    return false;
  }

  [[nodiscard]] int visibleRow(int id, int effect) const {
    if (id <= 0 || effect < -1) {
      return -1;
    }

    return m_filter.find([&](int item) {
      return matches(item, id, effect);
    });
  }

  bool load(const Path& file, bool reload, std::string& error) {
    // A failed reload keeps this draft. A different file cannot inherit it.
    if (!m_file.empty() && m_file.lexically_normal() != file.lexically_normal()) {
      *this = {};
    }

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

    cancelIcon();
    m_filter = {};
    const int previous = m_generation.current() ? m_document->maximum() : 0;
    m_generation = rpgm::DatabaseGeneration{};
    m_file = file;
    m_document = std::move(candidate);
    m_past.clear();
    m_future.clear();
    error.clear();
    if (reload) {
      publish(m_file, input);
      syncNames(1, previous);
    }

    return true;
  }

  void checkpoint() {
    m_document->checkpoint();
  }

  void discard() {
    cancelIcon();
    const int previous = m_document->maximum();
    m_document->discard();
    m_past.clear();
    m_future.clear();
    syncNames(1, previous);
  }

  bool update(int slot, const std::string& key, Json value) {
    auto previous = m_document->update(slot, key, std::move(value));
    if (previous.is_null()) {
      return false;
    }

    if (key == "iconIndex" && m_icon && m_icon->slot == slot) {
      cancelIcon();
    }

    remember({.slot = slot, .data = std::move(previous)});
    if (key == "name") {
      syncName(slot);
    }

    return true;
  }

  bool resize(int maximum, int selected) {
    const auto previous = m_document->maximum();
    if (maximum > previous && maximum > ObjectLimits(m_file.parent_path()).records(rpgm::files::ITEMS)) {
      return false;
    }

    auto suffix = m_document->resize(maximum, nullptr);
    if (suffix.is_null()) {
      return false;
    }

    cancelIcon();
    remember({.slot = selected, .data = std::move(suffix), .maximum = previous});
    syncNames(std::min(previous, m_document->maximum()) + 1, previous);
    return true;
  }

  [[nodiscard]] std::optional<int> undo(bool redo, int selected) {
    auto& from = redo ? m_future : m_past;
    if (from.empty()) {
      return std::nullopt;
    }

    cancelIcon();
    auto& to = redo ? m_past : m_future;
    auto change = std::move(from.back());
    from.pop_back();
    const auto slot = change.slot;
    if (change.maximum >= 0) {
      const auto previous = m_document->maximum();
      auto suffix = m_document->resize(change.maximum, std::move(change.data));
      to.push_back({.slot = selected, .data = std::move(suffix), .maximum = previous});
      syncNames(std::min(previous, m_document->maximum()) + 1, previous);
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

    const auto saved = m_document->snapshot(m_file);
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
  [[nodiscard]] bool matches(int item, int id, int effect) const {
    const rpgm::ItemFields fields(document(), item);
    if (!fields.valid() || document().id(item) != id) {
      return false;
    }

    if (effect == -1) {
      return true;
    }

    const auto& entries = fields.effects();
    return entries.is_array() && std::cmp_less(effect, entries.size());
  }

  struct IconEdit {
    int slot;
    int original;
    int size;
  };

  std::optional<IconEdit> m_icon;
  RecordFilter m_filter;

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
    if (!m_generation.current()) {
      return;
    }

    const auto index = static_cast<std::size_t>(slot);
    const auto& rows = m_document->rows();
    if (index >= rows.size() || rows.at(index).is_null()) {
      rpgm::syncRecordName(m_file, index, std::nullopt);
      return;
    }

    rpgm::syncRecordName(m_file, index, m_document->name(slot));
  }

  void syncNames(int first, int previous) const {
    if (!m_generation.current() || rpgm::activeDocuments(m_file.parent_path()) == nullptr) {
      return;
    }

    const rpgm::RecordNameBatch batch;
    const int last = std::max(previous, m_document->maximum());
    for (int slot = first; slot <= last; ++slot) {
      syncName(slot);
    }
  }

  static void publish(const Path& file, const rpgm::ItemDocument::Input& input) {
    if (auto* documents = rpgm::activeDocuments(file.parent_path())) {
      documents->publish(file, input);
    }
  }

  rpgm::DatabaseGeneration m_generation;
  Path m_file;
  std::shared_ptr<rpgm::ItemDocument> m_document = std::make_shared<rpgm::ItemDocument>();
  std::vector<Change> m_past;
  std::vector<Change> m_future;
};
} // namespace editor

#endif
