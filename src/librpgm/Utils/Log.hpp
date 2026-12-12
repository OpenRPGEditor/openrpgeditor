#pragma once

#include <spdlog/fmt/ostr.h>
#include <spdlog/spdlog.h>

#include <cstddef>
#include <filesystem>
#include <memory>
#include <string_view>

/**
 * The logger librpgm and the editor share.
 *
 * Each part of the program logs as a source of its own, whose identifier starts each line: RPGM for librpgm, APP
 * for the editor, SCRIPT for what scripts print, and PLUGIN for the plugin log. Every source writes to the same
 * sinks: the console, and one log file, once the editor opens it with openFile(). What's logged before that is kept
 * and written at the top of the file when it's opened.
 */
namespace Log {

enum class Source : std::size_t {
  RPGM,
  APP,
  Script,
  Plugin,
  Count,
};

// The identifier a source's lines start with
std::string_view identifier(Source source);

spdlog::logger& logger(Source source);

/**
 * Starts writing to @p file, replacing what it held, beginning with what was logged before it was opened. Logging
 * goes on to the console alone if it can't be opened.
 */
bool openFile(const std::filesystem::path& file);
[[nodiscard]] std::filesystem::path filePath();

void setLevel(spdlog::level::level_enum level);

} // namespace Log

#ifndef ORE_DEACTIVATE_LOGGING

#if DEBUG
#define RPGM_TRACE(...) ::Log::logger(::Log::Source::RPGM).trace(__VA_ARGS__)
#define RPGM_DEBUG(...) ::Log::logger(::Log::Source::RPGM).debug(__VA_ARGS__)
#define APP_TRACE(...) ::Log::logger(::Log::Source::APP).trace(__VA_ARGS__)
#define APP_DEBUG(...) ::Log::logger(::Log::Source::APP).debug(__VA_ARGS__)
#else
#define RPGM_TRACE(...)
#define RPGM_DEBUG(...)
#define APP_TRACE(...)
#define APP_DEBUG(...)
#endif

#define RPGM_INFO(...) ::Log::logger(::Log::Source::RPGM).info(__VA_ARGS__)
#define RPGM_WARN(...) ::Log::logger(::Log::Source::RPGM).warn(__VA_ARGS__)
#define RPGM_ERROR(...) ::Log::logger(::Log::Source::RPGM).error(__VA_ARGS__)
#define RPGM_FATAL(...) ::Log::logger(::Log::Source::RPGM).critical(__VA_ARGS__)

#define APP_INFO(...) ::Log::logger(::Log::Source::APP).info(__VA_ARGS__)
#define APP_WARN(...) ::Log::logger(::Log::Source::APP).warn(__VA_ARGS__)
#define APP_ERROR(...) ::Log::logger(::Log::Source::APP).error(__VA_ARGS__)
#define APP_FATAL(...) ::Log::logger(::Log::Source::APP).critical(__VA_ARGS__)

#else

#define RPGM_TRACE(...)
#define RPGM_DEBUG(...)
#define RPGM_INFO(...)
#define RPGM_WARN(...)
#define RPGM_ERROR(...)
#define RPGM_FATAL(...)
#define APP_TRACE(...)
#define APP_DEBUG(...)
#define APP_INFO(...)
#define APP_WARN(...)
#define APP_ERROR(...)
#define APP_FATAL(...)

#endif
