#pragma once

#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventState.hpp"
#include "Database/Globals.hpp"
#include "Database/MapData.hpp"
#include "Database/MapPlanes.hpp"
#include "Database/ProjectFiles.hpp"
#include "Database/TileHelper.hpp"
#include "Editor/Logging/Log.hpp"
#include "Editor/Map/EventDefaults.hpp"
#include "Editor/Map/EventGraphic.hpp"
#include "Editor/Map/EventMotion.hpp"
#include "Editor/Map/EventPreviewPages.hpp"
#include "Editor/Map/MapDocument.hpp"
#include "Editor/Map/RegionDefinitions.hpp"
#include "Editor/Map/Tilemap/MapTiles.hpp"
#include "Editor/Project/ProjectExtensions.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/core/SpdlogSink.hpp"
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <format>
#include <fstream>
#include <magic_enum/magic_enum.hpp>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace editor {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;

inline Json readFile(const fs::path& file) {
  std::ifstream stream(file);
  return stream ? Json::parse(stream, nullptr, false) : Json{};
}

struct MapEntry {
  int id;
  std::string name;
  int parentId{};
  int order{};
  float scrollX{};
  float scrollY{};
  bool expanded{true};
};

struct Project {
  fs::path data;
  std::string title;
  fs::path projectFile;
  std::optional<ProjectFiles::ProjectVersion> version;
  bool extensionsEnabled{};

  // An MV plugin may add MZ fields to System.json. Prefer the selected project marker.
  [[nodiscard]] bool isMZ() const {
    if (version) {
      return version->isMZ;
    }

    if (!documents) {
      return false;
    }

    const auto system = documents->find(rpgm::files::dataFile(data, rpgm::files::SYSTEM));
    return system && (system->value().contains("advanced") || system->value().contains("tileSize"));
  }

  [[nodiscard]] std::string displayTitle() const {
    if (!title.empty()) {
      return title;
    }

    const auto name = projectFile.empty() ? data.parent_path().lexically_normal().filename() : projectFile.stem();
    const auto text = name.u8string();
    return std::string(text.begin(), text.end());
  }

  int tileSize{};
  int characterShift{6};
  std::vector<MapEntry> maps;
  int editMapId{};

  [[nodiscard]] int indexOfMap(int id) const {
    const auto match = std::ranges::find(maps, id, &MapEntry::id);
    return match == maps.end() ? -1 : int(match - maps.begin());
  }

  [[nodiscard]] int initialMapIndex() const {
    if (const int index = indexOfMap(editMapId); index >= 0) {
      return index;
    }

    if (maps.empty()) {
      return -1;
    }

    // The array is indexed by ID. The editor order is independent of it.
    const auto first = std::ranges::min_element(maps, {}, [](const MapEntry& map) {
      return std::pair{map.parentId != 0, map.order};
    });

    return int(first - maps.begin());
  }

  void revealMap(int index) {
    for (size_t remaining = maps.size(); index >= 0 && index < int(maps.size()) && remaining > 0; --remaining) {
      if (maps[index].parentId <= 0) {
        break;
      }

      index = indexOfMap(maps[index].parentId);
      if (index >= 0) {
        maps[index].expanded = true;
      }
    }
  }

  std::shared_ptr<rpgm::DatabaseDocuments> documents;
  std::shared_ptr<Database> database;

  glacier::DiagnosticBag open(const fs::path& path) {
    Project next;
    auto result = next.read(path);
    if (!result.hasErrors()) {
      *this = std::move(next);
      ResourceManager::instance()->setBasepath(data.parent_path().string());
    }

    return result;
  }

