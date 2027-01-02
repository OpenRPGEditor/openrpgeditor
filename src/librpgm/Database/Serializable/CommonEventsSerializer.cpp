#include "Database/Serializable/CommonEventsSerializer.hpp"
#include "Database/JsonFormat.hpp"

void CommonEventsSerializer::serialize(std::ofstream& os) const {
  nlohmann::ordered_json data;

  if (m_data.events().empty()) {
    data.push_back(nullptr);
    os << data.dump(rpgm::jsonIndent(filepath()), ' ', false, nlohmann::ordered_json::error_handler_t::replace);
    return;
  }

  for (const auto& event : m_data.events()) {
    data.push_back(event);
  }

  os << data.dump(rpgm::jsonIndent(filepath()), ' ', false, nlohmann::ordered_json::error_handler_t::replace);
}

void CommonEventsSerializer::deserialize(std::ifstream& is) {
  auto data = readData(is, true);
  if (data.is_null()) {
    return;
  }

  m_data.events().clear();
  m_data.events().reserve(data.size());
  m_data.disableSignals();

  for (const auto& [_, value] : data.items()) {
    value.get_to(m_data.events().emplace_back());
  }

  m_data.enableSignals();
}
