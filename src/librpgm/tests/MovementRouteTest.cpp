#include "Database/MovementRoute.hpp"
#include "Database/EditStamp.hpp"
#include "Database/EventCommands/EventDummy.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/EventCommands/MovementRoute/Wait.hpp"
#include "Database/TrackedVector.hpp"

#include "Database/CommandValidation.hpp"
#include "Database/EventCode.hpp"
#include "Database/MovementDraft.hpp"
#include "Database/MovementParameters.hpp"
#include "Database/MovementSequence.hpp"
#include <array>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

namespace {
bool checkParameters() {
  using Json = nlohmann::ordered_json;
  using rpgm::MovementParameters;
  constexpr int maxSwitch = 3000;
  for (int id = magic_enum::enum_integer(EventCode::Move_Down); id <= magic_enum::enum_integer(EventCode::Script_del_Movement); ++id) {
    const auto code = magic_enum::enum_cast<EventCode>(id);
    if (!code) {
      return false;
    }

    const auto spec = MovementParameters::forCode(*code);
    auto values = spec.defaults();
    if (!spec.editable(values, maxSwitch) || !validCommandParameters(id, values)) {
      return false;
    }

    values.emplace_back("plugin");
    if (!spec.editable(values, maxSwitch) || !validCommandParameters(id, values)) {
      return false;
    }

    if (!spec.fields.empty() && (spec.editable(Json::array(), maxSwitch) || validCommandParameters(id, Json::array()))) {
      return false;
    }
  }

  const auto jump = MovementParameters::forCode(EventCode::Jump);
  const auto toggle = MovementParameters::forCode(EventCode::Switch_ON);
  const auto wait = MovementParameters::forCode(EventCode::Wait_del_Movement);
  const auto sound = MovementParameters::forCode(EventCode::Play_SE_del_Movement);
  const auto audio = Json::array({{{"name", "Bell"}}});
  return jump.defaults() == Json::array({0, 0}) && jump.editable({-1000, 1000}, maxSwitch) && !jump.editable({0, 1001}, maxSwitch) && toggle.editable({maxSwitch}, maxSwitch) &&
         !toggle.editable({maxSwitch + 1}, maxSwitch) && wait.defaults() == Json::array({60}) && !wait.editable({0}, maxSwitch) &&
         validCommandParameters(magic_enum::enum_integer(EventCode::Wait_del_Movement), Json::array({0})) && !sound.editable(audio, maxSwitch) &&
         validCommandParameters(magic_enum::enum_integer(EventCode::Play_SE_del_Movement), audio);
}

bool checkSequence() {
  using Json = nlohmann::ordered_json;
  using magic_enum::enum_integer;
  using rpgm::MovementSequence;
  constexpr int maxSwitch = 80;
  Json list;
  MovementSequence sequence(list);
  sequence.ensureEnd();
  sequence.ensureEnd();
  if (list.size() != 1 || list.front().at("code") != enum_integer(EventCode::Event_Dummy)) {
    return false;
  }

  list.back().emplace("plugin", "retain");
  const auto stop = list.back();
  constexpr std::array path{enum_integer(EventCode::Move_Right), enum_integer(EventCode::Move_Down), enum_integer(EventCode::Move_Left)};
  auto steps = MovementSequence::path(path);
  steps.front().emplace("plugin", true);
  if (!sequence.insert(0, steps, maxSwitch) || sequence.copy(0, 3) != steps || !sequence.move(0, 2, 1) || list.front() != steps.back() || !sequence.move(1, 3, -1)) {
    return false;
  }

  const auto saved = list;
  auto invalid = steps;
  invalid.back().at("code") = enum_integer(EventCode::Wait_del_Movement);
  if (sequence.insert(0, invalid, maxSwitch) || sequence.insert(-1, steps, maxSwitch) || sequence.insert(4, steps, maxSwitch) || sequence.erase(0, 4) || !sequence.copy(0, 4).empty() ||
      sequence.move(0, 2, -1) || sequence.move(1, 3, 1) || list != saved) {
    return false;
  }

  return sequence.erase(0, 3) && list.size() == 1 && list.back() == stop && sequence.insert(0, steps, maxSwitch) && list == saved;
}

bool checkDraft() {
  using Json = nlohmann::ordered_json;
  rpgm::MovementDraft draft;
  const Json wait{{"code", magic_enum::enum_integer(EventCode::Wait_del_Movement)}, {"parameters", {30, "plugin"}}};
  const Json route{{"list", Json::array({wait})}, {"extension", "keep"}};
  if (!draft.load(route, true) || draft.record().contains("wait") || !draft.record().at("repeat") || draft.steps().size() != 2) {
    return false;
  }

  const auto original = draft.revision();
  if (draft.load(Json::array(), false) || draft.setParameter(-1, 0, 40) || draft.setParameter(0, 0, 30) || draft.setParameter(0, 2, 40) || draft.erase(0, 2) || draft.revision() != original) {
    return false;
  }

  if (!draft.setParameter(0, 0, 40) || draft.revision() == original || draft.parameter(0, 1) != "plugin" || draft.record().at("extension") != "keep") {
    return false;
  }

  return draft.load(Json::object(), false) && draft.steps().size() == 1 && draft.record().at("wait") == false;
}

struct Observer {
  int notifications{};
  bool current{};

  void changed(MovementRoute* route, const TrackedVector<std::shared_ptr<IEventCommand>>& list) {
    current = route != nullptr && list == route->list();
    ++notifications;
  }
};
} // namespace

int main() {
  Observer observer;
  MovementRoute route;
  const auto stop = std::make_shared<EventDummy>();
  const auto first = std::make_shared<MovementWaitCommand>();
  const auto second = std::make_shared<MovementWaitCommand>();
  route.listModified().connect<&Observer::changed>(&observer);
  route.list().emplace_back(first);
  route.list().emplace_back(stop);
  route.markSaved();

  if (route.addCommand(second, 2) != 2 || route.list().back() != stop || observer.notifications != 1 || !observer.current) {
    return 1;
  }

  route.restoreOriginal();
  if (route.isModified() || route.list().size() != 2 || route.list().front() != first || route.list().back() != stop) {
    return 2;
  }

  const auto prior = observer.notifications;
  const auto stamp = EditStamp::current();
  {
    const EditStamp::Loading loading;
    if (route.addCommand(second, std::numeric_limits<int>::max()) != 2 || route.list().back() != stop) {
      return 3;
    }
  }

  if (observer.notifications != prior || EditStamp::current() != stamp || route.isModified()) {
    return 4;
  }

  MovementRoute partial;
  if (partial.addCommand(first, 10) != 1 || partial.addCommand(second, 1) != 2 || partial.list().front() != first || partial.list().back() != second) {
    return 5;
  }

  if (partial.addCommand(second, -3) != 1 || partial.list().front() != second) {
    return 6;
  }

  if (!checkParameters()) {
    return 7;
  }

  if (!checkSequence()) {
    return 8;
  }

  if (!checkDraft()) {
    return 9;
  }

  return 0;
}
