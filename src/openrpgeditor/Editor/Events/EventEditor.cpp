#include "Editor/Events/EventEditor.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/App/MainWindow.hpp"
#include "Editor/App/Undo/MapUndoCommands.hpp"
#include <misc/cpp/imgui_stdlib.h>

#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/App/Managers/SettingsManager.hpp"
#include <ImGuiNotify.hpp>

#include "Database/Event.hpp"
#include "Database/EventPage.hpp"
#include "Database/EventParser.hpp"

#include <algorithm>
#include <format>
#include <string>

#include "Database/Database.hpp"
#include "imgui.h"
#include "imgui_internal.h"

#include "Database/EventCommands/ShowChoice.hpp"
#include <clip.h>

static clip::format OREEventPageFormat = -1;

EventEditor::EventEditor(Event* event)
: IEventEditor(event)
, ITypedDialogController(120, 30, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings, std::to_string(event->id())) {
  dialogLayout().setHasApplyButton(true);
}

void EventEditor::open() {
  if (!m_open && m_event) {
    m_working.emplace(m_event->clone());
    m_selectedPage = std::clamp(m_selectedPage, 0, std::max(0, m_working->pageCount() - 1));
    m_confirmed = false;
    m_history.reset(stateKey(), {m_working->clone(), m_selectedPage});
  }
  m_open = true;
}

std::string EventEditor::stateKey() {
  // The event as it would be saved: which page is selected isn't an edit
  nlohmann::ordered_json json;
  EventParser::serialize(json, *m_working);
  return json.dump();
}

void EventEditor::recordHistory() {
  // Not while something's being dragged or typed in, so a drag or a word typed is one step
  if (!m_working || ImGui::IsAnyItemActive()) {
    return;
  }
  if (std::string key = stateKey(); m_history.differs(key)) {
    m_history.record(std::move(key), {m_working->clone(), m_selectedPage});
  }
}

void EventEditor::restore(const EditState& state) {
  // The pages are new, and their editors with them
  m_working.emplace(state.event.clone());
  m_selectedPage = std::clamp(state.selectedPage, 0, std::max(0, m_working->pageCount() - 1));
}

void EventEditor::undo() {
  if (const EditState* state = m_history.undo()) {
    restore(*state);
  }
}

void EventEditor::redo() {
  if (const EditState* state = m_history.redo()) {
    restore(*state);
  }
}

void EventEditor::drawUndoButtons() {
  ImGui::BeginDisabled(!m_history.canUndo());
  if (ImGui::Button(trNOOP("Undo"))) {
    undo();
  }
  ImGui::SetItemTooltip("%s", trNOOP("Ctrl+Z"));
  ImGui::EndDisabled();
  ImGui::BeginDisabled(!m_history.canRedo());
  if (ImGui::Button(trNOOP("Redo"))) {
    redo();
  }
  ImGui::SetItemTooltip("%s", trNOOP("Ctrl+Shift+Z or Ctrl+Y"));
  ImGui::EndDisabled();
}

void EventEditor::apply() {
  if (!m_working || !m_event) {
    return;
  }
  // Only write it back if something changed, so opening and closing the editor doesn't mark the event as modified
  nlohmann::ordered_json before;
  nlohmann::ordered_json after;
  EventParser::serialize(before, *m_event);
  EventParser::serialize(after, *m_working);
  if (before == after) {
    return;
  }
  Event previous = m_event->clone();
  if (m_event->name() != m_working->name()) {
    m_event->setName(m_working->name());
  }
  if (m_event->note() != m_working->note()) {
    m_event->setNote(m_working->note());
  }
  // The event gets copies of its own, the pages being edited keep theirs
  std::vector<EventPage> pages;
  for (const auto& page : m_working->pages()) {
    pages.push_back(page.clone());
  }
  m_event->setPages(pages);
  m_event->renderer()->setPage(std::clamp(m_selectedPage, 0, std::max(0, m_event->pageCount() - 1)));

  // The editor edits events on the map that's open
  if (MapInfo* info = MainWindow::instance()->currentMapInfo(); info && info->mapLoaded() && info->map()->event(m_event->id()) == m_event) {
    MainWindow::instance()
        ->mapUndoStack(info->id())
        .push(std::make_unique<EventChangeCommand>(trFormat("Edit {}", Database::eventNameAndId(m_event)), info->id(), m_event->id(), std::move(previous), m_event->clone()));
  }
}

