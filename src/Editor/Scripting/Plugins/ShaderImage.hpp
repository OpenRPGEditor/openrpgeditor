#ifndef ORE_SHADER_IMAGE_HPP
#define ORE_SHADER_IMAGE_HPP

#include "glacier/core/Image.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/ImageEffect.hpp"
#include "glacier/widgets/containers/WidgetType.hpp"
#include "glacier/widgets/core/Widget.hpp"

#include <memory>
#include <string_view>

namespace editor {
class ShaderImage final : public glacier::Widget {
public:
  static constexpr glacier::WidgetType DESIGNER_TYPE{.name = "ShaderImage", .category = "Graphics", .baseClass = "Widget", .customRendering = true};

  explicit ShaderImage(glacier::Widget* parent = nullptr);

  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "ShaderImage";
  }

  void setImage(glacier::Image image);
  void setFilter(std::shared_ptr<const glacier::render::ImageEffect> filter);
  void setSplit(float split) noexcept;

  [[nodiscard]] const glacier::Image& image() const noexcept {
    return m_source;
  }

  [[nodiscard]] const glacier::Image& output() const noexcept {
    return m_result;
  }

  [[nodiscard]] glacier::Rect imageRect() const;

protected:
  void paint(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  glacier::Image m_source;
  glacier::Image m_result;
  float m_split{.5F};
};
} // namespace editor

#endif
