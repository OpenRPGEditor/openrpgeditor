#include "Editor/Database/ClassEditor.hpp"
#include "Database/ClassCurves.hpp"
#include "Database/ClassLearnings.hpp"
#include "Editor/Database/ClassController.hpp"
#include "Editor/Database/DatabaseCategory.hpp"
#include "Editor/Database/EffectController.hpp"
#include "Editor/Database/EffectList.hpp"
#include "Editor/Database/RecordForm.hpp"
#include "Editor/Database/RPGEquations.hpp"
#include "Editor/Widgets/ParameterGraphButton.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/Slider.hpp"
#include "glacier/widgets/input/TextEdit.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <cstdint>
#include <limits>
#if ORE_COMPILE_LAYOUTS
#include "Editor/Database/ClassRecord.ui.hpp"
#include "Editor/Database/ExperienceCurve.ui.hpp"
#include "Editor/Database/LearningRecord.ui.hpp"
#include "Editor/Database/ParameterCurve.ui.hpp"
#endif
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <format>
#include <string>
#include <utility>

namespace editor {
namespace {
constexpr std::array COLORS{0xcf805e, 0x5080de, 0xc04060, 0x90b15f, 0xbf50af, 0x409f40, 0x50afde, 0xe5aa35};
constexpr std::array SETTINGS{"basis", "extra", "accelA", "accelB"};

int maximum(int index) {
  return index < 2 ? 9999 : 999;
}

using Curve = rpgm::curves::Levels;

} // namespace

struct ClassEditor::Impl {
  record::Selection selected;
  glacier::Dialog dialog{""};
  glacier::DialogButtonBox footer;
  record::Form main, parameter, experience, learning;
  record::Form* active{};
  EffectList* traits{};
  record::EffectController traitController;
  std::shared_ptr<EffectChoices> choices;
  Curve values{};
  record::ClassController controller{selected};
  int parameterIndex{}, drag{-1};
  int originalSkill{};
  bool conflict{};
  int preferredSkill{};
  std::vector<int> skills;
  rpgm::curves::Experience exp{};
  glacier::Vec2 pointer{};
  bool updating{};
  glacier::ScopedConnection translation;

