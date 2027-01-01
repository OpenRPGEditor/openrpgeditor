#pragma once
#include "Editor/Database/IconSheet.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include <memory>
#include <nlohmann/json_fwd.hpp>

namespace editor {
namespace record {
class RecordCommands;
} // namespace record

class DatabasePages;
class EffectChoices;
class EffectList;

class RecordEditor final : public glacier::Widget {
public:
  explicit RecordEditor(DatabasePages& pages, std::shared_ptr<EffectChoices> choices = {});
  ~RecordEditor() override;
  [[nodiscard]] static bool supportsCategory(int category);
  void setRecord(std::string path);
  void refresh();
  void restoreAction(int row);
  [[nodiscard]] glacier::LineEdit* propertyInput() const;
  [[nodiscard]] bool hasPendingInput() const;
  void commitInput();
  [[nodiscard]] bool selectStep(int step);
  EffectList* effects() const;
  void setGeometry(const glacier::Rect& bounds) override;
  bool handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;
  glacier::Signal<std::string, int> objectRequested;
  glacier::Signal<std::string, std::string> imageRequested;
  glacier::Signal<const nlohmann::ordered_json&> previewRequested;
  glacier::Signal<> pickersInvalidated;
  glacier::Signal<int> iconRequested;
  glacier::Signal<std::string, int, bool> commandRequested;
  [[nodiscard]] record::RecordCommands* commandList() const;
  void cancelPicker();
  void setObject(int id);
  void setImage(std::string name);
  void setIcon(int index);
  [[nodiscard]] IconSheet iconSheet() const;

private:
  struct Impl;
  std::unique_ptr<Impl> m;
};
} // namespace editor
