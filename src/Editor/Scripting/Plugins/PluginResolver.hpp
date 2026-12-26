#pragma once

#include "Editor/Scripting/Plugins/PluginInfo.hpp"

#include <map>
#include <string>
#include <vector>

/**
 * Where a plugin stands. The resolver settles everything up to Ready; the plugin manager takes Ready plugins on to
 * Loaded, or to CompileError or LoadError.
 */
enum class PluginStatus {
  Disabled,
  // meta.json couldn't be read, or another plugin has the same identifier
  InvalidManifest,
  // A dependency it needs isn't installed, or is disabled
  MissingDependency,
  // A dependency it needs is installed, but not in a version it accepts
  VersionMismatch,
  // It depends on itself through other plugins
  DependencyCycle,
  // A dependency it needs couldn't be loaded
  Blocked,
  // A library no enabled plugin uses, so it isn't loaded
  NotNeeded,
  Ready,
  Loaded,
  CompileError,
  // It built, but couldn't be started: no EditorPlugin class, or an exception in its constructor or onLoad
  LoadError,
};

const char* toString(PluginStatus status);

[[nodiscard]] inline bool isFailure(const PluginStatus status) {
  return status != PluginStatus::Disabled && status != PluginStatus::NotNeeded && status != PluginStatus::Ready && status != PluginStatus::Loaded;
}

/**
 * The identifier of the core library, which holds EditorPlugin. Every plugin of type "plugin" depends on it, whether
 * or not it says so; saying so lets it ask for a version.
 */
inline constexpr const char* CORE_LIBRARY_IDENTIFIER = "ore.core";

/**
 * A plugin linked against another: the dependency's shared types and functions and [export] functions are declared
 * in the plugin when it's built.
 */
struct PluginLink {
  std::string identifier;
  bool optional{false};
};

struct PluginResolution {
  PluginStatus status{PluginStatus::Ready};
  // Why it isn't Ready, for the plugin manager and the log
  std::string detail;
  // Dependencies it will be linked against, in the order they're declared
  std::vector<PluginLink> links;
  // What the resolver decided that isn't an error: optional dependencies left out, and why
  std::vector<std::string> notes;
};

struct PluginCandidate {
  const PluginInfo* info{nullptr};
  bool enabled{true};
};

struct ResolvedPlugins {
  std::map<std::string, PluginResolution> plugins;
  // Ready plugins, each after everything it links against
  std::vector<std::string> loadOrder;
};

/**
 * Works out which of the installed plugins can be loaded, what each links against, and the order to load them in.
 *
 *  1. Each enabled plugin's dependencies are looked up. A missing, disabled or out-of-range dependency fails the
 *     plugin if it's required, and is left out if it's optional.
 *  2. A plugin whose required dependency failed is Blocked by it; an optional one is left out.
 *  3. Plugins that depend on themselves through others fail as a DependencyCycle, along with what depends on them.
 *  4. Libraries no Ready plugin links against, directly or through other libraries, are NotNeeded.
 *  5. What's left is ordered so every plugin comes after what it links against, by identifier where it doesn't
 *     matter, so the order is the same every time.
 */
ResolvedPlugins resolvePlugins(const std::vector<PluginCandidate>& candidates);
