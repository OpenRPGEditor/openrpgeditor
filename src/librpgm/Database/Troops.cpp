#include "Database/Troops.hpp"

void Troops::forEachChild(const std::function<void(IModifiable&)>& visit) {
  visitChildren(visit, m_troops);
}
