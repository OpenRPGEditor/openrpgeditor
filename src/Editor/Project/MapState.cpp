#include "Database/DatabaseDocuments.hpp"
#include "Database/DocumentSource.hpp"
#include "Database/Globals.hpp"
#include "Database/JsonFormat.hpp"
#include "Database/JsonTransaction.hpp"
#include "Database/MapEventTemplate.hpp"
#include "Database/MergeEventSlots.hpp"
#include "Editor/Logging/Log.hpp"
#include "Editor/Map/MapEventWarningsPriv.hpp"
#include "Editor/Map/RegionDefinitions.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "Editor/Project/Project.hpp"
#include "Editor/Project/ProjectExtensions.hpp"
#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/core/SpdlogSink.hpp"
#include "Utils/AtomicFile.hpp"
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace editor {
namespace {
rpgm::DatabaseDocuments::Input saveSource(const MapState& canvas) {
  if (canvas.documents == nullptr) {
    return {};
  }

  auto current = canvas.documents->find(canvas.path);
  if (current != nullptr) {
    if (current->value() != canvas.source()) {
      return {};
    }

    if (rpgm::matchesSource(canvas.path, current->source())) {
      return current;
    }
  }

  // Prepared maps can lack a resident input. An external formatter can also
  // change the bytes without changing the canvas. Never publish this probe.
  const auto disk = rpgm::DatabaseDocuments::read(canvas.path);
  return disk != nullptr && disk->value() == canvas.source() ? disk : nullptr;
}
} // namespace

bool MapState::insertEventTemplate(Json event, int slot, int column, int row, Direction direction, std::vector<std::string>& warnings) {
  if (entry.id <= 0 || !m_previews.empty() || !projectExtensionsEnabled(projectRoot())) {
    return false;
  }

  const rpgm::mapData::TemplatePlacement placement{
      .mapId = entry.id,
      .width = document.width,
      .height = document.height,
      .slot = slot,
      .column = column,
      .row = row,
      .direction = direction,
      .limit = ObjectLimits(path.parent_path()).maximum("events", rpgm::MergeEventSlots::MAX_MANUAL_SLOT),
  };
  auto staged = placement.prepare(eventRecords(), std::move(event));
  if (!staged) {
    return false;
  }

  const auto previous = [this](int id) {
    return std::cmp_less(id, eventRecords().size()) ? eventRecords().at(id) : Json(nullptr);
  };

  EventChange change;
  change.id = slot;
  change.previousSize = eventRecords().size();
  change.insertedSize = staged->size;
  change.before = previous(slot);
  change.after = std::move(staged->inserted);
  change.related.reserve(staged->related.size());
  for (auto& edit : staged->related) {
    change.related.push_back({.id = edit.id, .before = previous(edit.id), .after = std::move(edit.record)});
  }

  warnings.clear();
  appendMapEventWarnings(warnings, entry.id, staged->issues);
  applyEvent(change, false);
  rememberEvent(std::move(change));
  return true;
}

glacier::DiagnosticBag MapState::save() {
  glacier::DiagnosticBag diagnostics(glacier::spdlogSink(Log::logger(Log::Source::APP)));
  const auto input = saveSource(*this);
  if (input == nullptr) {
    diagnostics.error("Map changed since it was loaded. Reload before saving.");
    return diagnostics;
  }

  std::unique_ptr<RegionDefinitions::Pending> metadata;
  if (regions.isModified()) {
    if (projectExtensionsEnabled(projectRoot())) {
      metadata = regions.stage(regionFile(), entry.id);
    }

    if (metadata == nullptr) {
      diagnostics.error("Cannot stage {}. Check for external changes or disabled project extensions.", regionFile().string());
      return diagnostics;
    }
  }

  if (metadata == nullptr || mapDataModified()) {
    auto next = updated();
    if (next.is_null()) {
      diagnostics.error("Cannot write {}", path.string());
      return diagnostics;
    }

    auto bytes = next.dump(rpgm::jsonIndent(path), ' ', false, Json::error_handler_t::replace);
    rpgm::AtomicFile output(path);
    if (Json::parse(bytes, nullptr, false) != next || !output.stageChecked(bytes, input->source())) {
      diagnostics.error("Cannot write {}", path.string());
      return diagnostics;
    }

    if (!output.commit()) {
      diagnostics.error("Cannot replace {}. Check for external changes.", path.string());
      return diagnostics;
    }

    const auto saved = std::make_shared<const rpgm::JsonTransaction>(std::move(next), std::move(bytes));
    documents->publish(path, saved);
    checkpointSnapshot(snapshot(saved));
  }

  // A sidecar failure must leave its edits dirty even after the map commits.
  if (metadata != nullptr && (!projectExtensionsEnabled(projectRoot()) || !regions.commit(*metadata))) {
    diagnostics.error("Cannot replace {}. Check for external changes.", regionFile().string());
  }

  return diagnostics;
}
} // namespace editor
