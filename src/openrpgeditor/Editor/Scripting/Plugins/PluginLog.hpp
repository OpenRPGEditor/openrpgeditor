#pragma once

#include <cstddef>
#include <deque>
#include <string>
#include <vector>

/**
 * A place in a script: the section is the script file's path, as it was built.
 */
struct ScriptLocation {
  std::string section;
  int line{0};
  int column{0};

  [[nodiscard]] bool valid() const { return !section.empty() && line > 0; }
  bool operator==(const ScriptLocation&) const = default;
};

struct ScriptStackFrame {
  std::string function;
  ScriptLocation location;
};

/**
 * What plugins, the compiler, the plugin manager and the debugger report, for the Plugin Log.
 *
 * The log belongs to the plugin manager and keeps the newest MaxEntries entries: a plugin that logs every frame, or
 * throws every frame, pushes the oldest out rather than growing it for as long as the editor runs. A message repeated
 * from the same place straight after is counted on the entry it repeats rather than added again.
 */
class PluginLog {
public:
  enum class Level { Info, Warning, Error };
  /**
   * Where a message came from:
   *
   *   Compile   the compiler, building a plugin
   *   Resolve   the plugin manager, working out what can be loaded
   *   Runtime   a script exception, or a script stopped by the debugger or for taking too long
   *   Script    a plugin's own log::info, log::warn and log::error
   */
  enum class Source { Compile, Resolve, Runtime, Script };

  struct Entry {
    Level level{Level::Info};
    Source source{Source::Script};
    // The plugin's identifier, or empty for the editor itself
    std::string plugin;
    std::string message;
    ScriptLocation location;
    // For runtime errors, innermost first
    std::vector<ScriptStackFrame> callStack;
    std::string time;
    int repeats{1};
    // Unique while the editor runs, so a view can tell entries apart as old ones are dropped
    std::size_t id{0};
  };

  static constexpr std::size_t MaxEntries = 2000;

  void add(Entry entry);
  void add(Level level, Source source, std::string plugin, std::string message, ScriptLocation location = {});
  void clear();

  [[nodiscard]] const std::deque<Entry>& entries() const { return m_entries; }
  [[nodiscard]] int count(const Level level) const { return m_counts[static_cast<int>(level)]; }
  /**
   * Goes up whenever an entry is added, counted again or dropped, so a view of the log knows to look again.
   */
  [[nodiscard]] std::size_t revision() const { return m_revision; }

  // Paths under this folder are shown relative to it
  void setBaseDirectory(std::string directory) { m_baseDirectory = std::move(directory); }
  [[nodiscard]] std::string displayPath(const std::string& section) const;

  /**
   * log::info, log::warn and log::error: logged against the plugin whose script called them, at the line it called
   * them from.
   */
  void scriptInfo(const std::string& message) { addFromScript(Level::Info, message); }
  void scriptWarning(const std::string& message) { addFromScript(Level::Warning, message); }
  void scriptError(const std::string& message) { addFromScript(Level::Error, message); }

  static const char* toString(Level level);
  static const char* toString(Source source);

private:
  void addFromScript(Level level, const std::string& message);

  std::deque<Entry> m_entries;
  int m_counts[3]{};
  std::size_t m_revision{0};
  std::size_t m_nextId{1};
  std::string m_baseDirectory;
};