  // Reading a candidate on a worker must not switch the live resource paths.
  glacier::DiagnosticBag read(fs::path path) {
    glacier::DiagnosticBag diagnostics(glacier::spdlogSink(Log::logger(Log::Source::APP)));
    std::error_code ec;
    projectFile.clear();
    version.reset();
    extensionsEnabled = false;
    if (fs::is_regular_file(path, ec)) {
      version = ProjectFiles::readVersion(path);
      if (!version) {
        diagnostics.error("Unsupported project version");
        return diagnostics;
      }

      projectFile = path;
      path = path.parent_path();
    }

    data = path / "data";
    documents = std::make_shared<rpgm::DatabaseDocuments>(data);
    const auto& system = documents->value(rpgm::files::dataFile(data, rpgm::files::SYSTEM));
    if (!system.contains("gameTitle") || !system["gameTitle"].is_string() || (system.contains("tileSize") && !system["tileSize"].is_number_integer())) {
      diagnostics.error("Invalid System.json");
      return diagnostics;
    }

    title = system["gameTitle"].get<std::string>();
    if (projectFile.empty()) {
      const bool preferMZ = isMZ();
      for (const bool mz : {preferMZ, !preferMZ}) {
        const auto marker = path / (mz ? "Game.rmmzproject" : "Game.rpgproject");
        if (!fs::is_regular_file(marker, ec)) {
          continue;
        }

        if (auto detected = ProjectFiles::readVersion(marker)) {
          version = std::move(detected);
          projectFile = marker;
          break;
        }
      }
    }

    extensionsEnabled = projectExtensionsEnabled(path);
    tileSize = system.value("tileSize", 48);
    if (tileSize <= 0) {
      diagnostics.error("Invalid tile size");
      return diagnostics;
    }

    const bool haveSets = documents->value(rpgm::files::dataFile(data, rpgm::files::TILESETS)).is_array();
    maps.clear();
    editMapId = system.contains("editMapId") && system["editMapId"].is_number_integer() ? system["editMapId"].get<int>() : 0;
    const auto& info = documents->value(rpgm::files::dataFile(data, rpgm::files::MAP_INFOS));
    if (!haveSets || !info.is_array()) {
      diagnostics.error("Invalid map index or tileset database");
      return diagnostics;
    }

    for (const auto& [index, item] : info.items()) {
      if (item.is_null()) {
        continue;
      }

      if (!item.is_object() || !item.contains("id") || !item["id"].is_number_integer() || !item.contains("name") || !item["name"].is_string()) {
        diagnostics.error("Invalid record at MapInfos.json index {}", index);
        continue;
      }

      const auto integer = [&](const char* key) {
        return item.contains(key) && item[key].is_number_integer() ? item[key].get<int>() : 0;
      };

      const auto offset = [&](const char* key) {
        return item.contains(key) && item[key].is_number() ? item[key].get<float>() : 0.f;
      };

      maps.push_back({item.at("id"), item.at("name"), integer("parentId"), integer("order"), offset("scrollX"), offset("scrollY"),
                      item.contains("expanded") && item["expanded"].is_boolean() && item["expanded"].get<bool>()});
    }

    if (maps.empty()) {
      diagnostics.error("The project contains no maps");
      return diagnostics;
    }

    // Share the worker's inputs with the typed readers and the database tabs.
    // Animation and common event lists use their lightweight name indexes.
    if (!diagnostics.hasErrors()) {
      for (const auto name : {
               rpgm::files::ACTORS,
               rpgm::files::ITEMS,
               rpgm::files::CLASSES,
               rpgm::files::STATES,
               rpgm::files::SKILLS,
               rpgm::files::WEAPONS,
               rpgm::files::ARMORS,
               rpgm::files::ENEMIES,
               rpgm::files::TROOPS,
           }) {
        (void)documents->open(rpgm::files::dataFile(data, name));
      }
    }

    return diagnostics;
  }
};

struct MapState {
  MapDocument document;
  RegionDefinitions regions;
  MapTiles tiles;
  fs::path path;
  using Snapshot = std::shared_ptr<const Json>;

  [[nodiscard]] const Json& source() const {
    static const Json empty;
    return m_source ? *m_source : empty;
  }

  [[nodiscard]] const Snapshot& snapshot() const {
    return m_source;
  }

  [[nodiscard]] static Snapshot snapshot(const rpgm::DatabaseDocuments::Input& input) {
    return input ? Snapshot(input, &input->value()) : nullptr;
  }

private:
  Snapshot m_source;

  [[nodiscard]] fs::path projectRoot() const {
    return path.parent_path().parent_path();
  }

  [[nodiscard]] fs::path regionFile() const {
    return projectRoot() / "oreconfig" / std::format("Regions{:03}.json", entry.id);
  }

  struct EventEdit {
    int id{};
    Json before;
    Json after;
  };

  struct EventChange : EventEdit {
    std::size_t previousSize{};
    std::size_t insertedSize{};
    std::vector<EventEdit> related;
  };

