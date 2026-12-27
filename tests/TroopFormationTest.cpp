#include "Database/TroopFormation.hpp"
#include "Database/EditStamp.hpp"
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <print>
#include <source_location>
#include <vector>

namespace {
using Formation = ProjectFiles::TroopFormation;
using Json = Formation::Json;

bool check(bool passed, std::source_location source = std::source_location::current()) {
  if (!passed) {
    std::println(stderr, "TroopFormationTest failed on line {}", source.line());
  }

  return passed;
}

bool verifyDraft() {
  const auto troop = Json::parse(R"({"members":[null,{"enemyId":4,"x":21,"y":9,"hidden":true,"metadata":{"tag":3}},{"enemyId":2,"extra":[1,2]}]})", nullptr, false);
  const auto stamp = EditStamp::current();
  Formation draft;
  draft.load(troop);
  if (!check(draft.size() == 3 && !draft.valid(-1) && !draft.valid(0) && !draft.valid(3) && draft.valid(1)) || !check(draft.enemyIds() == std::vector{0, 4, 2} && draft.member(1).hidden())) {
    return false;
  }

  draft.place(0, 44, 23);
  draft.setHidden(-1, true);
  draft.remove(3);
  if (!check(draft.records() == troop.at("members"))) {
    return false;
  }

  draft.place(1, 120, 80);
  draft.setHidden(1, false);
  draft.append(9);
  draft.remove(0);
  const auto result = draft.records();
  if (!check(result.size() == 3 && result.front().at("enemyId") == 4 && result.front().at("x") == 120 && result.front().at("y") == 80 && result.front().at("hidden") == false) ||
      !check(result.front().at("metadata") == troop.at("members").at(1).at("metadata") && result.at(1) == troop.at("members").at(2)) ||
      !check(result.back().at("enemyId") == 9 && result.back().at("x") == 0 && result.back().at("y") == 0 && result.back().at("hidden") == false)) {
    return false;
  }

  draft.load(troop);
  return check(draft.records() == troop.at("members") && EditStamp::current() == stamp);
}

bool verifyMemberReferences() {
  const auto source = Json::parse(R"({
    "members":[{"enemyId":8},{"enemyId":3},{"enemyId":8}],
    "pages":[
      {"conditions":{"enemyIndex":2,"custom":2},"list":[
        {"code":111,"parameters":[5,2,1,2]},
        {"code":122,"parameters":[2,2,0,3,4,2,2]},
        {"code":339,"parameters":[0,2,2,2]},
        {"code":337,"parameters":[2,2,false]},
        {"code":337,"parameters":[2,2,true]},
        {"code":339,"parameters":[1,2,2,2]},
        {"code":122,"parameters":[2,2,0,3,3,2,2]},
        {"code":111,"parameters":[4,2,1,2]},
        {"code":331,"parameters":[-1,2]},
        {"code":335,"parameters":[0]},
        {"code":335,"parameters":[8]},
        {"code":355,"parameters":["$gameTroop.members()[2]"]},
        {"code":336,"parameters":["2",2]},
        {"code":122,"parameters":[]},
        null
      ]},
      {"conditions":{"enemyIndex":1},"list":[]},
      null
    ]
  })",
                                  nullptr, false);
  auto troop = source;
  if (!check(!Formation::removeMember(troop, -1) && !Formation::removeMember(troop, 3) && troop == source)) {
    return false;
  }

  auto& direct = troop.at("pages").at(1).at("list");
  for (const int code : {331, 332, 333, 334, 335, 336, 337, 342}) {
    direct.push_back(Json{{"code", code}, {"parameters", Json::array({2, 2})}, {"extra", 2}});
  }

  if (!check(Formation::removeMember(troop, 1))) {
    return false;
  }

  const auto& pages = troop.at("pages");
  const auto& commands = pages.front().at("list");
  if (!check(pages.front().at("conditions").at("enemyIndex") == 1 && pages.front().at("conditions").at("custom") == 2 && pages.at(1).at("conditions").at("enemyIndex") == 2) ||
      !check(commands.at(0).at("parameters") == Json::array({5, 1, 1, 2})) || !check(commands.at(1).at("parameters") == Json::array({2, 2, 0, 3, 4, 1, 2})) ||
      !check(commands.at(2).at("parameters") == Json::array({0, 1, 2, 2})) || !check(commands.at(3).at("parameters") == Json::array({1, 2, false}))) {
    return false;
  }

  for (std::size_t index = 4; index < commands.size(); ++index) {
    if (!check(commands.at(index) == source.at("pages").front().at("list").at(index))) {
      return false;
    }
  }

  for (const auto& command : direct) {
    if (!check(command.at("parameters") == Json::array({1, 2}) && command.at("extra") == 2)) {
      return false;
    }
  }

  return check(pages.back().is_null() && troop.at("members").size() == 2);
}

bool verifyForcedActions(bool mz) {
  auto skills = Json::array({nullptr});
  auto commands = Json::array();
  auto expected = Json::array();
  const auto append = [&](int subject, int skill, int target, int result) {
    const int source = subject == 0 ? 2 : 6;
    commands.push_back(Json{{"code", 339}, {"parameters", Json::array({subject, source, skill, target})}});
    expected.push_back(Json{{"code", 339}, {"parameters", Json::array({subject, subject == 0 ? 1 : source, skill, result})}});
  };

  for (int scope = 0; scope <= 14; ++scope) {
    const int skill = scope + 1;
    skills.push_back(Json{{"id", 1}, {"scope", scope}});
    const bool ally = scope == 7 || scope == 9 || (mz && scope == 12);
    append(0, skill, 2, ally ? 1 : 2);
    append(1, skill, 2, scope == 1 ? 1 : 2);
  }

  append(1, 2, -1, -1);
  append(1, 2, -2, -2);
  append(0, 8, 1, 2);
  append(0, 8, 0, 0);
  append(0, 8, 9, 9);
  append(0, 0, 2, 2);
  append(0, 16, 2, 2);
  append(1, 99, 2, 2);
  skills.emplace_back(nullptr);
  const auto source = Json{{"members", Json::array({Json{{"enemyId", 1}}, Json{{"enemyId", 2}}, Json{{"enemyId", 3}}})}, {"pages", Json::array({Json{{"list", commands}}})}};
  auto troop = source;
  const auto lookup = [&] {
    return Formation::Skills{.records = &skills, .mz = mz};
  };

  return check(Formation::removeMember(troop, 1, lookup)) && check(troop.at("pages").front().at("list") == expected);
}

bool verifyInvalid() {
  Formation draft;
  const auto troop = Json::parse(R"({"members":[false,{"enemyId":"4","x":18446744073709551615,"hidden":0,"extra":"kept"}]})", nullptr, false);
  draft.load(troop);
  if (!check(!draft.valid(0) && draft.member(1).x() == 0 && draft.member(1).enemyId() == 0 && !draft.member(1).hidden() && draft.records() == troop.at("members"))) {
    return false;
  }

  draft.load(Json::object());
  return check(draft.empty() && draft.records() == Json::array());
}
} // namespace

int main() {
  return verifyDraft() && verifyMemberReferences() && verifyForcedActions(false) && verifyForcedActions(true) && verifyInvalid() ? EXIT_SUCCESS : EXIT_FAILURE;
}
