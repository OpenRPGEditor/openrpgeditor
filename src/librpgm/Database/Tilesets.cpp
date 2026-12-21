#include "Database/Tilesets.hpp"

void Tilesets::forEachChild(const std::function<void(IModifiable&)>& visit) {
  visitChildren(visit, m_tilesets);
}
