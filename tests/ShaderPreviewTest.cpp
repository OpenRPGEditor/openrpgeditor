#include "Editor/Scripting/Plugins/ShaderPreview.hpp"

#include "Editor/Scripting/Plugins/PIXIShim.hpp"
#include "Editor/Scripting/Plugins/ShaderImage.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/DoubleSpinBox.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"
#include "glacier/widgets/input/Slider.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <format>
#include <fstream>
#include <ios>
#include <limits>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <print>
#include <string>
#include <string_view>
#include <vector>

namespace {
namespace render = glacier::render;
using editor::PIXIShim;
using editor::ShaderPreview;

bool capture(const std::string& name, const std::vector<std::uint8_t>& pixels, unsigned width, unsigned height) {
  std::ofstream file(name, std::ios::binary);
  file << "P6\n" << width << ' ' << height << "\n255\n";
  for (std::size_t offset = 0; offset + 3 < pixels.size(); offset += 4) {
    const void* pixel = &pixels.at(offset);
    file.write(static_cast<const char*>(pixel), 3);
  }

  return file.good();
}

bool comparePixels(const std::vector<std::uint8_t>& source, const std::vector<std::uint8_t>& output, const glacier::Rect& image, unsigned width, unsigned height) {
  if (source.size() != static_cast<std::size_t>(width) * height * 4 || output.size() != source.size()) {
    return false;
  }

  std::size_t changed{};
  std::size_t matched{};
  for (unsigned row = 0; row < height; ++row) {
    for (unsigned col = 0; col < width; ++col) {
      if (!image.contains({.x = static_cast<float>(col), .y = static_cast<float>(row)})) {
        continue;
      }

      const auto offset = ((static_cast<std::size_t>(row) * width) + col) * 4;
      if (std::abs(source.at(offset) - output.at(offset)) < 12) {
        continue;
      }

      ++changed;
      if (std::abs(source.at(offset) - output.at(offset + 2)) <= 2 && std::abs(source.at(offset + 2) - output.at(offset)) <= 2 && std::abs(source.at(offset + 1) - output.at(offset + 1)) <= 2) {
        ++matched;
      }
    }
  }

  std::println("Channel swap verified on {} of {} changed pixels", matched, changed);
  return changed > 1000 && matched * 10 >= changed * 9;
}
} // namespace

