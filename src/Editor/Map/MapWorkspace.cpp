#include "Editor/Map/MapWorkspace.hpp"
#include "Editor/Database/MapDraftsPriv.hpp"
#include <cstddef>

#include "Database/DatabaseFiles.hpp"
#include "Database/MapData.hpp"
#include "Database/MapPlacement.hpp"
#include "Database/SystemPositions.hpp"
#include "Editor/App/Managers/ClipboardManager.hpp"
#include "Editor/App/NoticeDialog.hpp"
#include "Editor/Map/DungeonGenerator.hpp"
#include "Editor/Map/MapAssembly.hpp"
#include "Editor/Map/MapBrowser.hpp"
#include "Editor/Map/MapDocument.hpp"
#include "Editor/Map/MapDungeonDialog.hpp"
#include "Editor/Map/MapOperations.hpp"
#include "Editor/Map/MapPresetPreview.hpp"
#include "Editor/Map/MapPropertiesDialog.hpp"
#include "Editor/Map/MapSampleDialog.hpp"
#include "Editor/Map/MapShiftDialog.hpp"
#include "Editor/Map/MapSplit.hpp"
#include "Editor/Map/MapTreeDocument.hpp"
#include "Editor/Map/MergeMapsDialog.hpp"
#include "Editor/Map/RegionDefinitions.hpp"
#include "Editor/Map/SaveMapPresetDialog.hpp"
#include "Editor/Map/SplitMapDialog.hpp"
#include "Editor/Project/Project.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace editor {
namespace {
using Action = MapBrowser::Action;
using Clipboard = ::ClipboardManager;
using glacier::tr;
using glacier::trFormat;

constexpr int MAX_REGION = 255;

bool painting(const MapState& canvas) {
  return canvas.document.editing() || std::ranges::any_of(canvas.layers, &MapDocument::editing);
}

std::string warningCount(std::size_t count) {
  return count == 1 ? tr("One warning.") : trFormat("{} warnings.", count);
}

std::string warningDetails(const std::vector<std::string>& warnings) {
  std::string detail;
  for (const auto& warning : warnings) {
    if (!detail.empty()) {
      detail += '\n';
    }

    detail += warning;
  }

  return detail;
}

std::string warningSummary(const std::vector<std::string>& warnings) {
  if (warnings.empty()) {
    return {};
  }

  return warningCount(warnings.size()) + '\n' + warningDetails(warnings);
}

// The clipboard stores exactly the two MV/MZ objects. Only links back to
// this source change on paste. Dynamic and plugin operands stay untouched.
void redirectSelfLinks(Json& map, int source, int destination, std::vector<std::string>& warnings) {
  const auto events = map.find("events");
  if (source <= 0 || source == destination || events == map.end()) {
    return;
  }

  std::vector<MapAssembly::Source> sources(1);
  sources.front().mapId = source;

  for (const auto& event : *events) {
    if (event.is_null()) {
      continue;
    }

    const int id = event.at("id").get<int>();
    sources.front().eventIds.emplace(id, id);
  }

  for (auto& event : *events) {
    if (!event.is_null()) {
      MapAssembly::remapEvent(event, {.mapId = source}, destination, sources, warnings);
    }
  }
}
} // namespace

struct MapWorkspace::Impl {
  MapWorkspace& host;
  Project& project;
  MapState& canvas;
  MapBrowser& browser;
  MapTreeDocument tree;
  std::map<int, RegionDefinitions> parked;
  std::string error;
  glacier::ScopedConnection selection, command, changed, failure;

  // A local cut is a deferred reparent. No map, child, or incoming reference
  // disappears if the clipboard is replaced or the paste fails.
  Json clipboard;
  std::optional<RegionDefinitions> clipboardRegions;
  int cutId{};

  NoticeDialog notice;
  MapPropertiesDialog properties;

  [[nodiscard]] MapDrafts mapDrafts() const {
    return host.stagedCatalogues ? host.stagedCatalogues() : MapDrafts{};
  }

  MapSampleDialog samples;
  SaveMapPresetDialog preset;
  MapShiftDialog shift;
  MapDungeonDialog dungeon;
  MergeMapsDialog merge;
  SplitMapDialog split;
  std::vector<int> childIds;
  std::vector<MapTreeDocument::Insertion> children;
  std::map<int, RegionDefinitions> childRegions;
  int target{};
  int newId{};
  std::optional<MapState> assembled;
  std::optional<std::pair<int, int>> crop;

