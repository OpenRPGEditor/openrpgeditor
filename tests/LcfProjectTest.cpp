#include "Editor/Project/Import/LcfProject.hpp"
#include "LcfFixture.hpp"

#include <cstdio> // IWYU pragma: keep
#include <print>

#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <lcf/saveopt.h>
#include <string>
#include <system_error>

#define CHECK(condition)                                                                                                                                                                               \
  if (const bool passed = static_cast<bool>(condition); !passed) {                                                                                                                                     \
    std::println(stderr, "{} failed at line {} ({})", __FILE__, __LINE__, #condition);                                                                                                                 \
    return false;                                                                                                                                                                                      \
  }

namespace {
namespace fs = std::filesystem;
using Json = editor::LcfProject::Json;

std::string bytes(const fs::path& path) {
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input), {}};
}

bool check(bool is2003) {
  std::error_code error;
  const lcfTest::Fixture fixture;
  CHECK(!fixture.directory.empty());
  const auto& root = fixture.directory;
  editor::LcfProject project;
  CHECK(!project.open(root, is2003) && !project.error().empty());
  CHECK(lcfTest::createProject(root, is2003 ? lcf::EngineVersion::e2k3 : lcf::EngineVersion::e2k));
  const auto database = bytes(root / "RPG_RT.ldb");
  const auto map = bytes(root / "map0007.LmU");
  const auto index = bytes(root / "RPG_RT.LMT");
  CHECK(!map.empty() && !database.empty() && !index.empty());
  CHECK(project.open(root, is2003, "windows-1252"));
  CHECK(project.maps().size() == 1 && project.maps().at(7) == "Meadow" && project.encoding() == "windows-1252");
  CHECK(project.commonEvents().size() == 1 && project.commonEvents().at(5) == "Sun");
  CHECK(project.selectMap(7) && project.events().size() == 1);
  const auto& event = project.events().front();
  CHECK(event.at("id") == 4 && event.at("x") == "12" && event.at("y") == "2" && event.at("name") == "Bell");
  const auto& page = event.at("pages").front();
  CHECK(page.at("conditions").at("switch1Valid") == true && page.at("conditions").at("switch1Id") == 6 && page.at("image").at("characterName") == "Actor");
  const auto& list = page.at("list");
  CHECK(list.size() == 3 && list.at(0).at("code") == 230 && list.at(0).at("parameters") == Json::array({30}) && list.at(1).at("code") == 101 && list.at(2).at("parameters") == Json::array({"Hello"}));
  CHECK(project.selectCommon(5) && project.common().at("event_commands") == list && project.common().at("switch_id") == "6");
  CHECK(!project.selectCommon(6) && !project.common().is_object());
  CHECK(!project.selectMap(9) && !project.events().is_array());
  CHECK(project.open(root, is2003) && !project.encoding().empty() && project.selectMap(7));
  CHECK(bytes(root / "RPG_RT.ldb") == database && bytes(root / "map0007.LmU") == map && bytes(root / "RPG_RT.LMT") == index);
  CHECK(fs::remove(root / "map0007.LmU", error) && !project.selectMap(7) && !project.events().is_array());
  CHECK(!project.open(root, is2003, "../bad") && project.maps().empty() && project.commonEvents().empty());
  return true;
}
} // namespace

int main() {
  return check(false) && check(true) ? 0 : 1;
}
