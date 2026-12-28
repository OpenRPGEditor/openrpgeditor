#ifndef ORE_APPLICATION_LICENSE_HPP
#define ORE_APPLICATION_LICENSE_HPP

#include "glacier/core/Resource.hpp"
#include <string>
#include <string_view>

namespace editor {
[[nodiscard]] inline std::string readApplicationText(std::string_view path) {
  const auto bytes = glacier::Resource::read(path);
  return bytes ? std::string(bytes->begin(), bytes->end()) : std::string{};
}

[[nodiscard]] inline const std::string& applicationDisclaimer() {
  static const auto text = readApplicationText(":/assets/DISCLAIMER");
  return text;
}

[[nodiscard]] inline const std::string& applicationLicense() {
  static const auto text = readApplicationText(":/assets/LICENSE");
  return text;
}
} // namespace editor

#endif
