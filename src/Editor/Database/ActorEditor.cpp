#include "Editor/Database/ActorEditor.hpp"
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif
#include "Editor/App/Managers/ClipboardManager.hpp"
#include "Editor/Database/RecordNames.hpp"
#include "glacier/core/Translation.hpp"

#include <algorithm>
#include <format>

#if ORE_COMPILE_LAYOUTS
#include "Editor/Database/ActorGeneral.ui.hpp"
#endif

namespace editor {
using namespace glacier;

ActorEditor::ActorEditor() {
  m_list = emplaceChild<TableView>();
  m_general = emplaceChild<HeaderedGroupBox>();
  const auto translate = [this] {
    m_list->setHeaders({tr("Actor")});
    m_general->setTitle(tr("General Settings"));
  };
  translate();
  m_translation = translations().changed.connectScoped(translate);
  m_form = m_general->emplaceChild<JsonLayout>();
  auto& factory = m_form->factory();
  factory.registerType<ComboBox>("ComboBox");
  factory.registerType<SpinBox>("SpinBox");
  factory.registerType<ScriptEditor>("ScriptEditor");
  DiagnosticBag diagnostics;
#if ORE_COMPILE_LAYOUTS
  if (!m_form->load(generated::ActorGeneral, diagnostics))
    return;
#else
  const auto bytes = Resource::read(":/assets/layouts/ActorGeneral.json");
  if (!bytes || !m_form->load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics))
    return;
#endif
#if ORE_LIVE_LAYOUTS
  LiveLayouts::track(*m_form, "ActorGeneral");
#endif
  m_name = dynamic_cast<LineEdit*>(m_form->widget("name"));
  m_nickname = dynamic_cast<LineEdit*>(m_form->widget("nickname"));
  m_profile = dynamic_cast<ScriptEditor*>(m_form->widget("profile"));
  m_note = dynamic_cast<ScriptEditor*>(m_form->widget("note"));
  m_class = dynamic_cast<ComboBox*>(m_form->widget("classId"));
  m_initial = dynamic_cast<SpinBox*>(m_form->widget("initialLevel"));
  m_maximum = dynamic_cast<SpinBox*>(m_form->widget("maxLevel"));
  if (!m_name || !m_nickname || !m_profile || !m_note || !m_class || !m_initial || !m_maximum) {
    diagnostics.error("{}", tr("Missing or invalid controls in ActorGeneral.json"));
    return;
  }
  m_ready = true;
  m_list->rowSelected.connect([this](int row) {
    if (!m_updating && row >= 0 && row < int(m_visible.size()))
      populate(m_visible[row]);
  });
  for (auto* input : {m_name, m_nickname})
    input->textChanged.connect([this](auto) { updateRecord(); });
  for (auto* input : {m_profile, m_note})
    input->textChanged.connect([this](auto) { updateRecord(); });
  for (auto* input : {m_initial, m_maximum})
    input->valueChanged.connect([this](int) { updateRecord(); });
  m_class->currentIndexChanged.connect([this](int) { updateRecord(); });
}

bool ActorEditor::load(const std::filesystem::path& file, bool reload) {
  if (!m_ready || !m_document.load(file, reload))
    return false;
  m_classes.clear();
  std::vector<std::string> names;
  const auto classes = rpgm::databaseValue(file.parent_path() / "Classes.json");
  for (size_t i = 1; i < classes.size(); ++i) {
    const auto& job = classes[i];
    if (!job.contains("name") || !job["name"].is_string())
      continue;
    m_classes.push_back(int(i));
    names.push_back(std::format("{:04}: {}", i, job.value("name", "")));
  }
  // A project may reference a class that was removed. Never silently
  // substitute the first available class when editing a different field.
  for (const auto& actor : m_document.records()) {
    if (std::ranges::find(m_classes, actor.classId) == m_classes.end()) {
      m_classes.push_back(actor.classId);
      names.push_back(std::format("{:04}", actor.classId));
    }
  }
  m_class->setItems(std::move(names));
  refresh(0);
  return true;
}

std::string_view ActorEditor::name() const {
  if (m_row < 0)
    return {};
  return m_document.records()[m_row].name;
}

std::string ActorEditor::rowName(int row, bool showStatus) const {
  const auto& actor = m_document.records()[row];
  return std::format("{:04}: {}{}", actor.index, actor.name, showStatus && m_document.isRecordModified(row) ? "*" : "");
}

void ActorEditor::filter(std::string_view query, bool nameOnly) {
  if (m_query == query && m_nameOnly == nameOnly)
    return;
  m_query = query;
  m_nameOnly = nameOnly;
  refresh(m_row);
}

void ActorEditor::refresh(int row) {
  m_updating = true;
  m_list->clearRows();
  m_visible.clear();
  int selected = 0;
  for (int i = 0; i < int(m_document.records().size()); ++i) {
    if (!m_query.empty() && !(m_nameOnly ? m_document.records()[i].name : rowName(i, false)).contains(m_query))
      continue;
    if (row == i)
      selected = int(m_visible.size());
    m_visible.push_back(i);
    m_list->addRow({rowName(i)});
  }
  if (!m_visible.empty()) {
    m_list->setSelectedRow(selected);
    m_list->scrollToRow(selected);
  }
  m_updating = false;
  populate(m_visible.empty() ? -1 : m_visible[selected]);
}

