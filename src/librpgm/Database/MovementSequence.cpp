#include "Database/MovementSequence.hpp"

#include "Database/EventCode.hpp"
#include "Database/Globals.hpp" // IWYU pragma: keep
#include "Database/JsonInteger.hpp"
#include "Database/MovementParameters.hpp"

#include <algorithm>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <span>
#include <utility>

namespace rpgm {
bool MovementSequence::hasEnd() const {
  if (!m_list->is_array() || m_list->empty()) {
    return false;
  }

  const auto& last = m_list->back();
  const auto code = last.find("code");
  return code != last.end() && fitsInt(*code) && code->get<int>() == magic_enum::enum_integer(EventCode::Event_Dummy);
}

void MovementSequence::ensureEnd() {
  if ((m_list->is_null() || m_list->is_array()) && !hasEnd()) {
    m_list->push_back({{"code", magic_enum::enum_integer(EventCode::Event_Dummy)}, {"parameters", Json::array()}});
  }
}

bool MovementSequence::contains(int first, int past) const {
  return first >= 0 && past > first && std::cmp_less(past, m_list->size()) && hasEnd();
}

MovementSequence::Json MovementSequence::path(std::span<const int> moves) {
  auto steps = Json::array();
  for (int code : moves) {
    steps.push_back({{"code", code}, {"parameters", Json::array()}});
  }

  return steps;
}

bool MovementSequence::canInsert(const Json& steps, int maxSwitch) {
  if (!steps.is_array() || steps.empty()) {
    return false;
  }

  return std::ranges::all_of(steps, [maxSwitch](const Json& step) {
    const auto id = step.find("code");
    if (id == step.end() || !fitsInt(*id)) {
      return false;
    }

    const auto code = magic_enum::enum_cast<EventCode>(id->get<int>());
    if (!code || *code < EventCode::Move_Down || *code > EventCode::Script_del_Movement) {
      return false;
    }

    const auto spec = MovementParameters::forCode(*code);
    const auto args = step.find("parameters");
    return args == step.end() ? spec.fields.empty() : spec.editable(*args, maxSwitch);
  });
}

bool MovementSequence::insert(int before, const Json& steps, int maxSwitch) {
  if (!hasEnd() || before < 0 || std::cmp_greater_equal(before, m_list->size()) || !canInsert(steps, maxSwitch)) {
    return false;
  }

  if (std::cmp_greater(m_list->size(), std::numeric_limits<int>::max()) || std::cmp_greater(steps.size(), std::numeric_limits<int>::max() - static_cast<int>(m_list->size()))) {
    return false;
  }

  m_list->insert(m_list->begin() + before, steps.begin(), steps.end());
  return true;
}

MovementSequence::Json MovementSequence::copy(int first, int past) const {
  return contains(first, past) ? Json(m_list->begin() + first, m_list->begin() + past) : Json::array();
}

bool MovementSequence::erase(int first, int past) {
  if (!contains(first, past)) {
    return false;
  }

  m_list->erase(m_list->begin() + first, m_list->begin() + past);
  return true;
}

bool MovementSequence::move(int first, int past, int offset) {
  if (!contains(first, past)) {
    return false;
  }

  auto& list = m_list->get_ref<Json::array_t&>();
  if (offset == -1 && first > 0) {
    std::rotate(list.begin() + first - 1, list.begin() + first, list.begin() + past);
  } else if (offset == 1 && std::cmp_less(past, list.size() - 1)) {
    std::rotate(list.begin() + first, list.begin() + past, list.begin() + past + 1);
  } else {
    return false;
  }

  return true;
}
} // namespace rpgm
