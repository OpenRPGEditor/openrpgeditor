#pragma once
#include "Database/CommandSequence.hpp"
#include "Editor/App/ViewInput.hpp"
#include "Editor/Map/Commands/CommandController.hpp"
#include "Editor/Map/Commands/CommandMenu.hpp"
#include "Editor/Map/Commands/EventCommandDialog.hpp"
#include "Editor/Map/EventExtensions.hpp"
#include "Editor/Map/EventPageController.hpp"
#include "Editor/Map/EventPageExtras.hpp"
#include "Editor/Scripting/Plugins/CommandRegistration.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"

#include "glacier/core/Types.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/widgets/containers/ScrollArea.hpp"
#include "glacier/widgets/containers/Splitter.hpp"
#include <deque>
#include <filesystem>
#include <memory>
#include <nlohmann/json.hpp>
#include <utility>
#include <vector>

namespace editor {
struct MapState;
struct MapTiles;
class CommandView;
class EventImageBox;
class EventLocaleDialog;
class EventTemplateSave;
class NoticeDialog;

class EventDialog final : public glacier::Dialog {
public:
  EventDialog();
  ~EventDialog() override;

  void setPluginEditors(ore::script::CommandEditors::Open openEditor, ore::script::CommandEditors::List list = {}) {
    m_commandDialog.setPluginEditors({.open = std::move(openEditor), .list = std::move(list)});
  }

  void configureExtensions(EventExtensions extensions) {
    m_extensions = std::move(extensions);
  }

  void refreshEventName(int id) {
    if (m_commands != nullptr) {
      m_commandController.refreshEventName(id);
    }
  }

  void setTiles(const MapTiles* tiles);

  void setRouteMap(const MapState* map);

  void setCommandFont(const glacier::FontDescriptor& font);
  void configurePickers(bool grouped, bool mz = false, const EventPageExtras::NameProvider& names = {});
  void setHideDisabledValues(bool hide);
  void open(const nlohmann::ordered_json& event, int mapWidth, int mapHeight, bool extensionsEnabled = false);

  [[nodiscard]] bool selectReference(int page, int step);

  [[nodiscard]] const nlohmann::ordered_json& event() const {
    return m_draft;
  }

  void handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

  [[nodiscard]] bool detached() const noexcept {
    return m_detached;
  }

  [[nodiscard]] bool modified() const {
    return m_draft != m_baseline;
  }

  void setDetached(bool detached);

  glacier::Signal<> applied;
  glacier::Signal<nlohmann::ordered_json*> routeRequested;

private:
  void chooseTemplate();
  void chooseLocaleKeys();
  glacier::PushButton* m_saveTemplate{};
  std::unique_ptr<EventTemplateSave> m_templatePicker;
  EventExtensions m_extensions;
  glacier::PushButton* m_insertKeys{};
  std::unique_ptr<EventLocaleDialog> m_locale;

  void syncTabs(int current, const CommandController::Selection& selection = {});
  void closePage(int index);
  void movePage(int from, int to);
  void showPage(const CommandController::Selection& selection = {});
  enum class PageAction {
    Add,
    Cut,
    Copy,
    Paste,
    Remove,
    Clear
  };

  void changePage(PageAction action);
  bool handleContextMenu(const glacier::render::InputEvent& event, glacier::Rect viewport);

  CommandMenu m_commandMenu;
  glacier::MenuBar m_pageMenu;
  std::array<glacier::Action*, 6> m_pageActions{};
  bool handleFooter(const glacier::render::InputEvent& event);
  void save(bool close);

  [[nodiscard]] EventPageController pageController() {
    return {m_draft, m_extensionsEnabled};
  }

  nlohmann::ordered_json* currentPage();

  nlohmann::ordered_json m_draft;
  nlohmann::ordered_json m_baseline;

  struct Revision {
    nlohmann::ordered_json event;
    int page;
    CommandController::Selection commands;
  };

  void record();
  void restore(bool redo);
  std::deque<Revision> m_history;
  size_t m_revision{};
  EventImageBox* m_image{};
  const MapState* m_routeMap{};
  EventCommandDialog m_commandDialog;
  void commandAction(CommandAction action);
  void refreshCommands();
  void selectCommand(int visualRow, bool extend, bool whole, bool alt = false);
  CommandController m_commandController;
  EventCommandDialog::CommitResult commitCommand(int row, const nlohmann::ordered_json& command, rpgm::CommandSequence::Edit edit);
  EventPageExtras* m_extras{};
  glacier::TabWidget* m_tabs{};
  glacier::Widget* m_viewport{};
  glacier::ScrollArea* m_settings{};
  glacier::Splitter* m_split{};
  glacier::Widget* m_contents{};
  glacier::Widget* m_commandButtons{};
  float m_settingsWidth{};
  int m_columns{};
  bool m_ready{};
  bool m_extensionsEnabled{};
  bool m_loading{};
  glacier::JsonLayout* m_form{};
  glacier::Label* m_status{};
  CommandView* m_commands{};
  glacier::FontDescriptor m_commandFont;
  glacier::ComboBox* m_pendingPopup{};
  bool m_detached{};
  glacier::PushButton* m_detach{};
  glacier::PushButton* m_resetPage{};
  std::unique_ptr<NoticeDialog> m_resetPrompt;
  glacier::DialogButtonBox m_footer;
  glacier::DialogButtonBox::Buttons m_buttons{};
  ViewPointer m_pointer;
  void layoutForm(glacier::Rect viewport);
  void layoutPanes();
  bool handleSplit(const glacier::render::InputEvent& event);

  glacier::JsonLayout* m_shell{};
  glacier::Widget* m_area{};
  glacier::Widget* m_buttonRow{};
  float m_footerHeight{};
  glacier::Rect m_bounds{};
  bool m_rtl{};
  glacier::ScopedConnection m_translationChange;
};
} // namespace editor
