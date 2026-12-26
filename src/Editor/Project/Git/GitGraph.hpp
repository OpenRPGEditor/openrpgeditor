#pragma once

#include <string>
#include <vector>

namespace editor::git {
struct GraphRow {
  int lane{};
  bool incoming{};
  std::vector<int> through;
  std::vector<int> outgoing;
  bool continues{};
};

struct Commit {
  std::string id;
  std::string date;
  std::string subject;
  std::vector<std::string> parents;
  std::vector<std::string> branches;
  bool head{};
  GraphRow graph;
};

// The history is topologically ordered, with children before parents.
void layoutGraph(std::vector<Commit>& history);
} // namespace editor::git