  Impl(MapWorkspace& host, Project& project, MapState& canvas, MapBrowser& browser)
  : host(host)
  , project(project)
  , canvas(canvas)
  , browser(browser) {
    selection = browser.mapRequested.connectScoped([this](int index) {
      if (bound() && index >= 0 && std::cmp_less(index, this->project.maps.size())) {
        this->host.select(this->project.maps.at(index).id);
      }
    });

    command = browser.actionRequested.connectScoped([this](Action action, int id) {
      this->host.request(action, id);
    });

    changed = browser.changed.connectScoped([this] {
      sync(false, false);
    });

    failure = browser.failed.connectScoped([this](std::string detail) {
      fail(std::move(detail));
    });

    properties.setValidator([this] {
      return commitProperties();
    });

    samples.accepted.connect([this] {
      if (valid()) {
        insert(samples.name(), samples.map());
      }
    });

    preset.accepted.connect([this] {
      this->host.message.emit(tr("Saved map preset."));
    });

    shift.accepted.connect([this] {
      if (const auto* data = currentTarget()) {
        edit(MapOperations::shift(*data, shift.dx(), shift.dy()), name(target));
      }
    });

    dungeon.accepted.connect([this] {
      generate();
    });

    split.setValidator([this](const auto& pieces, auto& summary) {
      return partition(pieces, summary);
    });

    split.accepted.connect([this] {
      publishChildren();
      clearChildren();
    });

    split.rejected.connect([this] {
      clearChildren();
    });

    merge.setValidator([this](const auto& positions, const auto& name, auto& summary) {
      return assemble(positions, name, summary);
    });

    merge.accepted.connect([this] {
      if (valid() && assembled) {
        publish(std::move(*assembled), MapOperations::info(newId, target, 0, merge.name()));
      }

      assembled.reset();
    });

    merge.rejected.connect([this] {
      assembled.reset();
    });
  }

  [[nodiscard]] bool bound() const {
    return project.documents && canvas.documents == project.documents && tree.info(canvas.entry.id) != nullptr;
  }

  bool fail(std::string reason) {
    error = reason.empty() ? tr("Could not complete the map operation.") : std::move(reason);
    host.failed.emit(error);
    return false;
  }

  bool valid() {
    if (!bound()) {
      return fail(tr("Open the project map first."));
    }

    if (painting(canvas) || (host.strokeActive && host.strokeActive())) {
      return fail(tr("Finish the current tile stroke first."));
    }

    error.clear();
    return true;
  }

  [[nodiscard]] std::string name(int id) const {
    return tree.info(id)->at("name").get<std::string>();
  }

  const Json* currentTarget() {
    if (!valid()) {
      return nullptr;
    }

    const auto* value = tree.map(target);
    if (value == nullptr) {
      fail(tr("The selected map is no longer available."));
    }

    return value;
  }

  void rememberView() {
    if (!host.center) {
      return;
    }

    const int index = project.indexOfMap(canvas.entry.id);
    const auto position = host.center();
    if (index >= 0 && std::isfinite(position.x) && std::isfinite(position.y)) {
      project.maps.at(index).scrollX = position.x;
      project.maps.at(index).scrollY = position.y;
    }
  }

  bool capture() {
    if (!valid()) {
      return false;
    }

    rememberView();
    if (!canvas.mapDataModified()) {
      return true;
    }

    const int index = project.indexOfMap(canvas.entry.id);
    if (!tree.capture(canvas)) {
      return fail(tree.error());
    }

    if (index != project.indexOfMap(canvas.entry.id)) {
      sync(false, true);
    }

    // Further strokes are relative to this staged revision. The tree remains
    // dirty until the corresponding checked write succeeds.
    if (auto staged = tree.mapSnapshot(canvas.entry.id); staged != nullptr && *staged != canvas.source()) {
      canvas.checkpointSnapshot(std::move(staged));
    }

    return true;
  }

  void sync(bool replaced, bool refresh) {
    if (!bound()) {
      return;
    }

    const int index = project.indexOfMap(canvas.entry.id);
    if (index < 0) {
      return;
    }

    canvas.entry = project.maps.at(index);
    tree.setCurrent(canvas.entry.id);
    if (refresh) {
      browser.refresh();
    }

    if (browser.tree().rowForMap(index) < 0) {
      browser.open(index);
    } else {
      browser.select(index);
    }

    if (host.mapChanged) {
      host.mapChanged(index, replaced);
    }
  }

