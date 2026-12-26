#include "Editor/Logging/Log.hpp"
#include "Utils/Log.hpp"

#include <spdlog/sinks/dist_sink.h>
#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/sinks/ringbuffer_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>

#include <array>
#include <fstream>
#include <mutex>

namespace Log {
namespace {

constexpr auto CONSOLE_PATTERN = "%^[%T] [%n] [%l] %v%$";
constexpr auto FILE_PATTERN = "[%Y-%m-%d %T.%e] [%n] [%l] %v";
// What's kept from before the file is opened
constexpr std::size_t EARLY_MESSAGES = 1024;

/**
 * The sinks every source writes to: one distributing sink, holding the console and, until the file is opened, a ring
 * buffer of what's been logged; then the file in its place.
 */
struct Logging {
  Logging()
  : sinks(std::make_shared<spdlog::sinks::dist_sink_mt>())
  , early(std::make_shared<spdlog::sinks::ringbuffer_sink_mt>(EARLY_MESSAGES)) {
    auto console = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    console->set_pattern(CONSOLE_PATTERN);
    early->set_pattern(FILE_PATTERN);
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

  std::ofstream stream;
  std::filesystem::path path;
  std::shared_ptr<spdlog::sinks::dist_sink_mt> sinks;
  std::shared_ptr<spdlog::sinks::ringbuffer_sink_mt> early;
  std::shared_ptr<spdlog::sinks::ostream_sink_mt> file;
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

spdlog::logger& logger(const Source source) {
  return *logging().loggers[static_cast<std::size_t>(source)];
}

bool openFile(const std::filesystem::path& file) {
  Logging& state = logging();
  std::scoped_lock lock(state.mutex);
  if (state.file) {
    state.sinks->remove_sink(state.file);
    state.file.reset();
  }

  state.stream.close();
  state.stream.clear();
  std::error_code error;
  if (file.has_parent_path()) {
    std::filesystem::create_directories(file.parent_path(), error);
  }

  state.stream.open(file, std::ios::trunc);
  if (!state.stream) {
    logger(Source::APP).error("Couldn't open the log file {}", file.string());
    return false;
  }

  if (state.early) {
    for (const auto& line : state.early->last_formatted()) {
      state.stream << line;
    }
  }

  state.path = file;
  state.file = std::make_shared<spdlog::sinks::ostream_sink_mt>(state.stream);
  state.file->set_pattern(FILE_PATTERN);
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
  return state.file ? state.path : std::filesystem::path{};
}

void installLogHook() {
  rpgm::setLogHook([](rpgm::LogLevel level, std::string_view message) {
    constexpr std::array levels{spdlog::level::trace, spdlog::level::debug, spdlog::level::info, spdlog::level::warn, spdlog::level::err, spdlog::level::critical};
    logger(Source::RPGM).log(levels[static_cast<size_t>(level)], "{}", message);
  });
}

void setLevel(const spdlog::level::level_enum level) {
  Logging& state = logging();
  state.level = level;
  for (const auto& logger : state.loggers) {
    logger->set_level(level);
  }
}

} // namespace Log
