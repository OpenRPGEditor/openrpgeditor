#pragma once

#include <filesystem>
#include <nlohmann/json.hpp>

namespace ore::script {
using Json = nlohmann::json;

struct Conversion {
  Json data;
  std::string error;

  explicit operator bool() const noexcept {
    return error.empty();
  }
};

Conversion readMarshal(const std::filesystem::path& path);
Conversion readLcf(const std::filesystem::path& path, std::string_view encoding, bool is2003);
Conversion convert(const std::filesystem::path& path, std::string_view script, std::string_view encoding = "", bool is2003 = true);
} // namespace ore::script
