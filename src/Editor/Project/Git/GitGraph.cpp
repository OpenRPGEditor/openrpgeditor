#include "Editor/Project/Git/GitGraph.hpp"

#include <map>
#include <set>
#include <string_view>
#include <vector>

namespace editor::git {
void layoutGraph(std::vector<Commit>& history) {
  std::map<std::string_view, int> pending;
  std::set<int> active;
  std::set<int> vacant;
  int nextLane{};
  const auto allocate = [&] {
    if (vacant.empty()) {
      return nextLane++;
    }

    const auto first = vacant.begin();
    const int lane = *first;
    vacant.erase(first);
    return lane;
  };

  for (auto& commit : history) {
    auto& row = commit.graph;
    row = {};
    const auto current = pending.extract(commit.id);
    row.incoming = !current.empty();
    row.lane = row.incoming ? current.mapped() : allocate();
    active.erase(row.lane);
    row.through.assign(active.begin(), active.end());

    // Only join edges that target the very same parent. Keep the first
    // parent in this lane unless another branch already leads to it.
    for (const auto& parent : commit.parents) {
      const auto [target, added] = pending.try_emplace(parent);
      if (added) {
        target->second = row.outgoing.empty() ? row.lane : allocate();
        active.insert(target->second);
      }

      row.outgoing.push_back(target->second);
    }

    if (!active.contains(row.lane)) {
      vacant.insert(row.lane);
    }
  }

  if (!history.empty()) {
    history.back().graph.continues = !pending.empty();
  }
}
} // namespace editor::git
