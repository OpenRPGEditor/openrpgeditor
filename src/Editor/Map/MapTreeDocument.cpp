#include "Editor/Map/MapTreeDocument.hpp"
#include "Database/Database.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/DocumentSource.hpp"
#include "Database/JsonFormat.hpp"
#include "Database/JsonTransaction.hpp"
#include "Database/MapData.hpp"
#include "Database/MapInfos.hpp"
#include "Database/MapSplit.hpp"
#include "Editor/Map/RegionDefinitions.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "Editor/Project/Project.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <system_error>
#include <utility>
#include <vector>

namespace editor {
using glacier::tr;
using glacier::trFormat;

namespace {
using Input = rpgm::DatabaseDocuments::Input;
using Payload = std::shared_ptr<const Json>;
using States = std::map<int, MapStateType>;
using Branches = std::map<int, std::vector<int>>;
using Drop = MapTreeDocument::Drop;

bool sameSource(const Input& current, const Input& saved) {
  return current == saved || (current != nullptr && saved != nullptr && current->source() == saved->source());
}

const Json& field(const Json& value, std::string_view key) {
  static const Json empty;
  const auto item = value.find(key);
  return item == value.end() ? empty : *item;
}

int integer(const Json& value, std::string_view key) {
  const auto& n = field(value, key);
  return n.is_number_integer() && n >= 0 && n <= std::numeric_limits<int>::max() ? n.get<int>() : 0;
}

bool existsAt(const Json& index, int id) {
  return id > 0 && size_t(id) < index.size() && index[id].is_object();
}

bool validMap(const Json& value) {
  int w = integer(value, "width"), h = integer(value, "height");
  const auto& data = field(value, "data");
  if (!rpgm::mapData::validDimensions(w, h) || integer(value, "tilesetId") <= 0 || !rpgm::mapData::events(value).is_array() || !data.is_array() || data.size() != 6UZ * w * h) {
    return false;
  }

  const auto stride = size_t(w * h);
  for (size_t i = 0; i < data.size(); ++i) {
    const auto& cell = data[i];
    if (!cell.is_number_integer()) {
      return false;
    }

    if (i / stride == 4) {
      if (cell < std::numeric_limits<int32_t>::min() || cell > std::numeric_limits<int32_t>::max()) {
        return false;
      }
    } else if (cell < 0 || cell > 65535) {
      return false;
    }
  }

  return true;
}

Branches children(const Json& index) {
  Branches result;
  for (const auto& row : index) {
    if (row.is_object()) {
      result[integer(row, "parentId")].push_back(integer(row, "id"));
    }
  }

  for (auto& [parent, ids] : result) {
    std::ranges::stable_sort(ids, {}, [&](int id) {
      return integer(index[id], "order");
    });
  }

  return result;
}

// Iterative preorder keeps IDs stable even for deeply nested projects.
bool order(Json& index, const Branches& tree) {
  std::vector<int> stack{0};
  std::set<int> visited;
  int rank = 0;
  while (!stack.empty()) {
    int parent = stack.back();
    stack.pop_back();
    if (parent) {
      index[parent]["order"] = ++rank;
    }

    auto it = tree.find(parent);
    if (it == tree.end()) {
      continue;
    }

    for (auto child : it->second) {
      if (!existsAt(index, child) || !visited.insert(child).second) {
        return false;
      }

      index[child]["parentId"] = parent;
    }

    stack.insert(stack.end(), it->second.rbegin(), it->second.rend());
  }

  if (size_t(std::ranges::count_if(index, [](const auto& item) {
        return item.is_object();
      })) != visited.size()) {
    return false;
  }

  return true;
}

struct Snapshot {
  Json index;
  States states;
  std::map<int, Payload> edits;
  std::map<int, std::shared_ptr<const rpgm::MapSplitLinks>> origins;
  int current{};
};

// Persist the viewport on save without treating navigation as a project edit.
bool indexChanged(const Json& current, const Json& saved) {
  if (current.size() != saved.size()) {
    return true;
  }

  const auto differs = [](const Json& left, const Json& right) {
    return std::ranges::any_of(left.items(), [&](const auto& field) {
      const auto& key = field.key();
      if (key == "scrollX" || key == "scrollY" || key == "expanded") {
        return false;
      }

      const auto other = right.find(key);
      return other == right.end() || field.value() != *other;
    });
  };

  return !std::ranges::equal(current, saved, [&](const Json& item, const Json& original) {
    if (item == original) {
      return true;
    }

    return item.is_object() && original.is_object() && !differs(item, original) && !differs(original, item);
  });
}

// Bound extra padding when a compact index supplies untrusted slot numbers.
// Indexes already stored by slot need no padding, regardless of project size.
constexpr std::size_t MAX_INDEX_PADDING = (1024UZ * 1024UZ) / sizeof(Json);

bool reserved(const fs::path& path, std::error_code& error) {
  const auto status = fs::symlink_status(path, error);
  if (error == std::errc::no_such_file_or_directory) {
    error.clear();
  }

  return static_cast<bool>(error) || status.type() != fs::file_type::not_found;
}
} // namespace

struct MapTreeDocument::Impl {
  Project* project{};
  std::weak_ptr<Database> database;
  std::shared_ptr<rpgm::DatabaseDocuments> documents;
  Input indexSource, systemSource;
  Json normalized;

