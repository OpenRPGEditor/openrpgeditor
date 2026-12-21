#include "Database/States.hpp"

void States::forEachChild(const std::function<void(IModifiable&)>& visit) {
  visitChildren(visit, m_states);
}
