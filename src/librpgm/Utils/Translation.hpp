#ifndef RPGM_TRANSLATION_HPP
#define RPGM_TRANSLATION_HPP

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

// The host can replace or clear the translator at any time. Each lookup owns
// its result, so reloading a catalog cannot invalidate an existing command.
namespace rpgm::i18n {
using Translator = std::string (*)(std::string_view);
using Lookup = const char* (*)(const char*);

namespace detail {
template <typename Callback>
std::atomic<Callback>& hook() noexcept {
  static std::atomic<Callback> callback{};
  return callback;
}
} // namespace detail

inline void setTranslator(Translator callback) noexcept {
  detail::hook<Translator>().store(callback);
}

inline void setLookup(Lookup callback) noexcept {
  detail::hook<Lookup>().store(callback);
}

inline std::string translate(std::string_view source) {
  if (const auto callback = detail::hook<Translator>().load()) {
    return callback(source);
  }

  std::string key(source);
  if (const auto lookup = detail::hook<Lookup>().load()) {
    if (const auto* value = lookup(key.c_str())) {
      return value;
    }
  }

  return key;
}

namespace detail {
// Catalogs can reorder arguments. Accept only plain fields and escaped braces,
// and fall back to the checked source format if a field was lost or corrupted.
template <std::size_t Count>
bool validFields(std::string_view pattern) {
  std::array<bool, Count> used{};
  std::size_t next = 0;
  bool numbered = false;
  while (!pattern.empty()) {
    const auto start = pattern.find_first_of("{}");
    if (start == std::string_view::npos) {
      break;
    }
    pattern.remove_prefix(start);
    if (pattern.starts_with("{{") || pattern.starts_with("}}")) {
      pattern.remove_prefix(2);
      continue;
    }
    if (pattern.front() != '{') {
      return false;
    }
    const auto end = pattern.find('}');
    if (end == std::string_view::npos) {
      return false;
    }
    const auto field = pattern.substr(1, end - 1);
    std::size_t index{};
    if (field.empty()) {
      if (numbered) {
        return false;
      }
      index = next++;
    } else {
      if (next != 0 || (field.size() > 1 && field.front() == '0')) {
        return false;
      }
      numbered = true;
      const auto* const last = field.data() + field.size();
      const auto [ptr, error] = std::from_chars(field.data(), last, index);
      if (error != std::errc{} || ptr != last) {
        return false;
      }
    }
    if (index >= Count) {
      return false;
    }
    used[index] = true;
    pattern.remove_prefix(end + 1);
  }
  return std::ranges::all_of(used, [](bool present) {
    return present;
  });
}
} // namespace detail

inline std::string tr(std::string_view source) {
  return rpgm::i18n::translate(source);
}

template <typename... Args>
inline std::string trFormat(std::format_string<Args...> source, Args&&... args) {
  const auto translated = rpgm::i18n::translate(source.get());
  if (translated == source.get() || !rpgm::i18n::detail::validFields<sizeof...(Args)>(translated)) {
    return std::format(source, std::forward<Args>(args)...);
  }
  return std::vformat(translated, std::make_format_args(args...));
}

} // namespace rpgm::i18n

#define trNOOP(S) ::rpgm::i18n::translate(S)
#define trENUM(S, X) X
#define trENUMAlt(S, X) X
#endif
