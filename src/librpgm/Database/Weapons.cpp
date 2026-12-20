#include "Database/Weapons.hpp"

void Weapons::forEachChild(const std::function<void(IModifiable&)>& visit) {
  visitChildren(visit, m_weapons);
}
