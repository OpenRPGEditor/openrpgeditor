#pragma once

#include "Database/DatabaseField.hpp"
#include "Editor/Database/DatabaseCategory.hpp"
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace rpgm {
class DatabaseSave;
}

class SearchResult;

namespace editor {
struct CommandHistory;

// Several tabs project different fields of the same file. Their history and
// saved state belong to the file, independent of the current selection.
class DatabasePages {
public:
  using Json = nlohmann::ordered_json;
  DatabasePages();
  ~DatabasePages();

  // One-based switch and variable names share the System document's history,
  // even if another tab is being displayed while a picker is open.
  using Names = std::map<int, std::string>;
  bool readNames(bool variables, Names& labels);
  bool setNames(bool variables, const Names& before, const Names& after);

  // An empty draft is authoritative. Only a missing draft falls back to the saved records.
  using DraftNames = std::function<std::optional<Names>(const std::filesystem::path&)>;
  void setDirectory(const std::filesystem::path& data, DraftNames drafts = {});
  static constexpr int STANDARD_CATEGORIES = categoryId(DatabaseCategory::GameConstants);
  [[nodiscard]] bool extensionsEnabled() const;
  bool select(int category);
  // Check staged records without changing the active page or its undo history.
  [[nodiscard]] std::optional<int> troopSlot(const SearchResult& result);
  [[nodiscard]] bool hasReference(int category, int id, int entry, int learningSkill = 0);
  static constexpr int COMMON_EVENTS_CATEGORY = categoryId(DatabaseCategory::CommonEvent);
  static constexpr int CONSTANTS_CATEGORY = categoryId(DatabaseCategory::GameConstants);
  static constexpr int TEMPLATES_CATEGORY = categoryId(DatabaseCategory::Templates);
  static constexpr int MAPPINGS_CATEGORY = categoryId(DatabaseCategory::Mappings);
  [[nodiscard]] const Json* lcfMappings();
  [[nodiscard]] const Json* commonEvents();
  bool replaceCommonEvent(int id, const Json& before, const Json& after);

  bool selectMapping(int category);
  static constexpr int DOCUMENTATION_CATEGORY = categoryId(DatabaseCategory::Documentation);
  static constexpr int LOCALES_CATEGORY = categoryId(DatabaseCategory::Locales);
  bool selectLocale(std::string_view language, int mapId);
  // Read through the editing cache without moving the active undo stack.
  [[nodiscard]] std::weak_ptr<const Json> watchLocale(std::string_view language, int mapId);
  [[nodiscard]] const Json* localeDocument(std::string_view language, int mapId);
  [[nodiscard]] int category() const;
  [[nodiscard]] const std::filesystem::path& file() const;
  [[nodiscard]] const Json& document() const;
  // Includes unsaved edits. Never loads a document or changes the active selection.
  [[nodiscard]] const Json* editedCatalogue(std::string_view kind) const;
  [[nodiscard]] const std::string& error() const;

  // Keep a picker tied to a single array slot without retaining the document or copying its contents.
  struct RecordWatch {
    std::weak_ptr<const void> document;
    std::shared_ptr<const bool> unchanged;

    [[nodiscard]] bool valid() const {
      return unchanged && *unchanged && !document.expired();
    }
  };

  // Keys are one-based positions in the unfiltered template document. Zero appends.
  struct EventTemplates {
    Names names;
    std::size_t count{};
    RecordWatch watch;
  };

  [[nodiscard]] EventTemplates eventTemplates();
  [[nodiscard]] Json readEventTemplate(const EventTemplates& choices, int slot);
  bool saveEventTemplate(const EventTemplates& choices, int slot, std::string_view name, const Json& event);

  [[nodiscard]] RecordWatch watchRecord(std::string_view pointer) const;

  [[nodiscard]] RecordWatch watchList(std::string_view pointer) const;

  // Bind a raw field to its record, or to its document for non-record pages.
  [[nodiscard]] RecordWatch watchField(const Json::json_pointer& field) const;

  // A topic occupies matching slots in two arrays. Structural changes invalidate both.
  [[nodiscard]] RecordWatch watchDocumentation() const;
  [[nodiscard]] RecordWatch watchSystem() const;

  struct RowHistory {
    int before{-1};
    int after{-1};
  };

  struct RestoredRow {
    rpgm::FieldPath path;
    int row{-1};
    std::shared_ptr<const CommandHistory> commands;
  };

  // Absolute JSON pointer. The empty pointer replaces the complete document.
  // Replace a containing array or object for structural edits.
  bool set(std::string_view pointer, Json value);
  bool set(std::string_view pointer, Json value, std::optional<RowHistory> rows);
  bool set(std::string_view pointer, Json value, std::optional<RowHistory> rows, std::shared_ptr<const CommandHistory> commands);

  // Indexed pages reserve slot zero. Other documents report -1.
  [[nodiscard]] int maximum() const;
  bool setMaximum(int count, bool mz);
  [[nodiscard]] bool canUndo() const;
  [[nodiscard]] bool canRedo() const;
  bool undo(bool redo = false);
  bool undo(bool redo, RestoredRow* restored);
  [[nodiscard]] bool isModified() const;
  [[nodiscard]] bool currentModified() const;
  [[nodiscard]] const Json* modifiedDocument(std::string_view file) const;
  bool save();
  [[nodiscard]] bool stage(rpgm::DatabaseSave& batch);
  bool saveConstants();
  bool saveTemplates();
  bool generateConstants();
  [[nodiscard]] std::map<int, std::string> constantNames(std::string_view key) const;
  bool reload();
  void discard();

private:
  enum class SaveScope : std::uint8_t {
    All,
    Constants,
    Templates,
  };

  [[nodiscard]] RecordWatch watchPath(rpgm::FieldPath path) const;
  bool stageConstants(rpgm::DatabaseSave& batch);
  bool stagePages(rpgm::DatabaseSave& batch, SaveScope scope);
  bool selectEventTemplate(const EventTemplates& choices, int slot);
  bool saveImpl(SaveScope scope);
  struct State;
  std::unique_ptr<State> m;
};
} // namespace editor
