#include "Database/Serializable/StatesSerializer.hpp"
#include "Database/JsonFormat.hpp"

void StatesSerializer::serialize(std::ofstream& os) const {
  nlohmann::ordered_json data;
  if (m_data.states().empty()) {
    data.push_back(nullptr);
    os << data.dump(rpgm::jsonIndent(filepath()), ' ', false, nlohmann::ordered_json::error_handler_t::replace);
    return;
  }

  for (const State& state : m_data.states()) {
    if (state.isValid()) {
      data.push_back(state);
    } else {
      data.push_back(nullptr);
    }
  }

  os << data.dump(rpgm::jsonIndent(filepath()), ' ', false, nlohmann::ordered_json::error_handler_t::replace);
}

void StatesSerializer::deserialize(std::ifstream& is) {
  auto data = readData(is, true);
  if (data.is_null()) {
    return;
  }

  m_data.states().clear();
  m_data.states().reserve(data.size());
  m_data.disableSignals();

  int i = 0;
  for (const auto& [_, value] : data.items()) {
    State& state = m_data.states().emplace_back();
    state.m_isValid = value != nullptr;
    state.disableSignals();
    if (state.isValid()) {
      value.get_to(state);
    } else {
      state.m_id = i;
    }

    ++i;
    state.enableSignals();
  }

  m_data.enableSignals();
}
