#include "Database/MovementDraft.hpp"
#include "Database/MovementSequence.hpp"
#include <algorithm>
#include <cstddef>
#include <optional>
#include <string_view>
#include <utility>

namespace rpgm {
bool MovementDraft::load(const Json& route, bool autonomous) {
  // Older imports can store an empty route as null. ensureEnd supplies its stop row.
  const auto list = route.find("list");
  if (!route.is_object() || (list != route.end() && !list->is_null() && !list->is_array())) {
    return false;
  }

  m_route = route;
  if (!m_route.contains("list")) {
    m_route.emplace("list", Json::array());
  }

  MovementSequence(m_route.at("list")).ensureEnd();
  m_sources.clear();
  if (!autonomous) {
    const auto count = steps().size();
    m_sources.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
      m_sources.emplace_back(index);
    }
  }

  for (const auto* key : optionNames()) {
    if (!m_route.contains(key) && !(autonomous && std::string_view(key) == "wait")) {
      m_route.emplace(key, std::string_view(key) == "repeat");
    }
  }

  ++m_revision;
  return true;
}

void MovementDraft::restore(const MovementDraft& snapshot) {
  m_route = snapshot.m_route;
  m_sources = snapshot.m_sources;
  ++m_revision;
}

bool MovementDraft::option(std::size_t index) const {
  if (index >= optionNames().size()) {
    return false;
  }

  const auto* key = optionNames().at(index);
  const auto value = m_route.find(key);
  return value != m_route.end() && value->is_boolean() ? value->get<bool>() : std::string_view(key) == "repeat";
}

bool MovementDraft::setOption(std::size_t index, bool enabled) {
  if (index >= optionNames().size()) {
    return false;
  }

  const auto value = m_route.find(optionNames().at(index));
  if (value == m_route.end() || *value == enabled) {
    return false;
  }

  *value = enabled;
  ++m_revision;
  return true;
}

bool MovementDraft::setParameter(int row, std::size_t index, const Json& value) {
  if (row < 0 || !m_route.contains("list") || std::cmp_greater_equal(row, steps().size())) {
    return false;
  }

  auto& command = m_route.at("list").at(row);
  const auto args = command.find("parameters");
  if (args == command.end() || !args->is_array() || index >= args->size() || args->at(index) == value) {
    return false;
  }

  args->at(index) = value;
  ++m_revision;
  return true;
}

bool MovementDraft::insert(int row, const Json& steps, int maxSwitch) {
  if (!m_route.contains("list") || !MovementSequence(m_route.at("list")).insert(row, steps, maxSwitch)) {
    return false;
  }

  if (!m_sources.empty()) {
    m_sources.insert(m_sources.begin() + row, steps.size(), std::nullopt);
  }

  ++m_revision;
  return true;
}

bool MovementDraft::erase(int first, int past) {
  if (!m_route.contains("list") || !MovementSequence(m_route.at("list")).erase(first, past)) {
    return false;
  }

  if (!m_sources.empty()) {
    m_sources.erase(m_sources.begin() + first, m_sources.begin() + past);
  }

  ++m_revision;
  return true;
}

bool MovementDraft::move(int first, int past, int offset) {
  if (!m_route.contains("list") || !MovementSequence(m_route.at("list")).move(first, past, offset)) {
    return false;
  }

  if (!m_sources.empty()) {
    if (offset < 0) {
      std::rotate(m_sources.begin() + first - 1, m_sources.begin() + first, m_sources.begin() + past);
    } else {
      std::rotate(m_sources.begin() + first, m_sources.begin() + past, m_sources.begin() + past + 1);
    }
  }

  ++m_revision;
  return true;
}

MovementDraft::Json MovementDraft::copy(int first, int past) {
  return m_route.contains("list") ? MovementSequence(m_route.at("list")).copy(first, past) : Json::array();
}
} // namespace rpgm