  Impl(ClassEditor& owner, DatabasePages& pages, std::shared_ptr<EffectChoices> data)
  : selected{.pages = pages, .category = categoryId(DatabaseCategory::Class), .path = {}}
  , main(owner)
  , parameter(dialog)
  , experience(dialog)
  , learning(owner)
  , choices(data ? std::move(data) : std::make_shared<EffectChoices>()) {
    dialog.setOpen(false);
    dialog.setResizable(true);
    dialog.setMinimumSize({.width = 550, .height = 410});
    dialog.rejected.connect([this] {
      refresh();
    });

    main.layout->factory().registerNative<ParameterGraphButton>();
    main.layout->factory().registerType("EffectList", [this](glacier::Widget& parent, const glacier::WidgetFactory::Properties&) {
      traits = parent.emplaceChild<EffectList>(choices);
      return glacier::WidgetFactory::Control{.widget = traits};
    });
#if ORE_COMPILE_LAYOUTS
    if (!main.load("ClassRecord", &glacier::generated::CLASS_RECORD) || !parameter.load("ParameterCurve", &glacier::generated::PARAMETER_CURVE) ||
        !experience.load("ExperienceCurve", &glacier::generated::EXPERIENCE_CURVE) || !learning.load("LearningRecord", &glacier::generated::LEARNING_RECORD)) {
      return;
    }
#else
    if (!main.load("ClassRecord", nullptr) || !parameter.load("ParameterCurve", nullptr) || !experience.load("ExperienceCurve", nullptr) || !learning.load("LearningRecord", nullptr)) {
      return;
    }
#endif
    if (!traits) {
      return;
    }

    traits->changed.connect([this](record::Json entries) {
      if (!updating && active == &main && !traitController.apply(selected, std::move(entries), traits->rowChange())) {
        refresh();
      }
    });

    main.edit("name")->textChanged.connect([this](std::string_view text) {
      if (!updating) {
        controller.setName(text);
      }
    });

    main.get<glacier::TextEdit>("note")->textChanged.connect([this](std::string_view text) {
      if (!updating) {
        controller.setNote(text);
      }
    });

    for (int i = 0; i < 8; ++i) {
      auto* button = main.button(std::format("params/{}", i));
      button->clicked.connect([this, i] {
        editParameter(i);
      });
    }

    main.button("expParams")->clicked.connect([this] {
      editExperience();
    });

    for (auto* form : {&parameter, &experience, &learning}) {
      form->button("cancel")->clicked.connect([this] {
        refresh();
      });
    }

    parameter.spin("level")->setRange(1, 99);
    parameter.spin("growth")->setRange(0, 20);
    for (const auto* key : {"start", "end", "growth"}) {
      parameter.spin(key)->valueChanged.connect([this](int) {
        if (!updating) {
          updateParameterEquation();
        }
      });
    }

    parameter.spin("level")->valueChanged.connect([this](int level) {
      if (!updating) {
        syncLevel(level);
      }
    });

    parameter.spin("value")->valueChanged.connect([this](int value) {
      if (!updating) {
        const int index = parameter.spin("level")->value() - 1;
        values[index] = value;
        if (index == 0 || index == 98) {
          parameter.spin(index ? "end" : "start")->setValue(value);
        }
      }
    });

    for (int i = 0; i < 5; ++i) {
      parameter.button(std::format("rank{}", i))->clicked.connect([this, i] {
        rpg::equations::quickGenerateParameters(4 - i, parameterIndex, maximum(parameterIndex), values);
        syncLevel(parameter.spin("level")->value());
      });
    }

    parameter.button("generate")->clicked.connect([this] {
      rpg::equations::generateParameters(parameter.spin("start")->value(), parameter.spin("end")->value(), parameter.spin("growth")->value(), values);
      syncLevel(parameter.spin("level")->value());
    });

    parameter.button("accept")->clicked.connect([this] {
      finish(controller.applyParameter(parameterIndex, values));
    });

    for (int i = 0; i < 4; ++i) {
      auto* spin = experience.spin(SETTINGS[i]);
      spin->valueChanged.connect([this, i](int value) {
        if (!updating) {
          exp[i] = value;
          updateExperience();
        }
      });
    }

    experience.get<glacier::CheckBox>("next")->toggled.connect([this](bool) {
      updateExperience();
    });

    experience.button("accept")->clicked.connect([this] {
      finish(controller.applyExperience(exp));
    });

    for (auto* table : {main.table("learnings"), learning.table("skills"), experience.table("levels")}) {
      table->setColumnsResizable(true);
    }

    main.table("learnings")->setFirstColumnWidth(64);
    main.table("learnings")->rowSelected.connect([this](int row) {
      updateLearningButtons(row);
    });

    main.table("learnings")->dummyRowActivated.connect([this] {
      editLearning(-1);
    });

    main.button("addSkill")->clicked.connect([this] {
      editLearning(-1);
    });

    main.button("editSkill")->clicked.connect([this] {
      editSelectedLearning();
    });

    main.button("removeSkill")->clicked.connect([this] {
      removeLearning();
    });

    learning.table("skills")->rowSelected.connect([this](int row) {
      if (!updating && row >= 0 && std::cmp_less(row, skills.size())) {
        preferredSkill = skills.at(row);
      }
    });

    learning.edit("search")->textChanged.connect([this](std::string_view) {
      if (!updating) {
        showSkills(preferredSkill);
      }
    });

    learning.button("accept")->clicked.connect([this] {
      applyLearning();
    });

    translation = glacier::translations().changed.connectScoped([this] {
      refresh();
    });
  }

  void layoutDialog(glacier::Rect viewport) {
    dialog.layoutIn(viewport, {.width = 720, .height = 560});
    active->layout->setGeometry(dialog.contentsRect());
    footer.layout(active->layout->widget("footer")->geometry(), {active->button("accept"), active->button("cancel"), nullptr});
  }

