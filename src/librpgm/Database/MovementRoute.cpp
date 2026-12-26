#include "Database/MovementRoute.hpp"
#include "Database/CommandParser.hpp"
#include "Database/EventCode.hpp"
#include "Database/IModifiable.hpp"
#include "Database/TrackedVector.hpp"
#include "Utils/SignalSlot.hpp"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <nlohmann/json.hpp>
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
  CommandParser::serialize(json["list"], route.m_list, true);
  json["repeat"] = route.m_repeat;
  json["skippable"] = route.m_skippable;
  json["wait"] = route.m_wait;
}

void from_json(const nlohmann::ordered_json& json, MovementRoute& route) {
  CommandParser parser;
  route.m_list = parser.parse(json["list"]);
  route.m_repeat = json.value("repeat", route.m_repeat);
  route.m_skippable = json.value("skippable", route.m_skippable);
  route.m_wait = json.value("wait", route.m_wait);
}