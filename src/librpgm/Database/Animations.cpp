#include "Database/Animations.hpp"

#include <fstream>
#include <nlohmann/json.hpp>

void Animations::forEachChild(const std::function<void(IModifiable&)>& visit) {
  visitChildren(visit, m_animations);
}