  std::optional<Json> m_events;
  std::optional<EventPreviewPages> m_gamePages;

  // Event coordinates can be edited directly. Compare against the last
  // checkpoint without walking the JSON records on each frame.
  struct EventPosition {
    int id;
    int x;
    int y;
  };

  std::vector<EventPosition> m_savedPositions;

  void checkpointPositions() {
    m_savedPositions.clear();
    m_savedPositions.reserve(actors.size());
    for (const auto& actor : actors) {
      if (actor.id != 0) {
        m_savedPositions.push_back({.id = actor.id, .x = actor.x, .y = actor.y});
      }
    }
  }

  [[nodiscard]] bool positionsModified() const {
    auto saved = m_savedPositions.begin();
    for (const auto& actor : actors) {
      if (actor.id == 0) {
        continue;
      }

      if (saved == m_savedPositions.end() || saved->id != actor.id || saved->x != actor.x || saved->y != actor.y) {
        return true;
      }

      ++saved;
    }

    return saved != m_savedPositions.end();
  }

  std::map<int, EventChange> m_previews;
  std::size_t m_committedEventCount{};
  std::deque<EventChange> m_eventUndo;
  std::deque<EventChange> m_eventRedo;

public:
  std::vector<rpgm::EventState> actors;
  std::vector<EventGraphic> graphics;
  std::vector<EventMotion> routes;
  std::vector<EventMotion> motion;

  [[nodiscard]] bool eventActive(std::size_t row) const {
    if (row >= actors.size()) {
      return false;
    }

    return !m_gamePages || m_gamePages.value().page(actors.at(row).id) >= 0;
  }

  void setPreviewPages(bool enabled) {
    std::optional<EventPreviewPages> next;
    if (enabled) {
      next.emplace(documents.get());
    }

    if (next || m_gamePages) {
      const auto& records = eventRecords();
      for (std::size_t row = 0; row < actors.size(); ++row) {
        const int id = actors.at(row).id;
        if (id <= 0 || static_cast<std::size_t>(id) >= records.size()) {
          continue;
        }

        const auto& event = records.at(static_cast<std::size_t>(id));
        const int before = m_gamePages ? m_gamePages->page(id) : 0;
        const int after = next ? next->select(id, event) : 0;

        if (before != after) {
          decodePage(row, event, after);
        }
      }
    }

    m_gamePages = std::move(next);
    resetMotion();
  }

  struct AttachmentRows {
    std::size_t target;
    std::size_t source;
    EventAttachment::Axis axis;
  };

  std::vector<AttachmentRows> attachments;

  [[nodiscard]] std::shared_ptr<const EventPreviewPages::State> previewState() const {
    return m_gamePages ? m_gamePages->state() : nullptr;
  }

  bool setPreviewValue(EventPreviewPages::Kind kind, std::size_t id, std::int64_t value) {
    if (!m_gamePages) {
      return false;
    }

    auto& pages = *m_gamePages;
    const auto& records = eventRecords();
    if (!pages.setValue(kind, id, value)) {
      return false;
    }

    bool changed = false;
    for (std::size_t row = 0; row < actors.size(); ++row) {
      const int eventId = actors.at(row).id;
      if (eventId <= 0 || static_cast<std::size_t>(eventId) >= records.size()) {
        continue;
      }

      const auto& event = records.at(static_cast<std::size_t>(eventId));
      const int before = pages.page(eventId);
      const int after = pages.select(eventId, event);
      if (before == after) {
        continue;
      }

      // The engine changes the page in place, even mid-step.
      changed = true;
      decodePage(row, event, after);
      auto& current = motion.at(row);
      const auto previous = std::move(current);
      current = routes.at(row);
      startMotion(row);
      current.x = previous.x;
      current.y = previous.y;
      current.realX = previous.realX;
      current.realY = previous.realY;
    }

    if (changed) {
      refreshAttachments();
    }

    return true;
  }

  void refreshAttachments() {
    attachments.clear();
    for (const auto& route : routes) {
      const auto& link = route.attachment;
      if (link.target == 0) {
        continue;
      }

      const int targetRow = eventRow(link.target);
      const int sourceRow = eventRow(link.source);
      if (targetRow >= 0 && sourceRow >= 0) {
        attachments.push_back({.target = static_cast<std::size_t>(targetRow), .source = static_cast<std::size_t>(sourceRow), .axis = link.axis});
      }
    }
  }

