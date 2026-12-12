#include "Editor/Scripting/Plugins/PluginLog.hpp"

#include "Editor/Scripting/Plugins/PluginHost.hpp"
#include "Utils/Log.hpp"

#include <chrono>
#include <format>

const char* PluginLog::toString(const Level level) {
  switch (level) {
  case Level::Info:
    return "Info";
  case Level::Warning:
    return "Warning";
  case Level::Error:
    return "Error";
  }
  return "?";
}

const char* PluginLog::toString(const Source source) {
  switch (source) {
  case Source::Compile:
    return "Compile";
  case Source::Resolve:
    return "Resolve";
  case Source::Runtime:
    return "Runtime";
  case Source::Script:
    return "Script";
  }
  return "?";
}

void PluginLog::add(Entry entry) {
  ++m_revision;
  if (!m_entries.empty()) {
    Entry& last = m_entries.back();
    if (last.level == entry.level && last.source == entry.source && last.plugin == entry.plugin && last.message == entry.message && last.location == entry.location) {
      ++last.repeats;
      return;
    }
  }
  if (m_entries.size() >= MaxEntries) {
    --m_counts[static_cast<int>(m_entries.front().level)];
    m_entries.pop_front();
  }
  const auto now = std::chrono::zoned_time(std::chrono::current_zone(), std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));
  entry.time = std::format("{:%H:%M:%S}", now);
  entry.id = m_nextId++;
  ++m_counts[static_cast<int>(entry.level)];
  // Into the editor's log file too, as PLUGIN, with the plugin and where
  constexpr spdlog::level::level_enum levels[]{spdlog::level::info, spdlog::level::warn, spdlog::level::err};
  const std::string where = entry.location.valid() ? std::format(" ({}:{})", displayPath(entry.location.section), entry.location.line) : "";
  ::Log::logger(::Log::Source::Plugin).log(levels[static_cast<int>(entry.level)], "{}{}{}{}", entry.plugin, entry.plugin.empty() ? "" : ": ", entry.message, where);
  m_entries.push_back(std::move(entry));
}

void PluginLog::add(const Level level, const Source source, std::string plugin, std::string message, ScriptLocation location) {
  add(Entry{.level = level, .source = source, .plugin = std::move(plugin), .message = std::move(message), .location = std::move(location)});
}

void PluginLog::clear() {
  m_entries.clear();
  m_counts[0] = m_counts[1] = m_counts[2] = 0;
  ++m_revision;
}

void PluginLog::addFromScript(const Level level, const std::string& message) { add(level, Source::Script, PluginHost::runningPlugin(), message, PluginHost::runningLocation()); }

std::string PluginLog::displayPath(const std::string& section) const {
  if (!m_baseDirectory.empty() && section.starts_with(m_baseDirectory)) {
    std::string relative = section.substr(m_baseDirectory.size());
    while (!relative.empty() && (relative.front() == '/' || relative.front() == '\\')) {
      relative.erase(relative.begin());
    }
    return relative;
  }
  return section;
}
