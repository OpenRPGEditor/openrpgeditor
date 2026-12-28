#pragma once
#include "glacier/widgets/input/LineEdit.hpp"

#include "Database/ActorDocument.hpp"
#include "Editor/Database/ActorController.hpp"
#include "Editor/Database/EffectList.hpp"
#include "Editor/Picker/ImagePicker.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/widgets/input/TextEdit.hpp"

#include <filesystem>
#include <functional>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <string_view>
#include <utility>

namespace editor {
class RecordPanel;

class ActorEditor final : public glacier::Widget {
public:
  [[nodiscard]] RecordPanel* recordPanel() const {
    return m_column;
  }

  explicit ActorEditor(std::shared_ptr<EffectChoices> choices = {});
  using CatalogueProvider = ActorController::CatalogueProvider;

  void setCatalogueProvider(CatalogueProvider provider) {
    m_controller.setCatalogueProvider(std::move(provider));
  }

  void refreshCatalogues();
  bool load(const std::filesystem::path& file, bool reload = false);
  void filter(std::string_view query, bool nameOnly);
  [[nodiscard]] bool hasTraitReference(int id, int trait) const;
  [[nodiscard]] bool selectTrait(int id, int trait);

  [[nodiscard]] int maximum() const {
    return m_controller.document().maximum();
  }

  [[nodiscard]] int selectedSlot() const {
    const int row = m_controller.row();
    const auto& actors = m_controller.document().records();
    if (row < 0 || std::cmp_greater_equal(row, actors.size())) {
      return -1;
    }

    return static_cast<int>(m_controller.current().index);
  }

  bool setMaximum(int count);
  void undo(bool redo);
  [[nodiscard]] glacier::LineEdit* propertyInput() const;
  [[nodiscard]] bool hasPendingInput() const;
  void commitInput();
  bool save();
  void refreshMarkers();
  void discard();

  [[nodiscard]] ProjectFiles::ActorDocument& document() {
    return m_controller.document();
  }

  [[nodiscard]] std::string_view name() const;
  void setGeometry(const glacier::Rect& area) override;
  bool handle(glacier::render::Renderer& renderer, const glacier::render::InputEvent& event, glacier::Vec2 cursor);

  bool handlePopup(const glacier::render::InputEvent& event) {
    return m_ready && m_class->isPopupVisible() && m_class->handlePopupEvent(event);
  }

  [[nodiscard]] bool editingOverlay() const;
  void renderOverlay(glacier::render::Renderer& renderer, const glacier::Theme& theme);
  void hidePopup();
  void pollPopups();
  void renderPopups(glacier::render::Renderer& renderer, const glacier::Theme& theme);

protected:
  void paint(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  using Graphic = ProjectFiles::ActorDocument::Graphic;
  void openImage(Graphic graphic);
  void syncFaceIndex();
  void showImages();
  [[nodiscard]] const nlohmann::ordered_json& classes() const;
  void showEquipment();
  void editEquipment(int slot);
  void markChanged();
  void populate();
  void syncFields(bool reset);
  void refresh();
  ActorController m_controller;
  RecordPanel* m_column{};
  glacier::TableView* m_list{};
  glacier::TableView* m_equipment{};
  EffectList* m_traits{};
  int m_traitRow{-1};
  CheckerboardButton* m_face{};
  CheckerboardButton* m_character{};
  CheckerboardButton* m_battler{};
  glacier::SpinBox* m_faceIndex{};
  ImagePicker m_imagePicker;
  ObjectPicker m_equipmentPicker;
  bool m_refreshGraphics{};
  glacier::JsonLayout* m_form{};
  glacier::LineEdit* m_name{};
  glacier::LineEdit* m_nickname{};
  glacier::TextEdit* m_profile{};
  glacier::TextEdit* m_note{};
  glacier::SpinBox* m_initial{};
  glacier::SpinBox* m_maximum{};
  glacier::ComboBox* m_class{};
  std::vector<int> m_classes;
  bool m_updating{};
  bool m_ready{};
  glacier::ScopedConnection m_translation;
};
} // namespace editor
