#include "Database/Actors.hpp"

#include <fstream>

void Actors::forEachChild(const std::function<void(IModifiable&)>& visit) {
  visitChildren(visit, m_actors);
}
