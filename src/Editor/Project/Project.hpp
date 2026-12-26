#pragma once

#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventState.hpp"
#include "Database/MapData.hpp"
#include "Database/ProjectFiles.hpp"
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
#include "Utils/AtomicFile.hpp"
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <format>
#include <fstream>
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
    const auto& system = documents->value(data / "System.json");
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

    const bool haveSets = documents->value(data / "Tilesets.json").is_array();
    maps.clear();
    editMapId = system.contains("editMapId") && system["editMapId"].is_number_integer() ? system["editMapId"].get<int>() : 0;
    const auto& info = documents->value(data / "MapInfos.json");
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
      for (const auto* name : {"Actors.json", "Items.json", "Classes.json", "States.json", "Skills.json", "Weapons.json", "Armors.json", "Enemies.json", "Troops.json"}) {
        (void)documents->open(data / name);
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
  Json source;

private:
  [[nodiscard]] fs::path projectRoot() const {
    return path.parent_path().parent_path();
  }

  [[nodiscard]] fs::path regionFile() const {
    return projectRoot() / "oreconfig" / std::format("Regions{:03}.json", entry.id);
  }

  struct EventChange {
    int id;
    Json before;
    Json after;
    size_t previousSize;
  };

  Json m_events;
  std::optional<EventPreviewPages> m_gamePages;
  bool m_eventsModified{};
  std::optional<EventChange> m_preview;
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
      for (std::size_t row = 0; row < actors.size(); ++row) {
        const int id = actors.at(row).id;
        if (id <= 0 || static_cast<std::size_t>(id) >= m_events.size()) {
          continue;
        }

        const auto& event = m_events.at(static_cast<std::size_t>(id));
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
    if (!pages.setValue(kind, id, value)) {
      return false;
    }

    bool changed = false;
    for (std::size_t row = 0; row < actors.size(); ++row) {
      const int eventId = actors.at(row).id;
      if (eventId <= 0 || static_cast<std::size_t>(eventId) >= m_events.size()) {
        continue;
      }

      const auto& event = m_events.at(static_cast<std::size_t>(eventId));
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

  std::array<MapDocument, 5> layers;
  MapEntry entry;
  std::string tileset;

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
    glacier::DiagnosticBag diagnostics(glacier::spdlogSink(Log::logger(Log::Source::APP)));
    regions = RegionDefinitions{};
    entry = map;
    path = project.data / std::format("Map{:03}.json", map.id);
    documents = project.documents;
    if (!documents) {
      diagnostics.error("No project loaded");
      return diagnostics;
    }

    rpgm::DatabaseDocuments::Input input;
    if (prepared) {
      source = *prepared;
    } else {
      input = reload ? rpgm::DatabaseDocuments::read(path) : documents->open(path);
      source = input ? input->value() : Json{};
    }

    const auto integerField = [&](const char* key) {
      const auto field = source.find(key);
      return field != source.end() && field->is_number_integer();
    };
    if (!integerField("width") || !integerField("height") || !integerField("tilesetId") || !rpgm::mapData::events(source).is_array() || !source.contains("data") || !source.at("data").is_array()) {
      diagnostics.error("Invalid map file {}", path.string());
      return diagnostics;
    }

    const auto& width = source.at("width");
    const auto& height = source.at("height");
    if (width < 1 || width > rpgm::mapData::MAX_CELLS || height < 1 || height > rpgm::mapData::MAX_CELLS) {
      diagnostics.error("Invalid map dimensions");
      return diagnostics;
    }

    const int columns = width.get<int>();
    const int rows = height.get<int>();
    if (!rpgm::mapData::validDimensions(columns, rows) || source.at("data").size() != 6UZ * columns * rows) {
      diagnostics.error("Invalid map dimensions");
      return diagnostics;
    }

    // Native MZ maps can carry extra flags in the upper bits of shadow cells.
    const auto& data = source.at("data");
    const auto plane = static_cast<std::size_t>(columns) * rows;
    MapDocument::Layer cells;
    cells.reserve(data.size());
    for (std::size_t i = 0; i < data.size(); ++i) {
      const auto& cell = data.at(i);
      const bool shadow = i >= 4 * plane && i < 5 * plane;
      const int low = shadow ? INT32_MIN : 0;
      const int high = shadow ? INT32_MAX : UINT16_MAX;
      if (!cell.is_number_integer() || (cell.is_number_unsigned() ? cell.get<std::uint64_t>() > static_cast<std::uint64_t>(high) : cell.get<std::int64_t>() < low || cell.get<std::int64_t>() > high)) {
        diagnostics.error("Invalid tile");
        return diagnostics;
      }

      cells.push_back(static_cast<std::uint16_t>(cell.get<std::int32_t>()));
    }

    const auto stride = static_cast<std::ptrdiff_t>(plane);
    for (int layer = 0; layer < 5; ++layer) {
      const auto begin = cells.begin() + layer * stride;
      layers.at(layer).reset(columns, rows, MapDocument::Layer(begin, begin + stride));
    }

    document.reset(columns, rows, MapDocument::Layer(cells.begin() + 5 * stride, cells.end()));
    actors.clear();
    graphics.clear();
    routes.clear();
    motion.clear();
    m_preview.reset();
    m_eventUndo.clear();
    m_eventRedo.clear();
    m_events = rpgm::mapData::events(source);
    m_eventsModified = false;
    if (m_gamePages) {
      m_gamePages.emplace(documents.get());
    }

    const auto& events = m_events;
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

    resetMotion();
    const auto id = source["tilesetId"].get<size_t>();
    const auto& sets = documents->value(project.data / "Tilesets.json");
    if (id >= sets.size()) {
      diagnostics.error("Invalid tileset index");
      return diagnostics;
    }

    const auto& set = sets[id];
    if (!set.contains("name") || !set["name"].is_string() || !set.contains("tilesetNames") || !set["tilesetNames"].is_array() || set["tilesetNames"].size() != 9) {
      diagnostics.error("Invalid tileset");
      return diagnostics;
    }

    for (const auto& sheet : set["tilesetNames"]) {
      if (!sheet.is_string()) {
        diagnostics.error("Invalid tileset sheet");
        return diagnostics;
      }
    }

    tileset = set.at("name");
    tiles.tileSize = project.tileSize;
    tiles.characterShift = project.characterShift;
    tiles.flags.clear();
    if (set.contains("flags") && set["flags"].is_array()) {
      for (const auto& flag : set["flags"]) {
        tiles.flags.push_back(flag.is_number_integer() ? flag.get<unsigned>() : 0);
      }
    }

    for (size_t i = 0; i < tiles.images.size(); ++i) {
      const std::string name = set.at("tilesetNames").at(i);
      if (!name.empty() && ResourceManager::validSheetName(name)) {
        tiles.images[i] = ResourceManager::instance()->loadTilesetImage(name);
      }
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
            if (first.contains("code") && first.at("code") == std::to_underlying(EventCode::Script_del_Movement) && params != first.end() && params->is_array() && params->size() == 1 &&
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

  void applyEvent(const EventChange& change, bool reverse) {
    const auto& next = reverse ? change.before : change.after;
    const int id = change.id;
    auto it = std::ranges::lower_bound(actors, id, {}, &rpgm::EventState::id);
    const int row = int(it - actors.begin());
    const bool exists = it != actors.end() && it->id == id;
    m_events[id] = next;
    if (next.is_null()) {
      if (exists) {
        actors.erase(it);
        graphics.erase(graphics.begin() + row);
        routes.erase(routes.begin() + row);
      }

      if (reverse) {
        while (m_events.size() > change.previousSize) {
          m_events.erase(m_events.end() - 1);
        }
      }
    } else {
      if (!exists) {
        actors.emplace(it);
        graphics.emplace(graphics.begin() + row);
        routes.emplace(routes.begin() + row);
      }

      decodeEvent(row, id, next);
    }

    m_eventsModified = m_events != rpgm::mapData::events(source);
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
    int id = 1;
    while (size_t(id) < m_events.size() && !m_events[id].is_null()) {
      ++id;
    }

    return id;
  }

  const Json& eventData(int id) const {
    return m_events.at(id);
  }

  std::string eventName(const rpgm::EventState& actor) const {
    return actor.id == 0 ? "Player Start" : eventData(actor.id).value("name", "");
  }

  bool editEvent(int id, Json next) {
    if (m_preview || !previewEvent(id, std::move(next))) {
      return false;
    }

    finishEventPreview(true);
    return true;
  }

  // Apply updates the live map while retaining a single provisional command.
  // Existing undo and redo branches remain intact until the user accepts.
  bool previewEvent(int id, Json next) {
    if (m_preview && m_preview->id != id) {
      return false;
    }

    if (id <= 0) {
      return false;
    }

    const bool existing = eventRow(id) >= 0;
    if (!existing && (id != nextEventId() || next.is_null())) {
      return false;
    }

    if (!next.is_null()) {
      if (!next.is_object() || !next.contains("x") || !next.contains("y") || !next["x"].is_number_integer() || !next["y"].is_number_integer() || next["x"] < 0 || next["y"] < 0 ||
          next["x"] >= document.width || next["y"] >= document.height || (next.contains("name") && !next["name"].is_string()) || (next.contains("pages") && !next["pages"].is_array())) {
        return false;
      }

      next["id"] = id;
    }

    if (existing && next == m_events[id]) {
      return true;
    }

    if (!m_preview) {
      m_preview = EventChange{id, existing ? m_events[id] : Json(nullptr), std::move(next), m_events.size()};
    } else {
      m_preview->after = std::move(next);
    }

    applyEvent(*m_preview, false);
    return true;
  }

  bool finishEventPreview(bool accept) {
    if (!m_preview) {
      return false;
    }

    if (!accept || m_preview->before == m_preview->after) {
      applyEvent(*m_preview, true);
    } else {
      if (m_eventUndo.size() == 128) {
        m_eventUndo.pop_front();
      }

      m_eventUndo.push_back(std::move(*m_preview));
      m_eventRedo.clear();
    }

    m_preview.reset();
    return true;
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
    return !m_preview && !(redo ? m_eventRedo : m_eventUndo).empty();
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

  [[nodiscard]] bool isModified() const {
    return regions.isModified() || m_eventsModified || document.isModified() || std::ranges::any_of(layers, &MapDocument::isModified);
  }

  [[nodiscard]] Json updatedEvents() const {
    auto result = m_events;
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
    auto result = source;
    if (source.contains("events") || !m_events.empty()) {
      rpgm::mapData::setEvents(result, updatedEvents());
    }

    auto& data = result["data"];
    for (int layer = 0; layer < 6; ++layer) {
      const auto& cells = layer == 5 ? document.cells() : layers[layer].cells();
      for (int i = 0; i < document.count; ++i) {
        auto& cell = data[layer * document.count + i];
        if (layer == 4 && cell.is_number_integer()) {
          const auto flags = static_cast<std::uint32_t>(cell.get<std::int32_t>()) & 0xffff0000u;
          cell = static_cast<std::int32_t>(flags | cells[i]);
        } else {
          cell = cells[i];
        }
      }
    }

    return result;
  }

  void checkpoint(Json next) {
    m_events = rpgm::mapData::events(next);
    source = std::move(next);
    m_eventsModified = false;
    document.checkpoint();
    for (auto& layer : layers) {
      layer.checkpoint();
    }
  }

  glacier::DiagnosticBag save() {
    glacier::DiagnosticBag diagnostics(glacier::spdlogSink(Log::logger(Log::Source::APP)));
    if (readFile(path) != source) {
      diagnostics.error("Map changed on disk. Reload before saving.");
      return diagnostics;
    }

    std::unique_ptr<RegionDefinitions::Pending> metadata;
    if (regions.isModified()) {
      if (!projectExtensionsEnabled(projectRoot()) || !(metadata = regions.stage(regionFile(), entry.id))) {
        diagnostics.error("Cannot stage {}. Check for external changes or disabled project extensions.", regionFile().string());
        return diagnostics;
      }
    }

    auto next = updated();
    if (!metadata || next != source) {
      const auto bytes = next.dump(-1, ' ', false, Json::error_handler_t::replace);
      rpgm::AtomicFile output(path);
      if (Json::parse(bytes, nullptr, false) != next || !output.stage(bytes)) {
        diagnostics.error("Cannot write {}", path.string());
        return diagnostics;
      }

      if (readFile(path) != source || !output.commit()) {
        diagnostics.error("Cannot replace {}. Check for external changes.", path.string());
        return diagnostics;
      }

      if (documents) {
        documents->publish(path, std::make_shared<rpgm::JsonTransaction>(next, bytes));
      }

      checkpoint(std::move(next));
    }

    // Both files are staged before changing the map. A later metadata
    // conflict leaves the region edits dirty and the map checkpoint intact.
    if (metadata && (!projectExtensionsEnabled(projectRoot()) || !regions.commit(*metadata))) {
      diagnostics.error("Cannot replace {}. Check for external changes.", regionFile().string());
    }

    return diagnostics;
  }
};
} // namespace editor
