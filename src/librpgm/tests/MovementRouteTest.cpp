#include "Database/MovementRoute.hpp"
#include "Database/EditStamp.hpp"
#include "Database/EventCommands/EventDummy.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/EventCommands/MovementRoute/Wait.hpp"
#include "Database/TrackedVector.hpp"

#include "Database/CommandValidation.hpp"
#include "Database/EventCode.hpp"
#include "Database/MovementParameters.hpp"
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

  return 0;
}