std::tuple<bool, bool> EventEditor::draw() {
  if (OREEventPageFormat == -1) {
    OREEventPageFormat = clip::register_format("application/ore-EventPage");
  }

  if (!m_event || !m_open) {
    return {!m_open, m_confirmed};
  }
  if (!m_working) {
    open();
  }

  const std::string title = trFormat("Event {} - ID {}", working().name(), working().id());
  if (beginDialog(title)) {
    // What changed last frame is a step to undo
    recordHistory();
    // While the editor has focus these are its own, rather than the map's; a text field being typed in keeps its own
    if (!ImGui::GetIO().WantTextInput) {
      if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z, ImGuiInputFlags_RouteFocused | ImGuiInputFlags_Repeat)) {
        undo();
      }
      if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z, ImGuiInputFlags_RouteFocused | ImGuiInputFlags_Repeat) ||
          ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y, ImGuiInputFlags_RouteFocused | ImGuiInputFlags_Repeat)) {
        redo();
      }
    }
    drawTemplatePicker();
    drawHeader();
    drawPages();
    drawLocalization();
    if (const auto button = endDialog(); button == DialogLayout::Button::Ok) {
      apply();
      m_confirmed = true;
    } else if (button == DialogLayout::Button::Apply) {
      apply();
    }
  }
  if (!m_open) {
    // Cancelled, closed or applied, the copy goes either way
    m_working.reset();
  }

  return {!m_open, m_confirmed};
}

void EventEditor::drawHeader() {
  ImGui::HBoxLayout layout("##event_editor_header", {ImGui::GetContentRegionAvail().x, 0}, 1.f);
  layout.addWidget();
  GroupBox nameGroup(trNOOP("Name"), "##orpg_event_editor_event_name_group", {ImGui::GetScaledValue(200), 0});
  if (nameGroup.begin()) {
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (std::string name = working().name(); ImGui::InputText("##orpg_event_editor_event_name", &name)) {
      working().setName(name);
    }
  }
  nameGroup.end();
  layout.addWidget();
  GroupBox noteGroup(trNOOP("Note"), "##orpg_event_editor_event_note_group", {ImGui::GetScaledValue(200), 0});
  if (noteGroup.begin()) {
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (std::string note = working().note(); ImGui::InputText("##orpg_event_editor_event_note", &note)) {
      working().setNote(note);
    }
  }
  noteGroup.end();

  layout.addWidget();
  if (ImGui::Button(trNOOP("Copy\nEvent Page"))) {
    clip::lock l;
    nlohmann::ordered_json pageJson = *working().page(m_selectedPage);
    auto v = pageJson.dump();
    l.set_data(OREEventPageFormat, v.data(), v.size());
    m_hasFormat = true;
  }
  layout.addWidget();
  ImGui::BeginDisabled(!m_hasFormat);
  if (ImGui::Button(trNOOP("Paste\nEvent Page"))) {
    clip::lock l;
    if (l.is_convertible(OREEventPageFormat)) {
      auto len = l.get_data_length(OREEventPageFormat);
      std::string page;
      page.resize(len);
      if (l.get_data(OREEventPageFormat, page.data(), len)) {
        nlohmann::ordered_json pageJson = nlohmann::ordered_json::parse(page);
        EventPage pastedPage = pageJson.get<EventPage>();
        working().addPage(pastedPage);
      }
    }
    m_hasFormat = false;
  }
  ImGui::EndDisabled();
  layout.addWidget();
  ImGui::BeginGroup();
  drawUndoButtons();
  ImGui::EndGroup();
  layout.addWidget();
  if (ImGui::Button(trNOOP("Save as\nTemplate"))) {
    m_templatePicker = TemplatePicker(Database::instance()->templates->templateList(Template::TemplateType::Event), 0);
  }
  layout.addWidget();
  ORE_DISABLE_EXPERIMENTAL_BEGIN();
  if (ImGui::Button(trNOOP("Insert\n Locale Keys"))) {
    m_maxLocaleLines = 0;
    for (auto& cmd : working().page(m_selectedPage)->list()) {
      if (cmd->hasStringReference("{}", SearchType::Text) && cmd->code() != EventCode::When_Selected) {
        m_maxLocaleLines++;
      }
    }
    ImGui::OpenPopup("Localization");
  }
  if (ImGui::IsItemHovered()) {
    ImGui::BeginTooltip();
    {
      ImGui::TextUnformatted(trNOOP(
          "Inserts string keys into all ShowText or ShowChoice commands on the page.\n- Keys must be seperated by line.\n- Key total must equal dialogue total.\nThis feature is temporary until "
          "a proper feature is introduced."));
      ImGui::EndTooltip();
    }
  }
  ORE_DISABLE_EXPERIMENTAL_END();
  layout.addStretch();
}

