#include "Database/Templates.hpp"

#include "Database/IModifiable.hpp"
#include "Database/ProjectExtensions.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

void to_json(nlohmann::ordered_json& j, const Templates& templ) {
  j = {
      {"templates", templ.templates},
  };
}

void from_json(const nlohmann::ordered_json& j, Templates& templ) {
  templ.templates = j.value("templates", templ.templates);
}

Templates Templates::load(const std::filesystem::path& path) {
  if (std::ifstream file(path); file.is_open()) {
    nlohmann::ordered_json data = nlohmann::ordered_json::parse(file, nullptr, false);
    if (!data.is_object()) {
      return {};
    }

    const auto entries = data.find("templates");
    if (entries == data.end() || !entries->is_array() || !std::ranges::all_of(*entries, rpgm::validTemplate)) {
      return {};
    }

    Templates ret;
    data.get_to(ret);
    return ret;
  }

  return {};
}

bool Templates::serialize(const std::filesystem::path& path) {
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

void Templates::forEachChild(const std::function<void(IModifiable&)>& visit) {
  visitChildren(visit, templates);
}
