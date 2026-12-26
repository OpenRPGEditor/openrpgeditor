#pragma once

#include <format>
#include <functional>
#include <string_view>
#include <utility>

namespace rpgm {
enum class LogLevel {
  Trace,
  Debug,
  Info,
  Warning,
  Error,
  Critical
};

using LogHook = std::function<void(LogLevel, std::string_view)>;

// Messages are borrowed for the duration of the callback. An empty hook disables logging.
void setLogHook(LogHook hook);
void logMessage(LogLevel level, std::string_view message);

template <typename... Args>
void log(LogLevel level, std::format_string<Args...> format, Args&&... args) {
  logMessage(level, std::format(format, std::forward<Args>(args)...));
}
} // namespace rpgm

#if DEBUG && !defined(RPGM_DEACTIVATE_LOGGING)
#define RPGM_TRACE(...) ::rpgm::log(::rpgm::LogLevel::Trace, __VA_ARGS__)
#define RPGM_DEBUG(...) ::rpgm::log(::rpgm::LogLevel::Debug, __VA_ARGS__)
#else
#define RPGM_TRACE(...)
#define RPGM_DEBUG(...)
#endif

#ifndef RPGM_DEACTIVATE_LOGGING
#define RPGM_INFO(...) ::rpgm::log(::rpgm::LogLevel::Info, __VA_ARGS__)
#define RPGM_WARN(...) ::rpgm::log(::rpgm::LogLevel::Warning, __VA_ARGS__)
#define RPGM_ERROR(...) ::rpgm::log(::rpgm::LogLevel::Error, __VA_ARGS__)
#define RPGM_FATAL(...) ::rpgm::log(::rpgm::LogLevel::Critical, __VA_ARGS__)
#else
#define RPGM_INFO(...)
#define RPGM_WARN(...)
#define RPGM_ERROR(...)
#define RPGM_FATAL(...)
#endif
