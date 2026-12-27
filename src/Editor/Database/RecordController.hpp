#ifndef ORE_RECORD_CONTROLLER_HPP
#define ORE_RECORD_CONTROLLER_HPP

#include "Database/Database.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/DatabaseGeneration.hpp"
#include "Database/Globals.hpp"
#include "Database/StateRemoval.hpp"
#include "Editor/Database/IconSheet.hpp"
#include "Editor/Database/RecordBindingPriv.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace editor::record {
enum class Category : std::int8_t {
  Skill = 2,
  Weapon = 4,
  Armor = 5,
  Enemy = 6,
  State = 8,
  CommonEvent = 11,
};

enum class Picker : std::uint8_t {
  None,
  Icon,
  Battler,
  Animation,
  Trigger,
  Drop,
  Skill,
  State,
  Switch,
};

class RecordController {
public:
  explicit RecordController(Selection& selected)
  : m_selected(&selected) {}

  enum class Edit : std::uint8_t {
    Ignored,
    Changed,
    RefreshTurns,
  };

  Edit commit(std::string_view key, Json data) {
    const auto& object = m_selected->value();
    const int category = m_selected->category;
    if (!object.is_object() || (category == std::to_underlying(Category::Armor) && (key == "wtypeId" || key == "animationId")) ||
        (category == std::to_underlying(Category::Weapon) && (key == "atypeId" || key == "etypeId"))) {
      return Edit::Ignored;
    }

    if (category == std::to_underlying(Category::State) && (key == "minTurns" || key == "maxTurns")) {
      const rpgm::StateRemoval removal(object);
      if (removal.timed()) {
        const int turns = number(data);
        auto next = key == "minTurns" ? removal.withMinimum(turns) : removal.withMaximum(turns);
        m_selected->pages.set(m_selected->path, std::move(next));
      }

      return Edit::RefreshTurns;
    }

    if (key == "trigger" && m_pending.type == Picker::Trigger) {
      cancel();
    }

    return m_selected->set(key, std::move(data)) ? Edit::Changed : Edit::Ignored;
  }

  [[nodiscard]] bool automatic() const {
    const auto trigger = static_cast<CommonEventTriggerType>(integer(m_selected->value(), "trigger"));
    return trigger == CommonEventTriggerType::Autorun || trigger == CommonEventTriggerType::Parallel;
  }

  [[nodiscard]] std::string reference(std::string_view kind, int id) const {
    if (id <= 0) {
      return std::format("#{}", id);
    }

    // A draft is authoritative even if a record was removed or its name cleared.
    if (const auto* draft = m_selected->pages.editedCatalogue(kind)) {
      const auto slot = static_cast<std::size_t>(id);
      if (kind == "switches") {
        const auto& label = at(field(*draft, kind), slot);
        if (label.is_string() && !label.get_ref<const std::string&>().empty()) {
          return label.get<std::string>();
        }
      } else {
        const auto& row = at(*draft, slot);
        if (integer(row, "id") == id) {
          auto label = text(row, "name");
          if (!label.empty()) {
            return label;
          }
        }
      }

      return std::format("#{}", id);
    }

    const auto folder = m_selected->pages.file().parent_path();
    if (const auto* db = ::Database::instance(); db != nullptr && db->basePath == folder.parent_path()) {
      if (kind == "skills") {
        return db->skillNameOrId(id);
      }

      if (kind == "states") {
        return db->stateNameOrId(id);
      }

      if (kind == "switches") {
        return db->switchNameOrId(id);
      }

      if (kind == "animations") {
        return db->animationNameOrId(id);
      }

      if (kind == "items") {
        return db->itemNameOrId(id);
      }

      if (kind == "weapons") {
        return db->weaponNameOrId(id);
      }

      if (kind == "armors") {
        return db->armorNameOrId(id);
      }
    }

    // Standalone forms have no active game database. Share the picker's ID
    // semantics and resolve each catalogue once, including missing files.
    if (m_catalogueOwner.expired() || !m_generation.current()) {
      m_catalogueOwner = m_selected->pages.watchRecord(m_selected->path).document;
      m_generation = {};
      m_names.clear();
    }

    auto group = m_names.find(kind);
    if (group == m_names.end()) {
      group = m_names.emplace(kind, m_selected->pages.constantNames(kind)).first;
    }

    const auto entry = group->second.find(id);
    if (entry != group->second.end() && !entry->second.empty()) {
      return entry->second;
    }

    return std::format("#{}", id);
  }