void EventEditor::drawTemplatePicker() {
  if (!m_templatePicker) {
    return;
  }
  auto [closed, confirmed] = m_templatePicker->draw();
  if (!closed) {
    return;
  }
  if (confirmed) {
    nlohmann::ordered_json eventJson;
    EventParser::serialize(eventJson, working());
    if (m_templatePicker.value().selection() == 0) {
      Database::instance()->templates->addTemplate(Template(Database::instance()->templates->templates.size() + 1,
                                                            tr("New Event Template") + " " + std::to_string(Database::instance()->templates->templates.size() + 1), "", Template::TemplateType::Event,
                                                            eventJson.dump(), {}));
    } else {
      Database::instance()->templates->templates.at(m_templatePicker.value().selection() - 1).setCommands(eventJson.dump());
    }
    if (Database::instance()->templates->serialize(Database::instance()->basePath / "data/Templates.json")) {
      ImGui::InsertNotification(ImGuiToast{ImGuiToastType::Success, trNOOP("Saved event as template successfully!")});
    } else {
      ImGui::InsertNotification(ImGuiToast{ImGuiToastType::Error, trNOOP("Failed to saved event as template!")});
    }
    Database::instance()->templates->templates.back().setCommands(eventJson.dump());
  }
  m_templatePicker.reset();
}

void EventEditor::drawPages() {
  const float height = dialogLayout().layout().addWidget(1.f);
  if (!ImGui::BeginChild("##event_editor_pages", {-FLT_MIN, std::max(height, ImGui::GetFrameHeightWithSpacing() * 10)})) {
    ImGui::EndChild();
    return;
  }
  if (ImGui::BeginTabBar("##orpg_event_editor_page", ImGuiTabBarFlags_Reorderable | ImGuiTabBarFlags_TabListPopupButton | ImGuiTabBarFlags_FittingPolicyScroll)) {
    int erasedIdx = 0;
    bool erased = false;
    for (int i = 0; i < working().pageCount(); ++i) {
      if (!working().page(i)) {
        continue;
      }
      if (i == m_selectedPage && !working().page(i)->editor()->isSelected()) {
        working().page(i)->editor()->select();
      }
      // The page needs its event for what "This Event" means in its routes and commands
      static_cast<EVPage*>(working().page(i)->editor())->setParent(this);
      auto [del, selected] = working().page(i)->editor()->draw(working().pageCount() > 1, i);

      if (del) {
        erasedIdx = i;
        erased = true;
      }

      if (selected && !del) {
        m_selectedPage = i;
        // The map shows the event's page with the same number, the edits only show up once they're applied
        if (i < m_event->pageCount()) {
          m_event->renderer()->setPage(i);
        }
      }
    }
    const auto curTabBar = ImGui::GetCurrentTabBar();
    std::vector<std::pair<int, int>> reorderTable;
    auto& pages = working().pages();
    int selectedPageId = static_cast<EVPage*>(working().page(m_selectedPage)->editor())->tabItem()->ID;
    for (int i = 0; i < pages.size(); i++) {
      auto pageEditor = static_cast<EVPage*>(working().page(i)->editor());
      for (int j = 0; j < curTabBar->Tabs.size(); j++) {
        int id = curTabBar->Tabs[j].ID == curTabBar->ReorderRequestTabId ? curTabBar->Tabs[curTabBar->Tabs[j].IndexDuringLayout].ID : curTabBar->Tabs[j].ID;
        if (pageEditor->tabItem()->ID == id) {
          if (selectedPageId == pageEditor->tabItem()->ID) {
            m_selectedPage = j;
          }
          reorderTable.emplace_back(id, j);
          break;
        }
      }
    }

    if (!std::ranges::is_sorted(reorderTable, [](const auto& a, const auto& b) { return a.second < b.second; })) {
      std::ranges::sort(pages, [&reorderTable](const EventPage& a, const EventPage& b) {
        auto itA = std::ranges::find_if(reorderTable, [&a](const std::pair<int, int>& a2) { return a2.first == static_cast<EVPage*>(a.editor())->tabItem()->ID; });
        auto itB = std::ranges::find_if(reorderTable, [&b](const std::pair<int, int>& a2) { return a2.first == static_cast<EVPage*>(b.editor())->tabItem()->ID; });
        return itA->second < itB->second;
      });
      // We need to let the event know it's been modified since we did it ourselves.
      working().setModified();
    }

    if (ImGui::TabItemButton(" + ", ImGuiTabItemFlags_Trailing | ImGuiTabItemFlags_NoReorder)) {
      working().addPage({});
      m_selectedPage = working().pageCount() - 1;
    }
    if (erased) {
      working().removePage(erasedIdx);
      if (erasedIdx == m_selectedPage) {
        m_selectedPage = std::max(0, m_selectedPage - 1);
      } else if (m_selectedPage > erasedIdx) {
        m_selectedPage--;
      }
    }
    ImGui::EndTabBar();
  }
  ImGui::EndChild();
}

