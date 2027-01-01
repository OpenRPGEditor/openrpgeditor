#pragma once
#include "Database/CommonEvent.hpp"
#include "Database/CommonEvents.hpp"
#include "Database/Database.hpp"
#include "Database/DatabaseGeneration.hpp"
#include "Database/Effect.hpp"
#include "Database/Event.hpp"
#include "Database/Globals.hpp"
#include "Database/Map.hpp"
#include "Database/Trait.hpp"
#include "Database/Troop.hpp"
#include "Database/Troops.hpp"

#include <cstddef>
#include <cstdint>
#include <magic_enum/magic_enum.hpp>
#include <map>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <set>
#include <string>
#include <variant>
#include <vector>

// A search may also use private projections of unsaved editor documents.
// These snapshots never replace the project's editable maps.
struct ReferenceSearchData {
  using Events = std::map<int, Event>;

  struct MapLinks {
    int tileset{};
    std::vector<int> troops;
    bool operator==(const MapLinks&) const = default;
    [[nodiscard]] static MapLinks read(const nlohmann::ordered_json& row);
    [[nodiscard]] static MapLinks read(const Map& map);
  };

  struct MapData {
    std::string name;
    int width{}, height{};
    // A second query can share a parsed map while the input is unchanged.
    std::shared_ptr<Events> events;
    MapLinks links;
  };

  struct Learning {
    int skillId{};
    int level{};
  };

  // A record snapshot contains only the fields required for reference search.
  // Preserve original slots, including unrecognized or incomplete properties.
  struct Record {
    std::string name;
    std::vector<Effect> effects;
    std::vector<Trait> traits;
    std::vector<Learning> learnings;
  };

  using Records = std::map<int, Record>;
  [[nodiscard]] static bool sameInput(const nlohmann::ordered_json& left, const nlohmann::ordered_json& right);
  // The caller can index one slot at a time and yield between rows.
  static void indexEvent(Events& events, std::size_t slot, const nlohmann::ordered_json& row, bool namesOnly);
  static void indexTroop(Troops& troops, std::size_t slot, const nlohmann::ordered_json& row);
  static void indexCommon(CommonEvents& common, std::size_t slot, const nlohmann::ordered_json& row, bool namesOnly);
  static void indexNames(std::map<int, std::string>& names, SearchType type, const nlohmann::ordered_json& data);
  [[nodiscard]] static int recordId(SearchType type, const nlohmann::ordered_json& row, std::size_t slot);
  static void indexRecord(Records& records, SpecialDataParent parent, int id, const nlohmann::ordered_json& row);

  std::map<SpecialDataParent, std::shared_ptr<Records>> records;
  std::weak_ptr<Database> owner;
  std::map<int, MapData> maps;
  // Include loaded typed maps only if they belong to the selected scope.
  std::set<int> typedMaps;
  std::shared_ptr<CommonEvents> commonEvents;
  std::shared_ptr<Troops> troops;
};

class SearchResult {
public:
  enum class ResultSource {
    Event,
    CommonEvent,
    Special,
    MapProperty,
    TroopMember,
    TroopPage,
  };

  // Negative steps distinguish common event metadata from command rows.
  enum class CommonField : std::int8_t {
    Trigger = -2,
    Name = -1,
  };

  [[nodiscard]] bool isTrigger() const {
    return m_resultSource == ResultSource::CommonEvent && m_step == magic_enum::enum_integer(CommonField::Trigger);
  }

  // An encounter uses its original row. The tileset belongs to the whole map.
  [[nodiscard]] static SearchResult mapProperty(int mapId, std::optional<int> encounter);
  [[nodiscard]] bool matchesMapProperty(int id, SearchType type) const;

  explicit SearchResult(int commonId, int step);
  explicit SearchResult(int mapId, int eventId, int pageIndex);
  explicit SearchResult(int commonEventId, const std::shared_ptr<IEventCommand>& cmd, int step);
  explicit SearchResult(int mapId, int eventId, const std::shared_ptr<IEventCommand>& cmd, int pageIndex, int step);
  explicit SearchResult(SpecialDataParent type, int parentId, int dataId); // For effects and traits

  [[nodiscard]] bool isCurrent() const noexcept {
    return m_generation.current() && Database::instance() && (!m_data || m_data->owner.lock().get() == Database::instance());
  }

  [[nodiscard]] static SearchResult learning(int classId, int slot, int skillId);

  [[nodiscard]] int learningSkill() const {
    return m_learningSkill;
  }

  struct Property {
    std::string name;
    std::variant<EffectCode, TraitCode, ReferenceSearchData::Learning> code;
  };

  [[nodiscard]] std::optional<Property> property(int target, SearchType type) const;

  // Keep the selected source without retaining unrelated maps and catalogues.
  [[nodiscard]] SearchResult forNavigation() const;

  // Members use the data index. Page conditions have no command step.
  [[nodiscard]] static SearchResult troopMember(int troopId, int index);
  [[nodiscard]] static SearchResult troopPage(int troopId, int page, const std::shared_ptr<IEventCommand>& command = {}, int step = -1);
  [[nodiscard]] const Troop* getTroop() const;
  [[nodiscard]] std::optional<int> troopSlot(const nlohmann::ordered_json& rows) const;

  [[nodiscard]] Event* getEvent() const;
  [[nodiscard]] CommonEvent* getCommonEvent() const;

  [[nodiscard]] int getParentId() const {
    return m_parentId;
  }

  [[nodiscard]] SpecialDataParent getParentType() const {
    return m_type;
  }

  // Zero-based effect, trait or troop member index within this parent.
  [[nodiscard]] int getDataId() const {
    return m_dataId;
  }

  [[nodiscard]] int getEventId() const {
    return m_eventId;
  }

  [[nodiscard]] int getCommonEventId() const {
    return m_commonEventId;
  }

  [[nodiscard]] std::shared_ptr<IEventCommand> getCommand() const {
    return isCurrent() ? m_command : nullptr;
  }

  [[nodiscard]] int getMapId() const {
    return m_mapId;
  }

  [[nodiscard]] int getTile() const;

  [[nodiscard]] int getPage() const {
    return m_page;
  }

  [[nodiscard]] int getStep() const {
    return m_step;
  }

  [[nodiscard]] ResultSource resultSource() const {
    return m_resultSource;
  }

private:
  friend class ReferenceSearch;
  SearchResult() = default;
  rpgm::DatabaseGeneration m_generation;
  std::shared_ptr<ReferenceSearchData> m_data;
  ResultSource m_resultSource = ResultSource::Special;
  int m_eventId{-1};
  std::shared_ptr<IEventCommand> m_command;
  int m_commonEventId{-1};
  int m_mapId{-1};
  int m_step{-1};
  int m_page{0};
  SpecialDataParent m_type{};
  int m_parentId{0}; // Parent id
  int m_dataId{0};   // Original row in the record
  int m_learningSkill{};
};
