#include "Utils/Log.hpp"

#include <atomic>
#include <memory>

namespace rpgm {
namespace {
std::atomic<std::shared_ptr<const LogHook>> s_hook;
}

void setLogHook(LogHook hook) {
  s_hook.store(hook ? std::make_shared<const LogHook>(std::move(hook)) : nullptr);
}

void logMessage(LogLevel level, std::string_view message) {
  if (const auto hook = s_hook.load()) {
    (*hook)(level, message);
  }
}
} // namespace rpgm