  void show(record::Form& next) {
    const bool curve = &next == &parameter || &next == &experience;
    if (active != nullptr && !curve) {
      active->layout->setVisible(false);
    }

    conflict = false;
    if (&next != &main) {
      auto* const apply = next.button("accept");
      apply->setText(glacier::tr("Apply"));
      apply->setToolTip({});
      apply->setEnabled(true);
    }

    active = &next;
    active->layout->setVisible(true);
    if (curve) {
      dialog.setTitle(&next == &parameter ? glacier::tr("Parameter Curve") : glacier::tr("EXP Curve"));
      dialog.setOpen(true);
      layoutDialog(main.layout->geometry());
    }

    drag = -1;
  }

  // Read only the requested slots. Switching classes must not rebuild a large skills index.
  struct SkillNames {
    const record::Json* draft;
    const std::vector<std::string>* loaded;

    [[nodiscard]] std::size_t size() const {
      if (draft != nullptr) {
        return draft->size();
      }

      return loaded != nullptr ? loaded->size() : 0;
    }

    [[nodiscard]] std::string at(std::size_t slot) const {
      if (draft != nullptr) {
        return record::text(record::at(*draft, slot), "name");
      }

      return loaded != nullptr ? loaded->at(slot) : std::string{};
    }
  };

  [[nodiscard]] SkillNames skillNames() const {
    const auto& names = choices->names();
    const auto skillsIt = names.find("skills");
    return {.draft = selected.pages.editedCatalogue("skills"), .loaded = skillsIt == names.end() ? nullptr : &skillsIt->second};
  }

  void finish(bool saved) {
    if (!saved) {
      conflict = true;
      auto* const apply = active->button("accept");
      apply->setText(glacier::tr("Cannot apply"));
      apply->setToolTip(glacier::tr("Cancel and reopen this entry to see the latest changes."));
      apply->setEnabled(false);
      return;
    }

    if (dialog.isOpen()) {
      dialog.accept();
    }

    refresh(active == &learning ? controller.learningIndex() : main.table("learnings")->selectedRow());
  }

  void refresh(int position = -1) {
    dialog.setOpen(false);
    main.layout->setVisible(false);
    if (active) {
      active->layout->setVisible(false);
    }

    active = nullptr;
    const auto& obj = selected.value();
    if (!traits || !obj.is_object()) {
      if (traits != nullptr) {
        traits->setEntries(true, record::Json::array(), true);
      }

      return;
    }

    updating = true;
    show(main);
    choices->setProject(selected.pages.file().parent_path());
    main.edit("name")->setText(record::text(obj, "name"));
    auto* const note = main.get<glacier::TextEdit>("note");
    note->clearHistory();
    note->setText(record::text(obj, "note"));
    const bool reset = traitController.bind(selected);
    traits->setEntries(traitController.traits(), traitController.entries(), reset);
    controller.load();
    for (std::size_t index = 0; index < COLORS.size(); ++index) {
      auto* graph = main.get<ParameterGraphButton>(std::format("params/{}", index));
      graph->setCurve(controller.curve(index), maximum(static_cast<int>(index)), glacier::Color::fromHex(COLORS.at(index)));
    }

    exp = controller.experience();

    main.button("expParams")->setText(std::format("[{}, {}, {}, {}]", exp[0], exp[1], exp[2], exp[3]));
    auto* table = main.table("learnings");
    if (position < 0) {
      position = table->selectedRow();
    }

    table->setHeaders({glacier::tr("Level"), glacier::tr("Skill"), glacier::tr("Note")});
    table->setDummyRow(glacier::TableView::DummyRowMode::DoubleClick, glacier::tr("Add skill…"));
    table->clearRows();
    const auto names = skillNames();
    const rpgm::ClassLearnings list(obj);
    for (std::size_t index = 0; index < list.size(); ++index) {
      const auto entry = list.at(index);
      const int id = entry.skillId();
      table->addRow({std::to_string(entry.level()), id >= 0 && static_cast<std::size_t>(id) < names.size() ? names.at(id) : std::format("#{}", id), entry.note()});
    }

    if (table->rowCount() > 0) {
      table->setSelectedRow(glacier::util::clamp(position, 0, table->rowCount() - 1));
    }

    updateLearningButtons(table->selectedRow());
    updating = false;
  }

