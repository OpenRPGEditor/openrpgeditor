#include "Database/Docs.hpp"

#include "Database/Database.hpp"

#include <algorithm>
#include <format>
#include <fstream>

void to_json(nlohmann::ordered_json& j, const Docs& doc) {
  j = {
      {"docs", doc.docs},
  };
}

void from_json(const nlohmann::ordered_json& j, Docs& doc) {
  doc.docs = j.value("docs", doc.docs);
}

Docs Docs::load(const std::filesystem::path& path) {
  if (std::ifstream file(path); file.is_open()) {
    nlohmann::ordered_json data = nlohmann::ordered_json::parse(file, nullptr, false);
    if (!data.is_object()) {
      return {};
    }

    if (data.contains("docs") && (!data["docs"].is_array() || !std::ranges::all_of(data["docs"], [](const auto& item) {
          return item.is_object();
        }))) {
      return {};
    }

    Docs ret;
    data.get_to(ret);
    return ret;
  }

  return {};
}

bool Docs::serialize(const std::filesystem::path& path) {
  std::ofstream file(path);
  if (file.is_open()) {
    const nlohmann::ordered_json data = *this;
    file << data.dump(4, ' ', false, nlohmann::ordered_json::error_handler_t::replace);
    if (!file.flush()) {
      return false;
    }

    markSaved();
    return true;
  }

  return false;
}

void Docs::forEachChild(const std::function<void(IModifiable&)>& visit) {
  visitChildren(visit, docs);
}
