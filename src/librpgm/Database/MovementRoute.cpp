#include "Database/MovementRoute.hpp"
#include "Database/CommandParser.hpp"
#include "Database/EventCode.hpp"
#include "Database/Globals.hpp"
#include "Database/IModifiable.hpp"
#include "Database/JsonInteger.hpp"
#include "Database/MovementParameters.hpp"
#include "Database/TrackedVector.hpp"
#include "Utils/SignalSlot.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <memory>
#include <nlohmann/json.hpp>
#include <string_view>
#include <utility>

TrackedVector<std::shared_ptr<IEventCommand>>& MovementRoute::list() {
  return m_list;
}

const TrackedVector<std::shared_ptr<IEventCommand>>& MovementRoute::list() const {
  return m_list;
}

void MovementRoute::setList(const TrackedVector<std::shared_ptr<IEventCommand>>& list) {
  if (m_list == list) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(list);
  m_list = list;
  if (!signalsDisabled()) {
    emit_signal(listModified(), this, list);
  }

  setModified();
}

bool MovementRoute::repeat() const {
  return m_repeat;
}

void MovementRoute::setRepeat(bool repeat) {
  if (repeat == m_repeat) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(repeat);
  m_repeat = repeat;
  if (!signalsDisabled()) {
    emit_signal(repeatModified(), this, repeat);
  }

  setModified();
}

bool MovementRoute::skippable() const {
  return m_skippable;
}

void MovementRoute::setSkippable(bool skippable) {
  if (skippable == m_skippable) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(skippable);
  m_skippable = skippable;
  if (!signalsDisabled()) {
    emit_signal(skippableModified(), this, skippable);
  }

  setModified();
}

bool MovementRoute::wait() const {
  return m_wait;
}

void MovementRoute::setWait(bool wait) {
  if (wait == m_wait) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(wait);
  m_wait = wait;
  if (!signalsDisabled()) {
    emit_signal(waitModified(), this, wait);
  }

  setModified();
}

int MovementRoute::addCommand(const std::shared_ptr<IEventCommand>& command, int position) {
  // A complete route ends with a stop row. An unfinished route may have none.
  auto limit = m_list.size();
  if (!m_list.empty() && m_list.back() != nullptr && m_list.back()->code() == EventCode::Event_Dummy) {
    --limit;
  }

  position = std::clamp(position, 0, std::numeric_limits<int>::max() - 1);
  if (std::cmp_greater(position, limit)) {
    position = static_cast<int>(limit);
  }

  MODIFIABLE_SET_OLD_VALUE(list);
  m_list.insert(m_list.begin() + position, command);
  if (!signalsDisabled()) {
    emit_signal(listModified(), this, m_list);
  }

  setModified();
  return position + 1;
}

void MovementRoute::forEachChild(const std::function<void(IModifiable&)>& visit) {
  visitChildren(visit, m_list);
}

void MovementRoute::acceptValues() {
  MODIFIABLE_ACCEPT_VALUE(list);
  MODIFIABLE_ACCEPT_VALUE(repeat);
  MODIFIABLE_ACCEPT_VALUE(skippable);
  MODIFIABLE_ACCEPT_VALUE(wait);
}

void MovementRoute::restoreValues() {
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(list);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(repeat);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(skippable);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(wait);
}

bool MovementRoute::hasUntrackedChanges() const {
  return m_list.is_dirty();
}

void MovementRoute::clearUntrackedChanges(const std::uint64_t savedAt) {
  m_list.clear_dirty(savedAt);
}

rpgmutils::signal<void(MovementRoute*, const TrackedVector<std::shared_ptr<IEventCommand>>&)>& MovementRoute::listModified() {
  if (!m_listModified) {
    m_listModified.emplace();
  }

  return *m_listModified;
}

rpgmutils::signal<void(MovementRoute*, bool)>& MovementRoute::repeatModified() {
  if (!m_repeatModified) {
    m_repeatModified.emplace();
  }

  return *m_repeatModified;
}

rpgmutils::signal<void(MovementRoute*, bool)>& MovementRoute::skippableModified() {
  if (!m_skippableModified) {
    m_skippableModified.emplace();
  }

  return *m_skippableModified;
}

rpgmutils::signal<void(MovementRoute*, bool)>& MovementRoute::waitModified() {
  if (!m_waitModified) {
    m_waitModified.emplace();
  }

  return *m_waitModified;
}

void to_json(nlohmann::ordered_json& json, const MovementRoute& route) {
  json = route.m_extensions;
  auto& list = *json.emplace("list", nullptr).first;
  list = nlohmann::ordered_json::array();
  CommandParser::serialize(list, route.m_list, true);
  json["repeat"] = route.m_repeat;
  json["skippable"] = route.m_skippable;
  json["wait"] = route.m_wait;
}

