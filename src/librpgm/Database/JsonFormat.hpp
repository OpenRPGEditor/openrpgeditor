#pragma once

#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <utility>

namespace rpgm {
struct JsonFormat {
  static constexpr int skDefaultIndent = 4;
  static constexpr int skCompact = -1;

  int indent{skDefaultIndent};
  bool minify{};
};

using JsonFormatHook = std::function<JsonFormat(const std::filesystem::path&)>;

namespace detail {
inline auto& jsonFormatHook() {
  static std::atomic<std::shared_ptr<const JsonFormatHook>> hook;
  return hook;
}
} // namespace detail

// Keep the callback alive during a lookup even if the host changes it.
inline void setJsonFormatHook(JsonFormatHook hook) {
  detail::jsonFormatHook().store(hook ? std::make_shared<const JsonFormatHook>(std::move(hook)) : nullptr);
}

[[nodiscard]] inline int jsonIndent(const std::filesystem::path& file) {
  const auto hook = detail::jsonFormatHook().load();
  const auto format = hook ? (*hook)(file) : JsonFormat{};
  if (format.minify) {
    return JsonFormat::skCompact;
  }

  return format.indent > 0 ? format.indent : JsonFormat::skDefaultIndent;
}
} // namespace rpgm
