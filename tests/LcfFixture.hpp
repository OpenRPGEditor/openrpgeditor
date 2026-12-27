#ifndef ORE_LCF_FIXTURE_HPP
#define ORE_LCF_FIXTURE_HPP

#include <lcf/ldb/reader.h>
#include <lcf/lmt/reader.h>
#include <lcf/lmu/reader.h>
#include <lcf/rpg/database.h>
#include <lcf/rpg/eventcommand.h>
#include <lcf/rpg/map.h>
#include <lcf/rpg/treemap.h>
#include <lcf/saveopt.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iostream>
#include <string>
#include <system_error>

namespace lcfTest {
namespace fs = std::filesystem;

struct Fixture {
  fs::path directory;

  Fixture() {
    std::error_code error;
    directory = fs::current_path(error) / ("lcf-fixture-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (error || !fs::create_directory(directory, error)) {
      directory.clear();
    }
  }

  Fixture(const Fixture&) = delete;
  Fixture(Fixture&&) = delete;
  Fixture& operator=(const Fixture&) = delete;
  Fixture& operator=(Fixture&&) = delete;

  ~Fixture() {
    std::error_code error;
    if (!directory.empty()) {
      fs::remove_all(directory, error);
    }
  }
};

[[nodiscard]] inline bool createProject(const fs::path& directory, lcf::EngineVersion engine) {
  lcf::rpg::TreeMap tree;
  auto& root = tree.maps.emplace_back();
  root.type = lcf::rpg::TreeMap::MapType_root;
  root.name = "Test";
  auto& mapInfo = tree.maps.emplace_back();
  mapInfo.type = lcf::rpg::TreeMap::MapType_map;
  mapInfo.ID = 7;
  mapInfo.name = "Meadow";
  auto& area = tree.maps.emplace_back();
  area.type = lcf::rpg::TreeMap::MapType_area;
  area.ID = 9;
  tree.tree_order = {0, 7, 9};
  std::ofstream index(directory / "RPG_RT.LMT", std::ios::binary);
  if (!lcf::LMT_Reader::Save(index, tree, engine, "windows-1252")) {
    return false;
  }

  lcf::rpg::Map map;
  auto& event = map.events.emplace_back();
  event.ID = 4;
  event.name = "Bell";
  event.x = 12;
  event.y = 2;
  auto& page = event.pages.emplace_back();
  page.ID = 1;
  // liblcf initializes the named flag fields as the active union member.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-union-access)
  page.condition.flags.switch_a = true;
  page.condition.switch_a_id = 6;
  page.character_name = "Actor";
  auto& wait = page.event_commands.emplace_back();
  wait.code = static_cast<int>(lcf::rpg::EventCommand::Code::Wait);
  wait.parameters = {5};
  auto& message = page.event_commands.emplace_back();
  message.code = static_cast<int>(lcf::rpg::EventCommand::Code::ShowMessage);
  message.string = "Hello";
  std::ofstream level(directory / "map0007.LmU", std::ios::binary);
  if (!lcf::LMU_Reader::Save(level, map, engine, "windows-1252")) {
    return false;
  }

  lcf::rpg::Database database;
  auto& common = database.commonevents.emplace_back();
  common.ID = 5;
  common.name = "Sun";
  common.trigger = lcf::rpg::CommonEvent::Trigger_automatic;
  common.switch_flag = true;
  common.switch_id = 6;
  common.event_commands = page.event_commands;
  std::ofstream data(directory / "RPG_RT.ldb", std::ios::binary);
  if (!lcf::LDB_Reader::Save(data, database, "windows-1252")) {
    return false;
  }
  return static_cast<bool>(std::ofstream(directory / "lcf.as") << "invalid script");
}
} // namespace lcfTest

#endif