  const Json& savedIndex() const {
    return normalized.is_null() ? indexSource->value() : normalized;
  }

  std::map<int, Input> originals;
  std::map<int, Input> saved;
  Snapshot now;
  States savedStates;
  std::deque<Snapshot> past, future;
  rpgm::SettingsFile configFile;
  Json settings;
  bool configValid{};
  bool dirty{};
  std::string error;

  ~Impl() {
    if (const auto db = database.lock()) {
      db->mapInfosLoaded().disconnect(this);
    }
  }

  void syncCurrentMap() const {
    if (const auto db = database.lock(); db && db->mapInfos) {
      db->mapInfos->setCurrentMap(db->mapInfos->map(now.current));
    }
  }

  bool fail(std::string text) {
    error = std::move(text);
    return false;
  }

  bool ready() const {
    return project && documents && documents == project->documents;
  }

  [[nodiscard]] fs::path path(int id) const {
    return rpgm::files::dataFile(project->data, rpgm::files::mapName(id));
  }

  fs::path configPath() const {
    return project->data.parent_path() / "oreconfig/config.json";
  }

  bool extensions() const {
    return ready() && project->extensionsEnabled && projectExtensionsEnabled(project->data.parent_path());
  }

  bool member(int id) const {
    return ready() && existsAt(now.index, id);
  }

  [[nodiscard]] Payload payload(int id) const {
    return payload(now, id);
  }

  [[nodiscard]] Payload payload(const Snapshot& snapshot, int id) const {
    if (const auto edit = snapshot.edits.find(id); edit != snapshot.edits.end()) {
      return edit->second;
    }

    if (auto it = originals.find(id); it != originals.end() && it->second) {
      return MapState::snapshot(it->second);
    }

    return nullptr;
  }

  bool changed(int id) const {
    if (!member(id)) {
      return false;
    }

    auto value = payload(id);
    if (!value) {
      return false;
    }

    auto old = saved.find(id);
    return old == saved.end() || !old->second || old->second->value() != *value;
  }

  void remember(int id) {
    if (originals.contains(id)) {
      return;
    }

    auto input = documents->find(path(id));
    originals.emplace(id, input);
    saved.emplace(id, input);
  }

  void updateDirty() {
    dirty = indexChanged(now.index, savedIndex()) || now.states != savedStates || std::ranges::any_of(originals, [&](const auto& entry) {
              return changed(entry.first);
            });
  }

  void pullView() {
    for (auto& map : project->maps) {
      if (!member(map.id)) {
        continue;
      }

      auto& item = now.index[map.id];
      const auto offset = [&](const char* key, float value) {
        const auto& old = field(item, key);
        if (std::isfinite(value) && value != (old.is_number() ? old.get<float>() : 0.f)) {
          item[key] = value;
        }
      };

      offset("scrollX", map.scrollX);
      offset("scrollY", map.scrollY);
      if (map.expanded != (field(item, "expanded") == true)) {
        item["expanded"] = map.expanded;
      }
    }
  }

  bool writable() {
    auto db = project->database;
    if (db && db->mapInfos && (db->mapInfos->isModified() || db->mapInfos->hasModifiedMaps())) {
      return fail(tr("Save pending database map edits first."));
    }

    if (db && configValid && db->config.mapStateList != now.states) {
      return fail(tr("Map states changed in another editor."));
    }

    return true;
  }

  // Keep typed consumers on the same hierarchy without loading map files or
  // destroying any resident maps that survived the operation.
  void syncIndex(MapInfos& index) {
    index.setCurrentMap(nullptr);
    auto& rows = index.mapInfos();
    rows.resize(now.index.size());
    if (!rows[0]) {
      rows[0].emplace();
    }

    for (size_t i = 1; i < rows.size(); ++i) {
      if (!now.index[i].is_object()) {
        rows[i].reset();
      }
    }

    for (const auto& map : project->maps) {
      auto& row = rows[map.id];
      if (!row) {
        row.emplace();
      }

      from_json(Json{{"id", map.id}, {"name", map.name}}, *row);
      row->setOrder(map.order);
      row->setExpanded(map.expanded);
      row->setParentId(map.parentId);
      row->setScrollX(map.scrollX);
      row->setScrollY(map.scrollY);
    }

    index.connectSignals();
    index.buildTree(true);
    index.setCurrentMap(index.map(now.current));
  }

