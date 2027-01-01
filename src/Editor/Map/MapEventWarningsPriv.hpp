#pragma once

#include "Database/MapEventLinks.hpp"
#include <span>
#include <string>
#include <vector>

namespace editor {
void appendMapEventWarnings(std::vector<std::string>& warnings, int sourceId, std::span<const rpgm::MapEventLinks::Issue> issues);
} // namespace editor
