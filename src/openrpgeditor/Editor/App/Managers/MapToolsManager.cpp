#include "Editor/App/Managers/MapToolsManager.hpp"

#include "Editor/Map/Tools/PenMapTool.hpp"

MapToolsManager::MapToolsManager() {
   registerMapTool(std::make_shared<PenMapTool>());
 }
