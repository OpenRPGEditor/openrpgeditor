#ifndef ORE_FILENAME_NORMALIZER_HPP
#define ORE_FILENAME_NORMALIZER_HPP

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace editor {
class FilenameNormalizer {
public:
  enum class Kind : std::uint8_t {
    File,
    Directory,
  };

  // The result is relative to the trusted root. Never serialize a local drive or UNC prefix.
  [[nodiscard]] static std::filesystem::path resolve(const std::filesystem::path& root, std::string_view reference, Kind kind = Kind::File);
  [[nodiscard]] static bool renameCase(const std::filesystem::path& root, std::string_view from, std::string_view to);
  [[nodiscard]] static std::filesystem::path asset(const std::filesystem::path& root, std::string_view reference, std::string_view extension);
  [[nodiscard]] static std::filesystem::path path(std::string_view utf8);
  [[nodiscard]] static std::string text(const std::filesystem::path& file);
};
} // namespace editor

#endif
