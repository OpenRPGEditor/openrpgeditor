#include "Editor/Map/ReferenceSearchSource.hpp"

#include "Database/CommandRows.hpp"
#include "Database/CommonEvent.hpp"
#include "Database/CommonEvents.hpp"
#include "Database/Database.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/EditStamp.hpp"
#include "Database/Event.hpp"
#include "Database/Globals.hpp"
#include "Database/MapData.hpp"
#include "Database/SearchResult.hpp"
#include "Editor/Map/MapOperations.hpp"
#include "Editor/Project/Project.hpp"
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace editor {
namespace {
const Json& field(const Json& row, std::string_view key) {
  static const Json missing;
  const auto it = row.find(key);
  return it == row.end() ? missing : *it;
}

int integer(const Json& row, std::string_view key, int fallback = 0) {
  const auto& value = field(row, key);
  return value.is_number_integer() && value >= std::numeric_limits<int>::min() && value <= std::numeric_limits<int>::max() ? value.get<int>() : fallback;
}

int recordId(SearchType type, const Json& row, std::size_t index) {
  // ActorDocument identifies imported actors by slot, even when the ID is absent.
  if (type == SearchType::Actor) {
    return row.is_object() && std::in_range<int>(index) ? static_cast<int>(index) : 0;
  }

  return integer(row, "id");
}

std::string name(const Json& row) {
  const auto& value = field(row, "name");
  return value.is_string() ? value.get<std::string>() : std::string{};
}

void loadEvent(Event& event, int id, const Json& row, bool namesOnly) {
  event.setId(id);
  event.setName(name(row));
  event.setX(integer(row, "x", -1));
  event.setY(integer(row, "y", -1));
  const auto& pages = field(row, "pages");
  if (!pages.is_array() || namesOnly) {
    return;
  }

  for (const auto& source : pages) {
    auto& page = event.pages().emplace_back();
    const auto& condition = field(source, "conditions");
    auto& target = page.conditions();
    target.setActorValid(field(condition, "actorValid") == true);
    target.setActorId(integer(condition, "actorId"));
    target.setItemValid(field(condition, "itemValid") == true);
    target.setItemId(integer(condition, "itemId"));
    target.setSwitch1Valid(field(condition, "switch1Valid") == true);
    target.setSwitch1Id(integer(condition, "switch1Id"));
    target.setSwitch2Valid(field(condition, "switch2Valid") == true);
    target.setSwitch2Id(integer(condition, "switch2Id"));
    target.setVariableValid(field(condition, "variableValid") == true);
    target.setVariableId(integer(condition, "variableId"));
    CommandRows::parseList(field(source, "list"), page.list());
  }
}

using Documents = rpgm::DatabaseDocuments;
using Input = Documents::Input;
using Rows = std::shared_ptr<const Json>;
using Parent = SpecialDataParent;

struct Catalogue {
  Parent parent{};
  SearchType type{};
  std::string_view file;

  [[nodiscard]] bool effects() const {
    return parent == Parent::Skills || parent == Parent::Items;
  }
};

constexpr std::size_t MAP_CACHE_LIMIT = std::size_t{32} * 1024 * 1024;
constexpr std::size_t MAX_READY = 2;
constexpr int MAX_REQUESTS = 8;
constexpr int MAX_STEPS = 64;
constexpr std::chrono::milliseconds SEARCH_BUDGET{3};

constexpr std::array CATALOGUES{
    Catalogue{.parent = Parent::Skills, .type = SearchType::Skill, .file = rpgm::files::SKILLS},    Catalogue{.parent = Parent::Items, .type = SearchType::Items, .file = rpgm::files::ITEMS},
    Catalogue{.parent = Parent::Actors, .type = SearchType::Actor, .file = rpgm::files::ACTORS},    Catalogue{.parent = Parent::Classes, .type = SearchType::Class, .file = rpgm::files::CLASSES},
    Catalogue{.parent = Parent::Weapon, .type = SearchType::Weapons, .file = rpgm::files::WEAPONS}, Catalogue{.parent = Parent::Armor, .type = SearchType::Armors, .file = rpgm::files::ARMORS},
    Catalogue{.parent = Parent::Enemies, .type = SearchType::Enemy, .file = rpgm::files::ENEMIES},  Catalogue{.parent = Parent::States, .type = SearchType::State, .file = rpgm::files::STATES},
};

const Catalogue* findCatalogue(auto value, auto member) {
  for (const auto& entry : CATALOGUES) {
    if (entry.*member == value) {
      return &entry;
    }
  }

  return nullptr;
}

void loadProperties(const Json& entries, auto& properties) {
  if (!entries.is_array()) {
    return;
  }

  properties.resize(entries.size());
  for (std::size_t slot = 0; slot < entries.size(); ++slot) {
    const auto& row = entries.at(slot);
    const int code = integer(row, "code");
    const int id = integer(row, "dataId");
    if (code <= 0 || id <= 0) {
      continue;
    }

    // Do not deserialize optional plugin fields or malformed value operands.
    // Resolving the code and ID uses the same typed matcher as live records.
    const Json value{{"code", code}, {"dataId", id}};
    value.get_to(properties.at(slot));
  }
}

// A single worker may only read immutable paths. The project cache is owned by
// the editor thread, as are command constructors that consult Database::instance().
class Reader {
public:
  struct Result {
    int id{};
    Input input;
  };

  void request(int id, Documents::Path file) {
    const std::scoped_lock lock(m_mutex);
    m_paths.emplace_back(id, std::move(file));
    m_changed.notify_one();
  }

  std::optional<Result> take() {
    const std::scoped_lock lock(m_mutex);
    if (m_ready.empty()) {
      return {};
    }

    auto next = std::move(m_ready.front());
    m_ready.pop_front();
    m_changed.notify_one();
    return next;
  }

  void cancel() {
    const std::scoped_lock lock(m_mutex);
    ++m_generation;
    m_paths.clear();
    m_ready.clear();
    m_changed.notify_one();
  }

private:
  void read(const std::stop_token& stop) {
    std::unique_lock lock(m_mutex);
    while (m_changed.wait(lock, stop, [&] {
      return !m_paths.empty() && m_ready.size() < MAX_READY;
    })) {
      if (stop.stop_requested()) {
        break;
      }

      const auto generation = m_generation;
      auto [id, path] = std::move(m_paths.front());
      m_paths.pop_front();
      lock.unlock();
      auto input = Documents::read(path);
      if (input && !(id != 0 ? MapOperations::valid(input->value()) : input->value().is_array())) {
        input.reset();
      }

      lock.lock();
      if (generation == m_generation) {
        m_ready.push_back({.id = id, .input = std::move(input)});
      }
    }
  }

  std::mutex m_mutex;
  std::condition_variable_any m_changed;
  std::deque<std::pair<int, Documents::Path>> m_paths;
  std::deque<Result> m_ready;
  unsigned m_generation{};
  // Destroy first. The stop token wakes the worker even when its queue is full.
  std::jthread m_worker{[this](const std::stop_token& stop) {
    read(stop);
  }};
};

struct Payload {
  int width{}, height{};
  std::shared_ptr<const Json> events;

  static Payload from(const Json& source, const Input& owner = {}) {
    const auto& events = rpgm::mapData::events(source);
    if (!events.is_array()) {
      return {};
    }

    return {.width = integer(source, "width"), .height = integer(source, "height"), .events = owner ? std::shared_ptr<const Json>(owner, &events) : std::make_shared<const Json>(events)};
  }

  [[nodiscard]] bool same(const Payload& other) const {
    return width == other.width && height == other.height && events && other.events && (events == other.events || *events == *other.events);
  }
};

void loadCommon(CommonEvent& event, int id, const Json& row, bool namesOnly) {
  event.setId(id);
  event.setName(name(row));
  event.setSwitchId(integer(row, "switchId"));
  if (const int trigger = integer(row, "trigger"); trigger >= 0 && trigger <= static_cast<int>(CommonEventTriggerType::Parallel)) {
    event.setTrigger(static_cast<CommonEventTriggerType>(trigger));
  }

  if (!namesOnly) {
    CommandRows::parseList(field(row, "list"), event.commands());
  }
}
} // namespace

struct ReferenceSearchSource::State {
  using Events = std::map<int, Event>;

  struct Cached {
    Payload input;
    std::shared_ptr<Events> events;
    bool namesOnly{};
  };

  struct Building {
    int id{};
    Payload input;
    std::shared_ptr<Events> events;
    std::size_t row{1};
  };

  std::optional<Reader> reader;
  std::weak_ptr<Documents> documents;
  std::weak_ptr<Database> database;
  std::shared_ptr<ReferenceSearchData> result;
  std::map<int, std::string> names;
  std::set<int> typed;
  std::deque<int> queue, verify;
  int current{}, waiting{}, completed{}, skipped{};
  bool namesOnly{}, missingCommon{}, includeCommon{};
  std::optional<Building> building;
  std::map<int, Cached> cache;
  std::map<int, Payload> detached;

  struct CatalogueInput {
    Rows rows;
    std::shared_ptr<ReferenceSearchData::Records> records;
  };

  struct Pending {
    Catalogue file;
    CatalogueInput input;
    std::size_t index{1};
  };

  std::map<Parent, CatalogueInput> recordCache;
  std::deque<Pending> pending;
  std::vector<Parent> requested;
  Rows commonInput;
  std::shared_ptr<CommonEvents> common;
  bool commonNamesOnly{};
  std::size_t retained{};

  [[nodiscard]] bool active(const Project& project) const {
    return result && !database.expired() && !documents.expired() && database.lock() == project.database && Database::instance() == project.database.get() && documents.lock() == project.documents &&
           project.documents->directory() == project.data.lexically_normal() && (!project.database->documents || project.database->documents == project.documents);
  }

  static Documents::Path path(const Project& project, int id) {
    if (id == 0) {
      return rpgm::files::dataFile(project.data, rpgm::files::COMMON_EVENTS);
    }

    return rpgm::files::dataFile(project.data, rpgm::files::mapName(id));
  }

  [[nodiscard]] std::optional<Payload> local(const ReferenceSearchSource& source, int id) const {
    // A staged value can disappear on undo. Only borrow published transactions.
    if (id == current) {
      if (source.m_canvas.isModified()) {
        return Payload::from(source.m_canvas.updated());
      }

      return Payload::from(source.m_canvas.source);
    }

    if (source.m_staged) {
      if (const auto* staged = source.m_staged(id)) {
        return Payload::from(*staged);
      }
    }

    return {};
  }

  [[nodiscard]] std::optional<Payload> latest(const ReferenceSearchSource& source, int id) const {
    if (auto value = local(source, id)) {
      return value;
    }

    const auto& project = source.m_project;
    if (const auto* info = project.database->mapInfos ? project.database->mapInfos->map(id) : nullptr; info != nullptr && info->isMapModified()) {
      return {};
    }

    if (const auto input = project.documents->find(path(project, id))) {
      return Payload::from(input->value(), input);
    }

    if (const auto it = detached.find(id); it != detached.end()) {
      return it->second;
    }

    return {};
  }

  void request(const Project& project, int id) {
    if (!reader) {
      reader.emplace();
    }

    reader->request(id, path(project, id));
    ++waiting;
  }

  void attach(int id, const Cached& map) {
    result->maps.emplace(id, ReferenceSearchData::MapData{.name = names.at(id), .width = map.input.width, .height = map.input.height, .events = map.events});
    verify.push_back(id);
    ++completed;
  }

  void startMap(const ReferenceSearchSource& source, int id, const Input* arrived) {
    const auto& project = source.m_project;
    auto input = local(source, id);
    if (!input) {
      const auto* newlyLoaded = arrived != nullptr && project.database->mapInfos ? project.database->mapInfos->map(id) : nullptr;
      if (typed.contains(id) || (newlyLoaded != nullptr && newlyLoaded->mapLoaded())) {
        result->typedMaps.insert(id);
        ++completed;
        return;
      }

      const auto file = path(project, id);
      // A map may have been edited, opened or republished during I/O.
      if (const auto latest = project.documents->find(file)) {
        input = Payload::from(latest->value(), latest);
        detached.erase(id);
      } else if (const auto it = detached.find(id); it != detached.end()) {
        input = it->second;
      } else if (arrived == nullptr) {
        request(project, id);
        return;
      } else if (*arrived) {
        const auto& map = (*arrived)->value();
        // Do not pin hundreds of full, six-plane tile grids for a search.
        // Once the budget is used, keep just the events until the dialog closes.
        const std::size_t size = (*arrived)->source().size() + (map.at("data").size() * sizeof(Json));
        if (size <= MAP_CACHE_LIMIT && retained <= MAP_CACHE_LIMIT - size) {
          retained += size;
          project.documents->publish(file, *arrived);
          input = Payload::from(map, *arrived);
        } else {
          input = detached[id] = Payload::from(map);
        }
      }
    }

    if (!input || !input->events || !rpgm::mapData::validDimensions(input->width, input->height)) {
      ++completed;
      ++skipped;
      return;
    }

    const auto cached = cache.find(id);
    if (cached != cache.end() && (namesOnly || !cached->second.namesOnly) && cached->second.input.same(*input)) {
      attach(id, cached->second);
    } else {
      building.emplace(Building{.id = id, .input = std::move(*input), .events = std::make_shared<Events>()});
    }
  }

  // Clean inputs alias the immutable managed transaction. Copy a mutable
  // overlay only on change, and never publish it into the project cache.
  static Rows records(const ReferenceSearchSource& source, std::string_view file, const Rows& prior = {}) {
    Json scratch;
    if (source.m_database) {
      if (const auto* edits = source.m_database(file, scratch)) {
        if (prior && *prior == *edits) {
          return prior;
        }

        return edits == &scratch ? std::make_shared<const Json>(std::move(scratch)) : std::make_shared<const Json>(*edits);
      }
    }

    const auto& project = source.m_project;
    const auto input = project.documents->find(rpgm::files::dataFile(project.data, file));
    return input ? Rows(input, &input->value()) : nullptr;
  }

  void readRecord(const ReferenceSearchSource& source) {
    auto& job = pending.front();
    const auto file = job.file;
    auto& input = job.input;
    if (!input.rows) {
      auto& cached = recordCache[file.parent];
      input.rows = records(source, file.file, cached.rows);
      if (!input.rows || !input.rows->is_array()) {
        cached = {};
        pending.pop_front();
        return;
      }

      if (input.rows == cached.rows && cached.records) {
        result->records[file.parent] = cached.records;
        pending.pop_front();
        return;
      }

      input.records = std::make_shared<ReferenceSearchData::Records>();
    }

    if (job.index >= input.rows->size()) {
      result->records[file.parent] = input.records;
      recordCache[file.parent] = std::move(input);
      pending.pop_front();
      return;
    }

    const auto index = job.index++;
    const auto& row = input.rows->at(index);
    const int id = recordId(file.type, row, index);
    const auto& values = field(row, file.effects() ? "effects" : "traits");
    if (id <= 0 || !values.is_array() || values.empty()) {
      return;
    }

    const EditStamp::Loading loading;
    auto& record = (*input.records)[id];
    record.name = name(row);
    if (file.effects()) {
      loadProperties(values, record.effects);
    } else {
      loadProperties(values, record.traits);
    }
  }

  [[nodiscard]] bool recordsCurrent(const ReferenceSearchSource& source, Parent parent) const {
    const auto* file = findCatalogue(parent, &Catalogue::parent);
    if (file == nullptr) {
      return true;
    }

    const auto cached = recordCache.find(parent);
    if (cached == recordCache.end()) {
      return true;
    }

    const auto& prior = cached->second.rows;
    const auto currentRows = records(source, file->file, prior);
    return prior ? prior == currentRows : !currentRows || !currentRows->is_array();
  }

  [[nodiscard]] bool commonCurrent(const ReferenceSearchSource& source) const {
    if (!includeCommon) {
      return true;
    }

    if (result->commonEvents) {
      return (source.m_database || !source.m_project.database->commonEvents) && commonInput == records(source, rpgm::files::COMMON_EVENTS, commonInput);
    }

    const auto currentRows = records(source, rpgm::files::COMMON_EVENTS);
    if (missingCommon) {
      return !source.m_project.database->commonEvents && (!currentRows || !currentRows->is_array());
    }

    return !currentRows;
  }

  void startCommon(const ReferenceSearchSource& source, const Input* arrived) {
    const auto& project = source.m_project;
    const auto file = path(project, 0);
    auto latest = records(source, rpgm::files::COMMON_EVENTS, commonInput);
    if (project.database->commonEvents && (!latest || !source.m_database)) {
      return;
    }

    if (!latest && arrived == nullptr) {
      request(project, 0);
      return;
    }

    if (!latest && arrived != nullptr && *arrived) {
      project.documents->publish(file, *arrived);
      latest = Rows(*arrived, &(*arrived)->value());
    }

    if (!latest || !latest->is_array()) {
      missingCommon = true;
      return;
    }

    if (latest == commonInput && common && (namesOnly || !commonNamesOnly)) {
      result->commonEvents = common;
      return;
    }

    commonInput = latest;
    common.reset();
    result->commonEvents = std::make_shared<CommonEvents>();
    result->commonEvents->events().resize(latest->size());
    building = Building{};
  }

  void row(Building& item) {
    const EditStamp::Loading loading;
    const auto& rows = item.id != 0 ? *item.input.events : *commonInput;
    if (item.row < rows.size()) {
      const auto slot = item.row++;
      const auto& value = rows.at(slot);
      if (!value.is_object()) {
        return;
      }

      // MapState addresses map events by slot, including sparse arrays.
      if (item.id != 0) {
        loadEvent((*item.events)[static_cast<int>(slot)], static_cast<int>(slot), value, namesOnly);
      } else if (const int id = integer(value, "id", static_cast<int>(slot)); id > 0) {
        loadCommon(result->commonEvents->events().at(slot).emplace(), id, value, namesOnly);
      }

      return;
    }

    if (item.id != 0) {
      auto& saved = cache[item.id];
      saved = {.input = std::move(item.input), .events = std::move(item.events), .namesOnly = namesOnly};
      attach(item.id, saved);
    } else {
      common = result->commonEvents;
      commonNamesOnly = namesOnly;
    }

    building.reset();
  }
};

ReferenceSearchSource::ReferenceSearchSource(const Project& project, const MapState& canvas, StagedMap staged, StagedDatabase database)
: m_project(project)
, m_canvas(canvas)
, m_staged(std::move(staged))
, m_database(std::move(database))
, m_state(std::make_unique<State>()) {}

ReferenceSearchSource::~ReferenceSearchSource() = default;

int ReferenceSearchSource::currentMap() const {
  return m_canvas.documents && m_canvas.documents == m_project.documents && m_project.indexOfMap(m_canvas.entry.id) >= 0 ? m_canvas.entry.id : 0;
}

std::string ReferenceSearchSource::mapName(int id) const {
  const auto index = m_project.indexOfMap(id);
  return index < 0 ? std::string{} : m_project.maps.at(index).name;
}

int ReferenceSearchSource::mapCount() const {
  return static_cast<int>(m_project.maps.size());
}

void ReferenceSearchSource::addNames(SearchType type, std::map<int, std::string>& names) const {
  if (type == SearchType::Map) {
    for (const auto& entry : m_project.maps) {
      if (entry.id > 0) {
        names.insert_or_assign(entry.id, entry.name);
      }
    }
  } else if (type == SearchType::Event && currentMap() > 0) {
    names.clear();
    for (const auto& actor : m_canvas.actors) {
      if (actor.id > 0) {
        names.emplace(actor.id, m_canvas.eventName(actor));
      }
    }
  } else if (m_project.documents && m_project.database && m_project.database.get() == Database::instance()) {
    const auto* file = findCatalogue(type, &Catalogue::type);
    std::string_view key;
    if (file != nullptr) {
      key = file->file;
    } else if (type == SearchType::CommonEvent) {
      key = rpgm::files::COMMON_EVENTS;
    } else if (type == SearchType::Animation) {
      key = rpgm::files::ANIMATIONS;
    } else if (type == SearchType::Switch || type == SearchType::Variable || type == SearchType::ConditionSwitchOFF) {
      key = rpgm::files::SYSTEM;
    } else {
      return;
    }

    Json scratch;
    const auto input = m_project.documents->find(rpgm::files::dataFile(m_project.data, key));
    const auto* rows = m_database ? m_database(key, scratch) : nullptr;
    if (rows == nullptr && input) {
      rows = &input->value();
    }

    if (rows != nullptr && key == rpgm::files::SYSTEM) {
      rows = &field(*rows, type == SearchType::Variable ? "variables" : "switches");
    }

    if (rows == nullptr || !rows->is_array()) {
      return;
    }

    names.clear();
    for (std::size_t index = 1; index < rows->size(); ++index) {
      const auto& row = rows->at(index);
      if (key == rpgm::files::SYSTEM && row.is_string()) {
        names.emplace(static_cast<int>(index), row.get<std::string>());
      } else if (const int id = recordId(type, row, index); id > 0) {
        names.emplace(id, name(row));
      }
    }
  }
}

void ReferenceSearchSource::cancel() {
  if (m_state->reader) {
    m_state->reader->cancel();
  }

  m_state->result.reset();
  m_state->names.clear();
  m_state->typed.clear();
  m_state->queue.clear();
  m_state->pending.clear();
  m_state->requested.clear();
  m_state->includeCommon = false;
  m_state->verify.clear();
  m_state->building.reset();
  m_state->waiting = m_state->completed = m_state->skipped = 0;
  m_state->missingCommon = false;
}

void ReferenceSearchSource::clear() {
  cancel();
  m_state->cache.clear();
  m_state->detached.clear();
  m_state->recordCache.clear();
  m_state->common.reset();
  m_state->commonInput.reset();
}

std::shared_ptr<ReferenceSearchData> ReferenceSearchSource::begin(SearchType type) {
  if (m_state->documents.lock() != m_project.documents || m_state->database.lock() != m_project.database) {
    clear();
    m_state->documents = m_project.documents;
    m_state->database = m_project.database;
    m_state->retained = 0;
  } else {
    cancel();
  }

  m_state->result = std::make_shared<ReferenceSearchData>();
  m_state->result->owner = m_project.database;
  if (!m_state->active(m_project)) {
    return m_state->result;
  }

  m_state->current = currentMap();
  m_state->namesOnly = type == SearchType::EventName;
  if (m_project.database->mapInfos) {
    for (const auto& info : m_project.database->mapInfos->mapInfos()) {
      if (info && info->id() > 0 && info->mapLoaded()) {
        m_state->typed.insert(info->id());
      }
    }
  }

  for (const auto& entry : m_project.maps) {
    if (entry.id <= 0 || !m_state->names.emplace(entry.id, entry.name).second) {
      continue;
    }

    if (type != SearchType::Event || entry.id == m_state->current) {
      m_state->queue.push_back(entry.id);
    }
  }

  m_state->includeCommon = type != SearchType::Event && (!m_project.database->commonEvents || m_database);
  if (m_state->includeCommon) {
    m_state->queue.push_back(0);
  }

  for (const auto& file : CATALOGUES) {
    if (type == SearchType::Skill || type == SearchType::State || (type == SearchType::CommonEvent && file.effects())) {
      m_state->requested.push_back(file.parent);
      m_state->pending.push_back({.file = file, .input = {}});
    }
  }

  return m_state->result;
}

ReferenceSearchSource::Progress ReferenceSearchSource::advance() {
  if (!m_state->active(m_project) || m_state->current != currentMap() || m_state->names.size() != m_project.maps.size()) {
    return Progress::Changed;
  }

  using Clock = std::chrono::steady_clock;
  const auto until = Clock::now() + SEARCH_BUDGET;
  for (int steps = 0; steps < MAX_STEPS && (steps == 0 || Clock::now() < until); ++steps) {
    if (m_state->building) {
      m_state->row(*m_state->building);
      continue;
    }

    if (!m_state->pending.empty()) {
      m_state->readRecord(*this);
      continue;
    }

    std::optional<Reader::Result> loaded;
    if (m_state->waiting != 0 && m_state->reader) {
      loaded = m_state->reader->take();
    }

    int id{};
    if (loaded) {
      --m_state->waiting;
      id = loaded->id;
    } else if (!m_state->queue.empty() && m_state->waiting < MAX_REQUESTS) {
      id = m_state->queue.front();
      m_state->queue.pop_front();
    } else if (m_state->waiting != 0) {
      break;
    } else if (!m_state->verify.empty()) {
      // The editor can republish or undo a document while an unrelated
      // read is in flight. Check the input before displaying any rows.
      const int map = m_state->verify.front();
      m_state->verify.pop_front();
      const auto latest = m_state->latest(*this, map);
      if (!latest || !m_state->cache.at(map).input.same(*latest)) {
        return Progress::Changed;
      }

      continue;
    } else {
      if (!m_state->commonCurrent(*this)) {
        return Progress::Changed;
      }

      for (const auto parent : m_state->requested) {
        if (!m_state->recordsCurrent(*this, parent)) {
          return Progress::Changed;
        }
      }

      for (const auto& entry : m_project.maps) {
        const auto found = m_state->names.find(entry.id);
        if (found == m_state->names.end() || found->second != entry.name) {
          return Progress::Changed;
        }
      }

      return Progress::Complete;
    }

    if (id != 0) {
      m_state->startMap(*this, id, loaded ? &loaded->input : nullptr);
    } else {
      m_state->startCommon(*this, loaded ? &loaded->input : nullptr);
    }
  }

  return Progress::Working;
}

int ReferenceSearchSource::completed() const {
  return m_state->completed;
}

int ReferenceSearchSource::skipped() const {
  return m_state->skipped;
}

bool ReferenceSearchSource::missingCommonEvents() const {
  return m_state->missingCommon;
}

bool ReferenceSearchSource::isCurrent(const SearchResult& result) const {
  if (!m_state->active(m_project)) {
    return false;
  }

  if (result.resultSource() == SearchResult::ResultSource::CommonEvent) {
    return m_state->commonCurrent(*this);
  }

  if (result.resultSource() == SearchResult::ResultSource::Special) {
    return m_state->recordsCurrent(*this, result.getParentType());
  }

  const int map = result.getMapId();
  if (m_project.indexOfMap(map) < 0 || m_state->current != currentMap()) {
    return false;
  }

  if (!m_state->result->maps.contains(map)) {
    return m_state->result->typedMaps.contains(map) && !m_state->local(*this, map);
  }

  const auto latest = m_state->latest(*this, map);
  const auto& prior = m_state->cache.at(map).input;
  const int id = result.getEventId();
  return latest && latest->events && id > 0 && static_cast<std::size_t>(id) < latest->events->size() && static_cast<std::size_t>(id) < prior.events->size() && latest->width == prior.width &&
         latest->height == prior.height && latest->events->at(id) == prior.events->at(id);
}
} // namespace editor
