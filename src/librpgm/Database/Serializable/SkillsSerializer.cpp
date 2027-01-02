#include "Database/Serializable/SkillsSerializer.hpp"
#include "Database/JsonFormat.hpp"

#include <iostream>

void SkillsSerializer::serialize(std::ofstream& os) const {
  nlohmann::ordered_json data;
  if (m_data.skills().empty()) {
    data.push_back(nullptr);
    os << data.dump(rpgm::jsonIndent(filepath()), ' ', false, nlohmann::ordered_json::error_handler_t::replace);
    return;
  }

  for (const Skill& skill : m_data.skills()) {
    if (skill.isValid()) {
      data.push_back(skill);
    } else {
      data.push_back(nullptr);
    }
  }

  os << data.dump(rpgm::jsonIndent(filepath()), ' ', false, nlohmann::ordered_json::error_handler_t::replace);
}

void SkillsSerializer::deserialize(std::ifstream& is) {
  auto data = readData(is, true);
  if (data.is_null()) {
    return;
  }

  m_data.skills().clear();
  m_data.skills().reserve(data.size());

  int i = 0;
  for (const auto& [_, value] : data.items()) {
    Skill& skill = m_data.skills().emplace_back();
    skill.m_isValid = value != nullptr;
    if (skill.isValid()) {
      value.get_to(skill);
    } else {
      skill.m_id = i;
    }

    ++i;
  }
}
