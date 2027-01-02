#include "Database/Serializable/TroopsSerializer.hpp"
#include "Database/JsonFormat.hpp"

void TroopsSerializer::serialize(std::ofstream& os) const {
  nlohmann::ordered_json data;

  if (m_data.troops().empty()) {
    data.push_back(nullptr);
    os << data.dump(rpgm::jsonIndent(filepath()), ' ', false, nlohmann::ordered_json::error_handler_t::replace);
    return;
  }

  for (const Troop& troop : m_data.troops()) {
    if (troop.isValid()) {
      data.push_back(troop);
    } else {
      data.push_back(nullptr);
    }
  }

  os << data.dump(rpgm::jsonIndent(filepath()), ' ', false, nlohmann::ordered_json::error_handler_t::replace);
}

void TroopsSerializer::deserialize(std::ifstream& is) {
  auto data = readData(is, true);
  if (data.is_null()) {
    return;
  }

  m_data.troops().clear();
  m_data.troops().reserve(data.size());

  int i = 0;
  for (const auto& [_, value] : data.items()) {
    Troop& troop = m_data.troops().emplace_back();
    troop.m_isValid = value != nullptr;
    if (troop.m_isValid) {
      value.get_to(troop);
    } else {
      troop.m_id = i;
    }

    ++i;
  }
}