void from_json(const nlohmann::ordered_json& json, MovementRoute& route) {
  const auto isCoreField = [](std::string_view key) {
    return key == "list" || key == "repeat" || key == "skippable" || key == "wait";
  };

  route.m_extensions = nullptr;
  if (!json.is_object()) {
    route.m_list = {};
    route.m_repeat = false;
    route.m_skippable = false;
    route.m_wait = false;
    return;
  }

  if (std::ranges::any_of(json.items(), [&](const auto& field) {
        return !isCoreField(field.key());
      })) {
    // Reserve the original field positions without retaining a second copy of the commands.
    for (const auto& [key, value] : json.items()) {
      route.m_extensions.emplace(key, isCoreField(key) ? nlohmann::ordered_json(nullptr) : nlohmann::ordered_json(value));
    }
  }

  const auto list = json.find("list");
  if (list != json.end() && list->is_array()) {
    CommandParser parser;
    route.m_list = parser.parse(*list);
  } else {
    route.m_list = {};
  }

  route.m_repeat = json.value("repeat", false);
  route.m_skippable = json.value("skippable", false);
  route.m_wait = json.value("wait", false);
}

namespace rpgm {
MovementParameters MovementParameters::forCode(EventCode code) {
  using magic_enum::enum_integer;
  static constexpr std::array jump{Field{.kind = Kind::Integer, .minimum = -1000, .maximum = 1000}, Field{.kind = Kind::Integer, .minimum = -1000, .maximum = 1000}};
  static constexpr std::array wait{Field{.kind = Kind::Integer, .minimum = 1, .maximum = 9999, .initial = 60}};
  static constexpr std::array switchId{Field{.kind = Kind::SwitchId, .minimum = 1, .initial = 1}};
  static constexpr std::array speed{
      Field{.kind = Kind::Integer, .minimum = enum_integer(MovementSpeed::x8_Slower), .maximum = enum_integer(MovementSpeed::x4_Faster), .initial = enum_integer(MovementSpeed::Normal)},
  };
  static constexpr std::array frequency{
      Field{.kind = Kind::Integer, .minimum = enum_integer(MovementFrequency::Lowest), .maximum = enum_integer(MovementFrequency::Highest), .initial = enum_integer(MovementFrequency::Normal)},
  };
  static constexpr std::array image{Field{.kind = Kind::Text}, Field{.kind = Kind::Integer, .minimum = 0, .maximum = 7}};
  static constexpr std::array opacity{Field{.kind = Kind::Integer, .minimum = 0, .maximum = 255, .initial = 255}};
  static constexpr std::array blend{Field{.kind = Kind::Integer, .minimum = enum_integer(Blend::Normal), .maximum = enum_integer(Blend::Screen), .initial = enum_integer(Blend::Normal)}};
  static constexpr std::array sound{Field{.kind = Kind::Sound}};
  static constexpr std::array script{Field{.kind = Kind::Text}};

  switch (code) {
  case EventCode::Jump:
    return {jump};
  case EventCode::Wait_del_Movement:
    return {wait};
  case EventCode::Switch_ON:
  case EventCode::Switch_OFF:
    return {switchId};
  case EventCode::Speed:
    return {speed};
  case EventCode::Frequency:
    return {frequency};
  case EventCode::Change_Image:
    return {image};
  case EventCode::Change_Opacity:
    return {opacity};
  case EventCode::Change_Blend_Mode:
    return {blend};
  case EventCode::Play_SE_del_Movement:
    return {sound};
  case EventCode::Script_del_Movement:
    return {script};
  default:
    return {};
  }
}

nlohmann::ordered_json MovementParameters::defaults() const {
  auto parameters = nlohmann::ordered_json::array();
  for (const auto& field : fields) {
    switch (field.kind) {
    case Kind::Text:
      parameters.emplace_back("");
      break;
    case Kind::Sound:
      parameters.push_back({{"name", ""}, {"volume", 90}, {"pitch", 100}, {"pan", 0}});
      break;
    case Kind::Integer:
    case Kind::SwitchId:
      parameters.emplace_back(field.initial);
      break;
    }
  }

  return parameters;
}

bool MovementParameters::editable(const nlohmann::ordered_json& parameters, int maxSwitch) const {
  if (!parameters.is_array() || parameters.size() < fields.size()) {
    return false;
  }

  std::size_t index = 0;
  for (const auto& field : fields) {
    const auto& value = parameters.at(index++);
    switch (field.kind) {
    case Kind::Integer:
    case Kind::SwitchId:
      if (!fitsInt(value) || value.get<int>() < field.minimum || value.get<int>() > field.upperBound(maxSwitch)) {
        return false;
      }

      break;
    case Kind::Text:
      if (!value.is_string()) {
        return false;
      }

      break;
    case Kind::Sound:
      if (!value.contains("name") || !value.at("name").is_string()) {
        return false;
      }

      for (const auto* key : {"volume", "pitch", "pan"}) {
        if (!value.contains(key) || !value.at(key).is_number()) {
          return false;
        }
      }

      break;
    }
  }

  return true;
}
} // namespace rpgm
