#include "Editor/Scripting/Plugins/PluginImages.hpp"
#include "Editor/Scripting/Plugins/PluginFiles.hpp"
#include "glacier/core/Translation.hpp"

#include <memory>
#include <png.h>
#include <vector>

namespace ore::script {
namespace {
constexpr unsigned MAX_DIMENSION = 4096;
constexpr unsigned MAX_PIXELS = 4 * 1024 * 1024;

bool pngName(std::string_view name) {
  if (name.size() < 5 || name[name.size() - 4] != '.') {
    return false;
  }

  const auto suffix = name.substr(name.size() - 3);
  if ((suffix[0] != 'p' && suffix[0] != 'P') || (suffix[1] != 'n' && suffix[1] != 'N') || (suffix[2] != 'g' && suffix[2] != 'G')) {
    return false;
  }

  return true;
}

glacier::Image decode(const std::string& bytes) {
  // Decode the verified bytes directly. Never let an image backend resolve
  // a filename, look up an embedded resource, or follow external references.
  png_image png{};
  png.version = PNG_IMAGE_VERSION;
  const std::unique_ptr<png_image, decltype(&png_image_free)> guard(&png, png_image_free);
  if (!png_image_begin_read_from_memory(&png, bytes.data(), bytes.size()) || !png.width || !png.height || png.width > MAX_DIMENSION || png.height > MAX_DIMENSION ||
      png.width > MAX_PIXELS / png.height) {
    return {};
  }

  png.format = PNG_FORMAT_RGBA;
  std::vector<std::uint8_t> pixels(PNG_IMAGE_SIZE(png));
  if (!png_image_finish_read(&png, nullptr, pixels.data(), 0, nullptr)) {
    return {};
  }

  return glacier::Image::fromRGBA8(png.width, png.height, pixels);
}
} // namespace

glacier::Image PluginImages::load(const std::filesystem::path& pluginDirectory, std::string_view relativeName, glacier::DiagnosticBag& diagnostics) {
  if (!pngName(relativeName)) {
    diagnostics.error("{}", glacier::tr("Plugin images must use PNG format"));
    return {};
  }

  std::string bytes;
  if (!PluginFiles::read(pluginDirectory, relativeName, bytes, diagnostics)) {
    return {};
  }

  auto image = decode(bytes);
  if (image.isNull()) {
    diagnostics.error("{}", glacier::tr("Invalid PNG or dimensions exceed 4096 per side or 4 megapixels"));
  }

  return image;
}
} // namespace ore::script
