#include "TilesetController.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseSave.hpp"
#include "Database/DocumentSource.hpp"
#include "Database/JsonTransaction.hpp"
#include "Database/TilesetDocument.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/core/Translation.hpp"

#include <algorithm>
#include <filesystem>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <utility>

namespace editor {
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

  m_file = file;
  m_draft = std::make_shared<Draft>(std::move(input), std::move(candidate));
  return true;
}

void TilesetController::publish(const std::filesystem::path& file, const Input& input) {
  if (auto* documents = rpgm::activeDocuments(file.parent_path())) {
    documents->publish(file, input);
  }
}

bool TilesetController::reload() {
  if (!loaded() || !load(m_file, rpgm::databaseInput(m_file, true))) {
    return false;
  }

  publish(m_file, m_draft->input);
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
  if (!rpgm::matchesSource(m_file, source->source())) {
    // Keep the exact disk bytes for the atomic swap, allowing only formatting changes.
    const auto disk = rpgm::DatabaseDocuments::read(m_file);
    if (!disk || nlohmann::json(disk->value()) != nlohmann::json(source->value())) {
      error = glacier::tr("Tilesets.json changed outside the editor. Reload before saving.");
      return false;
    }

    source = disk;
  }

  auto data = m_draft->input->value();
  document().overlay(data);
  auto bytes = data.dump(-1, ' ', false, nlohmann::ordered_json::error_handler_t::replace);
  if (nlohmann::ordered_json::parse(bytes, nullptr, false) != data) {
    error = glacier::tr("Could not write Tilesets.json.");
    return false;
  }

  // Save the staged records even if the editor is closed or reloaded before commit.
  auto accept = [file = m_file, draft = std::weak_ptr{m_draft}, records = document().snapshot(), data = std::move(data)](std::string saved) mutable {
    auto input = std::make_shared<rpgm::JsonTransaction>(std::move(data), std::move(saved));
    publish(file, input);
    if (const auto current = draft.lock()) {
      current->input = std::move(input);
      current->document.checkpoint(std::move(records));
    }
  };

  if (!batch.stage(m_file, source->source(), std::move(bytes), std::move(accept), m_draft->input)) {
    error = glacier::tr("Cannot prepare Tilesets.json. Check for external changes or write errors.");
    return false;
  }

  return true;
}
} // namespace editor
