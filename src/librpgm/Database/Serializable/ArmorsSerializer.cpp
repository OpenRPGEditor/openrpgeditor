#include "Database/Serializable/ArmorsSerializer.hpp"
#include "Database/JsonFormat.hpp"

void ArmorsSerializer::serialize(std::ofstream& os) const {
  nlohmann::ordered_json data;

  if (m_data.armors().empty()) {
    data.push_back(nullptr);
    os << data.dump(rpgm::jsonIndent(filepath()), ' ', false, nlohmann::ordered_json::error_handler_t::replace);
    return;
  }

  for (const Armor& armor : m_data.armors()) {
    if (armor.isValid()) {
      data.push_back(armor);
    } else {
      data.push_back(nullptr);
    }
  }

  os << data.dump(rpgm::jsonIndent(filepath()), ' ', false, nlohmann::ordered_json::error_handler_t::replace);
}

void ArmorsSerializer::deserialize(std::ifstream& is) {
  auto data = readData(is, true);
  if (data.is_null()) {
    return;
  }

  m_data.armors().clear();
  m_data.armors().reserve(data.size());
  m_data.disableSignals();

  int i = 0;
  for (const auto& [_, value] : data.items()) {
    Armor& armor = m_data.armors().emplace_back();
    armor.m_isValid = value != nullptr;
    if (armor.isValid()) {
      value.get_to(armor);
    } else {
      armor.m_id = i;
    }

    ++i;
  }

  m_data.enableSignals();
}
