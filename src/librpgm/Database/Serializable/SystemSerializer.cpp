#include "Database/Serializable/SystemSerializer.hpp"

void SystemSerializer::serialize(std::ofstream& os) const {
  nlohmann::ordered_json data = m_data;
  if (m_data.m_encryptionKey && (m_data.m_hasEncryptedAudio || m_data.m_hasEncryptedImages)) {
    data["hasEncryptedImages"] = m_data.m_hasEncryptedImages ? *m_data.m_hasEncryptedImages : false;
    data["hasEncryptedAudio"] = m_data.m_hasEncryptedAudio ? *m_data.m_hasEncryptedAudio : false;
    data["encryptionKey"] = *m_data.m_encryptionKey;
  }
  os << data.dump(4, ' ', false, nlohmann::ordered_json::error_handler_t::replace);
}

void SystemSerializer::deserialize(std::ifstream& is) {
  auto data = readData(is, false);
  if (data.is_null())
    return;
  m_data = data.get<System>();
  if (data.contains("hasEncryptedImages") && data["hasEncryptedImages"].is_boolean())
    data["hasEncryptedImages"].get_to(m_data.m_hasEncryptedImages);
  if (data.contains("hasEncryptedAudio") && data["hasEncryptedAudio"].is_boolean())
    data["hasEncryptedAudio"].get_to(m_data.m_hasEncryptedAudio);
  if (data.contains("encryptionKey") && data["encryptionKey"].is_string())
    data["encryptionKey"].get_to(m_data.m_encryptionKey);
}
