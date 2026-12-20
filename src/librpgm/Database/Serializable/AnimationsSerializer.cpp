#include "Database/Serializable/AnimationsSerializer.hpp"

void AnimationsSerializer::serialize(std::ofstream& os) const {
  nlohmann::ordered_json data;

  if (m_data.animations().empty()) {
    data.push_back(nullptr);
    os << data.dump(4, ' ', false, nlohmann::ordered_json::error_handler_t::replace);
    return;
  }

  for (const Animation& animation : m_data.animations()) {
    if (animation.m_isValid) {
      data.push_back(animation);
    } else {
      data.push_back(nullptr);
    }
  }

  os << data.dump(4, ' ', false, nlohmann::ordered_json::error_handler_t::replace);
}

void AnimationsSerializer::deserialize(std::ifstream& is) {
  auto data = readData(is, true);
  if (data.is_null())
    return;
  m_data.animations().clear();
  m_data.animations().reserve(data.size());
  m_data.disableSignals();

  int i = 0;
  for (const auto& [_, value] : data.items()) {
    Animation& animation = m_data.animations().emplace_back();
    animation.m_isValid = value != nullptr;
    if (animation.m_isValid) {
      value.get_to(animation);
    } else {
      animation.m_id = i;
    }
    ++i;
  }
  m_data.enableSignals();
}