  void editParameter(int index) {
    parameterIndex = index;
    values = controller.curve(index);
    updating = true;
    for (auto* id : {"start", "end", "value"}) {
      parameter.spin(id)->setRange(index == 1 ? 0 : 1, maximum(index));
    }

    parameter.spin("growth")->setValue(10);
    parameter.get<glacier::Label>("caption")->setText(glacier::trFormat("{} · Drag across the graph to edit levels", main.button(std::format("params/{}", index))->text()));
    show(parameter);
    syncLevel(1);
  }

  void updateParameterEquation() const {
    const int start = parameter.spin("start")->value();
    const int end = parameter.spin("end")->value();
    const int growth = parameter.spin("growth")->value();
    parameter.get<glacier::Label>("symbols")->setText(glacier::trFormat("Generate Curve   ·   L = level   ·   t = (L − 1) / 98   ·   g = ({} − 10) / 10", growth));
    parameter.get<glacier::Label>("equation")->setText(glacier::trFormat("P(L) = ceil({0} + ({1} − {0}) × (t + g × (t² − t)))", start, end));
  }

  void syncLevel(int level) {
    updating = true;
    parameter.spin("start")->setValue(values.front());
    parameter.spin("end")->setValue(values.back());
    parameter.spin("level")->setValue(level);
    parameter.spin("value")->setValue(values[level - 1]);
    updateParameterEquation();
    updating = false;
  }

  void editExperience() {
    updating = true;
    for (std::size_t index = 0; index < exp.size(); ++index) {
      auto* spin = experience.spin(SETTINGS.at(index));
      const int value = exp.at(index);
      // Imported classes can exceed the stock editor ranges.
      const int low = glacier::util::min(index == 1 ? 0 : 10, value);
      const int high = glacier::util::max(index == 1 ? 40 : 50, value);
      auto* slider = experience.get<glacier::Slider>(std::format("{}Slider", SETTINGS.at(index)));
      slider->setRange(static_cast<float>(low), static_cast<float>(high));
      spin->setRange(low, high);
      spin->setValue(value);
      slider->setValue(static_cast<float>(value));
    }

    updating = false;
    show(experience);
    updateExperience();
  }

  void updateExperience() {
    auto* table = experience.table("levels");
    table->clearRows();
    table->setHeaders({glacier::tr("Level"), glacier::tr("Total"), glacier::tr("Next")});
    const bool next = experience.get<glacier::CheckBox>("next")->isChecked();
    const auto symbols = glacier::trFormat("L = level   ·   n = L − 1   ·   p = 0.9 + {} / 250", exp.at(2));
    experience.get<glacier::Label>("symbols")->setText(next ? glacier::trFormat("{}   ·   Next = EXP(L + 1) − EXP(L)", symbols) : symbols);
    experience.get<glacier::Label>("equation")
        ->setText(exp.at(3) <= 0 ? glacier::tr("EXP(L) = 0 when Acceleration B is zero or negative")
                                 : glacier::trFormat("EXP(L) = round({} × n^p × L × (L + 1) / (6 + L² / (50 × {})) + {} × n)", exp.at(0), exp.at(3), exp.at(1)));

    const auto totalAt = [this](int level) {
      return rpg::equations::experienceForLevel(level, exp.at(0), exp.at(1), exp.at(2), exp.at(3));
    };

    auto total = totalAt(1);
    for (std::size_t index = 0; index < values.size(); ++index) {
      const int level = static_cast<int>(index) + 1;
      const bool last = index + 1 == values.size();
      const auto following = last ? total : totalAt(level + 1);
      const auto delta = static_cast<std::int64_t>(following) - total;
      const std::int64_t plotted = next ? delta : total;
      values.at(index) = static_cast<int>(glacier::util::clamp<std::int64_t>(plotted, 0, std::numeric_limits<int>::max()));
      table->addRow({std::to_string(level), std::to_string(total), last ? "—" : std::to_string(delta)});
      total = following;
    }
  }

  void updateLearningButtons(int row) const {
    main.button("editSkill")->setEnabled(row >= 0);
    main.button("removeSkill")->setEnabled(row >= 0);
  }

  void editSelectedLearning() {
    const int row = main.table("learnings")->selectedRow();
    if (row >= 0) {
      editLearning(row);
    }
  }