  void replace(MapState next, bool refresh = true) {
    if (host.beforeMapChange) {
      host.beforeMapChange();
    }

    const int previous = canvas.entry.id;
    const int id = next.entry.id;
    if (previous == id) {
      next.regions = std::move(canvas.regions);
    } else {
      // A RegionDefinitions copy is a dialog draft without a backing file.
      // Move the owner, including its original bytes and undo stack.
      if (canvas.regions.isModified()) {
        parked.insert_or_assign(previous, std::move(canvas.regions));
      }

      if (const auto item = parked.extract(id)) {
        next.regions = std::move(item.mapped());
      }
    }

    canvas = std::move(next);
    sync(true, refresh);
    if (!canvas.regions.error().empty()) {
      host.failed.emit(canvas.regions.error());
    }
  }

  [[nodiscard]] bool hasStart(int id) const {
    // The managed document is current after a System save. The typed
    // catalogue can still reflect the last full project load.
    const auto saved = project.documents->find(rpgm::files::dataFile(project.data, rpgm::files::SYSTEM));
    if (!saved || rpgm::SystemPositions(saved->value()).usesMap(id)) {
      return true;
    }

    const auto* draft = host.stagedSystem ? host.stagedSystem() : nullptr;
    return draft != nullptr && rpgm::SystemPositions(*draft).usesMap(id);
  }

  bool history(bool forward) {
    if (!valid() || host.isOpen()) {
      return false;
    }

    if (forward && canvas.mapDataModified()) {
      return false;
    }

    if (!capture()) {
      return false;
    }

    for (const auto& entry : project.maps) {
      if (tree.wouldRemove(entry.id, forward) && hasStart(entry.id)) {
        return fail(tr("Move the player or vehicle starting location before removing this map."));
      }
    }

    MapState next;
    if (!(forward ? tree.redo(&next) : tree.undo(&next))) {
      return fail(tree.error());
    }

    cutId = 0;
    if (canvas.entry.id == next.entry.id && canvas.source() == next.source()) {
      sync(false, true);
    } else {
      replace(std::move(next));
    }

    return true;
  }

  bool reload() {
    if (!valid()) {
      return false;
    }

    rememberView();
    MapState next;
    if (!tree.reload(canvas, next)) {
      return fail(tree.error());
    }

    if (host.beforeMapChange) {
      host.beforeMapChange();
    }

    canvas = std::move(next);
    sync(true, true);
    host.message.emit(trFormat("Reloaded {}", canvas.path.filename().string()));
    return true;
  }

  bool prepare(MapState& next, int id, const std::string& label, const Json& map) {
    if (!MapOperations::valid(map)) {
      return fail(tr("Invalid map data."));
    }

    const auto result = next.load(project, MapEntry{.id = id, .name = label}, false, &map);
    if (result.hasErrors()) {
      return fail(std::string(result.lastError()));
    }

    if (id == newId && !next.regions.error().empty()) {
      return fail(next.regions.error());
    }

    return true;
  }

  bool publish(MapState next, Json info) {
    if (!valid()) {
      return false;
    }

    if (tree.insert(target, std::move(info), next.source(), next.entry.id) == 0) {
      return fail(tree.error());
    }

    // Reusing an ID after undoing an insertion abandons that redo branch.
    parked.erase(next.entry.id);
    replace(std::move(next));
    return true;
  }

  bool insert(const std::string& label, const Json& data) {
    MapState next;
    return prepare(next, newId, label, data) && publish(std::move(next), MapOperations::info(newId, target, 0, label));
  }

  bool edit(const Json& data, const std::string& label) {
    const auto* original = currentTarget();
    if (original == nullptr) {
      return false;
    }

    const bool replaceGrid = data != *original;
    if (!replaceGrid && name(target) == label) {
      return true;
    }

    MapState next;
    if (replaceGrid && !prepare(next, target, label, data)) {
      return false;
    }

    if (!tree.edit(target, {{"name", label}}, data)) {
      return fail(tree.error());
    }

    if (target == canvas.entry.id && replaceGrid) {
      replace(std::move(next));
    } else {
      sync(false, true);
    }

    return true;
  }

