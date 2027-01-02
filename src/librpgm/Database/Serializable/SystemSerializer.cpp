#include "Database/Serializable/SystemSerializer.hpp"
#include "Database/JsonFormat.hpp"

void SystemSerializer::serialize(std::ofstream& os) const {
  nlohmann::ordered_json data = m_data;
  os << data.dump(rpgm::jsonIndent(filepath()), ' ', false, nlohmann::ordered_json::error_handler_t::replace);
}

void SystemSerializer::deserialize(std::ifstream& is) {
  auto data = readData(is, false);
  if (data.is_null()) {
    return;
  }

  m_data = data.get<System>();
}