int main(int argc, char** argv) {
  const bool native = argc >= 2;
  const std::string_view api = native ? argv[1] : "";
  render::RendererConfig config{.backend = render::BackendType::Null, .initialWidth = 1220, .initialHeight = 678, .windowTitle = "PIXI"};
  if (api == "gl") {
    config.backend = render::BackendType::OpenGL;
  } else if (api == "vk") {
    config.backend = render::BackendType::Vulkan;
  } else if (api == "dx11" || api == "dx12") {
    config.backend = api == "dx11" ? render::BackendType::Direct3D11 : render::BackendType::Direct3D12;
    config.provider = render::WindowProvider::Win32;
  } else if (native) {
    return 11;
  }

  render::Renderer renderer(config);
  if (!renderer.isValid()) {
    std::println(stderr, "{}", renderer.lastError());
    return native ? 77 : 1;
  }

  ShaderPreview preview;
  if (!preview.ready() || (argc >= 3 && !preview.loadImage(argv[2]))) {
    std::println(stderr, "Preview load failed: {}", preview.status());
    return 2;
  }

  const auto& form = preview.form();
  const auto* image = dynamic_cast<editor::ShaderImage*>(form.widget("result"));
  auto* code = dynamic_cast<glacier::ScriptEditor*>(form.widget("code"));
  auto* slider = dynamic_cast<glacier::Slider*>(form.widget("split"));
  auto* value = dynamic_cast<glacier::DoubleSpinBox*>(form.widget("value"));
  const auto* apply = form.widget("apply");
  if (image == nullptr || code == nullptr || slider == nullptr || value == nullptr || apply == nullptr || image->image().isNull()) {
    return 3;
  }

  const auto theme = glacier::Theme::dark();
  preview.setGeometry({.x = 16, .y = 14, .width = 1188, .height = 650});
  const auto renderFrame = [&] {
    renderer.beginFrame(theme);
    preview.render(renderer, theme);
    renderer.endFrame(false);
  };

  unsigned width{};
  unsigned height{};

  const auto read = [&](std::vector<std::uint8_t>& pixels) {
    return renderer.window().readPixelsRGBA8(pixels, width, height);
  };

  for (const auto version : {PIXIShim::Version::MV, PIXIShim::Version::MZ}) {
    preview.setVersion(version);
    slider->setValue(50);
    renderFrame();
    renderFrame();
    if (native != preview.applied() || preview.status().empty() || value->value() != 1) {
      std::println(stderr, "Unexpected status {} and uniform {:.6f}", preview.status(), value->value());
      return 4;
    }

    const auto area = image->imageRect();
    if (area.width < 100 || area.height < 100 || code->geometry().width < 200 || code->geometry().height < 150) {
      return 5;
    }

    if (argc >= 4) {
      std::vector<std::uint8_t> pixels;
      const auto name = std::string(argv[3]) + (version == PIXIShim::Version::MV ? "-mv.ppm" : "-mz.ppm");
      if (!read(pixels) || !capture(name, pixels, width, height)) {
        return 6;
      }
    }

    const auto drag = [&](float targetX) {
      using enum render::InputEventType;
      const auto center = glacier::util::rectCenter(area);
      preview.handleEvent({.type = MouseDown, .x = center.x, .y = center.y, .button = 1});
      preview.handleEvent({.type = MouseMove, .x = targetX, .y = center.y, .leftButtonHeld = true});
      preview.handleEvent({.type = MouseUp, .x = targetX, .y = center.y, .button = 1});
      renderFrame();
    };

    std::vector<std::uint8_t> source;
    std::vector<std::uint8_t> output;
    drag(area.right() + 10);
    if (slider->value() != 100 || (native && !read(source))) {
      return 7;
    }

    drag(area.x - 10);
    if (slider->value() != 0 || (native && (!read(output) || !comparePixels(source, output, area, width, height)))) {
      return 8;
    }
  }

  // Optional local fixtures can be exercised without distributing external shaders.
  if (argc >= 6) {
    std::ifstream file(argv[5]);
    const auto values = nlohmann::ordered_json::parse(file, nullptr, false);
    if (!values.is_object() || !preview.loadShader(argv[4])) {
      return 12;
    }

    auto* selected = dynamic_cast<glacier::ComboBox*>(form.widget("uniform"));
    if (selected == nullptr) {
      return 13;
    }

    preview.setVersion(argc >= 7 && std::string_view(argv[6]) == "mz" ? PIXIShim::Version::MZ : PIXIShim::Version::MV);
    renderFrame();
    const auto supply = [&](const std::string& name, double scalar) {
      const auto& labels = selected->items();
      const auto item = std::ranges::find(labels, name);
      if (item == labels.end()) {
        std::println(stderr, "Unknown uniform {}. {}", name, preview.status());
        return false;
      }

      selected->setCurrentIndex(static_cast<int>(item - labels.begin()));
      value->setValue(scalar);
      return std::abs(value->value() - scalar) < .0001;
    };

    for (const auto& [name, uniform] : values.items()) {
      if (uniform.is_array()) {
        for (std::size_t index = 0; index < uniform.size(); ++index) {
          if (!uniform.at(index).is_number() || !supply(std::format("{}[{}]", name, index), uniform.at(index).get<double>())) {
            return 14;
          }
        }
      } else if (!uniform.is_number() || !supply(name, uniform.get<double>())) {
        return 15;
      }
    }

    preview.handleEvent({.type = render::InputEventType::KeyEnter, .control = true});
    slider->setValue(50);
    renderFrame();
    renderFrame();
    std::println("{}", preview.status());
    std::vector<std::uint8_t> pixels;
    if (!preview.applied() || !read(pixels) || !capture(std::string(argv[3]) + "-panel.ppm", pixels, width, height)) {
      return 16;
    }

    // Draw one texel per pixel so external comparison doesn't include preview scaling.
    const auto record = [&](const glacier::Image& frame, const std::string& suffix) {
      if (width < frame.width() || height < frame.height()) {
        return false;
      }

      renderer.beginFrame(theme);
      renderer.drawImage({.x = 0, .y = 0, .width = static_cast<float>(frame.width()), .height = static_cast<float>(frame.height())}, frame);
      renderer.endFrame(false);
      return read(pixels) && capture(std::string(argv[3]) + suffix, pixels, width, height);
    };

    if (!record(image->image(), "-source.ppm") || !record(image->output(), "-result.ppm")) {
      return 17;
    }
  }

  const auto last = image->output().effect();
  const auto original = std::string(code->text());
  code->setText("invalid");
  preview.handleEvent({.type = render::InputEventType::KeyEnter, .control = true});
  renderFrame();
  if (preview.applied() || last != image->output().effect() || !preview.modified() || value->isEnabled()) {
    return 9;
  }

  code->setText(original);
  const auto point = glacier::util::rectCenter(apply->geometry());
  preview.handleEvent({.type = render::InputEventType::MouseDown, .x = point.x, .y = point.y, .button = 1});
  preview.handleEvent({.type = render::InputEventType::MouseUp, .x = point.x, .y = point.y, .button = 1});
  renderFrame();
  if (preview.applied() != native || preview.modified()) {
    return 10;
  }

  auto* selector = dynamic_cast<glacier::ComboBox*>(form.widget("uniform"));
  if (selector == nullptr) {
    return 18;
  }

  code->setText("uniform int steps; uniform bool active; uniform float rate; void main() { gl_FragColor = vec4(rate); }");
  preview.handleEvent({.type = render::InputEventType::KeyEnter, .control = true});
  renderFrame();
  if (selector->items().size() != 3 || !value->isEnabled()) {
    return 19;
  }

  selector->setCurrentIndex(0);
  value->setValue(-2.8);
  if (value->value() != -3) {
    return 20;
  }

  selector->setCurrentIndex(1);
  value->setValue(0.25);
  if (value->value() != 0) {
    return 21;
  }

  selector->setCurrentIndex(2);
  value->setValue(0.25);
  preview.handleEvent({.type = render::InputEventType::KeyEnter, .control = true});
  renderFrame();
  if (value->value() != 0.25 || preview.applied() != native) {
    return 22;
  }

  selector->setCurrentIndex(0);
  value->setValue(std::numeric_limits<double>::quiet_NaN());
  return value->value() == -3 ? 0 : 23;
}
