#include "Editor/Map/TilesetUsage.hpp"

#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/DocumentSource.hpp"
#include "Database/EventCode.hpp"
#include "Database/JsonTransaction.hpp"
#include "Database/MapData.hpp"
#include "Editor/Map/MapTreeDocument.hpp"
#include "Editor/Project/Project.hpp"
#include "glacier/core/Translation.hpp"
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace editor {
namespace {
namespace files = rpgm::files;
using Documents = rpgm::DatabaseDocuments;
using glacier::tr;
using glacier::trFormat;

enum class Kind : std::uint8_t {
  Index,
  Map,
  Common,
  Troops,
};

struct Input {
  Kind kind;
  Documents::Path file;
  Documents::Input saved;
  bool operator==(const Input&) const = default;
};

struct Usage {
  int highest{};
  std::string file;
  bool invalid{};

  [[nodiscard]] std::string error(int limit) const {
    if (invalid) {
      return trFormat("Cannot check tileset references in {}.", file);
    }

    if (highest > limit) {
      return trFormat("{} uses tileset {}. Keep at least {}.", file, highest, highest);
    }

    return {};
  }
};

const Json& field(const Json& row, std::string_view key) {
  static const Json empty;
  const auto found = row.find(key);
  return found == row.end() ? empty : *found;
}

bool include(int& highest, const Json& id) {
  if (!id.is_number_integer() || id <= 0 || id > std::numeric_limits<int>::max()) {
    return false;
  }

  highest = std::max(highest, id.get<int>());
  return true;
}

bool commands(int& highest, const Json& list) {
  if (!list.is_array()) {
    return list.is_null();
  }

  for (const auto& command : list) {
    if (field(command, "code") != magic_enum::enum_integer(EventCode::Change_Tileset)) {
      continue;
    }

    const auto& args = field(command, "parameters");
    if (!args.is_array() || args.empty() || !include(highest, args.front())) {
      return false;
    }
  }

  return true;
}

bool pages(int& highest, const Json& event) {
  const auto& entries = field(event, "pages");
  if (!entries.is_array()) {
    return entries.is_null();
  }

  for (const auto& page : entries) {
    if (!commands(highest, field(page, "list"))) {
      return false;
    }
  }

  return true;
}

Usage inspect(Kind kind, const Json& object, std::string name) {
  Usage result{.file = std::move(name)};
  const auto& entries = kind == Kind::Map ? rpgm::mapData::events(object) : object;
  if (!entries.is_array() || (kind == Kind::Map && !include(result.highest, field(object, "tilesetId")))) {
    result.invalid = true;
    return result;
  }

  for (const auto& row : entries) {
    if (row.is_null()) {
      continue;
    }

    if (!row.is_object() || !(kind == Kind::Common ? commands(result.highest, field(row, "list")) : pages(result.highest, row))) {
      result.invalid = true;
      break;
    }
  }

  return result;
}

struct Scan {
  std::vector<Input> inputs;
  Usage result;
  std::atomic_bool ready;

  void read(const std::stop_token& stop) {
    for (const auto& input : inputs) {
      if (stop.stop_requested()) {
        break;
      }

      // Compare immutable loaded documents without replacing the editor's copy.
      if (input.saved && !rpgm::matchesSource(input.file, input.saved->source())) {
        result = {.file = input.file.filename().string(), .invalid = true};
        break;
      }

      if (input.kind == Kind::Index) {
        continue;
      }

      const auto saved = input.saved ? input.saved : Documents::read(input.file);
      const auto name = input.file.filename().string();
      if (!saved) {
        result = {.file = name, .invalid = true};
        break;
      }

      auto usage = inspect(input.kind, saved->value(), name);
      if (usage.invalid || usage.highest > result.highest) {
        result = std::move(usage);
      }

      if (result.invalid) {
        break;
      }
    }

    ready.store(true, std::memory_order_release);
  }
};

} // namespace

struct TilesetUsage::State {
  State(const Project& owner, const MapState& active, MapTreeDocument& maps, Records edited)
  : project(owner)
  , canvas(active)
  , tree(maps)
  , records(std::move(edited)) {}

  ~State() = default;
  State(State&&) = delete;
  State& operator=(State&&) = delete;
  State(const State&) = delete;
  State& operator=(const State&) = delete;

  const Project& project;
  const MapState& canvas;
  MapTreeDocument& tree;
  Records records;
  std::weak_ptr<Documents> documents;
  std::shared_ptr<Scan> scan;
  std::jthread worker;

  [[nodiscard]] std::string liveMaps(int limit) const {
    Usage current{.file = files::mapName(canvas.entry.id)};
    if (!include(current.highest, field(canvas.source(), "tilesetId"))) {
      return tr("Cannot check the current map's tileset.");
    }

    // Tile layer changes need no grid copy to inspect live event commands.
    for (const auto& event : canvas.actors) {
      if (event.id > 0 && !pages(current.highest, canvas.eventData(event.id))) {
        return tr("Cannot check the current map's events.");
      }
    }

    if (auto error = current.error(limit); !error.empty()) {
      return error;
    }

    for (const auto& map : project.maps) {
      if (!tree.mapModified(map.id)) {
        continue;
      }

      // A modified map already has a staged payload in the tree.
      const auto* staged = tree.map(map.id);
      if (staged == nullptr) {
        return trFormat("Cannot check map {}.", map.id);
      }

      auto error = inspect(Kind::Map, *staged, files::mapName(map.id)).error(limit);
      if (!error.empty()) {
        return error;
      }
    }

    return {};
  }

  [[nodiscard]] std::string collect(int limit, std::vector<Input>& inputs) const {
    if (auto error = liveMaps(limit); !error.empty()) {
      return error;
    }

    const auto add = [&](Kind kind, std::string_view name) {
      const auto file = files::dataFile(project.data, name);
      inputs.push_back({.kind = kind, .file = file, .saved = project.documents->find(file)});
    };

    for (const auto& [kind, name] : {std::pair{Kind::Common, files::COMMON_EVENTS}, std::pair{Kind::Troops, files::TROOPS}}) {
      Json scratch;
      if (const auto* staged = records ? records(name, scratch) : nullptr) {
        if (auto error = inspect(kind, *staged, std::string(name)).error(limit); !error.empty()) {
          return error;
        }
      } else {
        add(kind, name);
      }
    }

    // Retain published dependencies until the maps themselves are saved.
    // Deleting or changing a map in an unsaved tree must not hide its file.
    const auto indexFile = files::dataFile(project.data, files::MAP_INFOS);
    const auto index = project.documents->find(indexFile);
    if (!index || !index->value().is_array()) {
      return tr("Cannot check the map index.");
    }

    inputs.push_back({.kind = Kind::Index, .file = indexFile, .saved = index});
    // A compact MapInfos array stores a map's persistent ID in the row.
    // Its position in the file can differ from that ID.
    const auto& rows = index->value();
    if (rows.empty() || !rows.front().is_null()) {
      return tr("Cannot check the map index.");
    }

    for (const auto& row : rows) {
      if (row.is_null()) {
        continue;
      }

      int id{};
      if (!include(id, field(row, "id"))) {
        return tr("Cannot check the map index.");
      }

      add(Kind::Map, files::mapName(id));
    }

    return {};
  }
};

TilesetUsage::TilesetUsage(const Project& project, const MapState& canvas, MapTreeDocument& tree, Records records)
: m_state(std::make_unique<State>(project, canvas, tree, std::move(records))) {}

TilesetUsage::~TilesetUsage() = default;

std::optional<std::string> TilesetUsage::check(int maximum) {
  const auto& project = m_state->project;
  if (maximum < 1 || !project.documents || project.documents != m_state->canvas.documents || project.data.lexically_normal() != project.documents->directory() ||
      m_state->tree.info(m_state->canvas.entry.id) == nullptr) {
    cancel();
    return tr("Cannot check tilesets for this project.");
  }

  if (m_state->scan && !m_state->scan->ready.load(std::memory_order_acquire)) {
    return {};
  }

  std::vector<Input> inputs;
  if (auto error = m_state->collect(maximum, inputs); !error.empty()) {
    cancel();
    return error;
  }

  if (!m_state->scan || m_state->worker.get_stop_token().stop_requested() || m_state->documents.lock() != project.documents || m_state->scan->inputs != inputs) {
    m_state->documents = project.documents;
    m_state->scan = std::make_shared<Scan>();
    m_state->scan->inputs = std::move(inputs);
    m_state->worker = std::jthread([scan = m_state->scan](const std::stop_token& stop) {
      scan->read(stop);
    });
    return {};
  }

  // Unopened maps have no published snapshot. A later request must check
  // their current contents even when the document pointers are identical.
  const auto finished = std::move(m_state->scan);
  return finished->result.error(maximum);
}

void TilesetUsage::cancel() {
  // Do not join a file read from a modal cancellation or project change.
  m_state->worker.request_stop();
  if (m_state->scan && m_state->scan->ready.load(std::memory_order_acquire)) {
    m_state->scan.reset();
  }
}
} // namespace editor
