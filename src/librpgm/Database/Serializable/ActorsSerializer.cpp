#include "Database/Serializable/ActorsSerializer.hpp"
#include "Database/JsonFormat.hpp"

void ActorsSerializer::serialize(std::ofstream& os) const {
  nlohmann::ordered_json data;

  if (m_data.actorList().empty()) {
    data.push_back(nullptr);
    os << data.dump(rpgm::jsonIndent(filepath()), ' ', false, nlohmann::ordered_json::error_handler_t::replace);
    return;
  }

  for (const Actor& actor : m_data.actorList()) {
    if (actor.isValid()) {
      data.push_back(actor);
    } else {
      data.push_back(nullptr);
    }
  }

  os << data.dump(rpgm::jsonIndent(filepath()), ' ', false, nlohmann::ordered_json::error_handler_t::replace);
}

void ActorsSerializer::deserialize(std::ifstream& is) {
  auto data = readData(is, true);
  if (data.is_null()) {
    return;
  }

  m_data.disableSignals();
  m_data.actorList().clear();
  m_data.actorList().reserve(data.size());

  int i = 0;
  for (const auto& [_, value] : data.items()) {
    Actor& actor = m_data.actorList().emplace_back();
    actor.disableSignals();
    actor.setValid(value != nullptr);
    if (actor.isValid()) {
      value.get_to(actor);
    } else {
      actor.setId(i);
    }

    actor.enableSignals();
    ++i;
  }

  m_data.enableSignals();
}