void ActorEditor::populate(int row) {
  m_row = row;
  m_form->setVisible(row >= 0);
  hidePopup();
  if (row < 0)
    return;
  m_updating = true;
  const auto& actor = m_document.records()[row];
  m_name->setText(actor.name);
  m_nickname->setText(actor.nickname);
  m_profile->setText(actor.profile);
  m_note->setText(actor.note);
  m_initial->setRange(1, actor.maxLevel);
  m_initial->setValue(actor.initialLevel);
  m_maximum->setRange(actor.initialLevel, 99);
  m_maximum->setValue(actor.maxLevel);
  const auto index = std::ranges::find(m_classes, actor.classId) - m_classes.begin();
  if (index == std::ssize(m_classes)) {
    // A pasted actor can refer to a class absent from this project.
    m_classes.push_back(actor.classId);
    auto names = m_class->items();
    names.push_back(std::format("{:04}", actor.classId));
    m_class->setItems(std::move(names));
  }
  m_class->setCurrentIndex(int(index));
  m_updating = false;
}

void ActorEditor::updateRecord() {
  if (m_updating || m_row < 0 || m_class->currentIndex() < 0)
    return;
  auto actor = m_document.records()[m_row];
  actor.name = m_name->text();
  actor.nickname = m_nickname->text();
  actor.profile = m_profile->text();
  actor.note = m_note->text();
  actor.initialLevel = m_initial->value();
  actor.maxLevel = m_maximum->value();
  actor.classId = m_classes[m_class->currentIndex()];
  if (m_document.update(m_row, std::move(actor))) {
    m_list->setCellText(m_list->selectedRow(), 0, rowName(m_row));
    m_initial->setRange(1, m_maximum->value());
    m_maximum->setRange(m_initial->value(), 99);
  }
}

void ActorEditor::undo(bool redo) {
  if (const int row = m_document.undo(redo); row >= 0)
    refresh(row);
}

bool ActorEditor::save() {
  if (!m_document.isModified())
    return true;
  if (!m_document.save())
    return false;
  // Keep the current selection and scroll position while clearing markers.
  for (int row = 0; row < int(m_visible.size()); ++row)
    m_list->setCellText(row, 0, rowName(m_visible[row]));
  return true;
}

void ActorEditor::discard() {
  m_document.discard();
  refresh(m_row);
}

void ActorEditor::setGeometry(const Rect& area) {
  Widget::setGeometry(area);
  const float width = util::clamp(area.width * .25f, 150.f, 275.f);
  m_list->setGeometry({area.x, area.y, width, area.height});
  m_general->setGeometry({area.x + width + 6, area.y, util::max(0.f, area.width - width - 6), area.height});
  m_form->setGeometry(m_general->contentsRect());
}

bool ActorEditor::handle(render::Renderer& renderer, const render::InputEvent& event, Vec2 cursor) {
  using enum render::InputEventType;
  if (!m_ready || !isVisible())
    return false;
  if (m_row >= 0 && m_list->isFocused() && (event.type == KeyCopy || event.type == KeyPaste || event.type == KeyCut)) {
    auto& clipboard = ::ClipboardManager::instance();
    constexpr auto kind = ::ClipboardManager::Kind::Actors;
    if (event.type == KeyPaste) {
      if (const auto actors = clipboard.get(kind); actors && (m_query.empty() || actors->size() == 1) && m_document.paste(m_row, *actors))
        refresh(m_row);
    } else {
      const bool copied = clipboard.set(kind, m_document.copy(m_row));
      if (event.type == KeyCut && copied && m_document.clear(m_row))
        refresh(m_row);
    }
    return true;
  }
  if (m_list->handleScrollBarEvent(event))
    return true;
  if (event.type == MouseWheel && m_row >= 0 && (m_initial->handleWheel(event.y, cursor) || m_maximum->handleWheel(event.y, cursor)))
    return true;
  if (event.type == MouseWheel && m_list->handleWheel(event.y, cursor))
    return true;
  if (event.type == MouseMove) {
    m_list->handleMouseMove(cursor);
    if (m_row >= 0) {
      m_initial->handleMouseMove(cursor);
      m_maximum->handleMouseMove(cursor);
      for (auto* input : std::array<Widget*, 3>{m_class, m_name, m_nickname})
        input->setHovered(input->geometry().contains(cursor));
    }
  }
  if (event.type == MouseDown && event.button == 1) {
    if (m_list->handleClick(cursor))
      return true;
    if (m_row >= 0 && m_class->geometry().contains(cursor)) {
      m_class->showPopup(renderer);
      return true;
    }
    if (m_row >= 0 && (m_initial->handleClick(cursor) || m_maximum->handleClick(cursor)))
      return true;
  }
  if (m_row < 0)
    return false;
  for (auto* input : {m_profile, m_note})
    if (input->isFocused() && input->handleEvent(event))
      return true;
  return false;
}

void ActorEditor::hidePopup() {
  if (m_class)
    m_class->hidePopup();
}
void ActorEditor::pollPopups() {
  if (m_class)
    m_class->pollPopupEvents();
}
void ActorEditor::renderPopups(render::Renderer& renderer, const Theme& theme) {
  if (m_class)
    m_class->renderPopup(renderer, theme);
}
} // namespace editor
