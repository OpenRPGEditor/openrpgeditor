#pragma once
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/input/LineEdit.hpp"

#include <filesystem>
#include <memory>
#include <nlohmann/json_fwd.hpp>

namespace rpgm {
class DatabaseSave;
}

namespace editor {
class DatabasePages;
class EffectChoices;
class RecordPanel;

class ItemEditor final : public glacier::Widget {
public:
  ItemEditor();
  [[nodiscard]] RecordPanel* recordPanel() const;
  [[nodiscard]] std::shared_ptr<EffectChoices> effectChoices() const;
  ~ItemEditor() override;
  bool load(const std::filesystem::path& file, const nlohmann::ordered_json* events = nullptr, bool reload = false);
  [[nodiscard]] const nlohmann::ordered_json& items() const;
  [[nodiscard]] glacier::LineEdit* propertyInput() const;
  [[nodiscard]] bool hasPendingInput() const;
  void commitInput();
  void setAnimations(const DatabasePages& pages, bool grouped);
  bool save();
  [[nodiscard]] bool stage(rpgm::DatabaseSave& batch);
  void checkpoint();
  void discard();
  void filter(std::string_view query, bool nameOnly);
  [[nodiscard]] int maximum() const;
  bool setMaximum(int count);
  [[nodiscard]] bool hasEffectReference(int id, int effect) const;
  bool selectItem(int id, int effect = -1);
  [[nodiscard]] int selectedId() const;
  [[nodiscard]] int selectedSlot() const;
  [[nodiscard]] std::string_view name() const;
  [[nodiscard]] const std::string& error() const;
  void undo(bool redo = false);
  [[nodiscard]] bool canUndo() const;
  [[nodiscard]] bool canRedo() const;
  [[nodiscard]] bool isModified() const;
  void setGeometry(const glacier::Rect& area) override;
  bool handle(glacier::render::Renderer& renderer, const glacier::render::InputEvent& event, glacier::Vec2 cursor);
  bool handlePopup(const glacier::render::InputEvent& event);
  void hidePopup();
  void pollPopups();
  [[nodiscard]] bool editingOverlay() const;
  [[nodiscard]] bool isEditingEffect() const;
  void renderOverlay(glacier::render::Renderer&, const glacier::Theme&);
  void renderPopups(glacier::render::Renderer& renderer, const glacier::Theme& theme);

private:
  struct Impl;
  std::unique_ptr<Impl> m;
};
} // namespace editor
