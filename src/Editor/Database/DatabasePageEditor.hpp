#pragma once
#include "Editor/Database/DatabaseFieldController.hpp"
#include "Editor/Database/DatabaseFieldTree.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/EffectController.hpp"
#include "Editor/Database/EffectList.hpp"
#include "Editor/Database/RecordListController.hpp"
#include "Editor/Database/StartMaps.hpp"
#include "Editor/Scripting/Plugins/CommandRegistration.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include <functional>
#include <optional>
#include <utility>

class SearchResult;

namespace editor {
class AnimationEditor;
class AnimationPreview;
class AnimationTimeline;
class EventCommandDialog;
class MappingEditor;
class TemplateEditor;
class CommandMenu;

namespace record {
class RecordCommands;
} // namespace record

class TroopEditor;
class RecordEditor;
class RecordPanel;
class RecordPickers;
class ClassEditor;
class GameConstants;
class ProjectTexts;
class SystemRecords;

class DatabasePageEditor final : public glacier::Widget {
public:
  explicit DatabasePageEditor(std::shared_ptr<EffectChoices> choices = {}, std::function<DatabasePages::Names()> actors = {});
  void setGeometry(const glacier::Rect& bounds) override;
  ~DatabasePageEditor() override;

  [[nodiscard]] glacier::LineEdit* propertyInput() const;
  [[nodiscard]] bool editingProperty() const;
  [[nodiscard]] bool hasPendingProperty() const;
  bool commitProperty();
  [[nodiscard]] bool playingSounds() const;

  [[nodiscard]] RecordPanel* recordPanel() const {
    return m_column;
  }

  void open(int category);
  [[nodiscard]] bool selectReference(int id, int entry, const SearchResult* battle = nullptr);
  [[nodiscard]] int selectedSlot() const;
  bool setMaximum(int count);
  glacier::Signal<int> battleTestRequested;
  void refreshChoices();
  void refresh();
  void undo(bool redo);
  glacier::Signal<std::string, std::string, std::string, std::string> imagePairRequested;
  void setImagePair(const std::string& first, const std::string& second);

  void setPluginEditors(ore::script::CommandEditors editors) {
    m_pluginEditors = std::move(editors);
  }

  [[nodiscard]] EventCommandDialog* commandEditor() const {
    return m_command.get();
  }

  void setStartMaps(StartMaps maps);
  void setGroupedObjects(bool grouped);

  [[nodiscard]] bool groupedObjects() const {
    return m_groupedObjects;
  }

  bool editingEffects() const;
  void pollPopups();
  void renderOverlay(glacier::render::Renderer& renderer, const glacier::Theme& theme);
  bool handleEffects(glacier::render::Renderer& renderer, const glacier::render::InputEvent& event, glacier::Vec2 cursor);
  void filter(std::string_view text, bool byName);
  bool handle(const glacier::render::InputEvent& event, glacier::Vec2 cursor, std::optional<glacier::Rect> viewport = std::nullopt);

  std::string_view name() const {
    return m_name;
  }

  DatabasePages& pages() {
    return m_pages;
  }

private:
  using Json = nlohmann::ordered_json;
  using Path = Json::json_pointer;

  // The Advanced view edits the same document and history as each dedicated form.
  template <class T>
  void usePanel(T* panel) {
    m_panel = panel;
    panel->setVisible(true);
    m_input = [panel](const glacier::render::InputEvent& event, glacier::Rect viewport) {
      return panel->handle(event, viewport);
    };

    m_showPanel = [this, panel](std::string path) {
      if constexpr (requires { panel->setRecord(path); }) {
        panel->setRecord(std::move(path));
      } else {
        panel->filter(m_rows.query(), m_rows.byName());
        panel->refresh();
      }
    };
  }

  void choosePanel();
  void showRecord(int row);
  EffectList* activeEffects() const;
  ClassEditor* m_classes{};
  MappingEditor* m_mappings{};
  TemplateEditor* m_templates{};
  TroopEditor* m_troops{};
  bool m_groupedObjects{};
  StartMaps m_startMaps;
  RecordEditor* m_recordsPanel{};
  std::unique_ptr<RecordPickers> m_pickers;
  ore::script::CommandEditors m_pluginEditors;
  std::unique_ptr<EventCommandDialog> m_command;
  [[nodiscard]] record::RecordCommands* activeCommands() const;
  [[nodiscard]] CommandMenu* activeCommandMenu() const;
  void editCommand(std::string path, int row, bool insert);
  SystemRecords* m_system{};
  ProjectTexts* m_texts{};
  GameConstants* m_constants{};
  glacier::CheckBox* m_advanced{};
  glacier::Widget* m_panel{};
  std::function<bool(const glacier::render::InputEvent&, glacier::Rect)> m_input;
  std::function<void(std::string)> m_showPanel;
  bool m_open{};

  void showTimeline(const Json* record);
  void selectTiming(const std::string& track, int index);
  void showFields(const DatabaseFieldTree::Row& selected);
  void append(glacier::TreeNode& node, const Path& path, const Json& value);
  void showValue(int row);
  void apply();
  void finishEdit(DatabaseFieldController::Result result);
  glacier::JsonLayout* m_form{};
  AnimationTimeline* m_timeline{};
  AnimationPreview* m_preview{};
  AnimationEditor* m_animations{};
  glacier::Widget* m_previewArea{};
  EffectList* m_effects{};
  record::EffectController m_effectController;
  void showEffects(bool selected);
  RecordPanel* m_column{};
  glacier::TableView* m_records{};
  glacier::TreeView* m_fields{};
  glacier::LineEdit* m_value{};
  glacier::Label* m_heading{};
  glacier::Label* m_status{};
  glacier::PushButton* m_apply{};
  glacier::PushButton* m_add{};
  glacier::PushButton* m_remove{};
  glacier::PushButton* m_clear{};
  std::function<DatabasePages::Names()> m_actorNames;
  DatabasePages m_pages;
  RecordListController m_rows;
  DatabaseFieldTree m_tree;
  std::string m_name;
  DatabaseFieldController m_fieldController{m_pages};
  int m_record = -1;
  bool m_updating{};
  bool m_ready{};
  bool m_mz{};
};
} // namespace editor
