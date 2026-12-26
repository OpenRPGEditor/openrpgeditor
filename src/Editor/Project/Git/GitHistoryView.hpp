#pragma once

#include "Editor/Project/Git/GitGraph.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <span>

namespace editor::git {
class GitHistoryView {
public:
  void populate(glacier::TableView& table, std::span<const Commit> commits);
  void paint(glacier::render::Renderer& renderer, const glacier::Theme& theme, const glacier::TableView& table, std::span<const Commit> commits) const;

private:
  int m_lanes{};
};
} // namespace editor::git