void EventEditor::drawLocalization() {
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImGui::GetScaledSize(750, 650), ImGuiCond_Appearing);
  if (ImGui::BeginPopupModal("Localization", NULL, ImGuiWindowFlags_NoScrollbar)) {
    ImGui::TextUnformatted(m_maxLocaleLines == 0 ? trNOOP("No text found") : std::format("{} / {} keys required", m_localeLinesRequired, m_maxLocaleLines).c_str());
    if (ImGui::InputTextMultiline("##orpg_eventeditor_localization_multiline", &m_localizationInput,
                                  ImVec2{ImGui::GetContentRegionAvail().x - ImGui::GetStyle().FramePadding.x, ImGui::GetContentRegionAvail().y - ImGui::GetStyle().FramePadding.y * 5}))

    {
      int count = 0;
      for (char c : m_localizationInput) {
        if (c == '\n') {
          ++count;
        }
      }
      m_localeLinesRequired = count;
    }
    ImGui::BeginGroup();
    {
      ImGui::BeginDisabled(m_localeLinesRequired > m_maxLocaleLines || m_localeLinesRequired < m_maxLocaleLines);
      if (ImGui::Button("OK")) {
        m_localeConfirm = true;
        int index{0};

        int mapId = Database::instance()->mapInfos->currentMap()->id();
        int eventId = id();
        int pageId = m_selectedPage + 1;

        Database::instance()->locales->loadMap(Database::instance()->basePath / std::format("locales/en/Map0{:03}.json", mapId));

        std::vector<std::string> lines = splitString(m_localizationInput, '\n');
        std::vector<std::string> choiceLines;

        int localeIndex{1};
        for (auto& line : lines) {
          for (int i = 0; i < Database::instance()->locales->locales.size(); i++) {
            if (Database::instance()->locales->locales.at(i).first == trim(line)) {
              Database::instance()->locales->locales.at(i).first = std::format("Map{}-EV{}-Page{}-{}", mapId, eventId, pageId, localeIndex);
              localeIndex++;
            }
          }
        }

        for (auto& cmd : working().page(m_selectedPage)->list()) {
          if (cmd->code() == EventCode::Show_Choices) {
            if (cmd->hasStringReference("{}", SearchType::Text)) {
              if (!m_choiceParsing) {
                m_choiceParsing = true;
              }

              std::shared_ptr<ShowChoiceCommand> choiceCmd = std::static_pointer_cast<ShowChoiceCommand>(cmd);
              int showChoiceIndex{0};
              for (auto& choiceStr : choiceCmd->choices) {
                // choiceCmd->choices.at(setStringReference("{}", lines.at(index), SearchType::Text);
                int idx = stoi(lines.at(index));
                choiceCmd->choices.at(showChoiceIndex) = "{" + trim(Database::instance()->locales->locales.at(idx).first) + "}";
                if (m_choiceParsing) {
                  choiceLines.insert(choiceLines.begin() + showChoiceIndex, choiceStr);
                } else {
                  choiceLines.push_back(choiceStr);
                }
                showChoiceIndex++;
                index++;
              }
            }
          } else if (cmd->code() == EventCode::Show_Text) {
            if (cmd->hasStringReference("{}", SearchType::Text)) {
              int idx = stoi(lines.at(index));
              if (idx < Database::instance()->locales->locales.size()) {
                cmd->setStringReference("{}", "{" + trim(Database::instance()->locales->locales.at(idx).first) + "}", SearchType::Text);
              }
              index++;
            }
          }
          if (cmd->code() == EventCode::When_Selected) {
            if (cmd->hasStringReference("{}", SearchType::Text)) {
              cmd->setStringReference("", choiceLines.at(0), SearchType::Text);
              choiceLines.erase(choiceLines.begin(), choiceLines.begin() + 1);
            }
          }
          if (cmd->code() == EventCode::End_del_ShowChoices && m_choiceParsing) {
            m_choiceParsing = false;
          }
        }
        m_choiceParsing = false;
        m_maxLocaleLines = 0;
        m_localeLinesRequired = 0;

        Database::instance()->locales->saveCurrentLocale();
        m_localizationInput.clear();
        ImGui::CloseCurrentPopup();
      }
      ImGui::EndDisabled();
      ImGui::SameLine();
      if (ImGui::Button("Cancel")) {
        m_localeConfirm = false;
        m_localizationInput.clear();
        m_maxLocaleLines = 0;
        m_localeLinesRequired = 0;
        ImGui::CloseCurrentPopup();
      }
      ImGui::EndGroup();
    }
    ImGui::EndPopup();
  }
}
IEventEditor* IEventEditor::create(Event* ev) { return new EventEditor(ev); }
