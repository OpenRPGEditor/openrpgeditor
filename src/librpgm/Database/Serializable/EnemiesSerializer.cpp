#include "Database/Serializable/EnemiesSerializer.hpp"
#include "Database/JsonFormat.hpp"

void EnemiesSerializer::serialize(std::ofstream& os) const {
  nlohmann::ordered_json data;

  if (m_data.enemies().empty()) {
    data.push_back(nullptr);
    os << data.dump(rpgm::jsonIndent(filepath()), ' ', false, nlohmann::ordered_json::error_handler_t::replace);
    return;
  }

  for (const Enemy& enemy : m_data.enemies()) {
    if (enemy.isValid()) {
      data.push_back(enemy);
    } else {
      data.push_back(nullptr);
    }
  }

  os << data.dump(rpgm::jsonIndent(filepath()), ' ', false, nlohmann::ordered_json::error_handler_t::replace);
}

void EnemiesSerializer::deserialize(std::ifstream& is) {
  auto data = readData(is, true);
  if (data.is_null()) {
    return;
  }

  m_data.enemies().clear();
  m_data.enemies().reserve(data.size());
  m_data.disableSignals();

  int i = 0;
  for (const auto& [_, value] : data.items()) {
    Enemy& enemy = m_data.enemies().emplace_back();
    enemy.m_isValid = value != nullptr;
    if (enemy.isValid()) {
      value.get_to(enemy);
    } else {
      enemy.m_id = i;
    }

    ++i;
  }

  m_data.enableSignals();
}
