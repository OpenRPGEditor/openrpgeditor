#include "Editor/Scripting/Plugins/ShaderPreview.hpp"

#include "Editor/App/FormBindings.hpp"
#include "Editor/Scripting/Plugins/PIXIShim.hpp"
#include "Editor/Scripting/Plugins/ShaderImage.hpp"
#include "Editor/Scripting/Plugins/ShaderPreview.ui.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/core/Resource.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/ImageEffect.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/FileDialog.hpp"
#include "Utils/AtomicFile.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace editor {
namespace fs = std::filesystem;
namespace render = glacier::render;
namespace util = glacier::util;
using glacier::tr;
using glacier::trFormat;

ShaderPreview::ShaderPreview(glacier::Widget* parent)
: Widget(parent, "ShaderPreview") {
  m_form.factory().registerNative<ShaderImage>();
  FormBindings fields(m_form, "ShaderPreview");
  if (!fields.load<glacier::generated::SHADER_PREVIEW>()) {
    return;
  }

  fields.bind(m_engine, "engine");
  fields.bind(m_code, "code");
  fields.bind(m_uniform, "uniform");
  fields.bind(m_value, "value");
  fields.bind(m_split, "split");
  fields.bind(m_status, "status");
  fields.bind(m_image, "result");
  m_ready = fields.valid();
  if (!m_ready) {
    return;
  }

  m_code->setLanguage({
      .name = "GLSL",
      .lineComment = "//",
      .keywords = {"void", "int", "bool", "float", "vec2", "vec3", "vec4", "uniform", "varying", "precision", "mediump", "highp", "lowp", "sampler2D", "texture2D", "gl_FragColor", "mix"},
  });
  m_engine->setItems({tr("RPG Maker MV  ·  PIXI 4"), tr("RPG Maker MZ  ·  PIXI 5")});
  m_engine->currentIndexChanged.connect([this](int) {
    m_pending = true;
  });
  m_split->valueChanged.connect([this](float value) {
    m_image->setSplit(value * .01F);
  });
  m_code->textChanged.connect([this](std::string_view) {
    if (!m_binding) {
      m_stale = true;
      m_form.setValue("filename", m_name + (modified() ? " *" : ""));
      message(tr("Source changed. Apply the filter to update the preview."));
    }
  });

  m_uniform->currentIndexChanged.connect([this](int index) {
    selectUniform(index);
  });
  m_value->valueChanged.connect([this](double value) {
    const int index = m_uniform->currentIndex();
    if (m_binding || index < 0 || static_cast<std::size_t>(index) >= m_components.size()) {
      return;
    }

    const auto& component = m_components.at(static_cast<std::size_t>(index));
    auto& uniform = m_uniforms.at(component.name);
    auto& scalar = component.index < 0 ? uniform : uniform.at(static_cast<std::size_t>(component.index));
    if (!std::isfinite(value)) {
      selectUniform(index);
      return;
    }

    if (scalar.is_boolean() || scalar.is_number_integer()) {
      const double integral = std::round(value);
      if (integral != value) {
        m_binding = true;
        m_value->setValue(integral);
        m_binding = false;
        value = integral;
      }
    }

    if (scalar.is_boolean()) {
      scalar = value != 0;
    } else if (scalar.is_number_integer()) {
      scalar = static_cast<int>(value);
    } else {
      scalar = value;
    }

    m_stale = true;
    message(tr("Uniform changed. Apply the filter to update the preview."));
  });
  m_form.action.connect([this](const glacier::JsonLayoutEvent& event) {
    action(event.id);
  });
  m_dialog.accepted.connect([this] {
    const auto path = m_dialog.selectedPath();
    if (m_choice == Choose::Image) {
      loadImage(path);
    } else if (m_choice == Choose::Shader) {
      loadShader(path);
    } else {
      save(path);
    }
  });
  reset();
}

void ShaderPreview::message(std::string text) {
  if (m_status != nullptr) {
    m_status->setToolTip(text);
    m_status->setText(std::move(text));
  }
}

std::string_view ShaderPreview::status() const {
  return m_status != nullptr ? m_status->text() : std::string_view{};
}

bool ShaderPreview::applied() const {
  return m_ready && !m_stale && !m_pending && m_image->output().effect() && m_image->output().effect()->lastError().empty();
}

bool ShaderPreview::modified() const {
  return m_ready && m_saved != m_code->text();
}

