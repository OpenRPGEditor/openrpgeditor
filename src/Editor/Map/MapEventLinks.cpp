#include "Editor/Map/MapAssembly.hpp"

#include "Database/MapEventLinks.hpp"
#include "Database/MapPlacement.hpp"
#include "Editor/Map/MapEventWarningsPriv.hpp"
#include "glacier/core/Translation.hpp"
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace editor {
namespace {
std::string stepList(std::span<const std::size_t> rows) {
  std::string steps;
  for (const auto step : rows) {
    if (!steps.empty()) {
      steps += ", ";
    }

    steps += std::to_string(step);
  }

  return steps;
}
} // namespace

void MapAssembly::remapEvent(Json& event, const rpgm::MapPlacement& source, int destinationId, const std::vector<Source>& transformedPlacements, std::vector<std::string>& warnings,
                             const Locate& locate) {
  using Links = rpgm::MapEventLinks;
  Links::Locate lookup;
  if (locate) {
    lookup = [&locate](int column, int row) -> std::optional<Links::Tile> {
      if (const auto tile = locate(column, row)) {
        return Links::Tile{.mapId = tile->mapId, .x = tile->x, .y = tile->y};
      }

      return {};
    };
  }

  appendMapEventWarnings(warnings, source.mapId, Links::remap(event, source.mapId, destinationId, transformedPlacements, lookup));
}

void appendMapEventWarnings(std::vector<std::string>& warnings, int sourceId, std::span<const rpgm::MapEventLinks::Issue> issues) {
  using Links = rpgm::MapEventLinks;
  using glacier::trFormat;
  for (const auto& issue : issues) {
    std::string message;
    if (issue.steps.empty()) {
      message = trFormat("Map {}, event {}, page {}.", sourceId, issue.eventId, issue.page);
    } else if (issue.steps.size() == 1) {
      message = trFormat("Map {}, event {}, page {}, step {}.", sourceId, issue.eventId, issue.page, issue.steps.front());
    } else {
      message = trFormat("Map {}, event {}, page {}, steps {}.", sourceId, issue.eventId, issue.page, stepList(issue.steps));
    }

    if (!issue.autonomousSteps.empty()) {
      message += " " + trFormat("Autonomous movement ({}).", stepList(issue.autonomousSteps));
    }

    message += ' ';
    switch (issue.reason) {
    case Links::Reason::CustomCommand:
      message += glacier::tr("Check map, event and region references in scripts and plugin commands.");
      break;
    case Links::Reason::VariableLocation:
      message += glacier::tr("Check the map ID and coordinates supplied by variables.");
      break;
    case Links::Reason::MissingTarget:
      message += glacier::tr("Check for missing events or invalid locations.");
      break;
    case Links::Reason::IndirectId:
      message += glacier::tr("Check later uses of the ID stored in a variable.");
      break;
    }

    warnings.push_back(std::move(message));
  }
}
} // namespace editor
