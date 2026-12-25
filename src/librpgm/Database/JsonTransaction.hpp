#pragma once

#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <utility>

namespace rpgm {
// Keep the original bytes and parsed value together. Readers can validate a
// candidate without changing the last committed snapshot on any failure.
class JsonTransaction {
public:
  using Json = nlohmann::ordered_json;
  JsonTransaction() = default;

  JsonTransaction(Json value, std::string source)
  : m_value(std::move(value))
  , m_source(std::move(source)) {}

  [[nodiscard]] const std::string& source() const {
    return m_source;
  }

  template <class Validate>
  bool read(const std::filesystem::path& file, Validate validate) {
    std::ifstream input(file, std::ios::binary | std::ios::ate);
    const auto size = input.tellg();
    if (size <= 0) {
      return false;
    }

    std::string bytes(static_cast<size_t>(size), '\0');
    input.seekg(0);
    if (!input.read(bytes.data(), size) || input.peek() != std::char_traits<char>::eof() || input.bad() || bytes.find('\0') != std::string::npos) {
      return false;
    }

    auto candidate = Json::parse(bytes, nullptr, false);
    if (candidate.is_discarded() || !validate(std::as_const(candidate))) {
      return false;
    }

    m_value.swap(candidate);
    m_source.swap(bytes);
    return true;
  }

  [[nodiscard]] const Json& value() const {
    return m_value;
  }

  [[nodiscard]] std::string takeSource() {
    return std::move(m_source);
  }

private:
  Json m_value;
  std::string m_source;
};
} // namespace rpgm