  static MapEntry entry(const Json& item) {
    const auto offset = [&](const char* key) {
      const auto& number = field(item, key);
      return number.is_number() ? number.get<float>() : 0.F;
    };

    return {
        .id = integer(item, "id"),
        .name = field(item, "name").get<std::string>(),
        .parentId = integer(item, "parentId"),
        .order = integer(item, "order"),
        .scrollX = offset("scrollX"),
        .scrollY = offset("scrollY"),
        .expanded = field(item, "expanded") == true,
    };
  }

  bool prepare(const Snapshot& snapshot, int id, MapState& target) {
    if (!ready() || !existsAt(snapshot.index, id)) {
      return fail(tr("The requested map is unavailable."));
    }

    auto data = payload(snapshot, id);
    if (data == nullptr) {
      const auto source = documents->open(path(id));
      if (!source || !validMap(source->value())) {
        return fail(trFormat("Cannot read map {}.", id));
      }

      data = MapState::snapshot(source);
    }

    MapState next;
    const auto result = next.loadSnapshot(*project, entry(snapshot.index.at(id)), std::move(data));
    if (result.hasErrors()) {
      return fail(std::string(result.lastError()));
    }

    error = next.regions.error();
    target = std::move(next);
    return true;
  }

  void sync() {
    auto& maps = project->maps;
    maps.clear();

    for (const auto& item : now.index) {
      if (!item.is_object()) {
        continue;
      }

      maps.push_back(entry(item));
    }

    project->editMapId = now.current;
    if (auto db = project->database) {
      if (db->mapInfos) {
        syncIndex(*db->mapInfos);
      }

      if (db->system) {
        db->system->setEditMapId(now.current);
      }

      if (configValid) {
        db->config.mapStateList = now.states;
      }
    }

    updateDirty();
    error.clear();
  }

  bool accept(Snapshot next) {
    if (next.index == now.index && next.states == now.states && next.current == now.current && next.edits == now.edits) {
      return false;
    }

    if (!writable()) {
      return false;
    }

    if (past.size() >= 64) {
      past.pop_front();
    }

    past.push_back(std::move(now));
    now = std::move(next);
    future.clear();
    sync();
    return true;
  }

