#include "Database/Class.hpp"
#include "Database/ClassLearnings.hpp"
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <source_location>

namespace {
void require(bool ok, std::source_location loc = std::source_location::current()) {
  if (!ok) {
    std::fprintf(stderr, "Class serialization failed at %u\n", loc.line());
    std::exit(EXIT_FAILURE);
  }
}
} // namespace

int main() {
  using Json = nlohmann::ordered_json;
  const Json source = {{"learnings", Json::array({{{"level", 2}, {"skillId", 7}}, {{"skillId", 3}, {"plugin", {{"tag", true}}}, {"level", 9}}})}};
  const rpgm::ClassLearnings list(source);
  require(list.size() == 2 && list.at(1).skillId() == 3);
  auto skill = list.at(1);
  skill.setLevel(2);
  skill.setNote("shared level");
  int position = -1;
  const auto edited = list.withLearning(1, skill, &position);
  require(position == 1);
  require(edited && edited->at(0).at("skillId") == 7 && edited->at(1).at("plugin").at("tag") == true);
  require(edited && edited->at(1).at("note") == "shared level" && list.at(1).level() == 9);
  require(!list.withLearning(2, skill) && !list.withoutLearning(-1));
  const auto removed = list.withoutLearning(0);
  require(removed && removed->size() == 1 && removed->front() == source.at("learnings").at(1));
  skill.setLevel(1);
  const auto added = list.withLearning(-1, skill, &position);
  require(position == 0);
  require(added && added->size() == 3 && added->front().at("skillId") == 3);
  const Json invalid = {{"learnings", "extension"}};
  require(!rpgm::ClassLearnings(invalid).withLearning(-1, skill));
  const Json malformed = {{"learnings", Json::array({nullptr, {{"level", "unknown"}, {"skillId", 5000000000ULL}, {"note", false}}})}};
  const rpgm::ClassLearnings imported(malformed);
  require(!imported.withLearning(0, skill) && imported.at(0).skillId() == 0);
  require(imported.at(1).level() == 0 && imported.at(1).skillId() == 0 && imported.at(1).note().empty());

  auto noteOnly = imported.at(1);
  noteOnly.setNote("Preserve unrecognized fields");
  const auto patched = imported.withLearning(1, noteOnly, &position);
  require(patched && position == 1 && patched->at(1).at("level") == "unknown");
  require(patched && patched->at(1).at("skillId") == 5000000000ULL && patched->at(1).at("note") == noteOnly.note());
  const Json duplicates = {{"learnings", Json::array({Json(skill), Json(skill)})}};
  const auto duplicate = rpgm::ClassLearnings(duplicates).withLearning(-1, skill, &position);
  require(duplicate && position == 2 && duplicate->size() == 3);

  auto params = Json::array();
  for (int i = 0; i < 8; ++i) {
    auto row = Json::array({-i});
    for (int level = 1; level <= (i == 1 ? 98 : i == 2 ? 107 : 99); ++level) {
      row.push_back(level + i * 100);
    }

    params.push_back(row);
  }

  Class record;
  from_json(Json{{"params", params}}, record);
  require(record.params()[0].front() == 1 && record.params()[0].back() == 99);
  require(Json(record)["params"] == params);
  auto values = record.params();
  values[0].front() = 34;
  values[1].back() = 440;
  record.setParams(values);
  params[0][1] = 34;
  params[1].push_back(440);
  require(Json(record)["params"] == params);
  record.setExpParam(-1, 10);
  record.setExpParam(4, 11);
  require(record.expParams() == std::array<int, 4>{});

  const Json importedRows = Json::array({Json::array({-7, 500, nullptr, "plugin"}), Json::array(), nullptr, Json::array({0, 1}), nullptr, nullptr, nullptr, nullptr, Json::array({99})});
  const Json importedExp = Json::array({71, 20, 30, 30, "extension"});
  Class extended;
  from_json(Json{{"params", importedRows}, {"expParams", importedExp}}, extended);
  require(Json(extended).at("params") == importedRows && Json(extended).at("expParams") == importedExp);
  auto editedRows = extended.params();
  editedRows.front().at(1) = 42;
  extended.setParams(editedRows);
  extended.setExpParam(1, 21);
  auto expected = importedRows;
  expected.front().at(2) = 42;
  require(Json(extended).at("params") == expected);
  require(Json(extended).at("expParams") == Json::array({71, 21, 30, 30, "extension"}));

  const auto overflow = std::numeric_limits<Json::number_unsigned_t>::max();
  const auto invalidExp = Json::array({overflow, 20, 30, 30});
  Class oversized;
  from_json(Json{{"expParams", invalidExp}}, oversized);
  require(oversized.expParams().front() == 30);
  require(Json(oversized).at("expParams") == invalidExp);
  require(rpgm::ClassLearnings::number(Json{{"level", overflow}}, "level", 1) == 1);

  Class compact;
  from_json(Json{{"expParams", Json::array({36})}}, compact);
  require(compact.expParams() == std::array<int, 4>{36, 20, 30, 30});
  require(Json(compact).at("expParams") == Json::array({36}));
  compact.setExpParam(3, 45);
  require(Json(compact).at("expParams") == Json::array({36, 20, 30, 45}));
  require(Json(Class{}).at("params").size() == 8 && Json(Class{}).at("params").front().size() == 100);
}
