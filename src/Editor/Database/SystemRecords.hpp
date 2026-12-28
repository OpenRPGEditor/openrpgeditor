#pragma once

#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include <array>
#include <functional>
#include <map>
#include <memory>
#include <string>

namespace editor {
class DatabasePages;
class ImagePicker;
class ObjectPicker;
struct StartMaps;

class SystemRecords final : public glacier::Widget {
public:
  explicit SystemRecords(DatabasePages& pages, std::function<std::map<int, std::string>()> actors = {});
  ~SystemRecords() override;
  void refresh();
  [[nodiscard]] glacier::LineEdit* propertyInput() const;
  [[nodiscard]] bool hasPendingProperty() const;
  [[nodiscard]] bool commitProperty();
  void setStartMaps(StartMaps maps, bool grouped);
  [[nodiscard]] ObjectPicker* activeStart() const;
  [[nodiscard]] glacier::Dialog* activeDialog() const;
  [[nodiscard]] bool handleDialog(const glacier::render::InputEvent& event, glacier::Rect viewport = {}) const;
  [[nodiscard]] ImagePicker* activeImage() const;
  void filter(std::string_view text, bool byName);
  void setGeometry(const glacier::Rect& bounds) override;
  bool handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

  glacier::Signal<std::string, std::string, std::string, std::string> imagePairRequested;
  glacier::Signal<std::array<int, 3>> toneRequested;
  [[nodiscard]] bool setWindowTone(const std::array<int, 3>& tone);
  void setImagePair(const std::string& first, const std::string& second);

private:
  struct Impl;
  std::unique_ptr<Impl> m;
};
} // namespace editor
