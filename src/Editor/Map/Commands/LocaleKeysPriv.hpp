#ifndef ORE_LOCALE_KEYS_PRIV_HPP
#define ORE_LOCALE_KEYS_PRIV_HPP

#include <string_view>

namespace editor::localeKeys {
inline std::string_view trim(std::string_view line) {
  constexpr std::string_view spaces = " \t\r";
  const auto first = line.find_first_not_of(spaces);
  if (first == std::string_view::npos) {
    return {};
  }

  return line.substr(first, line.find_last_not_of(spaces) - first + 1);
}

inline std::string_view takeLine(std::string_view& input) {
  const auto end = input.find('\n');
  const auto key = trim(input.substr(0, end));
  input.remove_prefix(end == std::string_view::npos ? input.size() : end + 1);
  return key;
}

inline bool valid(std::string_view key) {
  return !key.empty() && key == trim(key) && key.find_first_of("{}\r\n") == std::string_view::npos && !key.contains('\0');
}
} // namespace editor::localeKeys

#endif