  void startMotion(std::size_t row) {
    const auto& route = routes.at(row);
    auto& graphic = graphics.at(row);
    motion.at(row).start(actors.at(row));
    graphic.direction = route.direction;
    graphic.stepping = route.stepping;
    graphic.animationWait = (9 - route.speed) * 3;
    graphic.reset();
  }

  void resetMotion() {
    refreshAttachments();
    motion = routes;
    for (std::size_t row = 0; row < motion.size(); ++row) {
      startMotion(row);
    }
  }

  bool passage(int x, int y, int bit) const {
    const auto flag = [&](int id) {
      return id >= 0 && size_t(id) < tiles.flags.size() ? tiles.flags[id] : 0x10u;
    };

    for (size_t i = 0; i < motion.size(); ++i) {
      if (motion[i].x != x || motion[i].y != y || motion[i].through || actors[i].priority != 0 || graphics[i].tileId <= 0) {
        continue;
      }

      const auto mask = flag(graphics[i].tileId);
      if (!(mask & 16)) {
        return !(mask & bit);
      }
    }

    for (int i = 3; i >= 0; --i) {
      const auto mask = flag(layers[i].cells()[y * document.width + x]);
      if (!(mask & 16)) {
        return !(mask & bit);
      }
    }

    return false;
  }

  bool canStep(size_t index, int x, int y, int dx, int dy) const {
    if (!eventActive(index)) {
      return false;
    }

    const auto inside = [&](int a, int b) {
      return a >= 0 && b >= 0 && a < document.width && b < document.height;
    };

    if (!inside(x, y) || !inside(x + dx, y + dy)) {
      return false;
    }

    if (motion[index].through) {
      return true;
    }

    if (dx && dy) {
      return (canStep(index, x, y, dx, 0) && canStep(index, x + dx, y, 0, dy)) || (canStep(index, x, y, 0, dy) && canStep(index, x, y + dy, dx, 0));
    }

    const int bit = dx > 0 ? 4 : dx < 0 ? 2 : dy > 0 ? 1 : 8;
    if (!passage(x, y, bit) || !passage(x + dx, y + dy, 8 / bit)) {
      return false;
    }

    for (size_t i = 0; i < motion.size(); ++i) {
      if (i != index && !motion[i].through && actors[i].priority == 1 && motion[i].x == x + dx && motion[i].y == y + dy) {
        return false;
      }
    }

    return true;
  }

  void tickPreview() {
    const bool player = !actors.empty() && actors.front().id == 0;
    for (size_t i = 0; i < motion.size(); ++i) {
      if (!eventActive(i)) {
        continue;
      }

      auto& state = motion[i];
      state.tick(
          [&](int dx, int dy) {
            return canStep(i, state.x, state.y, dx, dy);
          },
          player ? motion.front().x : -1, player ? motion.front().y : -1);
      auto& graphic = graphics[i];
      graphic.direction = state.direction;
      graphic.stepping = state.stepping;
      graphic.animationWait = (9 - state.speed) * 3;
      graphic.tick(state.moving() && state.walking);
    }

    // Copy only after every leader has advanced, regardless of event ID order.
    for (const auto& link : attachments) {
      motion.at(link.target).follow(motion.at(link.source), link.axis);
    }
  }

  std::array<MapDocument, ::TilePainter::skRegionLayer> layers;
  MapEntry entry;
  std::string tileset;
  bool worldTileset{};

  [[nodiscard]] bool refreshTileset(const Project& project) {
    return loadTileset(project, false);
  }

  std::shared_ptr<rpgm::DatabaseDocuments> documents;

