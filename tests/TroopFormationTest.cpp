#include "Database/TroopFormation.hpp"
#include "Database/EditStamp.hpp"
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
  return verifyDraft() && verifyInvalid() ? EXIT_SUCCESS : EXIT_FAILURE;
}
