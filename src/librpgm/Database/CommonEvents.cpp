#include "Database/CommonEvents.hpp"

void CommonEvents::forEachChild(const std::function<void(IModifiable&)>& visit) {
  visitChildren(visit, m_events);
}