  // The player marker occupies slot zero, outside the map's event data.
  // Refresh just that slot so edits and running event routes survive a
  // database save. The caller rebuilds its event list if the marker moved.
  bool refreshPlayer(const Project& project) {
    if (!documents || documents != project.documents || documents->directory() != project.data.lexically_normal() || path.parent_path().lexically_normal() != documents->directory()) {
      return false;
    }

    const auto input = documents->find(rpgm::files::dataFile(project.data, rpgm::files::SYSTEM));
    if (!input || !input->value().is_object()) {
      return false;
    }

    const auto& system = input->value();
    const auto number = [&](const char* key, int limit) {
      const auto item = system.find(key);
      return item != system.end() && item->is_number_integer() && *item >= 0 && *item < limit ? item->get<int>() : -1;
    };
    const int column = number("startX", document.width);
    const int row = number("startY", document.height);
    const bool present = !actors.empty() && actors.front().id == 0;
    if (entry.id <= 0 || !system.contains("startMapId") || system.at("startMapId") != entry.id || column < 0 || row < 0) {
      if (present) {
        actors.erase(actors.begin());
        graphics.erase(graphics.begin());
        routes.erase(routes.begin());
        motion.erase(motion.begin());
        refreshAttachments();
      }

      return present;
    }

    const bool moved = !present || actors.front().x != column || actors.front().y != row;
    if (!present) {
      actors.emplace(actors.begin());
      graphics.emplace(graphics.begin());
      routes.emplace(routes.begin());
      motion.emplace(motion.begin());
      refreshAttachments();
    }

    actors.front() = {.id = 0, .x = column, .y = row};
    graphics.front() = {};
    const auto party = system.find("partyMembers");
    const auto leader = party != system.end() && party->is_array() && !party->empty() && party->front().is_number_integer() ? party->front() : Json(1);
    const auto database = documents->find(rpgm::files::dataFile(project.data, rpgm::files::ACTORS));
    if (database && database->value().is_array() && leader > 0 && leader < database->value().size()) {
      graphics.front() = EventGraphic::loadImage(database->value().at(leader.get<std::size_t>()));
    }

    routes.front().direction = graphics.front().initialDirection;
    motion.front() = routes.front();
    motion.front().start(actors.front());
    return moved;
  }

  glacier::DiagnosticBag load(const Project& project, const MapEntry& map, bool reload = false, const Json* prepared = nullptr) {
    return loadSnapshot(project, map, prepared != nullptr ? std::make_shared<const Json>(*prepared) : nullptr, reload);
  }

  glacier::DiagnosticBag loadSnapshot(const Project& project, const MapEntry& map, Snapshot prepared, bool reload = false) {
    glacier::DiagnosticBag diagnostics(glacier::spdlogSink(Log::logger(Log::Source::APP)));
    regions = RegionDefinitions{};
    entry = map;
    path = rpgm::files::dataFile(project.data, rpgm::files::mapName(map.id));
    documents = project.documents;
    if (!documents) {
      diagnostics.error("No project loaded");
      return diagnostics;
    }

    rpgm::DatabaseDocuments::Input input;
    if (prepared) {
      m_source = std::move(prepared);
    } else {
      input = reload ? rpgm::DatabaseDocuments::read(path) : documents->open(path);
      m_source = snapshot(input);
    }

    const auto& original = source();
    const auto tileset = original.find("tilesetId");
    if (tileset == original.end() || !tileset->is_number_integer() || !rpgm::mapData::events(original).is_array()) {
      diagnostics.error("Invalid map file {}", path.string());
      return diagnostics;
    }

    MapDocument::Layer cells;
    const auto tiles = original.find("data");
    if (tiles != original.end() && tiles->is_array() && tiles->size() <= static_cast<std::size_t>(rpgm::mapData::MAX_CELLS) * TileHelper::gkMaxLayers) {
      cells.reserve(tiles->size());
    }

    const auto error = rpgm::mapData::readPlanes(original, [&cells](int value) {
      cells.push_back(static_cast<std::uint16_t>(value));
    });

    using rpgm::mapData::PlaneError;
    switch (error) {
    case PlaneError::Structure:
      diagnostics.error("Invalid map file {}", path.string());
      return diagnostics;
    case PlaneError::Dimensions:
      diagnostics.error("Invalid map dimensions");
      return diagnostics;
    case PlaneError::Cell:
      diagnostics.error("Invalid tile");
      return diagnostics;
    case PlaneError::None:
      break;
    }

    const int columns = original.at("width").get<int>();
    const int rows = original.at("height").get<int>();
    const auto stride = static_cast<std::ptrdiff_t>(columns) * rows;
    for (int layer = 0; layer < ::TilePainter::skRegionLayer; ++layer) {
      const auto begin = cells.begin() + layer * stride;
      layers.at(layer).reset(columns, rows, MapDocument::Layer(begin, begin + stride));
    }

    document.reset(columns, rows, MapDocument::Layer(cells.begin() + ::TilePainter::skRegionLayer * stride, cells.end()));
    actors.clear();
    graphics.clear();
    routes.clear();
    motion.clear();
    m_previews.clear();
    m_eventUndo.clear();
    m_eventRedo.clear();
    m_events.reset();
    if (m_gamePages) {
      m_gamePages.emplace(documents.get());
    }

    const auto& events = eventRecords();
    refreshPlayer(project);

    for (size_t i = 1; i < events.size(); ++i) {
      if (!events[i].is_object()) {
        continue;
      }

      const auto& event = events[i];
      if (!event.contains("x") || !event.contains("y") || !event["x"].is_number_integer() || !event["y"].is_number_integer() || (event.contains("name") && !event["name"].is_string())) {
        diagnostics.error("Invalid event");
        return diagnostics;
      }

      actors.emplace_back();
      graphics.emplace_back();
      routes.emplace_back();
      decodeEvent(int(actors.size()) - 1, int(i), event);
    }

    checkpointPositions();
    resetMotion();
    if (!loadTileset(project, true)) {
      diagnostics.error("Invalid tileset");
      return diagnostics;
    }

    if (reload && input) {
      documents->publish(path, input);
    }

    if (project.extensionsEnabled && !regions.open(regionFile(), map.id)) {
      diagnostics.warning("{}", regions.error());
    }

    return diagnostics;
  }

private:
  bool loadTileset(const Project& project, bool opening);

