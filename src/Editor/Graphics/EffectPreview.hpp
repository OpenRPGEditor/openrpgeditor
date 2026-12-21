#pragma once

#include <filesystem>
#include <nlohmann/json_fwd.hpp>

namespace glacier {
struct Theme;

namespace render {
class Renderer;
}
} // namespace glacier

namespace editor {
// Play until closed, or leave a requested frame in the back buffer for capture.
bool previewEffect(glacier::render::Renderer& renderer, const glacier::Theme& theme, const std::filesystem::path& project, const nlohmann::ordered_json& record, int captureFrame = -1,
                   bool spritePreview = false);
} // namespace editor
