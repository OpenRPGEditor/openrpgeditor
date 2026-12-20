#pragma once

#include <filesystem>

namespace glacier {
struct Theme;
namespace render {
class Renderer;
}
} // namespace glacier

namespace editor {
// Play until closed, or leave a requested frame in the back buffer for capture.
bool previewEffect(glacier::render::Renderer& renderer, const glacier::Theme& theme, const std::filesystem::path& project, int id, int captureFrame = -1);
} // namespace editor