  bool commitProperties() {
    if (!valid()) {
      return false;
    }

    if (newId != 0) {
      return insert(properties.name(), MapOperations::edit(nullptr, properties.result()));
    }

    const auto* data = currentTarget();
    if (data == nullptr) {
      return false;
    }

    const auto edited = MapOperations::edit(*data, properties.result());
    if (!edited.is_object()) {
      return fail(tr("Check the map dimensions and tileset."));
    }

    const auto size = std::pair{edited.at("width").get<int>(), edited.at("height").get<int>()};
    const auto count = [](const Json& map) {
      return std::ranges::count_if(rpgm::mapData::events(map), [](const Json& row) {
        return row.is_object();
      });
    };

    const auto removed = count(*data) - count(edited);
    if (removed > 0 && crop != size) {
      notice.show(
          tr("Resize Map"), trFormat("Resizing removes {} events outside the new map.", removed), tr("Choose Continue, then apply the new size to remove those events."),
          [this, size] {
            crop = size;
          },
          {}, tr("Continue"));
      return false;
    }

    crop.reset();
    return edit(edited, properties.name());
  }

  bool regionsFor(int id, RegionDefinitions& result) {
    if (id == canvas.entry.id) {
      result = canvas.regions;
    } else if (const auto found = parked.find(id); found != parked.end()) {
      result = found->second;
    } else if (!tree.loadRegions(result, id)) {
      return fail(tree.error());
    }

    if (!result.error().empty()) {
      return fail(result.error());
    }

    return true;
  }

  static MapAssembly::Regions definedRegions(const RegionDefinitions& source) {
    MapAssembly::Regions entries;
    for (int region = 1; region <= MAX_REGION; ++region) {
      const auto& name = source.name(region);
      const auto color = source.color(region);
      if (!name.empty() || color) {
        entries.emplace(region, MapAssembly::Region{.name = name, .color = color});
      }
    }

    return entries;
  }

  static void combineRegions(RegionDefinitions& draft, const MapAssembly::Regions& entries, const MapAssembly::Source& mapping, std::vector<std::string>& warnings) {
    for (const auto& [region, definition] : entries) {
      const auto& [label, color] = definition;
      const auto item = mapping.regionIds.find(region);
      const int id = item == mapping.regionIds.end() ? region : item->second;
      if ((!label.empty() && !draft.name(id).empty() && label != draft.name(id)) || (color && draft.color(id) && color != draft.color(id))) {
        warnings.push_back(trFormat("Map {} has a different definition for region {}. The first name and color take precedence.", mapping.mapId, id));
      }

      if (draft.name(id).empty() && !label.empty()) {
        draft.setName(id, label);
      }

      if (!draft.color(id) && color) {
        draft.setColor(id, color);
      }
    }
  }

  bool copy(bool cut) {
    const auto* source = currentTarget();
    if (source == nullptr) {
      return false;
    }

    Json payload = MapOperations::clipboard(*source, *tree.info(target));
    if (payload.is_null()) {
      return fail(tr("Cannot copy this map."));
    }

    std::optional<RegionDefinitions> definitions;
    if (project.extensionsEnabled && !regionsFor(target, definitions.emplace())) {
      return false;
    }

    if (!Clipboard::instance().set(Clipboard::Kind::Map, payload)) {
      return fail(tr("Cannot copy the map to the clipboard."));
    }

    clipboard = std::move(payload);
    clipboardRegions = std::move(definitions);
    cutId = cut ? target : 0;
    host.message.emit(cut ? tr("Paste to move this map and its children.") : tr("Copied map."));
    return true;
  }

  bool paste() {
    const auto payload = Clipboard::instance().get(Clipboard::Kind::Map);
    if (!payload) {
      return fail(tr("The clipboard does not contain a map."));
    }

    const bool local = *payload == clipboard;
    if (local && cutId != 0) {
      const int id = cutId;
      if (!tree.canMove(id, target, MapTreeDocument::Drop::Into)) {
        return fail(tr("The cut map cannot be moved there."));
      }

      MapState next;
      if (canvas.entry.id != id && !tree.load(next, id)) {
        return fail(tree.error());
      }

      if (!tree.move(id, target, MapTreeDocument::Drop::Into)) {
        return fail(tree.error());
      }

      cutId = 0;
      if (canvas.entry.id == id) {
        sync(false, true);
      } else {
        replace(std::move(next));
      }

      return true;
    }

    auto record = MapOperations::pasted(*payload);
    if (!record) {
      return fail(tr("The map on the clipboard is invalid."));
    }

    newId = tree.nextId();
    if (newId == 0) {
      return fail(tr("No free map ID."));
    }

    std::vector<std::string> warnings;
    const int source = record->info.at("id").get<int>();
    redirectSelfLinks(record->map, source, newId, warnings);
    MapState next;
    if (!prepare(next, newId, record->info.at("name").get<std::string>(), record->map)) {
      return false;
    }

    if (local && clipboardRegions && project.extensionsEnabled) {
      auto draft = next.regions;
      MapAssembly::Source identity;
      identity.mapId = source;
      combineRegions(draft, definedRegions(*clipboardRegions), identity, warnings);
      if (draft.isModified() && !next.regions.apply(draft)) {
        return fail(tr("Could not copy region definitions."));
      }
    }

    if (!publish(std::move(next), std::move(record->info))) {
      return false;
    }

    cutId = 0;
    if (!warnings.empty()) {
      notice.show(tr("Pasted Map"), trFormat("{} references need review.", warnings.size()), tr("Check references in scripts, plugin commands and variable-based locations."));
    }

    return true;
  }

