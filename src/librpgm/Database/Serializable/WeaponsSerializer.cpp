#include "Database/Serializable/WeaponsSerializer.hpp"
#include "Database/JsonFormat.hpp"

void WeaponsSerializer::serialize(std::ofstream& os) const {
  nlohmann::ordered_json data;

  if (m_data.weapons().empty()) {
    data.push_back(nullptr);
    os << data.dump(rpgm::jsonIndent(filepath()), ' ', false, nlohmann::ordered_json::error_handler_t::replace);
    return;
  }

  for (const Weapon& weapon : m_data.weapons()) {
    if (weapon.isValid()) {
      data.push_back(weapon);
    } else {
      data.push_back(nullptr);
    }
  }

  os << data.dump(rpgm::jsonIndent(filepath()), ' ', false, nlohmann::ordered_json::error_handler_t::replace);
}

void WeaponsSerializer::deserialize(std::ifstream& is) {
  auto data = readData(is, true);
  if (data.is_null()) {
    return;
  }

  m_data.weapons().clear();
  m_data.weapons().reserve(data.size());

  int i = 0;
  for (const auto& [_, value] : data.items()) {
    Weapon& weapon = m_data.weapons().emplace_back();
    weapon.m_isValid = value != nullptr;
    if (weapon.isValid()) {
      value.get_to(weapon);
    } else {
      weapon.m_id = i;
    }

    ++i;
  }
}
