#include "Editor/Map/MapAssembly.hpp"

#include "Database/MapEventLinks.hpp"
#include "Editor/Map/MapEventWarningsPriv.hpp"
#include "Editor/Map/MapPlacement.hpp"
#include "glacier/core/Translation.hpp"
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace editor {
void MapAssembly::remapEvent(Json& event, const MapPlacement& source, int destinationId, const std::vector<Source>& transformedPlacements, std::vector<std::string>& warnings, const Locate& locate) {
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
    switch (issue.reason) {
    case Links::Reason::CustomCommand:
      warnings.push_back(trFormat("Event {}, page {} from map {} contains scripts or plugin commands. Check their map, event and region references.", issue.eventId, issue.page, sourceId));
      break;
    case Links::Reason::VariableLocation:
      warnings.push_back(trFormat("Event {}, page {} from map {} uses variables for a location. Check the map ID and coordinates.", issue.eventId, issue.page, sourceId));
      break;
    case Links::Reason::MissingTarget:
      warnings.push_back(trFormat("Event {}, page {} from map {} has a missing event or invalid location. Check its destination.", issue.eventId, issue.page, sourceId));
      break;
    case Links::Reason::IndirectId:
      warnings.push_back(trFormat("Event {}, page {} from map {} stores an ID in a variable. Check later uses of that variable.", issue.eventId, issue.page, sourceId));
      break;
    }
  }
}
} // namespace editor