  void clearChildren() {
    childIds.clear();
    children.clear();
    childRegions.clear();
  }

  void publishChildren() {
    if (!valid() || children.empty()) {
      return;
    }

    if (!tree.insertBatch(target, std::move(children))) {
      fail(tree.error());
      return;
    }

    // Keep drafts belonging to the old redo branch out of reused map IDs.
    for (const int id : childIds) {
      parked.erase(id);
    }

    parked.merge(childRegions);
    sync(false, true);
  }

  bool partition(const std::vector<MapSplit::Rect>& pieces, std::string& summary) {
    clearChildren();
    const auto* source = currentTarget();
    if (source == nullptr) {
      summary = error;
      return false;
    }

    childIds = tree.nextIds(pieces.size());
    if (childIds.size() != pieces.size()) {
      summary = tr("Not enough free map IDs for these pieces.");
      return false;
    }

    std::vector<Json> maps;
    std::vector<std::string> warnings;
    std::shared_ptr<const rpgm::MapSplitLinks> origin;
    if (!MapSplit::compose(*source, target, pieces, childIds, maps, summary, warnings, tree.eventLimit(), &origin)) {
      return false;
    }

    MapAssembly::Regions definitions;
    if (project.extensionsEnabled) {
      RegionDefinitions regions;
      if (!regionsFor(target, regions)) {
        summary = error;
        return false;
      }

      definitions = definedRegions(regions);
    }

    const auto base = name(target);
    for (std::size_t index = 0; index < childIds.size(); ++index) {
      const int id = childIds.at(index);
      const auto label = trFormat("{} · Part {}", base, index + 1);
      children.push_back({.id = id, .info = MapOperations::info(id, target, 0, label), .map = std::move(maps.at(index)), .origin = origin});
      if (definitions.empty()) {
        continue;
      }

      auto& regions = childRegions[id];
      if (!tree.prepareRegions(regions, id)) {
        summary = tree.error();
        return false;
      }

      auto draft = regions;
      combineRegions(draft, definitions, {.mapId = target}, warnings);
      if (draft.isModified() && !regions.apply(draft)) {
        summary = tr("Could not copy region definitions.");
        return false;
      }
    }

    summary = warningSummary(warnings);
    return true;
  }

  bool assemble(const std::vector<rpgm::MapPlacement>& positions, const std::string& label, std::string& summary) {
    assembled.reset();
    if (!valid()) {
      summary = error;
      return false;
    }

    Json map;
    std::vector<std::string> warnings;
    MapAssembly::MapRegions definitions;
    if (project.extensionsEnabled) {
      for (const auto& position : positions) {
        RegionDefinitions regions;
        if (!regionsFor(position.mapId, regions)) {
          summary = error;
          return false;
        }

        definitions.emplace(position.mapId, definedRegions(regions));
      }
    }

    std::vector<MapAssembly::Source> sources;
    if (!MapAssembly::compose(tree, positions, newId, map, summary, warnings, &sources, definitions)) {
      return false;
    }

    MapState next;
    if (!prepare(next, newId, label, map)) {
      summary = error;
      return false;
    }

    if (project.extensionsEnabled) {
      auto draft = next.regions;

      for (const auto& source : sources) {
        combineRegions(draft, definitions.at(source.mapId), source, warnings);
      }

      if (draft.isModified() && !next.regions.apply(draft)) {
        summary = tr("Could not merge region definitions.");
        return false;
      }
    }

    summary = warningSummary(warnings);
    assembled.emplace(std::move(next));
    return true;
  }

  void generate() {
    const auto* source = currentTarget();
    if (source == nullptr) {
      return;
    }

    Json generated = *source;
    const auto seed = static_cast<std::uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    std::string detail;
    if (!DungeonGenerator::generate(generated, dungeon.options(seed), detail)) {
      fail(std::move(detail));
      return;
    }

    edit(generated, name(target));
  }

