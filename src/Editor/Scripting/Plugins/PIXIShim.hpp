#ifndef ORE_PIXISHIM_HPP
#define ORE_PIXISHIM_HPP

#include "Editor/Scripting/Preview/ScriptPreview.hpp"
#include "glacier/core/Types.hpp"
#if defined(ORE_PIXI_FILTERS) && ORE_PIXI_FILTERS
#include "glacier/render/ImageEffect.hpp"
#include "glacier/render/RenderTypes.hpp"
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#endif

namespace glacier::render {
class Renderer;
} // namespace glacier::render

namespace editor {

// Previews for isolated PIXI drawing commands and single-input filters.
class PIXIShim final {
public:
  using Version = ScriptPreview::Version;

  // Draw an existing snapshot. Neither sizing nor drawing evaluates a script.
  [[nodiscard]] static glacier::Rect previewFrame(glacier::Rect bounds, int width, int height);
  static void drawPreview(glacier::render::Renderer& renderer, glacier::Rect bounds, const ScriptPreview::Result& result, int width, int height);

#if defined(ORE_PIXI_FILTERS) && ORE_PIXI_FILTERS
  // Filters use a full-size, unpadded frame. Uniform values are captured at compile time.
  [[nodiscard]] static nlohmann::ordered_json defaults(std::string_view fragment);
  [[nodiscard]] static std::shared_ptr<const glacier::render::ImageEffect> compile(glacier::render::BackendType backend, Version version, std::string_view fragment, int width, int height,
                                                                                   const nlohmann::ordered_json& uniforms, std::string& error);
#endif
};
} // namespace editor

#endif
