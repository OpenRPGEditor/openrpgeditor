#pragma once

#include <array>
#include <atomic>
#include <charconv>
#include <format>
#include <string>
#include <string_view>
#include <utility>

// The host can replace or clear the translator at any time. Each lookup owns
// its result, so reloading a catalog cannot invalidate an existing command.
namespace ore::i18n {
using Translator = std::string (*)(std::string_view);
inline std::atomic<Translator> translator{};
inline void setTranslator(Translator callback) noexcept { translator.store(callback); }

// Legacy applications can still supply their original C-string lookup.
using Lookup = const char* (*)(const char*);
inline Lookup lookup{};
inline std::string translate(std::string_view source) {
  if (const auto callback = translator.load())
    return callback(source);
  std::string key(source);
  if (lookup)
    if (const auto* value = lookup(key.c_str()))
      return value;
  return key;
}

namespace detail {
// Catalogs can reorder arguments. Accept only plain fields and escaped braces,
// and fall back to the checked source format if a field was lost or corrupted.
template <size_t Count>
bool validFields(std::string_view pattern) {
  std::array<bool, Count> used{};
  size_t next = 0;
  bool numbered = false;
  while (!pattern.empty()) {
    const auto start = pattern.find_first_of("{}");
    if (start == std::string_view::npos)
      break;
    pattern.remove_prefix(start);
    if (pattern.starts_with("{{") || pattern.starts_with("}}")) {
      pattern.remove_prefix(2);
      continue;
    }
    if (pattern.front() != '{')
      return false;
    const auto end = pattern.find('}');
    if (end == std::string_view::npos)
      return false;
    const auto field = pattern.substr(1, end - 1);
    size_t index{};
    if (field.empty()) {
      if (numbered)
        return false;
      index = next++;
    } else {
      if (next || (field.size() > 1 && field.front() == '0'))
        return false;
      numbered = true;
      const auto last = field.data() + field.size();
      const auto [ptr, error] = std::from_chars(field.data(), last, index);
      if (error != std::errc{} || ptr != last)
        return false;
    }
    if (index >= Count)
      return false;
    used[index] = true;
    pattern.remove_prefix(end + 1);
  }
  for (bool present : used)
    if (!present)
      return false;
  return true;
}
} // namespace detail
} // namespace ore::i18n

inline std::string tr(std::string_view source) { return ore::i18n::translate(source); }

template <typename... Args>
inline std::string trFormat(std::format_string<Args...> source, Args&&... args) {
  const auto translated = ore::i18n::translate(source.get());
  if (translated == source.get() || !ore::i18n::detail::validFields<sizeof...(Args)>(translated))
    return std::format(source, std::forward<Args>(args)...);
  return std::vformat(translated, std::make_format_args(args...));
}

#define trNOOP(S) ::ore::i18n::translate(S)
#define trENUM(S, X) X
#define trENUMAlt(S, X) X
