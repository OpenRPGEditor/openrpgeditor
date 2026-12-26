#include "Database/Plugins.hpp"

#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>

namespace {
namespace fs = std::filesystem;

std::string read(const fs::path& path) {
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input), {}};
}

bool verify(const fs::path& folder) {
  std::error_code error;
  fs::create_directories(folder, error);
  if (error) {
    return false;
  }

  const auto file = folder / "plugins.js";
  std::ofstream(file) << R"(// Generated
var $plugins=[{"name":"A","status":true,"extra":{"x":3},"parameters":{"a":"01"}},{"name":"B","status":false}];)";
  auto document = Plugins::load(file);
  if (!document.valid() || document.plugins.size() != 2 || document.plugins.front().parameters.at(0).second != "01") {
    return false;
  }

  document.plugins.front().status = false;
  if (!document.serialize(file) || !document.serialize(file)) {
    return false;
  }

  if (!read(file).contains("var $plugins =\n[\n{")) {
    return false;
  }

  const auto saved = Plugins::load(file);
  if (!saved.valid() || saved.plugins.size() != 2 || saved.plugins.front().status || saved.plugins.back().name != "B" || saved.plugins.front().extra.at("extra").at("x") != 3 ||
      saved.plugins.front().parameters != document.plugins.front().parameters) {
    return false;
  }

  constexpr std::string_view external = "var $plugins = [];";
  std::ofstream(file) << external;
  if (document.serialize(file) || read(file) != external) {
    return false;
  }

  for (const auto* invalid : {"var $plugins=[{;", "var $plugins=[null];", "var $plugins=[]; extra();", R"(var $plugins=[{"name":"A","status":true,"parameters":{"value":5}}];)"}) {
    std::ofstream(file) << invalid;
    const auto broken = Plugins::load(file);
    if (broken.valid() || broken.serialize(file) || read(file) != invalid) {
      return false;
    }
  }

  fs::remove(file, error);
  const auto missing = Plugins::load(file);
  return !error && missing.valid() && missing.plugins.empty() && missing.serialize(file) && Plugins::load(file).valid();
}
} // namespace

int main(int argc, char* const* argv) {
  return argc == 2 && verify(argv[1]) ? 0 : 1;
}