void ShaderPreview::reset() {
  const auto bytes = glacier::Resource::read(":/assets/shaders/pixi/channel.glsl");
  if (!bytes) {
    message(tr("The example fragment shader is missing."));
    return;
  }

  m_binding = true;
  m_saved.assign(bytes->begin(), bytes->end());
  m_code->setText(m_saved);
  m_name = "channel.glsl";
  m_form.setValue("filename", m_name);
  m_components.clear();
  m_uniforms = {{"strength", 1.0}};
  m_binding = false;
  if (m_image->image().isNull()) {
    loadImage(":/assets/icons/castle.png");
  }

  m_split->setValue(50);
  m_pending = true;
}

void ShaderPreview::setVersion(PIXIShim::Version version) {
  if (m_engine != nullptr) {
    m_engine->setCurrentIndex(version == PIXIShim::Version::MZ ? 1 : 0);
  }
}

void ShaderPreview::choose(Choose choice) {
  m_choice = choice;
  glacier::FileDialog::Options options;
  options.directory = m_directory;
  if (choice == Choose::Image) {
    options.title = tr("Choose Preview Image");
    options.filters = {glacier::FileDialog::Filter(tr("PNG images"), "png")};
  } else {
    options.title = choice == Choose::Destination ? tr("Save Fragment Shader") : tr("Open Fragment Shader");
    options.filters = {glacier::FileDialog::Filter(tr("GLSL fragment shaders"), "glsl;frag;fs")};
    if (choice == Choose::Destination) {
      options.mode = glacier::FileDialog::Mode::SaveFile;
      options.fileName = m_name;
    }
  }

  m_dialog.open(std::move(options));
}

bool ShaderPreview::loadImage(const fs::path& path) {
  if (!m_ready) {
    return false;
  }

  const auto name = path.generic_string();
  const auto image = glacier::Image::loadPNG(name);
  if (image.isNull()) {
    message(tr("The selected PNG could not be loaded."));
    return false;
  }

  if (!name.starts_with(":/")) {
    m_directory = path.parent_path();
  }

  m_image->setImage(image);
  m_form.setValue("dimensions", std::format("{} × {}", image.width(), image.height()));
  m_pending = true;
  return true;
}

bool ShaderPreview::loadShader(const fs::path& path) {
  std::error_code error;
  if (!m_ready || !fs::is_regular_file(path, error)) {
    message(tr("The selected shader could not be read."));
    return false;
  }

  const auto size = fs::file_size(path, error);
  if (error || size > render::ImageEffect::MAX_SOURCE_BYTES) {
    message(trFormat("Choose a fragment shader up to {} KiB.", render::ImageEffect::MAX_SOURCE_BYTES / 1024));
    return false;
  }

  std::ifstream file(path, std::ios::binary);
  std::string text(static_cast<std::size_t>(size), '\0');
  if (text.empty() || !file.read(text.data(), static_cast<std::streamsize>(text.size())) || file.peek() != std::char_traits<char>::eof() || file.bad() || text.contains('\0')) {
    message(tr("The selected shader could not be read."));
    return false;
  }

  m_directory = path.parent_path();
  m_saved = std::move(text);
  m_code->setText(m_saved);
  m_name = path.filename().string();
  m_form.setValue("filename", m_name);
  m_components.clear();
  m_uniforms = Json::object();
  m_pending = true;
  return true;
}

bool ShaderPreview::save(const fs::path& path) {
  if (!rpgm::writeFileAtomic(path, m_code->text(), rpgm::AtomicFile::Mode::Create)) {
    message(tr("Choose a new filename. Existing files are kept intact."));
    return false;
  }

  m_directory = path.parent_path();
  m_saved = m_code->text();
  m_name = path.filename().string();
  m_form.setValue("filename", m_name);
  message(trFormat("Saved {}", m_name));
  return true;
}

void ShaderPreview::action(std::string_view id) {
  if ((id == "open" || id == "reset") && modified()) {
    message(tr("Save the edited shader or undo your changes first."));
    return;
  }

  if (id == "apply") {
    m_pending = true;
  } else if (id == "reset") {
    reset();
  } else if (id == "open") {
    choose(Choose::Shader);
  } else if (id == "image") {
    choose(Choose::Image);
  } else if (id == "save") {
    choose(Choose::Destination);
  }
}

void ShaderPreview::selectUniform(int index) {
  if (m_binding || index < 0 || static_cast<std::size_t>(index) >= m_components.size()) {
    return;
  }

  const auto& component = m_components.at(static_cast<std::size_t>(index));
  const auto& uniform = m_uniforms.at(component.name);
  const auto& scalar = component.index < 0 ? uniform : uniform.at(static_cast<std::size_t>(component.index));
  m_binding = true;
  m_value->setRange(scalar.is_boolean() ? 0 : -65535, scalar.is_boolean() ? 1 : 65535);
  m_value->setSingleStep(scalar.is_number_float() ? .05 : 1);
  m_value->setValue(scalar.is_boolean() ? static_cast<double>(scalar.get<bool>()) : scalar.get<double>());
  m_binding = false;
}

