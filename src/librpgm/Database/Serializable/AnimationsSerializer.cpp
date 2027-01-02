#include "Database/Serializable/AnimationsSerializer.hpp"
#include "Database/JsonFormat.hpp"

void AnimationsSerializer::serialize(std::ofstream& os) const {
  nlohmann::ordered_json data;

  if (m_data.animations().empty()) {
    data.push_back(nullptr);
    os << data.dump(rpgm::jsonIndent(filepath()), ' ', false, nlohmann::ordered_json::error_handler_t::replace);
    return;
  }

  for (const Animation& animation : m_data.animations()) {
    if (animation.m_isValid) {
      data.push_back(animation);
    } else {
      data.push_back(nullptr);
    }
  }

  os << data.dump(rpgm::jsonIndent(filepath()), ' ', false, nlohmann::ordered_json::error_handler_t::replace);
}

void AnimationsSerializer::deserialize(std::ifstream& is) {
  auto data = readData(is, true);
  if (data.is_null()) {
    return;
  }

  Animations candidate;
  auto& rows = candidate.animations();
  rows.clear();
  rows.reserve(data.size());
  for (const auto& value : data) {
    auto& row = rows.emplace_back();
    if (value.is_null()) {
      row.m_id = static_cast<int>(rows.size() - 1);
    } else if (!row.read(value)) {
      is.setstate(std::ios::failbit);
      return;
    }
  }

  m_data = std::move(candidate);
}
