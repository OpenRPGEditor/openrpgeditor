#include "Database/Armors.hpp"

void Armors::forEachChild(const std::function<void(IModifiable&)>& visit) {
  visitChildren(visit, m_armors);
}
