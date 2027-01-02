#include "Database/Serializable/ItemsSerializer.hpp"
#include "Database/JsonFormat.hpp"

void ItemsSerializer::serialize(std::ofstream& os) const {
  nlohmann::ordered_json data;

  if (m_data.items().empty()) {
    data.push_back(nullptr);
    os << data.dump(rpgm::jsonIndent(filepath()), ' ', false, nlohmann::ordered_json::error_handler_t::replace);
    return;
  }

  for (const Item& item : m_data.items()) {
    if (item.isValid()) {
      data.push_back(item);
    } else {
      data.push_back(nullptr);
    }
  }

  os << data.dump(rpgm::jsonIndent(filepath()), ' ', false, nlohmann::ordered_json::error_handler_t::replace);
}

void ItemsSerializer::deserialize(std::ifstream& is) {
  auto data = readData(is, true);
  if (data.is_null()) {
    return;
  }

  m_data.items().clear();
  m_data.items().reserve(data.size());
  m_data.disableSignals();

  int i = 0;
  for (const auto& [_, value] : data.items()) {
    Item& item = m_data.items().emplace_back();
    item.m_isValid = value != nullptr;
    if (item.isValid()) {
      value.get_to(item);
    } else {
      item.m_id = i;
    }

    ++i;
  }

  m_data.enableSignals();
}
