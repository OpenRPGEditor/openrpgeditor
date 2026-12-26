#include "Editor/Project/Git/GitHistoryView.hpp"
#include "Editor/Project/Git/GitGraph.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <array>
#include <cstddef>
#include <span>
#include <string>

namespace editor::git {
namespace util = glacier::util;
using glacier::tr;

void GitHistoryView::populate(glacier::TableView& table, std::span<const Commit> commits) {
  table.setHeaders({tr("Graph"), tr("Branch / ID"), tr("Subject")});
  m_lanes = 1;
  for (const auto& entry : commits) {
    m_lanes = util::max(m_lanes, entry.graph.lane + 1);
    for (const int lane : entry.graph.outgoing) {
      m_lanes = util::max(m_lanes, lane + 1);
    }

    std::string label;
    for (const auto& branch : entry.branches) {
      if (!label.empty()) {
        label += ", ";
      }

      label += branch;
    }

    table.addRow({{}, label.empty() ? entry.id.substr(0, 8) : label, entry.subject});
  }

  table.setColumnWidth(0, util::clamp((16.F * static_cast<float>(m_lanes)) + 14.F, 64.F, 132.F));
  table.setColumnWidth(1, 104.F);
}

void GitHistoryView::paint(glacier::render::Renderer& renderer, const glacier::Theme& theme, const glacier::TableView& table, std::span<const Commit> commits) const {
  const int first = table.firstVisibleRow();
  const int end = util::min(static_cast<int>(commits.size()), first + table.visibleRowCount() + 1);
  if (first >= end || m_lanes < 1 || !table.isVisible()) {
    return;
  }

  const auto area = table.geometry();
  const auto top = table.rowRect(first).y;
  const float width = util::min(area.width, table.columnWidth(0));
  if (width <= 8.F || area.bottom() <= top + 1.F) {
    return;
  }

  const float center = area.x + (width * .5F);
  const float step = util::min(16.F, (width - 8.F) / static_cast<float>(m_lanes));
  const auto position = [&](int lane) {
    const float offset = static_cast<float>(lane) - (static_cast<float>(m_lanes - 1) * .5F);
    return center + (step * offset);
  };

  const auto& palette = theme.palette;
  const std::array colors{palette.accentHover, palette.success, palette.warning, palette.danger, palette.textPrimary};
  const auto color = [&](int lane) {
    return colors.at(static_cast<std::size_t>(lane) % colors.size());
  };
  renderer.pushClipRect({center - (width * .5F) + 2.F, top, width - 4.F, area.bottom() - top - 1.F});
  for (int index = first; index < end; ++index) {
    const auto& entry = commits[static_cast<std::size_t>(index)];
    const auto& graph = entry.graph;
    const auto row = table.rowRect(index);
    const float nodeX = position(graph.lane);
    const float nodeY = row.y + (row.height * .5F);
    const float bottom = row.bottom();
    for (const int lane : graph.through) {
      renderer.drawLine({position(lane), row.y}, {position(lane), bottom}, color(lane), 2.F);
    }

    if (graph.incoming) {
      renderer.drawLine({nodeX, row.y}, {nodeX, nodeY}, color(graph.lane), 2.F);
    }

    for (const int lane : graph.outgoing) {
      const float target = position(lane);
      if (lane == graph.lane) {
        renderer.drawLine({nodeX, nodeY}, {nodeX, bottom}, color(lane), 2.F);
      } else {
        const float bend = (nodeY + bottom) * .5F;
        renderer.drawBezier({nodeX, nodeY}, {nodeX, bend}, {target, bend}, {target, bottom}, color(lane), 2.F);
      }
    }

    const float radius = entry.head ? 5.F : 3.5F;
    renderer.drawRectFilled({nodeX - radius, nodeY - radius, radius * 2.F, radius * 2.F}, entry.head ? palette.textPrimary : color(graph.lane), radius);
    if (entry.head || entry.parents.size() > 1) {
      renderer.drawRectFilled({nodeX - 2.F, nodeY - 2.F, 4.F, 4.F}, palette.base, 2.F);
    }
  }

  renderer.popClipRect();
}
} // namespace editor::git
