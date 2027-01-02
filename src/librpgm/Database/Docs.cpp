#include "Database/Docs.hpp"
#include "Database/JsonFormat.hpp"

#include "Database/IModifiable.hpp"
#include "Database/ProjectExtensions.hpp"
#include "Utils/AtomicFile.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

void to_json(nlohmann::ordered_json& j, const Docs& doc) {
  j = {
      {"docs", doc.docs},
  };
}

void from_json(const nlohmann::ordered_json& j, Docs& doc) {
  doc.docs = j.value("docs", doc.docs);
}

Docs Docs::load(const std::filesystem::path& path) {
  std::ifstream file(path);
  if (!file) {
    return {};
  }

  const auto data = nlohmann::ordered_json::parse(file, nullptr, false);
  const auto topics = data.find("docs");
  if (topics == data.end() || !topics->is_array() || !std::ranges::all_of(*topics, rpgm::validTopic)) {
    return {};
  }

  return data.get<Docs>();
}

bool Docs::serialize(const std::filesystem::path& path) {
  const nlohmann::ordered_json data = *this;
  if (!std::ranges::all_of(data.at("docs"), rpgm::validTopic)) {
    return false;
  }

  if (!rpgm::writeFileAtomic(path, data.dump(rpgm::jsonIndent(path), ' ', false, nlohmann::ordered_json::error_handler_t::replace))) {
    return false;
  }

  markSaved();
  return true;
}

void Docs::forEachChild(const std::function<void(IModifiable&)>& visit) {
  visitChildren(visit, docs);
}
