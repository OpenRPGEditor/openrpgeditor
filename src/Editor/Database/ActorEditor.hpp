#pragma once

#include "Database/ActorDocument.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Editor/Database/EffectList.hpp"
#include "Editor/Picker/ImagePicker.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "glacier/Glacier.hpp"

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
  using CatalogueProvider = std::function<const nlohmann::ordered_json*(std::string_view)>;

  void setCatalogueProvider(CatalogueProvider provider) {
    m_catalogue = std::move(provider);
  }

  void refreshCatalogues();
  bool load(const std::filesystem::path& file, bool reload = false);
  void filter(std::string_view query, bool nameOnly);
  [[nodiscard]] bool hasTraitReference(int id, int trait) const;
  [[nodiscard]] bool selectTrait(int id, int trait);

  [[nodiscard]] int maximum() const {
    return m_document.maximum();
  }

  bool setMaximum(int count);
  void undo(bool redo);
  bool save();
  void refreshMarkers();
  void discard();

  [[nodiscard]] ProjectFiles::ActorDocument& document() {
    return m_document;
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
  void showImages();
  [[nodiscard]] const nlohmann::ordered_json& classes() const;
  [[nodiscard]] const nlohmann::ordered_json& equipment(bool weapon);
  void showEquipment();
  void editEquipment(int slot);
  void markChanged();
  void populate(int row);
  void updateRecord();
  void refresh(int row);
  std::string rowName(int row, bool showStatus = true) const;
  ProjectFiles::ActorDocument m_document;
  RecordPanel* m_column{};
  glacier::TableView* m_list{};
  glacier::TableView* m_equipment{};
  EffectList* m_traits{};
  CheckerboardButton* m_face{};
  CheckerboardButton* m_character{};
  CheckerboardButton* m_battler{};
  glacier::SpinBox* m_faceIndex{};
  ImagePicker m_imagePicker;
  ObjectPicker m_equipmentPicker;
  Graphic m_graphic{};
  int m_equipmentSlot{};
  bool m_refreshGraphics{};
  CatalogueProvider m_catalogue;
  std::filesystem::path m_data;
  rpgm::DatabaseDocuments::Input m_jobs;
  rpgm::DatabaseDocuments::Input m_weapons;
  rpgm::DatabaseDocuments::Input m_armors;
  glacier::JsonLayout* m_form{};
  glacier::LineEdit* m_name{};
  glacier::LineEdit* m_nickname{};
  glacier::ScriptEditor* m_profile{};
  glacier::ScriptEditor* m_note{};
  glacier::SpinBox* m_initial{};
  glacier::SpinBox* m_maximum{};
  glacier::ComboBox* m_class{};
  std::vector<int> m_classes;
  std::vector<int> m_visible;
  std::string m_query;
  bool m_nameOnly{};
  bool m_updating{};
  bool m_ready{};
  int m_row{-1};
  glacier::ScopedConnection m_translation;
};
} // namespace editor