  void decodeEvent(int row, int i, const Json& event) {
    const auto slot = static_cast<std::size_t>(row);
    actors.at(slot) = {.id = i, .x = event.at("x").get<int>(), .y = event.at("y").get<int>()};
    decodePage(slot, event, m_gamePages ? m_gamePages->select(i, event) : 0);
  }

  void decodePage(std::size_t row, const Json& event, int index) {
    auto& actor = actors.at(row);
    actor.priority = 1;
    actor.through = index < 0;
    auto& route = routes.at(row);
    route = {};
    auto& graphic = graphics.at(row);
    graphic = {};
    const auto pages = event.find("pages");
    if (index >= 0 && pages != event.end() && pages->is_array() && static_cast<std::size_t>(index) < pages->size()) {
      const auto& page = pages->at(static_cast<std::size_t>(index));
      graphic = EventGraphic::load(page);
      const auto integer = [&](const char* key, int fallback) {
        return page.contains(key) && page[key].is_number_integer() ? page[key].get<int>() : fallback;
      };

      route.direction = graphic.initialDirection;
      route.type = glacier::util::clamp(integer("moveType", 0), 0, 3);
      route.speed = glacier::util::clamp(integer("moveSpeed", 3), 1, 6);
      route.frequency = glacier::util::clamp(integer("moveFrequency", 3), 1, 5);
      route.fixed = page.contains("directionFix") && page["directionFix"] == true;
      route.walking = !page.contains("walkAnime") || page["walkAnime"] == true;
      route.stepping = graphic.stepping;
      if (route.type == 3 && page.contains("moveRoute")) {
        const auto& data = page["moveRoute"];
        route.repeat = data.contains("repeat") && data["repeat"] == true;
        route.skip = data.contains("skippable") && data["skippable"] == true;
        if (data.contains("list") && data["list"].is_array()) {
          const auto& commands = data.at("list");
          if (route.repeat && (commands.size() == 1 || (commands.size() == 2 && commands.back().contains("code") && commands.back().at("code") == 0))) {
            const auto& first = commands.front();
            const auto params = first.find("parameters");
            if (first.contains("code") && first.at("code") == magic_enum::enum_integer(EventCode::Script_del_Movement) && params != first.end() && params->is_array() && params->size() == 1 &&
                params->front().is_string()) {
              route.attachment = EventAttachment::parse(params->front().get_ref<const std::string&>());
            }
          }

          for (const auto& item : commands) {
            if (!item.contains("code") || !item["code"].is_number_integer()) {
              continue;
            }

            const auto args = item.find("parameters");
            const int value = args != item.end() && args->is_array() && !args->empty() && args->front().is_number_integer() ? args->front().get<int>() : 0;
            route.route.push_back({item["code"].get<int>(), value});
          }
        }
      }

      if (page.contains("priorityType") && page["priorityType"].is_number_integer()) {
        actor.priority = page["priorityType"].get<int>();
      }

      if (page.contains("through") && page["through"].is_boolean()) {
        actor.through = page["through"].get<bool>();
      }
    }
  }