  struct Graphics {
    int iconSize{IconSheet::STANDARD_SIZE};
    bool sideView{};
  };

  [[nodiscard]] const Graphics& graphics() const {
    return m_graphics;
  }

  void refreshGraphics() {
    const auto folder = m_selected->pages.file().parent_path();
    if (const auto* draft = m_selected->pages.editedCatalogue("switches")) {
      readGraphics(*draft, folder);
      return;
    }

    // Reuse the project defaults until a System draft becomes available.
    if (folder != m_folder) {
      m_folder = folder;
      m_defaults = {};
      if (const auto input = rpgm::databaseInput(rpgm::files::dataFile(folder, rpgm::files::SYSTEM))) {
        readGraphics(input->value(), folder);
        m_defaults = m_graphics;
      }
    }

    m_graphics = m_defaults;
  }

  void begin(Picker type, int slot = -1) {
    if (type == Picker::Icon || type == Picker::Battler) {
      refreshGraphics();
    }

    const auto& object = m_selected->value();
    m_pending = {.type = type, .binding = RecordBinding(*m_selected), .slot = slot, .original = target(object, type, slot), .graphics = m_graphics};
  }

  void cancel() {
    m_pending = {};
  }

  void changeCondition() {
    if (m_pending.type == Picker::State || m_pending.type == Picker::Switch) {
      cancel();
    }
  }

  bool acceptIcon(int index) {
    return consume(Picker::Icon) && index >= 0 && m_selected->set("iconIndex", index);
  }

  bool acceptImage(std::string name) {
    return consume(Picker::Battler) && m_selected->set("battlerName", std::move(name));
  }

  Picker acceptObject(int id) {
    const Picker type = m_pending.type;
    if (type == Picker::Icon || type == Picker::Battler || !consume(type)) {
      return Picker::None;
    }

    if (type == Picker::Animation) {
      return id >= -1 && commit("animationId", id) == Edit::Changed ? type : Picker::None;
    }

    if (id <= 0) {
      return Picker::None;
    }

    if (type == Picker::Trigger && (!automatic() || !m_selected->set("switchId", id))) {
      return Picker::None;
    }

    return type;
  }

private:
  struct Request {
    Picker type{};
    RecordBinding binding;
    int slot{-1};
    Json original;
    Graphics graphics;
  };

  void readGraphics(const Json& system, const std::filesystem::path& folder) {
    const auto* db = ::Database::instance();
    const bool mz = db != nullptr && db->basePath == folder.parent_path() ? db->isMZ() : system.contains("advanced") || system.contains("battleSystem");
    const int size = mz ? integer(system, "iconSize") : 0;
    m_graphics = {.iconSize = size > 0 ? size : IconSheet::STANDARD_SIZE, .sideView = flag(system, "optSideView")};
  }

  // Capture only the picker target so other fields can be edited independently.
  static Json target(const Json& object, Picker type, int slot) {
    switch (type) {
    case Picker::Icon:
      return field(object, "iconIndex");
    case Picker::Battler:
      return field(object, "battlerName");
    case Picker::Animation:
      return field(object, "animationId");
    case Picker::Trigger:
      return Json::array({field(object, "trigger"), field(object, "switchId")});
    case Picker::Drop:
      return at(field(object, "dropItems"), slot);
    case Picker::Skill:
    case Picker::State:
    case Picker::Switch:
      return slot < 0 ? Json(field(object, "actions").size()) : at(field(object, "actions"), slot);
    case Picker::None:
      return {};
    }

    return {};
  }

  bool consume(Picker type) {
    if (type == Picker::None || m_pending.type != type) {
      return false;
    }

    const auto request = std::exchange(m_pending, Request{});
    if (!request.binding.matches(*m_selected) || target(m_selected->value(), type, request.slot) != request.original) {
      return false;
    }

    if (type == Picker::Icon || type == Picker::Battler) {
      refreshGraphics();
      return type == Picker::Icon ? request.graphics.iconSize == m_graphics.iconSize : request.graphics.sideView == m_graphics.sideView;
    }

    return true;
  }

  Selection* m_selected;
  Request m_pending;
  std::filesystem::path m_folder;
  Graphics m_defaults;
  Graphics m_graphics;
  mutable rpgm::DatabaseGeneration m_generation;
  mutable std::weak_ptr<const void> m_catalogueOwner;
  mutable std::map<std::string, DatabasePages::Names, std::less<>> m_names;
};
} // namespace editor::record

#endif
