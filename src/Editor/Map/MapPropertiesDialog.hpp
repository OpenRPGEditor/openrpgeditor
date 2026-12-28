#pragma once

#include "Editor/App/ViewInput.hpp"
#include "Editor/Map/MapEncounterController.hpp"
#include <nlohmann/json_fwd.hpp>
#include <string>

#include "Editor/Database/MapDraftsPriv.hpp"
#include "Editor/Picker/AudioPicker.hpp"
#include "Editor/Picker/ImagePicker.hpp"
#include "Editor/Picker/ObjectPicker.hpp"

namespace editor {
struct Project;

class MapPropertiesDialog final : public glacier::Dialog {
public:
  MapPropertiesDialog();
  void open(const Project& project, std::string name, const nlohmann::ordered_json& data = nullptr, MapDrafts drafts = {});

  void selectReference(int encounter);

  void setGroupedObjects(bool grouped) {
    m_grouped = grouped;
  }

  // The owner validates the draft before resizing map data or changing the tree.
  void setValidator(std::function<bool()> validator) {
    m_validator = std::move(validator);
  }

  [[nodiscard]] const nlohmann::ordered_json& result() const {
    return m_map;
  }

  [[nodiscard]] const std::string& name() const {
    return m_name;
  }

  [[nodiscard]] glacier::Dialog* activeDialog();
  void layout(glacier::Rect area);
  void handle(glacier::render::Renderer& renderer, const glacier::render::InputEvent& event, glacier::Rect area);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

  glacier::Signal<> applied;

private:
  using Json = nlohmann::ordered_json;
  bool loadForms();
  void bind();
  void translate();
  void updateControls();
  void refreshEncounters(int selection);
  void editEncounter(int row);
  void removeEncounter();
  void commitEncounter();
  [[nodiscard]] MapEncounterController::Regions encounterRegions() const;
  void updateEncounter();
  void commit(bool close);
  void remember();
  [[nodiscard]] bool modified() const;

  glacier::JsonLayout* m_form{};
  glacier::Dialog m_encounter;
  glacier::JsonLayout* m_encounterForm{};
  glacier::DialogButtonBox m_box;
  glacier::DialogButtonBox::Buttons m_footer{};
  glacier::DialogButtonBox::Buttons m_encounterFooter{};
  glacier::TableView* m_table{};
  glacier::ComboBox* m_scroll{};
  glacier::ScriptEditor* m_note{};
  ObjectPicker m_objects;
  ObjectPicker::Objects m_tilesets, m_troops;
  AudioPicker m_audio;
  ImagePicker m_image;
  Json m_map, m_original;
  MapEncounterController m_encounterController;
  std::string m_name, m_originalName;
  std::function<bool()> m_validator;
  glacier::ScopedConnection m_translation;
  ViewPointer m_pointer;
  bool m_pendingPopup{};
  int m_troop{};
  bool m_ready{}, m_loading{}, m_new{}, m_grouped{}, m_music{}, m_battleback{};
};
} // namespace editor
