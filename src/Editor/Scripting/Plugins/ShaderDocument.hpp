#ifndef ORE_SHADER_DOCUMENT_HPP
#define ORE_SHADER_DOCUMENT_HPP

#include "glacier/render/ImageEffect.hpp"
#include "Utils/AtomicFile.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace editor {
class ShaderDocument {
public:
  enum class Error : std::uint8_t {
    None,
    Read,
    Empty,
    Binary,
    TooLarge,
    Write,
  };

  static constexpr auto MAX_BYTES = glacier::render::ImageEffect::MAX_SOURCE_BYTES;

  [[nodiscard]] const std::string& source() const {
    return m_source;
  }

  [[nodiscard]] const std::string& name() const {
    return m_name;
  }

  void reset(std::string source) {
    m_source = std::move(source);
    m_name = "channel.glsl";
  }

  // A draft need not compile, but the editor must be able to reopen it.
  [[nodiscard]] static Error validate(std::string_view source) {
    if (source.size() > MAX_BYTES) {
      return Error::TooLarge;
    }

    if (source.empty()) {
      return Error::Empty;
    }

    return source.contains('\0') ? Error::Binary : Error::None;
  }

  [[nodiscard]] Error open(const std::filesystem::path& path) {
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error)) {
      return Error::Read;
    }

    const auto size = std::filesystem::file_size(path, error);
    if (error) {
      return Error::Read;
    }

    if (size > MAX_BYTES) {
      return Error::TooLarge;
    }

    std::ifstream file(path, std::ios::binary);
    std::string text(static_cast<std::size_t>(size), '\0');
    if (!file.read(text.data(), static_cast<std::streamsize>(text.size())) || file.peek() != std::char_traits<char>::eof() || file.bad()) {
      return Error::Read;
    }

    if (const auto result = validate(text); result != Error::None) {
      return result;
    }

    m_source = std::move(text);
    m_name = path.filename().string();
    return Error::None;
  }

  [[nodiscard]] Error save(const std::filesystem::path& path, std::string_view source) {
    if (const auto result = validate(source); result != Error::None) {
      return result;
    }

    if (!rpgm::writeFileAtomic(path, source, rpgm::AtomicFile::Mode::Create)) {
      return Error::Write;
    }

    m_source = source;
    m_name = path.filename().string();
    return Error::None;
  }

private:
  std::string m_source;
  std::string m_name;
};
} // namespace editor

#endif
