#include "Database/Serializable/MapInfosSerializer.hpp"
#include "Database/JsonFormat.hpp"
#include "Database/Serializable/MapSerializer.hpp"

void MapInfosSerializer::serialize(std::ofstream& outFile) const {
  nlohmann::ordered_json data;

  for (const auto& mapInfo : m_data.mapInfos()) {
    if (mapInfo && mapInfo->id() == 0) {
      data.push_back(nullptr);
      continue;
    }

    data.push_back(mapInfo);
  }

  outFile << data.dump(rpgm::jsonIndent(filepath()), ' ', false, nlohmann::ordered_json::error_handler_t::replace);
}

void MapInfosSerializer::deserialize(std::ifstream& inFile) {
  auto data = readData(inFile, true);
  if (data.is_null()) {
    return;
  }

  m_data.mapInfos().clear();
  m_data.mapInfos().reserve(data.size());

  for (const auto& [_, value] : data.items()) {
    auto& mapinfo = m_data.mapInfos().emplace_back();
    value.get_to(mapinfo);
  }

  if (m_data.mapInfos().empty()) {
    inFile.setstate(std::ios::failbit);
    return;
  }

  m_data.mapInfos()[0].emplace();
  m_data.mapInfos().shrink_to_fit();
  m_data.buildTree();
}