  bool erase() {
    if (!valid() || tree.info(target) == nullptr) {
      return false;
    }

    if (hasStart(target)) {
      return fail(tr("Move the player or vehicle starting location before deleting this map."));
    }

    MapState next;
    const bool active = canvas.entry.id == target;
    if (!tree.erase(target, active ? &next : nullptr)) {
      return fail(tree.error());
    }

    if (target == cutId) {
      cutId = 0;
    }

    if (active) {
      replace(std::move(next));
    } else {
      sync(false, true);
    }

    return true;
  }

  bool request(Action action, int id) {
    if (host.isOpen() || !valid()) {
      return false;
    }

    if ((id != 0 && tree.info(id) == nullptr) || (id == 0 && action != Action::New && action != Action::Sample && action != Action::Paste)) {
      return fail(tr("Select an available map."));
    }

    if (action != Action::SavePreset && !capture()) {
      return false;
    }

    target = id;
    crop.reset();
    newId = 0;
    if (action == Action::New || action == Action::Sample || action == Action::Merge) {
      newId = tree.nextId();
      if (newId == 0) {
        return fail(tr("No free map ID."));
      }
    }

    switch (action) {
    case Action::New:
      properties.open(project, trFormat("MAP{:03}", newId), nullptr, mapDrafts());
      break;
    case Action::Properties: {
      const auto* data = currentTarget();
      if (data == nullptr) {
        return false;
      }

      properties.open(project, name(id), *data, mapDrafts());
      break;
    }

    case Action::Copy:
    case Action::Cut:
      return copy(action == Action::Cut);
    case Action::Paste:
      return paste();
    case Action::Delete:
      if (project.maps.size() <= 1) {
        return fail(tr("The last map cannot be deleted."));
      }

      if (hasStart(id)) {
        return fail(tr("Move the player or vehicle starting location before deleting this map."));
      }

      notice.show(
          tr("Delete Map"), trFormat("Delete {:03} {} from the map tree?", id, name(id)),
          tr("Child maps move up one level. Check events and scripts that refer to this map. The original file stays on disk."),
          [this] {
            erase();
          },
          {}, tr("Delete"));
      break;
    case Action::Shift: {
      const auto* data = currentTarget();
      if (data == nullptr) {
        return false;
      }

      shift.open(data->at("width").get<int>(), data->at("height").get<int>());
      break;
    }

    case Action::Sample:
      samples.open();
      break;
    case Action::SavePreset: {
      std::string detail;
      auto preview = MapPresetPreview::create(project, tree, id, detail, &canvas, mapDrafts());
      if (!preview) {
        return fail(std::move(detail));
      }

      if (!preset.open(preview->map, std::move(preview->name), preview->mz, std::move(preview->png))) {
        return fail(tr("Could not open the map preset dialog."));
      }

      break;
    }

    case Action::Dungeon: {
      if (browser.canGenerateDungeon && !browser.canGenerateDungeon()) {
        return fail(tr("Dungeon generation is unavailable."));
      }

      if (id == canvas.entry.id) {
        dungeon.open(canvas.tiles);
      } else {
        std::string detail;
        const auto tiles = MapPresetPreview::loadTiles(project, tree, id, detail, mapDrafts());
        if (!tiles) {
          return fail(std::move(detail));
        }

        dungeon.open(*tiles);
      }

      break;
    }

    case Action::Split:
      if (!split.open(tree, id)) {
        return fail(tr("Could not open this map for splitting."));
      }

      break;

    case Action::Merge:
      if (project.maps.size() < 2 || !merge.open(project, tree, id)) {
        return fail(tr("Select at least two available maps to merge."));
      }

      break;
    }

    return host.isOpen() || fail(tr("Could not open the map dialog."));
  }

  glacier::Dialog* active() {
    if (notice.isOpen()) {
      return &notice;
    }

    if (properties.isOpen()) {
      return &properties;
    }

    if (shift.isOpen()) {
      return &shift;
    }

    if (samples.isOpen()) {
      return &samples;
    }

    if (preset.isOpen()) {
      return &preset;
    }

    if (dungeon.isOpen()) {
      return &dungeon;
    }

    if (split.isOpen()) {
      return &split;
    }

    return merge.isOpen() ? &merge : nullptr;
  }
};

MapWorkspace::MapWorkspace(Project& project, MapState& canvas, MapBrowser& browser)
: m_impl(std::make_unique<Impl>(*this, project, canvas, browser)) {}

