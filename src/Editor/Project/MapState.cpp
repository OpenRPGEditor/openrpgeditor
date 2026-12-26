#include "Database/DatabaseDocuments.hpp"
#include "Database/DocumentSource.hpp"
#include "Database/JsonTransaction.hpp"
#include "Editor/Logging/Log.hpp"
#include "Editor/Map/RegionDefinitions.hpp"
#include "Editor/Project/Project.hpp"
#include "Editor/Project/ProjectExtensions.hpp"
#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/core/SpdlogSink.hpp"
#include "Utils/AtomicFile.hpp"
#include <memory>
#include <utility>

namespace editor {
namespace {
rpgm::DatabaseDocuments::Input saveSource(const MapState& canvas) {
  if (canvas.documents == nullptr) {
    return {};
  }

  auto current = canvas.documents->find(canvas.path);
  if (current != nullptr) {
    if (current->value() != canvas.source) {
      return {};
    }

    if (rpgm::matchesSource(canvas.path, current->source())) {
      return current;
    }
  }

  // Prepared maps can lack a resident input. An external formatter can also
  // change the bytes without changing the canvas. Never publish this probe.
  const auto disk = rpgm::DatabaseDocuments::read(canvas.path);
  return disk != nullptr && disk->value() == canvas.source ? disk : nullptr;
}
} // namespace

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

  auto next = updated();
  if (metadata == nullptr || next != source) {
    auto bytes = next.dump(-1, ' ', false, Json::error_handler_t::replace);
    rpgm::AtomicFile output(path);
    if (Json::parse(bytes, nullptr, false) != next || !output.stageChecked(bytes, input->source())) {
      diagnostics.error("Cannot write {}", path.string());
      return diagnostics;
    }

    if (!output.commit()) {
      diagnostics.error("Cannot replace {}. Check for external changes.", path.string());
      return diagnostics;
    }

    documents->publish(path, std::make_shared<rpgm::JsonTransaction>(next, std::move(bytes)));
    checkpoint(std::move(next));
  }

  // A sidecar failure must leave its edits dirty even after the map commits.
  if (metadata != nullptr && (!projectExtensionsEnabled(projectRoot()) || !regions.commit(*metadata))) {
    diagnostics.error("Cannot replace {}. Check for external changes.", regionFile().string());
  }

  return diagnostics;
}
} // namespace editor
