#pragma once
#include <string>
#include <string_view>

namespace editor {
// Update the current caption so a language switch preserves pending edits.
template <typename Window>
void setModifiedTitle(Window& window, bool modified) {
  constexpr std::string_view marker = " *";
  const auto caption = window.title();
  if (caption.ends_with(marker) == modified) {
    return;
  }

  if (modified) {
    window.setTitle(std::string(caption) + std::string(marker));
  } else {
    window.setTitle(std::string(caption.substr(0, caption.size() - marker.size())));
  }
}
} // namespace editor
