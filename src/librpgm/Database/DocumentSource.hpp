#ifndef RPGM_DATABASE_DOCUMENT_SOURCE_HPP
#define RPGM_DATABASE_DOCUMENT_SOURCE_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <ios>
#include <string>
#include <string_view>
#include <system_error>

namespace rpgm {
// Check a transaction's original bytes without parsing or allocating a second document.
[[nodiscard]] inline bool matchesSource(const std::filesystem::path& path, std::string_view source) {
  std::error_code error;
  if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(path, error)) || error) {
    return false;
  }

  constexpr std::size_t blockSize = 16384;
  std::array<char, blockSize> buffer{};
  std::ifstream input(path, std::ios::binary);
  while (!source.empty()) {
    const auto count = std::min(source.size(), buffer.size());
    if (!input.read(buffer.data(), static_cast<std::streamsize>(count)) || !source.starts_with(std::string_view(buffer.data(), count))) {
      return false;
    }

    source.remove_prefix(count);
  }

  return input.peek() == std::char_traits<char>::eof() && input.eof() && !input.bad();
}
} // namespace rpgm

#endif
