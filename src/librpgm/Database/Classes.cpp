#include "Database/Classes.hpp"

void Classes::forEachChild(const std::function<void(IModifiable&)>& visit) {
  visitChildren(visit, m_classes);
}
