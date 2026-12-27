#ifndef ORE_RECORD_CONTROLLER_HPP
#define ORE_RECORD_CONTROLLER_HPP

#include "Database/Globals.hpp"
#include "Database/StateRemoval.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include <cstdint>
#include <filesystem>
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

  void setEffects(Json entries) const {
    static_cast<void>(m_selected->set(m_selected->category == std::to_underlying(Category::Skill) ? "effects" : "traits", std::move(entries)));
  }

  [[nodiscard]] bool automatic() const {
    const auto trigger = static_cast<CommonEventTriggerType>(integer(m_selected->value(), "trigger"));
    return trigger == CommonEventTriggerType::Autorun || trigger == CommonEventTriggerType::Parallel;
  }

  void begin(Picker type, int slot = -1) {
    const auto& object = m_selected->value();
    m_pending = {.type = type, .file = m_selected->pages.file(), .path = m_selected->path, .slot = slot, .id = integer(object, "id"), .original = target(object, type, slot)};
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
    std::filesystem::path file;
    std::string path;
    int slot{-1};
    int id{};
    Json original;
  };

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
    const auto& object = m_selected->value();
    return object.is_object() && m_selected->path == request.path && m_selected->pages.file() == request.file && integer(object, "id") == request.id &&
           target(object, type, request.slot) == request.original;
  }

  Selection* m_selected;
  Request m_pending;
};
} // namespace editor::record

#endif
