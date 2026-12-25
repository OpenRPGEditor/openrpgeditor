#include "Database/Skills.hpp"

void Skills::forEachChild(const std::function<void(IModifiable&)>& visit) {
  visitChildren(visit, m_skills);
}
