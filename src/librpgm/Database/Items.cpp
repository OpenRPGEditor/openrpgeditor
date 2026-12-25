#include "Database/Items.hpp"

void Items::forEachChild(const std::function<void(IModifiable&)>& visit) {
  visitChildren(visit, m_items);
}
