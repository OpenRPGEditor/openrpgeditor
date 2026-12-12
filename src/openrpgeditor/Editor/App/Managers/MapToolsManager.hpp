#pragma once

#include "Editor/Map/Tools/IMapTool.hpp"
#include "Utils/SignalSlot.hpp"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

/**
 * The map's drawing tools, in the order they're shown, and the one that's chosen. The editor's own are added first;
 * plugins add theirs while they're loaded.
 */
class MapToolsManager {
public:
  static MapToolsManager& instance() {
    static MapToolsManager _instance;
    return _instance;
  }

  // False if a tool with the same identifier is there already
  bool registerMapTool(const std::shared_ptr<IMapTool>& tool);
  // Removes a tool, choosing the first tool instead if it was the chosen one
  void removeMapTool(std::string_view identifier);

  bool setCurrentTool(std::string_view identifier);
  [[nodiscard]] std::string_view currentToolId() const { return m_currentTool ? m_currentTool->identifier() : std::string_view{}; }
  [[nodiscard]] const std::shared_ptr<IMapTool>& currentTool() const { return m_currentTool; }
  [[nodiscard]] std::shared_ptr<IMapTool> tool(std::string_view identifier) const;
  [[nodiscard]] const std::vector<std::shared_ptr<IMapTool>>& tools() const { return m_tools; }

  // After a tool is added, and before one is removed
  rpgmutils::signal<void(IMapTool*)>& toolAdded() { return m_toolAdded; }
  rpgmutils::signal<void(IMapTool*)>& toolRemoved() { return m_toolRemoved; }

protected:
  MapToolsManager();

private:
  std::vector<std::shared_ptr<IMapTool>> m_tools;
  std::shared_ptr<IMapTool> m_currentTool;
  rpgmutils::signal<void(IMapTool*)> m_toolAdded;
  rpgmutils::signal<void(IMapTool*)> m_toolRemoved;
};
