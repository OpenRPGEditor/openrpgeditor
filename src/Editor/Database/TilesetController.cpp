#include "TilesetController.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DocumentSource.hpp"
#include "Database/JsonTransaction.hpp"
#include "Database/TilesetDocument.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/core/Translation.hpp"
#include "Utils/AtomicFile.hpp"

#include <algorithm>
#include <filesystem>
#include <functional>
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
  m_input = std::move(input);
  m_document = std::move(candidate);
  return true;
}

void TilesetController::publish() const {
  if (auto* documents = rpgm::activeDocuments(m_file.parent_path())) {
    documents->publish(m_file, m_input);
  }
}

bool TilesetController::reload() {
  if (!loaded() || !load(m_file, rpgm::databaseInput(m_file, true))) {
    return false;
  }

  publish();
  return true;
}

bool TilesetController::unchanged() const {
  if (rpgm::matchesSource(m_file, m_input->source())) {
    return true;
  }

  const auto disk = rpgm::DatabaseDocuments::read(m_file);
  if (!disk) {
    return false;
  }

  // Key order and indentation alone do not constitute an external edit.
  return disk->source() == m_input->source() || nlohmann::json(disk->value()) == nlohmann::json(m_input->value());
}

bool TilesetController::save(const std::filesystem::path& file, std::string& error, const std::function<bool()>& beforeCommit) {
  error.clear();
  if (!loaded() || file != m_file) {
    error = glacier::tr("Open the database before saving.");
    return false;
  }

  if (!m_document.isModified()) {
    return beforeCommit();
  }

  if (!unchanged()) {
    error = glacier::tr("Tilesets.json changed outside the editor. Reload before saving.");
    return false;
  }

  auto data = m_input->value();
  m_document.overlay(data);
  auto bytes = data.dump(-1, ' ', false, nlohmann::ordered_json::error_handler_t::replace);
  rpgm::AtomicFile output(file);
  if (nlohmann::ordered_json::parse(bytes, nullptr, false) != data || !output.stage(bytes)) {
    error = glacier::tr("Could not write Tilesets.json.");
    return false;
  }

  if (!unchanged()) {
    error = glacier::tr("Tilesets.json changed outside the editor. Reload before saving.");
    return false;
  }

  if (!beforeCommit()) {
    return false;
  }

  if (!unchanged()) {
    error = glacier::tr("Tilesets.json changed outside the editor. Reload before saving.");
    return false;
  }

  if (!output.commit()) {
    error = glacier::tr("Could not replace Tilesets.json.");
    return false;
  }

  m_input = std::make_shared<rpgm::JsonTransaction>(std::move(data), std::move(bytes));
  publish();
  m_document.checkpoint();
  return true;
}
} // namespace editor
