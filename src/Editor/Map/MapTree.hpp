#pragma once
#include "glacier/widgets/containers/WidgetType.hpp"

#include "Editor/Map/MapTreeDocument.hpp"
#include "Editor/Project/Project.hpp"
#include <algorithm>
#include <unordered_map>

namespace editor {
class MapTree : public glacier::TreeView {
public:
  static constexpr glacier::WidgetType DESIGNER_TYPE{.name = "MapTree", .category = "Maps", .baseClass = "TreeView", .customRendering = false};

  void populate(const Project& project, const std::vector<bool>& visible = {}, bool revealMatches = false, const MapTreeDocument* document = nullptr) {
    clear();
    m_indices.clear();
    auto& resources = *ResourceManager::instance();
    const auto mapIcon = resources.loadEditorTexture("icons/editor/map-sheet.svg");
    auto& root = addRootItem(project.displayTitle(), resources.loadEditorTexture("icons/editor/package.svg"));
    root.draggable = false;
    std::unordered_map<int, std::vector<int>> children;
    for (int i = 0; i < int(project.maps.size()); ++i) {
      if (visible.empty() || visible[i]) {
        children[project.maps[i].parentId].push_back(i);
      }
    }

    std::vector<bool> visited(project.maps.size());
    const auto append = [&](auto&& self, glacier::TreeNode& node, int id) -> void {
      auto it = children.find(id);
      if (it == children.end()) {
        return;
      }

      std::ranges::stable_sort(it->second, {}, [&](int index) {
        return project.maps[index].order;
      });

      for (int index : it->second) {
        if (visited[index]) {
          continue;
        }

        visited[index] = true;
        const auto& map = project.maps[index];
        auto& child = node.children.emplace_back(map.name, revealMatches || map.expanded, std::vector<glacier::TreeNode>{});
        child.icon = mapIcon;
        if (document && project.extensionsEnabled) {
          const auto state = document->state(map.id);
          if (state == MapStateType::WorkInProgress) {
            child.labelColor = glacier::Color::fromHex(0xe95757);
          } else if (state == MapStateType::LowPriority) {
            child.labelColor = glacier::Color::fromHex(0xe08a36);
          }
        }

        m_indices.push_back(index);
        self(self, child, map.id);
      }
    };

    append(append, root, 0);
    // Keep orphaned or cyclic records reachable for repair.
    for (int i = 0; i < int(project.maps.size()); ++i) {
      if (!visited[i] && (visible.empty() || visible[i])) {
        root.children.push_back({project.maps[i].name, true, {}});
        root.children.back().icon = mapIcon;
        m_indices.push_back(i);
      }
    }
  }

  [[nodiscard]] const std::vector<int>& orderedIndices() const {
    return m_indices;
  }

  void centerSelection() {
    m_center = true;
  }

  int mapIndex(int row) {
    return lookup(row, -1);
  }

  int rowForMap(int index) {
    return lookup(-1, index);
  }

protected:
  void paint(glacier::render::Renderer& renderer, const glacier::Theme& theme) override {
    if (std::exchange(m_center, false)) {
      centerRow(selectedRow());
    }

    TreeView::paint(renderer, theme);
  }

private:
  bool m_center{};

  int lookup(int row, int index) {
    int visible = 0;
    size_t next = 0;
    int result = -1;
    const auto visit = [&](auto&& self, const glacier::TreeNode& node, bool expanded) -> void {
      for (const auto& child : node.children) {
        if (next == m_indices.size()) {
          return;
        }

        const int current = m_indices[next++];
        if (expanded) {
          ++visible;
          if (visible == row) {
            result = current;
          }

          if (current == index) {
            result = visible;
          }
        }

        self(self, child, expanded && child.expanded);
      }
    };

    if (!roots().empty()) {
      visit(visit, roots().front(), roots().front().expanded);
    }

    return result;
  }

  std::vector<int> m_indices;
};
} // namespace editor