void ShaderPreview::updateUniforms() {
  auto defaults = PIXIShim::defaults(m_code->text());
  if (!defaults.is_object()) {
    defaults = Json::object();
  }

  const auto previous = std::string(m_uniform->currentText());
  m_components.clear();
  std::vector<std::string> labels;
  for (auto item = defaults.begin(); item != defaults.end(); ++item) {
    const auto& name = item.key();
    auto& initial = item.value();
    const auto old = m_uniforms.find(name);
    if (old != m_uniforms.end() && initial.type() == old->type() && initial.size() == old->size()) {
      initial = *old;
    }

    if (initial.is_array()) {
      for (int index = 0; std::cmp_less(index, initial.size()); ++index) {
        m_components.push_back({.name = name, .index = index});
        labels.push_back(std::format("{}[{}]", name, index));
      }
    } else {
      m_components.push_back({.name = name});
      labels.push_back(name);
    }
  }

  m_uniforms = std::move(defaults);
  const auto found = std::ranges::find(labels, previous);
  const int selected = found == labels.end() ? 0 : static_cast<int>(found - labels.begin());
  m_binding = true;
  m_value->setEnabled(!labels.empty());
  m_uniform->setEnabled(!labels.empty());
  if (labels.empty()) {
    labels.push_back(tr("No uniforms"));
    m_value->setValue(0);
  }

  m_uniform->setItems(std::move(labels));
  m_uniform->setCurrentIndex(selected);
  m_binding = false;
  selectUniform(selected);
}

void ShaderPreview::apply(render::BackendType backend) {
  m_backend = backend;
  m_pending = false;
  m_stale = true;
  updateUniforms();
  const auto& image = m_image->image();
  if (image.isNull()) {
    message(tr("Choose a preview image."));
    return;
  }

  const auto version = m_engine->currentIndex() == 1 ? PIXIShim::Version::MZ : PIXIShim::Version::MV;
  std::string error;
  auto effect = PIXIShim::compile(backend, version, m_code->text(), static_cast<int>(image.width()), static_cast<int>(image.height()), m_uniforms, error);
  if (!effect) {
    message(trFormat("Filter error · {}", error));
    return;
  }

  const int tokens = effect->tokenCount();
  m_image->setFilter(std::move(effect));
  m_stale = false;
  message(trFormat("Filter applied   ·   {}   ·   {}   ·   {} tokens", m_engine->currentText(), render::backendTypeName(backend), tokens));
}

void ShaderPreview::setGeometry(const glacier::Rect& area) {
  Widget::setGeometry(area);
  m_form.setGeometry(area);
}

bool ShaderPreview::handleEvent(const render::InputEvent& event) {
  if (!m_ready) {
    return false;
  }

  if (m_dialog.isOpen()) {
    m_dialog.handle(event, geometry());
    return true;
  }

  using enum render::InputEventType;
  if (event.control && event.type == KeyEnter) {
    m_pending = true;
    return true;
  }

  const auto area = m_image->imageRect();
  const glacier::Vec2 pointer{.x = event.x, .y = event.y};
  if (event.type == MouseDown && event.button == 1 && area.contains(pointer)) {
    m_dragging = true;
  }

  if (m_dragging && (event.type == MouseDown || event.type == MouseMove || event.type == MouseUp)) {
    if (area.width > 0) {
      m_split->setValue(util::clamp((pointer.x - area.x) * 100 / area.width, 0.F, 100.F));
    }

    if (event.type == MouseUp || (event.type == MouseMove && event.leftButtonHeld == false)) {
      m_dragging = false;
    }

    return true;
  }

  return m_form.handleEvent(event);
}

void ShaderPreview::render(render::Renderer& renderer, const glacier::Theme& theme) {
  if (!m_ready) {
    renderer.drawCenteredText(geometry(), tr("Could not load the shader preview."), theme.palette.textPrimary);
    return;
  }

  m_dialog.poll();
  const auto backend = renderer.device().backendType();
  if (m_pending || m_backend != backend) {
    apply(backend);
  }

  if (!m_stale && m_image->output().effect()) {
    const auto error = m_image->output().effect()->lastError();
    if (!error.empty()) {
      m_stale = true;
      message(trFormat("Renderer error · {}", error));
    }
  }

  m_form.render(renderer, theme);
  if (m_dialog.isOpen()) {
    m_dialog.render(renderer, theme);
  }
}
} // namespace editor