  void editLearning(int index) {
    const auto entry = controller.openLearning(index, main.table("learnings")->selectedRow());
    if (!entry) {
      refresh(index);
      return;
    }

    updating = true;
    learning.edit("search")->setText("");
    auto* const level = learning.spin("skillLevel");
    const int value = index < 0 ? 1 : entry->level();
    level->setRange(glacier::util::min(1, value), glacier::util::max(99, value));
    level->setValue(value);
    learning.edit("skillNote")->setText(entry->note());
    updating = false;
    show(learning);
    originalSkill = entry->skillId();
    preferredSkill = originalSkill;
    showSkills(preferredSkill);
  }

  void showSkills(int id) {
    updating = true;
    auto* const table = learning.table("skills");
    table->setHeaders({glacier::tr("ID"), glacier::tr("Skill")});
    table->setFirstColumnWidth(90);
    table->clearRows();
    skills.clear();
    const auto names = skillNames();
    int selectedRow = 0;
    const auto search = learning.edit("search")->text();
    const auto add = [&](int skill, const std::string& name) {
      if (!std::ranges::contains_subrange(name, search, [](unsigned char left, unsigned char right) {
            return std::tolower(left) == std::tolower(right);
          })) {
        return;
      }

      if (skill == id) {
        selectedRow = static_cast<int>(skills.size());
      }

      skills.push_back(skill);
      table->addRow({std::format("{:04}", skill), name});
    };

    for (std::size_t slot = 1; slot < names.size(); ++slot) {
      add(static_cast<int>(slot), names.at(slot));
    }

    if (controller.learningIndex() >= 0 && (originalSkill <= 0 || std::cmp_greater_equal(originalSkill, names.size()))) {
      add(originalSkill, glacier::trFormat("Missing skill #{}", originalSkill));
    }

    learning.button("accept")->setEnabled(!conflict && !skills.empty());
    if (!skills.empty()) {
      table->setSelectedRow(selectedRow);
    }

    updating = false;
  }

  void applyLearning() {
    const int row = learning.table("skills")->selectedRow();
    if (conflict || row < 0 || std::cmp_greater_equal(row, skills.size())) {
      return;
    }

    finish(controller.applyLearning(learning.spin("skillLevel")->value(), skills.at(row), std::string(learning.edit("skillNote")->text())));
  }

  void removeLearning() {
    const int index = main.table("learnings")->selectedRow();
    if (index >= 0) {
      // A stale selection needs the current list just as a successful removal does.
      static_cast<void>(controller.removeLearning(index));
      refresh(index);
    }
  }

