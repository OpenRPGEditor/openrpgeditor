#include "Editor/Scripting/Plugins/PluginResolver.hpp"

#include <algorithm>
#include <format>
#include <functional>
#include <queue>
#include <set>

const char* toString(const PluginStatus status) {
  switch (status) {
  case PluginStatus::Disabled:
    return "Disabled";
  case PluginStatus::InvalidManifest:
    return "Invalid meta.json";
  case PluginStatus::MissingDependency:
    return "Missing dependency";
  case PluginStatus::VersionMismatch:
    return "Version mismatch";
  case PluginStatus::DependencyCycle:
    return "Dependency cycle";
  case PluginStatus::Blocked:
    return "Blocked";
  case PluginStatus::NotNeeded:
    return "Not needed";
  case PluginStatus::Ready:
    return "Ready";
  case PluginStatus::Loaded:
    return "Loaded";
  case PluginStatus::CompileError:
    return "Compile error";
  case PluginStatus::LoadError:
    return "Load error";
  }

  return "?";
}

namespace {
void fail(PluginResolution& resolution, const PluginStatus status, std::string detail) {
  resolution.status = status;
  resolution.detail = std::move(detail);
  resolution.links.clear();
}
} // namespace

ResolvedPlugins resolvePlugins(const std::vector<PluginCandidate>& candidates) {
  ResolvedPlugins result;
  std::map<std::string, const PluginCandidate*> byIdentifier;
  for (const PluginCandidate& candidate : candidates) {
    byIdentifier[candidate.info->identifier] = &candidate;
    result.plugins[candidate.info->identifier].status = candidate.enabled ? PluginStatus::Ready : PluginStatus::Disabled;
  }

  // 1. Look up each enabled plugin's dependencies
  for (const PluginCandidate& candidate : candidates) {
    PluginResolution& resolution = result.plugins[candidate.info->identifier];
    if (resolution.status != PluginStatus::Ready) {
      continue;
    }

    std::vector<PluginDependency> dependencies = candidate.info->dependencies;
    const bool listsCore = std::ranges::any_of(dependencies, [](const PluginDependency& d) {
      return d.identifier == CORE_LIBRARY_IDENTIFIER;
    });

    if (candidate.info->type == PluginInfo::Type::Plugin && !listsCore && candidate.info->identifier != CORE_LIBRARY_IDENTIFIER) {
      dependencies.insert(dependencies.begin(), PluginDependency{CORE_LIBRARY_IDENTIFIER, *VersionRange::parse("*"), false});
    }

    for (const PluginDependency& dependency : dependencies) {
      if (dependency.identifier == candidate.info->identifier) {
        fail(resolution, PluginStatus::DependencyCycle, "depends on itself");
        break;
      }

      const auto found = byIdentifier.find(dependency.identifier);
      const std::string wanted = dependency.range.text() == "*" ? dependency.identifier : std::format("{} {}", dependency.identifier, dependency.range.text());
      std::string problem;
      PluginStatus failure = PluginStatus::MissingDependency;
      if (found == byIdentifier.end()) {
        problem = "which isn't installed";
      } else if (!found->second->enabled) {
        problem = "which is disabled";
      } else if (!dependency.range.contains(found->second->info->version)) {
        problem = std::format("but {} is installed", found->second->info->version.toString());
        failure = PluginStatus::VersionMismatch;
      }

      if (problem.empty()) {
        resolution.links.push_back({dependency.identifier, dependency.optional});
      } else if (dependency.optional) {
        resolution.notes.push_back(std::format("Optional dependency left out: {}, {}", wanted, problem));
      } else {
        fail(resolution, failure, std::format("Needs {}, {}", wanted, problem));
        break;
      }
    }
  }

  // 2. A plugin can't load without a required dependency that can't; an optional one is left out
  const auto propagateFailures = [&] {
    bool changed = true;
    while (changed) {
      changed = false;
      for (auto& [identifier, resolution] : result.plugins) {
        if (resolution.status != PluginStatus::Ready) {
          continue;
        }

        for (auto it = resolution.links.begin(); it != resolution.links.end();) {
          const PluginResolution& target = result.plugins[it->identifier];
          if (!isFailure(target.status)) {
            ++it;
            continue;
          }

          if (it->optional) {
            resolution.notes.push_back(std::format("Optional dependency left out: {} can't be loaded ({})", it->identifier, toString(target.status)));
            it = resolution.links.erase(it);
            continue;
          }

          fail(resolution, PluginStatus::Blocked, std::format("Needs {}, which can't be loaded ({})", it->identifier, toString(target.status)));
          changed = true;
          break;
        }
      }
    }
  };

  propagateFailures();

  // 3. Find cycles: a depth-first search, where reaching a plugin still on the path closes a cycle
  {
    enum class Mark {
      None,
      OnPath,
      Done
    };

    std::map<std::string, Mark> marks;
    std::vector<std::string> path;
    std::map<std::string, std::string> cycles; // identifier -> the cycle it's on
    const std::function<void(const std::string&)> visit = [&](const std::string& identifier) {
      marks[identifier] = Mark::OnPath;
      path.push_back(identifier);
      for (const PluginLink& link : result.plugins[identifier].links) {
        if (result.plugins[link.identifier].status != PluginStatus::Ready) {
          continue;
        }

        if (marks[link.identifier] == Mark::OnPath) {
          const auto start = std::ranges::find(path, link.identifier);
          std::string cycle;
          for (auto it = start; it != path.end(); ++it) {
            cycle += *it + " -> ";
          }

          cycle += link.identifier;
          for (auto it = start; it != path.end(); ++it) {
            cycles.try_emplace(*it, cycle);
          }
        } else if (marks[link.identifier] == Mark::None) {
          visit(link.identifier);
        }
      }

      path.pop_back();
      marks[identifier] = Mark::Done;
    };

    for (const auto& [identifier, resolution] : result.plugins) {
      if (resolution.status == PluginStatus::Ready && marks[identifier] == Mark::None) {
        visit(identifier);
      }
    }

    for (const auto& [identifier, cycle] : cycles) {
      fail(result.plugins[identifier], PluginStatus::DependencyCycle, std::format("Dependency cycle: {}", cycle));
    }

    propagateFailures();
  }

  // 4. Libraries are loaded for the plugins that use them
  {
    std::set<std::string> needed;
    const std::function<void(const std::string&)> need = [&](const std::string& identifier) {
      if (!needed.insert(identifier).second) {
        return;
      }

      for (const PluginLink& link : result.plugins[identifier].links) {
        need(link.identifier);
      }
    };

    for (const auto& [identifier, resolution] : result.plugins) {
      if (resolution.status == PluginStatus::Ready && byIdentifier[identifier]->info->type == PluginInfo::Type::Plugin) {
        need(identifier);
      }
    }

    for (auto& [identifier, resolution] : result.plugins) {
      if (resolution.status == PluginStatus::Ready && !needed.contains(identifier)) {
        resolution.status = PluginStatus::NotNeeded;
        resolution.detail = "No enabled plugin uses it";
        resolution.links.clear();
      }
    }
  }

  // 5. Order what's left: Kahn's algorithm, taking the first ready identifier alphabetically each time
  {
    std::map<std::string, int> waitingOn;
    std::map<std::string, std::vector<std::string>> usedBy;
    for (const auto& [identifier, resolution] : result.plugins) {
      if (resolution.status != PluginStatus::Ready) {
        continue;
      }

      waitingOn[identifier] = static_cast<int>(resolution.links.size());
      for (const PluginLink& link : resolution.links) {
        usedBy[link.identifier].push_back(identifier);
      }
    }

    std::priority_queue<std::string, std::vector<std::string>, std::greater<>> ready;
    for (const auto& [identifier, count] : waitingOn) {
      if (count == 0) {
        ready.push(identifier);
      }
    }

    while (!ready.empty()) {
      std::string identifier = ready.top();
      ready.pop();
      for (const std::string& user : usedBy[identifier]) {
        if (--waitingOn[user] == 0) {
          ready.push(user);
        }
      }

      result.loadOrder.push_back(std::move(identifier));
    }
  }

  return result;
}