  void rememberEvent(EventChange change) {
    constexpr std::size_t historyLimit = 128;
    if (m_eventUndo.size() == historyLimit) {
      m_eventUndo.pop_front();
    }

    m_eventUndo.push_back(std::move(change));
    m_eventRedo.clear();
  }

  void applyEventSlot(Json::array_t& slots, const EventEdit& change, bool reverse) {
    const auto& next = reverse ? change.before : change.after;
    const int id = change.id;
    auto it = std::ranges::lower_bound(actors, id, {}, &rpgm::EventState::id);
    const int row = int(it - actors.begin());
    const bool exists = it != actors.end() && it->id == id;
    const auto index = static_cast<std::size_t>(id);
    if (index >= slots.size()) {
      slots.resize(index + 1);
    }

    slots.at(index) = next;
    if (next.is_null()) {
      if (exists) {
        actors.erase(it);
        graphics.erase(graphics.begin() + row);
        routes.erase(routes.begin() + row);
      }
    } else {
      if (!exists) {
        actors.emplace(it);
        graphics.emplace(graphics.begin() + row);
        routes.emplace(routes.begin() + row);
      }

      decodeEvent(row, id, next);
    }
  }

  void applyEvent(const EventChange& change, bool reverse) {
    const auto& original = rpgm::mapData::events(source());
    auto& records = m_events ? *m_events : m_events.emplace(original);
    auto& slots = records.get_ref<Json::array_t&>();
    applyEventSlot(slots, change, reverse);
    for (const auto& edit : change.related) {
      applyEventSlot(slots, edit, reverse);
    }

    if (change.insertedSize != 0) {
      slots.resize(reverse ? change.previousSize : change.insertedSize);
    } else if (reverse && change.before.is_null()) {
      while (slots.size() > change.previousSize && slots.back().is_null()) {
        slots.pop_back();
      }
    }

    if (records == original) {
      m_events.reset();
    }

    resetMotion();
  }

public:
  int eventRow(int id) const {
    const auto it = std::ranges::lower_bound(actors, id, {}, &rpgm::EventState::id);
    return it != actors.end() && it->id == id ? int(it - actors.begin()) : -1;
  }

  int eventAt(int x, int y) const {
    for (int row = int(actors.size()) - 1; row >= 0; --row) {
      if (actors[row].id > 0 && actors[row].x == x && actors[row].y == y) {
        return row;
      }
    }

    return -1;
  }

  int nextEventId() const {
    const auto& records = eventRecords();
    int id = 1;
    while (std::cmp_less(id, records.size()) && !records.at(id).is_null()) {
      ++id;
    }

    return id;
  }

  [[nodiscard]] const Json& eventRecords() const {
    return m_events ? *m_events : rpgm::mapData::events(source());
  }

  const Json& eventData(int id) const {
    return eventRecords().at(id);
  }

  std::string eventName(const rpgm::EventState& actor) const {
    return actor.id == 0 ? "Player Start" : eventData(actor.id).value("name", "");
  }

  [[nodiscard]] bool insertEventTemplate(Json event, int slot, int column, int row, Direction direction, std::vector<std::string>& warnings);

  bool editEvent(int id, Json next) {
    if (m_previews.contains(id) || !previewEvent(id, std::move(next))) {
      return false;
    }

    finishEventPreview(id, true);
    return true;
  }

  // Each dialog can apply repeatedly without changing the undo or redo branches.
  bool previewEvent(int id, Json next) {
    if (id <= 0) {
      return false;
    }

    const bool existing = eventRow(id) >= 0;
    if (!existing && !m_previews.contains(id) && (id != nextEventId() || next.is_null())) {
      return false;
    }

    if (!next.is_null()) {
      if (!next.is_object() || !next.contains("x") || !next.contains("y") || !next.at("x").is_number_integer() || !next.at("y").is_number_integer() || next.at("x") < 0 || next.at("y") < 0 ||
          next.at("x") >= document.width || next.at("y") >= document.height || (next.contains("name") && !next.at("name").is_string()) || (next.contains("pages") && !next.at("pages").is_array())) {
        return false;
      }

      next["id"] = id;
    }

    if (existing && next == eventData(id)) {
      return true;
    }

    if (m_previews.empty()) {
      m_committedEventCount = eventRecords().size();
    }

    auto [preview, inserted] = m_previews.try_emplace(id);
    auto& change = preview->second;
    if (inserted) {
      change.id = id;
      change.before = existing ? eventData(id) : Json(nullptr);
    }

    change.after = std::move(next);
    applyEvent(change, false);
    return true;
  }

