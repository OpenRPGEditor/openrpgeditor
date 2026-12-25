#include "Database/Enemies.hpp"

void Enemies::forEachChild(const std::function<void(IModifiable&)>& visit) {
  visitChildren(visit, m_enemies);
}
