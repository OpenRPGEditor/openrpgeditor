#include "Database/Serializable/MapSerializer.hpp"
#include "Database/JsonFormat.hpp"

#include <iostream>

void MapSerializer::serialize(std::ofstream& os) const {
  if (os.is_open()) {
    const nlohmann::ordered_json data = m_data;
    os << data.dump(rpgm::jsonIndent(filepath()), ' ', false, nlohmann::ordered_json::error_handler_t::replace);
  }
}

void MapSerializer::deserialize(std::ifstream& is) {
  if (is.is_open()) {
    auto data = readData(is, false);
    if (data.is_null()) {
      return;
    }

    data.get_to(m_data);
    m_data.m_isValid = true;
  }
}