  bool finishEventPreview(int id, bool accept) {
    const auto preview = m_previews.find(id);
    if (preview == m_previews.end()) {
      return false;
    }

    // Creations can be accepted in a different order from their first Apply.
    auto& change = preview->second;
    change.previousSize = m_committedEventCount;
    if (!accept || change.before == change.after) {
      applyEvent(change, true);
    } else {
      if (!change.after.is_null() && std::cmp_greater_equal(id, m_committedEventCount)) {
        m_committedEventCount = static_cast<std::size_t>(id) + 1;
      }

      rememberEvent(std::move(change));
    }

    m_previews.erase(preview);
    return true;
  }

  bool finishEventPreview(bool accept) {
    return m_previews.size() == 1 && finishEventPreview(m_previews.begin()->first, accept);
  }

  bool moveEvent(int row, int x, int y) {
    if (row < 0 || row >= int(actors.size()) || actors[row].id == 0) {
      return false;
    }

    const int id = actors[row].id;
    auto data = eventData(id);
    data["x"] = x;
    data["y"] = y;
    return editEvent(id, std::move(data));
  }

  bool canUndoEvent(bool redo = false) const {
    return m_previews.empty() && !(redo ? m_eventRedo : m_eventUndo).empty();
  }

  int undoEvent(bool redo = false) {
    auto& from = redo ? m_eventRedo : m_eventUndo;
    auto& to = redo ? m_eventUndo : m_eventRedo;
    if (!canUndoEvent(redo)) {
      return -1;
    }

    applyEvent(from.back(), !redo);
    to.push_back(std::move(from.back()));
    from.pop_back();
    return to.back().id;
  }

  bool reloadRegions(bool enabled) {
    if (regions.isModified()) {
      return false;
    }

    regions = RegionDefinitions{};
    if (!enabled) {
      return true;
    }

    return projectExtensionsEnabled(projectRoot()) && regions.open(regionFile(), entry.id);
  }

  [[nodiscard]] bool mapDataModified() const {
    return m_events.has_value() || document.isModified() || std::ranges::any_of(layers, &MapDocument::isModified) || positionsModified();
  }

  [[nodiscard]] bool isModified() const {
    return regions.isModified() || mapDataModified();
  }

  [[nodiscard]] Json updatedEvents() const {
    auto result = eventRecords();
    for (const auto& actor : actors) {
      if (actor.id == 0) {
        continue;
      }

      auto& event = result.at(actor.id);
      event.at("x") = actor.x;
      event.at("y") = actor.y;
    }

    return result;
  }

  [[nodiscard]] Json updated() const {
    auto result = source();
    if ((m_events || positionsModified()) && (result.contains("events") || !eventRecords().empty())) {
      rpgm::mapData::setEvents(result, updatedEvents());
    }

    rpgm::mapData::PlaneViews planes{};
    for (std::size_t index = 0; index < layers.size(); ++index) {
      const auto& layer = layers.at(index);
      planes.at(index) = {.width = layer.width, .height = layer.height, .cells = layer.cells()};
    }

    planes.at(::TilePainter::skRegionLayer) = {.width = document.width, .height = document.height, .cells = document.cells()};
    if (!rpgm::mapData::writePlanes(result, planes)) {
      return nullptr;
    }

    return result;
  }

  void checkpoint(Json next) {
    checkpointSnapshot(std::make_shared<const Json>(std::move(next)));
  }

  void checkpointSnapshot(Snapshot next) {
    m_source = std::move(next);
    m_events.reset();
    checkpointPositions();
    document.checkpoint();
    for (auto& layer : layers) {
      layer.checkpoint();
    }
  }

  glacier::DiagnosticBag save();
};
} // namespace editor