  void drawLevel() {
    const auto bounds = parameter.layout->widget("graph")->geometry();
    if (bounds.width <= 0 || bounds.height <= 0) {
      return;
    }

    const int index = glacier::util::clamp(int((pointer.x - bounds.x) * 99 / bounds.width), 0, 98);
    const auto value = glacier::util::clamp(int(std::round((bounds.bottom() - pointer.y) * maximum(parameterIndex) / bounds.height)), parameterIndex == 1 ? 0 : 1, maximum(parameterIndex));
    if (drag >= 0 && drag != index) {
      const auto first = values[drag];
      for (int i = drag; i != index; i += index > drag ? 1 : -1) {
        values[i] = first + (value - first) * (i - drag) / (index - drag);
      }
    }

    values[index] = value;
    drag = index;
    syncLevel(index + 1);
  }
};

ClassEditor::ClassEditor(DatabasePages& pages, std::shared_ptr<EffectChoices> choices)
: m(std::make_unique<Impl>(*this, pages, std::move(choices))) {}

ClassEditor::~ClassEditor() = default;

EffectList* ClassEditor::effects() const {
  return m->active == &m->main ? m->traits : nullptr;
}

void ClassEditor::setRecord(std::string path) {
  const bool changed = m->selected.path != path;
  m->selected.path = std::move(path);
  m->refresh(changed ? 0 : -1);
}

bool ClassEditor::selectLearning(int row, bool focus) {
  if (m->active != &m->main) {
    return false;
  }

  auto* table = m->main.table("learnings");
  if (row < 0 || row >= table->rowCount()) {
    return false;
  }

  table->setSelectedRow(row);
  table->scrollToRow(row);
  if (focus) {
    for (auto* widget : glacier::FocusChain(*m->main.layout).tabStops()) {
      widget->setFocused(widget == table);
    }
  }

  return true;
}

void ClassEditor::refresh() {
  m->refresh();
}

void ClassEditor::setGeometry(const glacier::Rect& bounds) {
  glacier::Widget::setGeometry(bounds);
  m->main.layout->setGeometry(bounds);
  m->learning.layout->setGeometry(bounds);
}

bool ClassEditor::handle(const glacier::render::InputEvent& event, glacier::Rect viewport) {
  using enum glacier::render::InputEventType;
  auto* form = m->active;
  if (!isVisible() || form == nullptr || m->selected.pages.category() != categoryId(DatabaseCategory::Class)) {
    return false;
  }

  if (event.type == MouseDown || event.type == MouseUp || event.type == MouseMove) {
    m->pointer = {.x = event.x, .y = event.y};
  }

  if (m->dialog.isOpen() && m->drag < 0 && m->dialog.handleMove(event, viewport)) {
    if (m->dialog.isOpen()) {
      m->layoutDialog(viewport);
    }

    return true;
  }

  if (m->drag >= 0) {
    const bool lost = (event.type == MouseMove || event.type == MouseLeave) && event.leftButtonHeld == false;
    if (lost || event.type == FocusLost || event.type == MouseUp || event.type == MouseDown) {
      m->drag = -1;
      if (event.type != MouseDown) {
        return true;
      }
    }
  }

  if ((event.type == MouseDown || event.type == MouseWheel) && !viewport.contains(m->pointer)) {
    return false;
  }

  if (event.type == KeyEscape && form != &m->main) {
    if (!form->handle(event, m->pointer)) {
      m->refresh();
    }

    return true;
  }

  if (form == &m->parameter) {
    if (event.type == MouseDown && event.button == 1 && form->layout->widget("graph")->geometry().contains(m->pointer)) {
      m->drawLevel();
      return true;
    }

    if (event.type == MouseMove && m->drag >= 0) {
      m->drawLevel();
      return true;
    }
  } else {
    const auto* detailTable = form == &m->learning ? "skills" : "levels";
    auto* table = form->table(form == &m->main ? "learnings" : detailTable);
    if (form->tableInput(*table, event, m->pointer)) {
      if (m->active == form && event.type == MouseDown && event.clicks >= 2 && table->selectedRow() >= 0) {
        if (form == &m->main) {
          m->editSelectedLearning();
        }

        if (form == &m->learning) {
          m->applyLearning();
        }
      }

      return true;
    }

    if (form == &m->main && table->isFocused()) {
      if (event.type == KeyDelete) {
        m->removeLearning();
        return true;
      }

      if (event.type == KeyEnter) {
        m->editSelectedLearning();
        return true;
      }
    }
  }

  return form->handle(event, m->pointer);
}

void ClassEditor::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isVisible() || m->active == nullptr || m->selected.pages.category() != categoryId(DatabaseCategory::Class)) {
    return;
  }

  const auto& form = m->dialog.isOpen() ? m->main : *m->active;
  form.layout->render(renderer, theme);
}

const glacier::Dialog* ClassEditor::activeDialog() const {
  return m->dialog.isOpen() ? &m->dialog : nullptr;
}

void ClassEditor::renderOverlay(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!m->dialog.isOpen()) {
    return;
  }

  const auto& metrics = renderer.window().displayMetrics();
  const glacier::Rect viewport{.width = metrics.logicalViewportWidth(), .height = metrics.logicalViewportHeight()};
  m->layoutDialog(viewport);
  renderer.drawRectFilled(viewport, glacier::Color::fromHex(0, .3F));
  m->dialog.render(renderer, theme);
  const bool param = m->active == &m->parameter;
  ParameterGraphButton::drawCurve(renderer, m->active->layout->widget("graph")->geometry(), theme, m->values, param ? maximum(m->parameterIndex) : glacier::util::max(1, std::ranges::max(m->values)),
                                  param ? glacier::Color::fromHex(COLORS.at(m->parameterIndex)) : theme.palette.accent,
                                  param ? m->parameter.spin("level")->value() - 1 : m->experience.table("levels")->selectedRow());
}
} // namespace editor