  bool restore(std::deque<Snapshot>& from, std::deque<Snapshot>& to, MapState* replacement) {
    if (!ready() || from.empty() || !writable()) {
      return false;
    }

    if (replacement != nullptr && !prepare(from.back(), from.back().current, *replacement)) {
      return false;
    }

    pullView();
    to.push_back(std::move(now));
    now = std::move(from.back());
    from.pop_back();
    sync();
    return true;
  }
};

MapTreeDocument::MapTreeDocument()
: m(std::make_unique<Impl>()) {}

MapTreeDocument::~MapTreeDocument() = default;

void MapTreeDocument::reset() {
  m = std::make_unique<Impl>();
}

const std::string& MapTreeDocument::error() const {
  return m->error;
}

bool MapTreeDocument::open(Project& project) {
  reset();
  auto docs = project.documents;
  if (!docs || docs->directory() != project.data.lexically_normal()) {
    return m->fail(tr("Open a project first."));
  }

  const auto index = docs->find(rpgm::files::dataFile(project.data, rpgm::files::MAP_INFOS));
  const auto system = docs->find(rpgm::files::dataFile(project.data, rpgm::files::SYSTEM));
  if (!index || !system || !system->value().is_object() || !index->value().is_array() || index->value().empty() || !index->value()[0].is_null()) {
    return m->fail(tr("Map index or system data is missing."));
  }

  auto& items = index->value();
  // Some tools serialize sparse IDs densely. Keep the source unchanged
  // until the first index edit, and address records by ID throughout.
  Json indexed = Json::array();
  indexed[items.size() - 1] = nullptr;
  for (size_t i = 1; i < items.size(); ++i) {
    if (items[i].is_null()) {
      continue;
    }

    int id = integer(items[i], "id");
    if (id == 0 || static_cast<std::size_t>(id) >= items.size() + MAX_INDEX_PADDING || existsAt(indexed, id) || !field(items.at(i), "name").is_string()) {
      return m->fail(tr("Invalid map index."));
    }

    indexed[id] = items[i];
  }

  auto checked = indexed;
  if (!order(checked, children(indexed))) {
    return m->fail(tr("Invalid map hierarchy."));
  }

  m->project = &project;
  m->documents = docs;
  m->systemSource = system;
  m->indexSource = index;
  if (indexed != items) {
    m->normalized = indexed;
  }

  m->now.index = std::move(indexed);
  m->now.current = project.editMapId;
  if (m->extensions()) {
    if (project.database) {
      m->now.states = project.database->config.mapStateList;
      m->configValid = project.database->config.isValid();
    } else if (m->configFile.read(m->configPath(), m->settings)) {
      m->configValid = ProjectConfig::readStates(m->settings, m->now.states);
    }
  }

  m->savedStates = m->now.states;

  // The file queue can publish the map index after the workspace selects its first map.
  if (project.database && !project.database->mapInfos) {
    m->database = project.database;
    project.database->mapInfosLoaded().connect<&Impl::syncCurrentMap>(m.get());
  }

  return true;
}

const Json* MapTreeDocument::info(int id) const {
  return m->member(id) ? &m->now.index[id] : nullptr;
}

const Json* MapTreeDocument::map(int id) {
  return mapSnapshot(id).get();
}

std::shared_ptr<const Json> MapTreeDocument::mapSnapshot(int id) {
  if (!info(id)) {
    return nullptr;
  }

  if (auto pending = m->payload(id)) {
    return pending;
  }

  auto source = m->documents->open(m->path(id));
  if (!source || !validMap(source->value())) {
    m->fail(trFormat("Cannot read map {}.", id));
    return nullptr;
  }

  return MapState::snapshot(source);
}

std::shared_ptr<const rpgm::MapSplitLinks> MapTreeDocument::splitOrigin(int id) const {
  const auto found = m->now.origins.find(id);
  return found == m->now.origins.end() ? nullptr : found->second;
}

int MapTreeDocument::eventLimit() const {
  return m->ready() ? ObjectLimits(m->project->data).maximum("events", 0) : 0;
}

int MapTreeDocument::nextId() const {
  const auto ids = nextIds(1);
  return ids.empty() ? 0 : ids.front();
}

std::vector<int> MapTreeDocument::nextIds(std::size_t count) const {
  if (!m->ready() || count == 0 || count > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
    return {};
  }

  const bool extensions = m->extensions();
  if (extensions) {
    const auto maximum = static_cast<std::size_t>(ObjectLimits(m->project->data).maximum("maps"));
    const auto used = m->project->maps.size();
    if (used >= maximum || count > maximum - used) {
      return {};
    }
  }

  std::vector<int> ids;
  for (std::int64_t candidate = 1; candidate <= std::numeric_limits<int>::max(); ++candidate) {
    const auto id = static_cast<int>(candidate);
    if (m->member(id)) {
      continue;
    }

    // Undo can restore an unsaved deletion along with its region definitions.
    if (m->originals.contains(id) && std::ranges::any_of(m->past, [id](const Snapshot& snapshot) {
          return existsAt(snapshot.index, id);
        })) {
      continue;
    }

    const auto path = m->path(id);
    if (m->documents->find(path)) {
      continue;
    }

    std::error_code error;
    const bool occupied = reserved(path, error) || (extensions && reserved(m->configPath().parent_path() / std::format("Regions{:03}.json", id), error));
    if (error) {
      return {};
    }

    if (!occupied) {
      ids.push_back(id);
      if (ids.size() == count) {
        return ids;
      }
    }
  }

  return {};
}

bool MapTreeDocument::canMove(int id, int target, Drop where) const {
  if (!info(id) || id == target || (!target && where != Drop::Into) || (target && !info(target))) {
    return false;
  }

  int parent = target;
  for (size_t step = 0; parent > 0; ++step) {
    if (step >= m->now.index.size() || !info(parent)) {
      return false;
    }

    if (parent == id) {
      return step == 1 && where == Drop::Into;
    }

    parent = integer(*info(parent), "parentId");
  }

  return true;
}

bool MapTreeDocument::move(int id, int target, Drop where) {
  if (!canMove(id, target, where)) {
    return m->fail(tr("A map cannot be moved there."));
  }

  m->pullView();
  auto next = m->now;
  auto& index = next.index;
  auto tree = children(index);
  int parent = integer(index[id], "parentId");
  int originalTarget = integer(index[target], "parentId");
  auto& siblings = tree[parent];
  if (where == Drop::Into && originalTarget == id) {
    // Promote the immediate child into the old slot before reparenting.
    std::erase(tree[id], target);
    std::ranges::replace(siblings, id, target);
  } else {
    std::erase(siblings, id);
  }

  if (where == Drop::Into) {
    tree[target].push_back(id);
    if (target) {
      index[target]["expanded"] = true;
    }
  } else {
    auto& list = tree[originalTarget];
    auto at = std::ranges::find(list, target);
    if (at == list.end()) {
      return false;
    }

    list.insert(at + (where == Drop::After), id);
  }

  if (!order(index, tree)) {
    return m->fail(tr("Invalid map hierarchy."));
  }

  return m->accept(std::move(next));
}

int MapTreeDocument::insert(int parentId, Json item, Json value, int expectedId) {
  Insertion insertion{.id = expectedId, .info = std::move(item), .map = std::move(value)};
  return insertMaps(parentId, {&insertion, 1}, true);
}

bool MapTreeDocument::insertBatch(int parentId, std::vector<Insertion> items) {
  return insertMaps(parentId, items, false) != 0;
}

int MapTreeDocument::insertMaps(int parentId, std::span<Insertion> items, bool selectFirst) {
  if (items.empty() || (parentId != 0 && info(parentId) == nullptr)) {
    m->fail(tr("Invalid map or parent."));
    return 0;
  }

  const auto ids = nextIds(items.size());
  if (ids.empty()) {
    m->fail(tr("No free map ID."));
    return 0;
  }

  std::size_t index = 0;
  for (auto& item : items) {
    if (!item.info.is_object() || !field(item.info, "name").is_string() || !validMap(item.map)) {
      m->fail(tr("Invalid map or parent."));
      return 0;
    }

    const int proposed = ids.at(index++);
    if (item.id != proposed && (!selectFirst || item.id != 0)) {
      m->fail(tr("The proposed map ID is no longer available."));
      return 0;
    }

    item.id = proposed;
  }

  m->pullView();
  auto next = m->now;
  auto tree = children(next.index);
  auto& records = next.index.get_ref<Json::array_t&>();
  const auto required = static_cast<std::size_t>(ids.back()) + 1;
  if (records.size() < required) {
    records.resize(required);
  }

  for (auto& item : items) {
    tree[parentId].push_back(item.id);
    if (item.info.contains("id")) {
      item.info.at("id") = item.id;
    } else {
      item.info.emplace("id", item.id);
    }

    item.info.emplace("expanded", false);
    next.index.at(item.id) = std::move(item.info);
    next.edits[item.id] = std::make_shared<Json>(std::move(item.map));
    if (item.origin) {
      next.origins.emplace(item.id, std::move(item.origin));
    }
  }

  if (parentId != 0) {
    auto& parent = next.index.at(parentId);
    if (parent.contains("expanded")) {
      parent.at("expanded") = true;
    } else {
      parent.emplace("expanded", true);
    }
  }

  if (!order(next.index, tree)) {
    m->fail(tr("Invalid map hierarchy."));
    return 0;
  }

  if (selectFirst) {
    next.current = ids.front();
  }

  for (const int id : ids) {
    m->remember(id);
  }

  return m->accept(std::move(next)) ? ids.front() : 0;
}

bool MapTreeDocument::erase(int id, MapState* replacement) {
  if (!info(id) || m->project->maps.size() <= 1) {
    return m->fail(tr("The last map cannot be deleted."));
  }

  m->pullView();
  auto next = m->now;
  auto tree = children(next.index);
  int parent = integer(next.index[id], "parentId");
  auto& siblings = tree[parent];
  auto where = std::ranges::find(siblings, id);
  if (where == siblings.end()) {
    return false;
  }

  auto position = siblings.erase(where);
  auto& promoted = tree[id];
  siblings.insert(position, promoted.begin(), promoted.end());
  tree.erase(id);
  // Leave the map file untouched. Unknown data and external references
  // survive, and nextId() never reuses a file that still exists.
  next.index[id] = nullptr;
  if (!order(next.index, tree)) {
    return m->fail(tr("Invalid map hierarchy."));
  }

  if (next.current == id) {
    next.current = parent ? parent : tree[0].front();
  }

  next.edits.erase(id);
  next.origins.erase(id);
  next.states.erase(id);
  MapState prepared;
  if (replacement != nullptr && !m->prepare(next, next.current, prepared)) {
    return false;
  }

  if (!m->accept(std::move(next))) {
    return false;
  }

  if (replacement != nullptr) {
    *replacement = std::move(prepared);
  }

  return true;
}

bool MapTreeDocument::edit(int id, Json details, Json data) {
  if (!info(id) || !details.is_object() || !validMap(data)) {
    return m->fail(tr("Invalid map data."));
  }

  auto previous = map(id);
  if (!previous) {
    return false;
  }

  m->pullView();
  auto next = m->now;
  auto& item = next.index[id];
  for (const auto& [key, value] : details.items()) {
    if (key != "id" && key != "order" && key != "parentId") {
      item[key] = value;
    }
  }

  if (!field(item, "name").is_string()) {
    return m->fail(tr("Invalid map name."));
  }

  for (const auto& [key, value] : previous->items()) {
    if (!data.contains(key)) {
      data[key] = value;
    }
  }

  if (*previous != data) {
    m->remember(id);
    const auto origin = next.origins.find(id);
    if (origin != next.origins.end()) {
      const auto group = origin->second;
      const auto updated = rpgm::MapSplit::updatedLinks(*previous, data, group);
      if (!updated) {
        next.origins.erase(origin);
      } else if (updated != group) {
        // Sibling identity is shared by all the pieces in this history entry.
        for (auto& piece : next.origins) {
          if (piece.second == group) {
            piece.second = updated;
          }
        }
      }
    }

    next.edits[id] = std::make_shared<Json>(std::move(data));
  }

  return m->accept(std::move(next));
}

MapStateType MapTreeDocument::state(int id) const {
  auto it = m->now.states.find(id);
  return info(id) && it != m->now.states.end() ? it->second : MapStateType::None;
}

bool MapTreeDocument::setState(int id, MapStateType state) {
  if (!info(id) || !m->configValid || !m->extensions() || state < MapStateType::None || state > MapStateType::LowPriority) {
    return m->fail(tr("Map states require writable project settings."));
  }

  if (this->state(id) == state) {
    return false;
  }

  m->pullView();
  auto next = m->now;
  if (state == MapStateType::None) {
    next.states.erase(id);
  } else {
    next.states[id] = state;
  }

  return m->accept(std::move(next));
}

bool MapTreeDocument::setExpanded(int id, bool expanded) {
  if (!info(id)) {
    return false;
  }

  int position = m->project->indexOfMap(id);
  if (position < 0 || !m->writable()) {
    return false;
  }

  if (auto db = m->project->database; db && db->mapInfos) {
    if (auto row = db->mapInfos->map(id)) {
      row->setExpanded(expanded);
    }
  }

  m->now.index[id]["expanded"] = expanded;
  m->project->maps[position].expanded = expanded;
  return true;
}

bool MapTreeDocument::setCurrent(int id) {
  if (!info(id)) {
    return false;
  }

  if (auto db = m->project->database; db && db->mapInfos) {
    db->mapInfos->setCurrentMap(db->mapInfos->map(id));
  }

  m->now.current = m->project->editMapId = id;
  if (auto db = m->project->database; db && db->system) {
    db->system->setEditMapId(id);
  }

  return true;
}

bool MapTreeDocument::mapModified(int id) const {
  return m->changed(id);
}

bool MapTreeDocument::canUndo() const {
  return m->ready() && !m->past.empty();
}

bool MapTreeDocument::canRedo() const {
  return m->ready() && !m->future.empty();
}

bool MapTreeDocument::wouldRemove(int id, bool redo) const {
  const auto& history = redo ? m->future : m->past;
  return m->member(id) && !history.empty() && !existsAt(history.back().index, id);
}

bool MapTreeDocument::undo(MapState* replacement) {
  return m->restore(m->past, m->future, replacement);
}

bool MapTreeDocument::redo(MapState* replacement) {
  return m->restore(m->future, m->past, replacement);
}

bool MapTreeDocument::isModified() const {
  return m->ready() && m->dirty;
}

bool MapTreeDocument::load(MapState& target, int id) {
  if (!m->member(id)) {
    return m->fail(tr("The requested map is unavailable."));
  }

  int position = m->project->indexOfMap(id);
  if (position < 0) {
    return m->fail(tr("Map index changed in another editor."));
  }

  if (!m->prepare(m->now, id, target)) {
    return false;
  }

  target.entry = m->project->maps.at(position);
  return true;
}

bool MapTreeDocument::loadRegions(RegionDefinitions& target, int id) {
  if (!m->member(id) || !m->extensions()) {
    return m->fail(tr("Region definitions are unavailable."));
  }

  // A parked region edit needs the same map baseline as the active canvas.
  if (map(id) == nullptr) {
    return false;
  }

  return prepareRegions(target, id);
}

bool MapTreeDocument::prepareRegions(RegionDefinitions& target, int id) {
  if (id <= 0 || !m->extensions()) {
    return m->fail(tr("Region definitions are unavailable."));
  }

  RegionDefinitions next;
  if (!next.open(m->configPath().parent_path() / std::format("Regions{:03}.json", id), id)) {
    return m->fail(next.error());
  }

  target = std::move(next);
  return true;
}

bool MapTreeDocument::reload(const MapState& canvas, MapState& replacement) {
  const int id = canvas.entry.id;
  if (!m->member(id) || canvas.documents != m->documents || canvas.path != m->path(id)) {
    return m->fail(tr("The map is outside this project."));
  }

  const int position = m->project->indexOfMap(id);
  if (position < 0 || (m->saved.contains(id) && !m->saved.at(id))) {
    return m->fail(tr("Save this new map before reloading it."));
  }

  if (!m->writable()) {
    return false;
  }

  const auto input = rpgm::DatabaseDocuments::read(canvas.path);
  if (!input || !validMap(input->value())) {
    return m->fail(trFormat("Cannot read map {}.", id));
  }

  MapState next;
  const auto result = next.loadSnapshot(*m->project, m->project->maps.at(position), MapState::snapshot(input));
  if (result.hasErrors()) {
    return m->fail(std::string(result.lastError()));
  }

  if (!next.regions.error().empty()) {
    return m->fail(next.regions.error());
  }

  // Replace only this payload's baseline. Undoing a move or an edit on
  // another map must never resurrect changes discarded by this reload.
  m->documents->publish(canvas.path, input);
  m->originals.erase(id);
  m->saved.erase(id);
  m->now.edits.erase(id);
  m->now.origins.erase(id);

  for (auto* history : {&m->past, &m->future}) {
    for (auto& snapshot : *history) {
      snapshot.edits.erase(id);
      snapshot.origins.erase(id);
    }
  }

  m->updateDirty();
  m->error.clear();
  replacement = std::move(next);
  return true;
}

bool MapTreeDocument::capture(const MapState& canvas) {
  int id = canvas.entry.id;
  if (!info(id) || canvas.documents != m->documents || canvas.path != m->path(id)) {
    return m->fail(tr("The map is outside this project."));
  }

  if (canvas.regions.isModified() && !canvas.mapDataModified()) {
    return true;
  }

  auto original = map(id);
  if (!original) {
    return false;
  }

  auto next = canvas.updated();
  if (next.is_null()) {
    return m->fail(tr("Invalid map data."));
  }

  if (next == *original) {
    return true;
  }

  // Properties can change while painting. Only carry them forward if both
  // editors agree on the canvas extent, event objects and tile grid.
  if (*original != canvas.source()) {
    for (auto key : {"width", "height", "data", "events"}) {
      const auto& current = field(*original, key);
      if (current != field(canvas.source(), key) && current != field(next, key)) {
        return m->fail(tr("Reload the current map before saving."));
      }
    }

    auto merged = *original;
    rpgm::mapData::copyEvents(merged, next);
    merged["data"] = std::move(next["data"]);
    next = std::move(merged);
    if (next == *original) {
      return true;
    }
  }

  return edit(id, Json::object(), std::move(next));
}

bool MapTreeDocument::save(MapState* canvas, const std::map<int, RegionDefinitions*>& parked) {
  if (!m->ready()) {
    return m->fail(tr("Open a project first."));
  }

  if (!m->writable()) {
    return false;
  }

  m->error.clear();
  if (canvas && canvas->isModified()) {
    if (!capture(*canvas)) {
      return false;
    }
  }

  auto& project = *m->project;
  m->pullView();

  struct Pending {
    int id;
    fs::path path;
    Input source;
    Input next;
    rpgm::AtomicFile output;

    Pending(int id, fs::path file, Input source, const Json& value)
    : id(id)
    , path(std::move(file))
    , source(std::move(source))
    , next(std::make_shared<rpgm::JsonTransaction>(value, value.dump(rpgm::jsonIndent(path), ' ', false, Json::error_handler_t::replace)))
    , output(path) {}
  };

  std::deque<Pending> pending;
  auto prepare = [&](int id, const fs::path& file, Input source, const Json& value) {
    auto& item = pending.emplace_back(id, file, std::move(source), value);
    std::optional<std::string_view> original;
    if (item.source) {
      original = item.source->source();
    }

    const auto current = m->documents->find(file);
    if (!sameSource(current, item.source) || !item.output.stageChecked(item.next->source(), original)) {
      return m->fail(trFormat("Cannot stage {}. Check for external changes before saving.", file.filename().string()));
    }

    return true;
  };

  // Stage and conflict-check every document before publishing. Maps precede
  // their index so an interrupted creation never points at an absent map.
  for (auto& [id, source] : m->saved) {
    if (m->changed(id) && !prepare(id, m->path(id), source, *m->payload(id))) {
      return false;
    }
  }

  if (m->now.index != m->savedIndex() && !prepare(0, rpgm::files::dataFile(project.data, rpgm::files::MAP_INFOS), m->indexSource, m->now.index)) {
    return false;
  }

  const auto systemPath = rpgm::files::dataFile(project.data, rpgm::files::SYSTEM);
  auto latest = m->documents->find(systemPath);
  if (!latest) {
    return m->fail(tr("System data unavailable."));
  }

  if (m->now.current != integer(m->systemSource->value(), "editMapId")) {
    int existing = integer(latest->value(), "editMapId");
    if (existing != m->now.current && existing != integer(m->systemSource->value(), "editMapId")) {
      return m->fail(tr("The current map changed in another editor."));
    }

    if (existing != m->now.current) {
      auto system = latest->value();
      system["editMapId"] = m->now.current;
      if (!prepare(-1, systemPath, latest, system)) {
        return false;
      }
    } else {
      m->systemSource = latest;
    }
  }

  // All changed sidecars share the same preflight as the map payloads.
  // A conflict on an inactive map must leave the active one untouched.
  std::vector<std::pair<RegionDefinitions*, std::unique_ptr<RegionDefinitions::Pending>>> metadata;
  const auto stageRegions = [&](int id, RegionDefinitions* regions) {
    if (!regions || !m->member(id)) {
      return m->fail(tr("The map for these region definitions is unavailable."));
    }

    if (!regions->isModified()) {
      return true;
    }

    // Changed and newly created maps already have a checked replacement.
    // A name or color edit alone must also guard its unchanged map.
    if (std::ranges::find(pending, id, &Pending::id) == pending.end()) {
      const auto file = m->path(id);
      const auto current = m->documents->find(file);
      const auto saved = m->saved.find(id);
      if (current == nullptr || (saved != m->saved.end() && !sameSource(current, saved->second)) || !rpgm::matchesSource(file, current->source())) {
        return m->fail(trFormat("Cannot stage region definitions for map {}. Check for external changes.", id));
      }
    }

    auto pendingRegions = m->extensions() ? regions->stage(m->configPath().parent_path() / std::format("Regions{:03}.json", id), id) : nullptr;
    if (!pendingRegions) {
      return m->fail(trFormat("Cannot stage region definitions for map {}. Check for external changes.", id));
    }

    metadata.emplace_back(regions, std::move(pendingRegions));
    return true;
  };

  if (canvas != nullptr && !stageRegions(canvas->entry.id, &canvas->regions)) {
    return false;
  }

  for (auto [id, regions] : parked) {
    if (canvas != nullptr && id == canvas->entry.id) {
      return m->fail(tr("Two editors have changed the same map’s region definitions."));
    }

    if (!stageRegions(id, regions)) {
      return false;
    }
  }

  if (m->now.states != m->savedStates) {
    if (!m->configValid || !m->extensions()) {
      return m->fail(tr("Project extensions are disabled or read-only."));
    }

    auto path = m->configPath();
    if (project.database) {
      auto& config = project.database->config;
      if (config.mapStateList != m->now.states || !config.serialize(path)) {
        return m->fail(tr("Project settings changed outside the editor."));
      }
    } else {
      m->settings["mapStateList"] = m->now.states;
      if (!m->configFile.write(path, m->settings)) {
        return m->fail(tr("Cannot save project settings. Check for external changes."));
      }
    }

    m->savedStates = m->now.states;
  }

  for (auto& item : pending) {
    if (!item.output.commit(item.source ? rpgm::AtomicFile::Mode::Replace : rpgm::AtomicFile::Mode::Create)) {
      m->dirty = true;
      return m->fail(trFormat("Cannot replace {}. Check for external changes.", item.path.filename().string()));
    }

    m->documents->publish(item.path, item.next);
    if (item.id > 0) {
      m->saved[item.id] = item.next;
    } else if (!item.id) {
      m->indexSource = item.next;
      m->normalized = nullptr;
    } else {
      m->systemSource = item.next;
    }
  }

  if (canvas != nullptr && m->member(canvas->entry.id) && canvas->mapDataModified()) {
    if (auto value = m->payload(canvas->entry.id)) {
      canvas->checkpointSnapshot(std::move(value));
    } else {
      canvas->checkpoint(canvas->updated());
    }

    if (int position = project.indexOfMap(canvas->entry.id); position >= 0) {
      canvas->entry = project.maps[position];
    }
  }

  m->updateDirty();

  for (auto& [regions, changes] : metadata) {
    if (!m->extensions() || !regions->commit(*changes)) {
      return m->fail(tr("Cannot save region definitions. Check for external changes."));
    }
  }

  return true;
}
} // namespace editor
