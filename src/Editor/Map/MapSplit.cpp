#include "Editor/Map/MapSplit.hpp"
#include "Database/MapEventLinks.hpp"
#include "Database/MapSplit.hpp"
#include "Editor/Map/MapEventWarningsPriv.hpp"
#include "glacier/core/Translation.hpp"
#include <memory>
#include <string>
#include <vector>

namespace editor {
bool MapSplit::compose(const Json& source, int sourceId, const std::vector<Rect>& pieces, const std::vector<int>& ids, std::vector<Json>& maps, std::string& error, std::vector<std::string>& warnings,
                       int eventLimit, std::shared_ptr<const rpgm::MapSplitLinks>* origin) {
  using Error = rpgm::MapSplit::Error;
  std::vector<rpgm::MapEventLinks::Issue> issues;
  switch (rpgm::MapSplit::compose(source, sourceId, pieces, ids, maps, issues, eventLimit, origin)) {
  case Error::None:
    warnings.clear();
    appendMapEventWarnings(warnings, sourceId, issues);
    error.clear();
    return true;
  case Error::InvalidSource:
    error = glacier::tr("Choose a valid map and at least two pieces.");
    break;
  case Error::InvalidDestination:
    error = glacier::tr("Each piece needs a unique new map ID.");
    break;
  case Error::OutsideMap:
    error = glacier::tr("Keep each piece inside the source map.");
    break;
  case Error::Overlap:
    error = glacier::tr("Map pieces cannot overlap.");
    break;
  case Error::SettingsSize:
    error = glacier::tr("Copying the map settings would use too much memory. Select fewer pieces.");
    break;
  case Error::SparseSlots:
    error = glacier::tr("Preserving sparse event IDs would use too much memory. Select fewer pieces.");
    break;
  case Error::EventLimit:
    error = glacier::tr("A selected event ID exceeds the project event limit.");
    break;
  }

  return false;
}
} // namespace editor
