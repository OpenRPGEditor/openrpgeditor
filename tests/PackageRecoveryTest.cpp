#include "Editor/Project/PackageRecovery.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/DocumentSource.hpp"
#include "Database/PackageManifest.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <system_error>

namespace {
namespace fs = std::filesystem;
using Recovery = editor::PackageRecovery;
using Result = Recovery::Result;

bool verify(const fs::path& root) {
  const auto data = root / "data";
  const auto system = data / rpgm::files::SYSTEM;
  const auto package = root / "package.json";
  const auto backup = root / "package.json.bak";
  std::error_code error;
  if (!fs::create_directories(data, error)) {
    return false;
  }

  constexpr std::string_view settings = R"({"gameTitle":"Port","advanced":{"screenWidth":1280,"screenHeight":720}})";
  const std::string large(100000, 'x');
  std::ofstream(system) << large;
  if (!rpgm::matchesSource(system, large) || rpgm::matchesSource(system, "x") || rpgm::matchesSource(system, large + "x")) {
    return false;
  }

  std::ofstream(system) << settings;
  rpgm::DatabaseDocuments documents(data);
  Recovery unloaded(documents);
  if (!unloaded.open() || unloaded.confirm(&documents, "Port", true) != Result::ProjectChanged || documents.find(system)) {
    return false;
  }

  const auto snapshot = documents.open(system);
  Recovery prompt(documents);
  if (!snapshot || !prompt.open() || prompt.package().exists() || fs::exists(package, error)) {
    return false;
  }

  rpgm::DatabaseDocuments other(data);
  if (!other.open(system) || prompt.confirm(&other, "Port", true) != Result::ProjectChanged || prompt.confirm(nullptr, "Port", true) != Result::ProjectChanged ||
      prompt.confirm(&documents, "Other", true) != Result::ProjectChanged) {
    return false;
  }

  std::ofstream(system) << R"({"gameTitle":"Port","advanced":{"screenWidth":1920,"screenHeight":720}})";
  if (prompt.confirm(&documents, "Port", true) != Result::ProjectChanged || fs::exists(package, error) || documents.find(system) != snapshot) {
    return false;
  }

  std::ofstream(system) << settings;
  if (prompt.confirm(&documents, "Port", true) != Result::Saved || documents.find(system) != snapshot) {
    return false;
  }

  const auto& result = prompt.package().document();
  const auto& window = result.at("window");
  if (window.at("width") != 1280 || window.at("height") != 720 || !result.contains("chromium-args")) {
    return false;
  }

  std::ofstream(package) << "broken";
  Recovery stale(documents);
  if (stale.open() || !stale.package().malformed()) {
    return false;
  }

  std::ofstream(system) << R"({"gameTitle":"Port","advanced":{"screenWidth":0,"screenHeight":32769}})";
  const auto replacement = rpgm::DatabaseDocuments::read(system);
  if (!replacement) {
    return false;
  }

  documents.publish(system, replacement);
  if (stale.confirm(&documents, "Port", false) != Result::ProjectChanged || fs::exists(backup, error)) {
    return false;
  }

  Recovery current(documents);
  if (current.open() || !current.package().malformed() || current.confirm(&documents, "Port", false) != Result::Saved) {
    return false;
  }

  const auto& mv = current.package().document();
  const auto& defaults = mv.at("window");
  std::string original;
  std::ifstream(backup) >> original;
  return original == "broken" && mv.contains("js-flags") && defaults.at("width") == 816 && defaults.at("height") == 624;
}
} // namespace

int main(int argc, char* const* argv) {
  if (argc != 2) {
    return 2;
  }

  const auto root = fs::path(argv[1]) / std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
  const bool passed = verify(root);
  std::error_code error;
  fs::remove_all(root, error);
  return passed && !error ? 0 : 1;
}
