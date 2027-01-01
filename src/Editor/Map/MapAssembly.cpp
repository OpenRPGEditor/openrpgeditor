#include "Editor/Map/MapAssembly.hpp"

#include "Database/MapData.hpp"
#include "Database/MapMerge.hpp"
#include "Database/MapPlacement.hpp"
#include "Editor/Map/MapEventWarningsPriv.hpp"
#include "Editor/Map/MapTreeDocument.hpp"
#include "glacier/core/Translation.hpp"
#include <string>
#include <utility>
#include <vector>

namespace editor {
namespace {
using glacier::tr;
using glacier::trFormat;

std::string mergeError(const rpgm::MapMerge::Result& merge) {
  using Error = rpgm::MapMerge::Error;
  switch (merge.error) {
  case Error::None:
    return {};
  case Error::TooFewMaps:
    return tr("Select at least two maps.");
  case Error::InvalidDestination:
    return tr("Choose a free destination map ID.");
  case Error::DuplicateMap:
    return trFormat("Map {} appears more than once.", merge.mapId);
  case Error::InvalidSource:
    return trFormat("Map {} is missing or invalid.", merge.mapId);
  case Error::DifferentTilesets:
    return tr("All maps must use the same tileset.");
  case Error::OutsideBounds:
    return trFormat("The merged map cannot exceed {} tiles, including gaps.", rpgm::mapData::MAX_CELLS);
  case Error::Overlap:
    return trFormat("Map {} overlaps map {}.", merge.mapId, merge.otherId);
  case Error::InvalidSlot:
    return trFormat("Map {} has an invalid or duplicate event slot.", merge.mapId);
  case Error::EventLimit:
    return tr("Too many events for one map.");
  case Error::InvalidEncounters:
    return trFormat("Map {} has an invalid encounter list.", merge.mapId);
  case Error::InvalidResult:
    return tr("Could not assemble a valid map.");
  }

  return tr("Could not assemble a valid map.");
}

void appendRegionWarnings(const std::vector<rpgm::MapMerge::RegionIssue>& issues, std::vector<std::string>& warnings) {
  using Reason = rpgm::MapMerge::RegionReason;
  for (const auto& issue : issues) {
    switch (issue.reason) {
    case Reason::UnassignedConflict:
      warnings.push_back(trFormat("Map {} has different encounters for unassigned tiles. The first region 0 rules take precedence.", issue.mapId));
      break;
    case Reason::Exhausted:
      warnings.push_back(trFormat("No free region ID for map {}, region {}. The first encounter rules take precedence.", issue.mapId, issue.original));
      break;
    case Reason::Reassigned:
      warnings.push_back(trFormat("Map {} uses region {} instead of {} to preserve its definition and encounters.", issue.mapId, issue.destination, issue.original));
      break;
    case Reason::GapEncounters:
      warnings.push_back(tr("Gaps between maps share the encounters of region 0."));
      break;
    }
  }
}

} // namespace

bool MapAssembly::compose(MapTreeDocument& document, const std::vector<rpgm::MapPlacement>& placements, int destinationMapId, Json& result, std::string& error, std::vector<std::string>& warnings,
                          std::vector<Source>* sources, const MapRegions& definitions) {
  if (placements.size() >= 2 && destinationMapId > 0 && document.info(destinationMapId) != nullptr) {
    error = tr("Choose a free destination map ID.");
    return false;
  }

  const auto lookup = [&document](int id) {
    return document.map(id);
  };

  rpgm::MapMerge::Origins origins;
  for (const auto& placement : placements) {
    if (auto origin = document.splitOrigin(placement.mapId)) {
      origins.emplace(placement.mapId, std::move(origin));
    }
  }

  auto merge = rpgm::MapMerge::compose(placements, destinationMapId, lookup, document.eventLimit(), definitions, origins);
  if (merge.error != rpgm::MapMerge::Error::None) {
    error = mergeError(merge);
    return false;
  }

  warnings.clear();
  if (merge.settingsDiffer) {
    warnings.push_back(trFormat("Map {} supplies the settings, notes and plugin data. Other maps have different values.", placements.front().mapId));
  }

  appendRegionWarnings(merge.regionIssues, warnings);
  for (const auto& entry : merge.eventIssues) {
    appendMapEventWarnings(warnings, entry.mapId, {&entry.issue, 1});
  }

  result = std::move(merge.map);
  if (sources != nullptr) {
    *sources = std::move(merge.sources);
  }

  error.clear();
  return true;
}
} // namespace editor
