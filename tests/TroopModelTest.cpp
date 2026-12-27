#include "Database/Troop.hpp"
#include "Database/TroopPages.hpp"
#include <cstdio>
#include <cstdlib>
#include <nlohmann/json.hpp>
#include <print>
#include <source_location>

namespace {
using Json = nlohmann::ordered_json;

bool check(bool ok, std::source_location source = std::source_location::current()) {
  if (!ok) {
    std::println(stderr, "TroopModelTest failed on line {}", source.line());
  }

  return ok;
}

bool verifyConditions() {
  for (const auto setter : {&Troop::Conditions::setActorValid, &Troop::Conditions::setTurnValid}) {
    Troop::Conditions condition;
    (condition.*setter)(true);
    Troop::Page page;
    page.setConditions(condition);
    if (!check(page.isModified() && page.conditions() == condition && page != Troop::Page{})) {
      return false;
    }

    page.restoreOriginal();
    if (!check(!page.isModified() && page.conditions() == Troop::Conditions{})) {
      return false;
    }
  }

  return true;
}

bool verifyReload() {
  const auto source = Json::parse(R"({"id":4,"name":"Slimes","members":[{"enemyId":2,"x":50,"y":70,"hidden":true}],
    "pages":[{"conditions":{"actorValid":true,"turnValid":true},"span":1,"list":[{"code":0,"indent":0,"parameters":[]}]}]})",
                                  nullptr, false);
  Troop troop;
  source.get_to(troop);
  if (!check(troop.isValid() && !troop.isModified() && troop.member(0) != nullptr && troop.member(0)->hidden() && troop.member(-1) == nullptr && troop.member(1) == nullptr) ||
      !check(troop.pages().size() == 1 && troop.pages().front().conditions().actorValid() && troop.pages().front().conditions().turnValid())) {
    return false;
  }

  const Json saved = troop;
  if (!check(saved.at("pages").front().at("list").size() == 1 && saved.at("pages").front().at("conditions").at("turnValid") == true)) {
    return false;
  }

  troop.pages().front().conditions().setTurnValid(false);
  troop.member(0)->setX(55);
  if (!check(troop.hasPendingChanges())) {
    return false;
  }

  troop.restoreOriginal();
  if (!check(!troop.isModified() && Json(troop) == saved)) {
    return false;
  }

  troop.setValid(false);
  if (!check(troop.isModified())) {
    return false;
  }

  troop.restoreOriginal();
  if (!check(troop.isValid() && !troop.isModified())) {
    return false;
  }

  troop.setName("pending");
  Json::object().get_to(troop);
  troop.restoreOriginal();
  return check(troop.isValid() && troop.name().empty() && troop.pages().empty() && troop.members().empty() && !troop.isModified());
}

bool verifyPageEdits() {
  const Json empty = Json::object();
  const rpgm::TroopPages pages(empty);
  const auto blank = rpgm::TroopPages::blank();
  if (!check(blank.at("list").size() == 1 && blank.at("list").front().at("code") == 0 && blank.at("conditions") == Json(Troop::Conditions{}))) {
    return false;
  }

  const Json record = {{"pages", Json::array({{{"span", 2}, {"plugin", 17}, {"conditions", {{"extra", 7}, {"turnA", 18}}}}})}};
  const rpgm::TroopPages original(record);
  const auto reset = original.cleared(0);
  if (!check(reset && reset->front().at("plugin") == 17 && reset->front().at("conditions").at("extra") == 7 && reset->front().at("conditions").at("turnA") == 0)) {
    return false;
  }

  const Json malformed = {{"pages", "extension"}};
  return check(pages.inserted(0, blank).has_value() && !original.removed(0) && !original.moved(0, 1) && !rpgm::TroopPages(malformed).inserted(0, blank));
}

bool verifyPage() {
  Troop::Page page;
  page.setSpan(2);
  page.conditions().setActorValid(true);
  const Json input = Json::object();
  from_json(input, page);
  Json output = {{"stale", 1}};
  to_json(output, page);
  return check(page.span() == 0 && !page.conditions().actorValid() && !page.isModified() && output.at("list") == Json::array() && !output.contains("stale"));
}
} // namespace

int main() {
  return verifyConditions() && verifyReload() && verifyPageEdits() && verifyPage() ? EXIT_SUCCESS : EXIT_FAILURE;
}
