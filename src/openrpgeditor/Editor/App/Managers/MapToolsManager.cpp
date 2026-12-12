#include "Editor/App/Managers/MapToolsManager.hpp"

#include "Editor/Map/Tools/DrawingTools.hpp"

#include <algorithm>

MapToolsManager::MapToolsManager() {
  registerMapTool(std::make_shared<PencilMapTool>());
  registerMapTool(std::make_shared<ShapeMapTool>(ShapeMapTool::Shape::Rectangle));
  registerMapTool(std::make_shared<ShapeMapTool>(ShapeMapTool::Shape::Ellipse));
  registerMapTool(std::make_shared<FloodFillMapTool>());
  registerMapTool(std::make_shared<ShadowPenMapTool>());
  registerMapTool(std::make_shared<EraserMapTool>());
}

bool MapToolsManager::registerMapTool(const std::shared_ptr<IMapTool>& tool) {
  if (!tool || this->tool(tool->identifier())) {
    return false;
  }
  m_tools.push_back(tool);
  if (!m_currentTool) {
    m_currentTool = tool;
  }
  emit_signal(m_toolAdded, tool.get());
  return true;
}

void MapToolsManager::removeMapTool(const std::string_view identifier) {
  const auto it = std::ranges::find_if(m_tools, [identifier](const auto& tool) { return tool->identifier() == identifier; });
  if (it == m_tools.end()) {
    return;
  }
  // Kept until it's gone everywhere, as the signal passes it
  const std::shared_ptr<IMapTool> removed = *it;
  emit_signal(m_toolRemoved, removed.get());
  m_tools.erase(it);
  if (m_currentTool == removed) {
    m_currentTool = m_tools.empty() ? nullptr : m_tools.front();
  }
}

bool MapToolsManager::setCurrentTool(const std::string_view identifier) {
  auto chosen = tool(identifier);
  if (!chosen) {
    return false;
  }
  m_currentTool = std::move(chosen);
  m_currentTool->resetDefaults();
  return true;
}

std::shared_ptr<IMapTool> MapToolsManager::tool(const std::string_view identifier) const {
  const auto it = std::ranges::find_if(m_tools, [identifier](const auto& tool) { return tool->identifier() == identifier; });
  return it == m_tools.end() ? nullptr : *it;
}
