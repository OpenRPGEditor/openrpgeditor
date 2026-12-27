#ifndef ORE_SHADER_PREVIEW_HPP
#define ORE_SHADER_PREVIEW_HPP

#include "Editor/Scripting/Plugins/PIXIShim.hpp"
#include "Editor/Scripting/Plugins/ShaderDocument.hpp"
#include "Editor/Scripting/Plugins/ShaderImage.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/FileDialog.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/DoubleSpinBox.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"
#include "glacier/widgets/input/Slider.hpp"
#include <cstdint>
#include <filesystem>
#include <nlohmann/json.hpp> // IWYU pragma: keep
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace editor {
class ShaderPreview final : public glacier::Widget {
public:
  explicit ShaderPreview(glacier::Widget* parent = nullptr);
  bool loadImage(const std::filesystem::path& path);
  bool loadShader(const std::filesystem::path& path);
  void setVersion(PIXIShim::Version version);

  [[nodiscard]] bool ready() const {
    return m_ready;
  }

  [[nodiscard]] bool choosingFile() const {
    return m_dialog.isOpen();
  }

  [[nodiscard]] bool applied() const;
  [[nodiscard]] bool modified() const;
  [[nodiscard]] std::string_view status() const;

  [[nodiscard]] glacier::JsonLayout& form() noexcept {
    return m_form;
  }

  void setGeometry(const glacier::Rect& area) override;
  bool handleEvent(const glacier::render::InputEvent& event);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  using Json = nlohmann::ordered_json;
  enum class Choose : std::uint8_t {
    Shader,
    Image,
    Destination,
  };

  void choose(Choose choice);
  void reset();
  void action(std::string_view id);
  void updateUniforms();
  void selectUniform(int index);
  void apply(glacier::render::BackendType backend);
  void message(std::string text);
  bool report(ShaderDocument::Error error);
  bool save(const std::filesystem::path& path);

  glacier::JsonLayout m_form;
  glacier::FileDialog m_dialog;
  glacier::ScriptEditor* m_code{};
  glacier::ComboBox* m_engine{};
  glacier::ComboBox* m_uniform{};
  glacier::DoubleSpinBox* m_value{};
  glacier::Slider* m_split{};
  glacier::Label* m_status{};
  ShaderImage* m_image{};
  Json m_uniforms;

  struct Component {
    std::string name;
    int index{-1};
  };

  std::vector<Component> m_components;
  ShaderDocument m_document;
  std::filesystem::path m_directory;
  Choose m_choice = Choose::Shader;
  glacier::render::BackendType m_backend = glacier::render::BackendType::Null;
  bool m_pending{true};
  bool m_ready{};
  bool m_binding{};
  bool m_dragging{};
  bool m_stale{};
};
} // namespace editor

#endif
