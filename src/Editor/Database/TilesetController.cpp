#include "Editor/Database/TilesetController.hpp"
#include "Database/Database.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseSave.hpp"
#include "Database/DocumentSource.hpp"
#include "Database/JsonFormat.hpp"
#include "Database/JsonTransaction.hpp"
#include "Database/RecordNameChange.hpp"
#include "Database/TilesetDocument.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/core/Translation.hpp"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace editor {
void TilesetController::Draft::syncNames(std::optional<int> id) const {
  if (!generation.current() || rpgm::activeDocuments(file.parent_path()) == nullptr) {
    return;
  }

  const auto* names = Database::instance()->commandReferences();
  if (names == nullptr) {
    return;
  }

  // Imported records can share an ID. The first occurrence owns its label.
  const auto& records = document.records();
  if (id) {
    const auto found = std::ranges::find(records, *id, &ProjectFiles::TilesetDocument::Record::referenceId);
    if (found != records.end() && *id > 0) {
      rpgm::syncRecordName(file, static_cast<std::size_t>(*id), found->name);
    }

    return;
  }

  const rpgm::RecordNameBatch batch;
  std::unordered_set<int> visible;
  for (const auto& record : records) {
    const int key = record.referenceId();
    if (key > 0 && visible.insert(key).second) {
      rpgm::syncRecordName(file, static_cast<std::size_t>(key), record.name);
    }
  }

  std::vector<int> removed;
  for (const auto& [key, name] : names->tilesets) {
    if (key > 0 && !visible.contains(key)) {
      removed.push_back(key);
    }
  }

  for (const int key : removed) {
    rpgm::syncRecordName(file, static_cast<std::size_t>(key), std::nullopt);
  }
}

bool TilesetController::load(const std::filesystem::path& file, Input input) {
  ProjectFiles::TilesetDocument candidate;
  if (!input || file.empty() || !candidate.load(input->value())) {
    return false;
  }

  for (const auto& record : candidate.records()) {
    if (!std::ranges::all_of(record.sheets, ResourceManager::validSheetName)) {
      return false;
    }
  }

  auto draft = std::make_shared<Draft>(std::move(input), std::move(candidate), file);
  draft->document.namesChanged.connect<&Draft::syncNames>(draft.get());
  m_draft = std::move(draft);
  m_draft->syncNames(std::nullopt);
  return true;
}

void TilesetController::publish(const std::filesystem::path& file, const Input& input) {
  if (auto* documents = rpgm::activeDocuments(file.parent_path())) {
    documents->publish(file, input);
  }
}

bool TilesetController::reload() {
  if (!loaded() || !load(file(), rpgm::databaseInput(file(), true))) {
    return false;
  }

  publish(file(), m_draft->input);
  return true;
}

bool TilesetController::stage(rpgm::DatabaseSave& batch, std::string& error) {
  error.clear();
  if (!loaded()) {
    error = glacier::tr("Open the database before saving.");
    return false;
  }

  if (!document().isModified()) {
    return true;
  }

  auto source = m_draft->input;
  if (!rpgm::matchesSource(file(), source->source())) {
    // Keep the exact disk bytes for the atomic swap, allowing only formatting changes.
    const auto disk = rpgm::DatabaseDocuments::read(file());
    if (!disk || nlohmann::json(disk->value()) != nlohmann::json(source->value())) {
      error = glacier::tr("Tilesets.json changed outside the editor. Reload before saving.");
      return false;
    }

    source = disk;
  }

  auto data = m_draft->input->value();
  document().overlay(data);
  auto bytes = data.dump(rpgm::jsonIndent(file()), ' ', false, nlohmann::ordered_json::error_handler_t::replace);
  if (nlohmann::ordered_json::parse(bytes, nullptr, false) != data) {
    error = glacier::tr("Could not write Tilesets.json.");
    return false;
  }

  // Save the staged records even if the editor is closed or reloaded before commit.
  auto accept = [file = file(), draft = std::weak_ptr{m_draft}, records = document().snapshot(), data = std::move(data)](std::string saved) mutable {
    auto input = std::make_shared<rpgm::JsonTransaction>(std::move(data), std::move(saved));
    publish(file, input);
    if (const auto current = draft.lock()) {
      current->input = std::move(input);
      current->document.checkpoint(std::move(records));
    }
  };

  if (!batch.stage(file(), source->source(), std::move(bytes), std::move(accept), m_draft->input)) {
    error = glacier::tr("Cannot prepare Tilesets.json. Check for external changes or write errors.");
    return false;
  }

  return true;
}
} // namespace editor
