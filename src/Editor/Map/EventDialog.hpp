#pragma once
#include "Database/CommandSequence.hpp"
#include "Editor/App/ViewInput.hpp"
#include "Editor/Map/Commands/CommandDocument.hpp"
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
#include <set>
#include <utility>
#include <vector>

namespace editor {
struct MapTiles;
class CommandView;
class EventImageBox;
class EventLocaleDialog;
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

  void setTiles(const MapTiles* tiles);

  void setRouteMap(const MapState* map) {
    m_routeMap = map;
  }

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
  void chooseLocaleKeys();
  EventExtensions m_extensions;
  glacier::PushButton* m_insertKeys{};
  std::unique_ptr<EventLocaleDialog> m_locale;

  void syncTabs(int current);
  void closePage(int index);
  void movePage(int from, int to);
  void showPage();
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
  enum class CommandAction {
    Insert,
    Edit,
    Cut,
    Copy,
    Paste,
    Delete
  };

  glacier::MenuBar m_commandMenu;
  std::array<glacier::Action*, 6> m_commandActions{};
  glacier::MenuBar m_pageMenu;
  std::array<glacier::Action*, 6> m_pageActions{};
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
  };

  void record();
  void restore(bool redo);
  std::deque<Revision> m_history;
  size_t m_revision{};
  EventImageBox* m_image{};
  const MapState* m_routeMap{};
  EventCommandDialog m_commandDialog;
  int m_commandRow{};
  bool m_insert{};
  void commandAction(std::string_view action);
  void refreshCommands(int selected, bool keepFolds = false);
  void selectCommand(int visualRow, bool extend, bool whole, bool alt = false);
  std::vector<int> m_visibleCommands;
  std::set<int> m_folded;
  std::set<int> m_reversed;
  int m_anchor = -1;
  int m_selectionFirst = -1;
  int m_selectionLast = -1;
  EventCommandDialog::CommitResult commitCommand(const nlohmann::ordered_json& command, rpgm::CommandSequence::Edit edit);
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
  CommandDocument m_document;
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