MapWorkspace::~MapWorkspace() {
  m_impl->browser.clearDocument();
}

bool MapWorkspace::open() {
  if (isOpen()) {
    return false;
  }

  if (m_impl->bound() && isModified()) {
    return m_impl->fail(tr("Save or discard pending edits before reopening the map tree."));
  }

  reset();
  if (!m_impl->browser.ready() || !m_impl->project.documents || m_impl->project.documents != m_impl->canvas.documents) {
    return m_impl->fail(tr("Load the project and its current map first."));
  }

  if (!m_impl->tree.open(m_impl->project)) {
    return m_impl->fail(m_impl->tree.error());
  }

  const int id = m_impl->canvas.entry.id;
  const int index = m_impl->project.indexOfMap(id);
  if (index < 0 || !m_impl->tree.setCurrent(id)) {
    m_impl->tree.reset();
    return m_impl->fail(tr("The current map is missing from this project."));
  }

  m_impl->browser.canPaste = [] {
    return Clipboard::instance().has(Clipboard::Kind::Map);
  };

  m_impl->browser.setDocument(m_impl->tree);
  m_impl->browser.open(index);
  m_impl->canvas.entry = m_impl->project.maps.at(index);
  return true;
}

void MapWorkspace::reset() {
  while (auto* dialog = activeDialog()) {
    dialog->reject();
  }

  m_impl->browser.clearDocument();
  m_impl->browser.canPaste = {};
  m_impl->tree.reset();
  m_impl->parked.clear();
  m_impl->assembled.reset();
  m_impl->clipboardRegions.reset();
  m_impl->clipboard = nullptr;
  m_impl->cutId = 0;
  m_impl->error.clear();
}

MapTreeDocument& MapWorkspace::document() {
  return m_impl->tree;
}

bool MapWorkspace::select(int mapId) {
  const auto restore = [this] {
    const int index = m_impl->project.indexOfMap(m_impl->canvas.entry.id);
    if (index >= 0) {
      m_impl->browser.select(index);
    }

    return false;
  };

  if (isOpen() || !m_impl->valid()) {
    return restore();
  }

  if (mapId == m_impl->canvas.entry.id) {
    m_impl->sync(false, false);
    return true;
  }

  MapState next;
  if (!m_impl->tree.load(next, mapId)) {
    m_impl->fail(m_impl->tree.error());
    return restore();
  }

  if (!m_impl->capture()) {
    return restore();
  }

  m_impl->replace(std::move(next), false);
  return true;
}

bool MapWorkspace::capture() {
  return !isOpen() && m_impl->capture();
}

bool MapWorkspace::replaceEvents(int mapId, const MapTreeDocument::Json& before, const MapTreeDocument::Json& after) {
  if (isOpen() || !m_impl->valid()) {
    return false;
  }

  if (mapId != m_impl->canvas.entry.id || !after.is_array() || m_impl->canvas.updatedEvents() != before) {
    return m_impl->fail(tr("The map events have changed. Review the import again."));
  }

  if (!m_impl->capture()) {
    return false;
  }

  m_impl->target = mapId;
  const auto* current = m_impl->currentTarget();
  if (current == nullptr || rpgm::mapData::events(*current) != before) {
    return m_impl->fail(tr("The map events have changed. Review the import again."));
  }

  auto result = *current;
  rpgm::mapData::setEvents(result, after);
  return m_impl->edit(result, m_impl->name(mapId));
}

bool MapWorkspace::save() {
  return !isOpen() && saveForExit();
}

bool MapWorkspace::saveForExit() {
  if (!m_impl->capture()) {
    return false;
  }

  std::map<int, RegionDefinitions*> pending;

  for (auto& [id, definitions] : m_impl->parked) {
    if (m_impl->tree.info(id) != nullptr && definitions.isModified()) {
      pending.emplace(id, &definitions);
    }
  }

  if (!m_impl->tree.save(&m_impl->canvas, pending)) {
    return m_impl->fail(m_impl->tree.error());
  }

  std::erase_if(m_impl->parked, [](const auto& item) {
    return !item.second.isModified();
  });

  m_impl->sync(false, true);
  return true;
}

