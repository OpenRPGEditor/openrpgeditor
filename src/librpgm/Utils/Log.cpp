#include "Utils/Log.hpp"

#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/dist_sink.h>
#include <spdlog/sinks/ringbuffer_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>

#include <array>
#include <fstream>
#include <mutex>

namespace Log {
namespace {

constexpr auto ConsolePattern = "%^[%T] [%n] [%l] %v%$";
constexpr auto FilePattern = "[%Y-%m-%d %T.%e] [%n] [%l] %v";
// What's kept from before the file is opened
constexpr std::size_t EarlyMessages = 1024;

/**
 * The sinks every source writes to: one distributing sink, holding the console and, until the file is opened, a ring
 * buffer of what's been logged; then the file in its place.
 */
struct Logging {
  Logging()
  : sinks(std::make_shared<spdlog::sinks::dist_sink_mt>())
  , early(std::make_shared<spdlog::sinks::ringbuffer_sink_mt>(EarlyMessages)) {
    auto console = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    console->set_pattern(ConsolePattern);
    early->set_pattern(FilePattern);
    sinks->add_sink(console);
    sinks->add_sink(early);

    for (std::size_t i = 0; i < loggers.size(); ++i) {
      loggers[i] = std::make_shared<spdlog::logger>(std::string(identifier(static_cast<Source>(i))), sinks);
      loggers[i]->set_level(level);
      loggers[i]->flush_on(spdlog::level::warn);
    }
    // spdlog::info() and the like log as the editor
    spdlog::set_default_logger(loggers[static_cast<std::size_t>(Source::APP)]);
  }

  std::shared_ptr<spdlog::sinks::dist_sink_mt> sinks;
  std::shared_ptr<spdlog::sinks::ringbuffer_sink_mt> early;
  std::shared_ptr<spdlog::sinks::basic_file_sink_mt> file;
  std::array<std::shared_ptr<spdlog::logger>, static_cast<std::size_t>(Source::Count)> loggers;
  spdlog::level::level_enum level{spdlog::level::debug};
  std::mutex mutex;
};

Logging& logging() {
  static Logging instance;
  return instance;
}

} // namespace

std::string_view identifier(const Source source) {
  switch (source) {
  case Source::RPGM:
    return "RPGM";
  case Source::APP:
    return "APP";
  case Source::Script:
    return "SCRIPT";
  case Source::Plugin:
    return "PLUGIN";
  case Source::Count:
    break;
  }
  return "?";
}

spdlog::logger& logger(const Source source) { return *logging().loggers[static_cast<std::size_t>(source)]; }

bool openFile(const std::filesystem::path& file) {
  Logging& state = logging();
  std::scoped_lock lock(state.mutex);
  if (state.file) {
    state.sinks->remove_sink(state.file);
    state.file.reset();
  }
  try {
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    {
      // What was logged before, first
      std::ofstream out(file, std::ios::trunc);
      if (state.early) {
        for (const std::string& line : state.early->last_formatted()) {
          out << line;
        }
      }
    }
    state.file = std::make_shared<spdlog::sinks::basic_file_sink_mt>(file.string(), false);
    state.file->set_pattern(FilePattern);
  } catch (const spdlog::spdlog_ex& e) {
    logger(Source::APP).error("Couldn't open the log file {}: {}", file.string(), e.what());
    return false;
  }
  state.sinks->add_sink(state.file);
  if (state.early) {
    state.sinks->remove_sink(state.early);
    state.early.reset();
  }
  return true;
}

std::filesystem::path filePath() {
  Logging& state = logging();
  std::scoped_lock lock(state.mutex);
  return state.file ? std::filesystem::path(state.file->filename()) : std::filesystem::path{};
}

void setLevel(const spdlog::level::level_enum level) {
  Logging& state = logging();
  state.level = level;
  for (const auto& logger : state.loggers) {
    logger->set_level(level);
  }
}

} // namespace Log
