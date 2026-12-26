#include "Database/MovementRoute.hpp"
#include "Database/EditStamp.hpp"
#include "Database/EventCommands/EventDummy.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/EventCommands/MovementRoute/Wait.hpp"
#include "Database/TrackedVector.hpp"

#include <limits>
#include <memory>

namespace {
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

  return 0;
}