bool MapWorkspace::reload() {
  if (isOpen() || !m_impl->valid()) {
    return false;
  }

  if (!m_impl->project.documents->find(m_impl->canvas.path)) {
    return m_impl->fail(tr("Save this new map before reloading it."));
  }

  if (!m_impl->canvas.isModified() && !m_impl->tree.mapModified(m_impl->canvas.entry.id)) {
    return m_impl->reload();
  }

  m_impl->notice.show(
      tr("Reload Map"), trFormat("Reload {} from disk?", m_impl->canvas.entry.name), tr("Unsaved tile, event and region edits on this map will be discarded. Other maps will keep their edits."),
      [this] {
        m_impl->reload();
      },
      {}, tr("Reload"));
  return true;
}

bool MapWorkspace::undo() {
  return m_impl->history(false);
}

bool MapWorkspace::redo() {
  return m_impl->history(true);
}

bool MapWorkspace::canUndo() const {
  return !isOpen() && m_impl->bound() && !painting(m_impl->canvas) && (!strokeActive || !strokeActive()) && m_impl->tree.canUndo();
}

bool MapWorkspace::canRedo() const {
  return !isOpen() && m_impl->bound() && !painting(m_impl->canvas) && (!strokeActive || !strokeActive()) && m_impl->tree.canRedo() && !m_impl->canvas.mapDataModified();
}

bool MapWorkspace::isModified() const {
  if (!m_impl->bound()) {
    return false;
  }

  if (m_impl->tree.isModified() || m_impl->canvas.isModified()) {
    return true;
  }

  return std::ranges::any_of(m_impl->parked, [this](const auto& item) {
    return m_impl->tree.info(item.first) != nullptr && item.second.isModified();
  });
}

const std::string& MapWorkspace::error() const {
  return m_impl->error;
}

void MapWorkspace::setGroupedObjects(bool grouped) {
  m_impl->properties.setGroupedObjects(grouped);
}

bool MapWorkspace::request(MapBrowser::Action action, int id) {
  return m_impl->request(action, id);
}

bool MapWorkspace::showMapReference(int mapId, int encounter) {
  if (!request(Action::Properties, mapId) || !m_impl->properties.isOpen()) {
    return false;
  }

  m_impl->properties.selectReference(encounter);
  return true;
}

bool MapWorkspace::cut(int id) {
  return request(Action::Cut, id);
}

bool MapWorkspace::merge(int id) {
  return request(Action::Merge, id);
}

bool MapWorkspace::isOpen() const {
  return activeDialog() != nullptr;
}

glacier::Dialog* MapWorkspace::activeDialog() const {
  return m_impl->active();
}

void MapWorkspace::layout(glacier::Rect area) {
  if (m_impl->properties.isOpen()) {
    m_impl->properties.layout(area);
  } else if (m_impl->shift.isOpen()) {
    m_impl->shift.layout(area);
  } else if (m_impl->samples.isOpen()) {
    m_impl->samples.layout(area);
  } else if (m_impl->preset.isOpen()) {
    m_impl->preset.layout(area);
  } else if (m_impl->dungeon.isOpen()) {
    m_impl->dungeon.layout(area);
  } else if (m_impl->merge.isOpen()) {
    m_impl->merge.layout(area);
  } else if (m_impl->split.isOpen()) {
    m_impl->split.layout(area);
  }
}

bool MapWorkspace::handle(glacier::render::Renderer& renderer, const glacier::render::InputEvent& event, glacier::Rect area) {
  using enum glacier::render::InputEventType;
  if (!isOpen()) {
    return false;
  }

  if (!m_impl->bound()) {
    reset();
    return false;
  }

  if (m_impl->notice.isOpen()) {
    m_impl->notice.handle(event, area);
  } else if (m_impl->properties.isOpen()) {
    m_impl->properties.handle(renderer, event, area);
  } else if (m_impl->shift.isOpen()) {
    m_impl->shift.handle(event, area);
  } else if (m_impl->samples.isOpen()) {
    m_impl->samples.handle(event, area, &renderer.window());
  } else if (m_impl->preset.isOpen()) {
    m_impl->preset.handle(event, area);
  } else if (m_impl->dungeon.isOpen()) {
    m_impl->dungeon.handle(event, area);
  } else if (m_impl->merge.isOpen()) {
    m_impl->merge.handle(event, area);
  } else if (m_impl->split.isOpen()) {
    m_impl->split.handle(event, area);
  }

  return event.type != Quit && event.type != WindowMoved && event.type != Resize && event.type != DpiChanged && event.type != FocusLost;
}

void MapWorkspace::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (auto* dialog = activeDialog()) {
    if (dialog == &m_impl->notice && m_impl->properties.isOpen()) {
      m_impl->properties.render(renderer, theme);
    }

    dialog->render(renderer, theme);
  }
}
} // namespace editor
