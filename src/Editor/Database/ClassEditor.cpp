#include "Editor/Database/ClassEditor.hpp"
#include "Database/RPGEquations.hpp"
#include "Editor/Database/EffectList.hpp"
#include "Editor/Database/RecordForm.hpp"
#if ORE_COMPILE_LAYOUTS
#include "Editor/Database/ClassRecord.ui.hpp"
#include "Editor/Database/ExperienceCurve.ui.hpp"
#include "Editor/Database/LearningRecord.ui.hpp"
#include "Editor/Database/ParameterCurve.ui.hpp"
#endif
#include <algorithm>
#include <cctype>

namespace editor {
using namespace glacier;
using namespace record;
namespace {
constexpr std::array colors{0xcf805e, 0x5080de, 0xc04060, 0x90b15f, 0xbf50af, 0x409f40, 0x50afde, 0xe5aa35};
constexpr std::array settings{"basis", "extra", "accelA", "accelB"};
constexpr std::array defaults{30, 20, 30, 30};
int maximum(int index) { return index < 2 ? 9999 : 999; }
using Curve = std::array<int, 99>;
Curve levels(const Json& row) {
  Curve values{};
  for (size_t i = 0; i < values.size(); ++i)
    values[i] = number(at(row, i + 1));
  return values;
}
void graph(render::Renderer& renderer, Rect bounds, const Theme& theme, const Curve& curve, int limit, Color color, int position = -1) {
  if (bounds.width <= 0 || bounds.height <= 0)
    return;
  renderer.pushClipRect(bounds);
  renderer.drawRectFilled(bounds, theme.palette.windowBg, 3);
  const float step = bounds.width / curve.size();
  Color shade = color;
  shade.a = .42f;
  Vec2 previous{};
  for (size_t i = 0; i < curve.size(); ++i) {
    float height = bounds.height * util::clamp(float(curve[i]) / limit, 0.f, 1.f);
    Vec2 point{bounds.x + step * (i + .5f), bounds.bottom() - height};
    renderer.drawRectFilled({point.x - step * .5f, point.y, step, height}, shade);
    if (i)
      renderer.drawLine(previous, point, color, 1.5f);
    if (int(i) == position)
      renderer.drawLine({point.x, bounds.y}, {point.x, bounds.bottom()}, theme.palette.textPrimary);
    previous = point;
  }
  renderer.popClipRect();
}
} // namespace

struct ClassEditor::Impl {
  Selection selected;
  Form main, parameter, experience, learning;
  Form* active{};
  EffectList* traits{};
  std::shared_ptr<EffectChoices> choices;
  Curve values{};
  std::array<Curve, 8> curves;
  int parameterIndex{}, learningIndex{-1}, drag{-1};
  std::vector<int> skills;
  std::array<int, 4> exp{};
  Vec2 pointer{};
  bool updating{};
  ScopedConnection translation;

  Impl(ClassEditor& owner, DatabasePages& pages, std::shared_ptr<EffectChoices> data)
  : selected{pages, 1, {}}
  , main(owner)
  , parameter(owner)
  , experience(owner)
  , learning(owner)
  , choices(data ? std::move(data) : std::make_shared<EffectChoices>()) {
    main.layout->factory().registerType("EffectList", [this](Widget& parent, const WidgetFactory::Properties&) {
      traits = parent.emplaceChild<EffectList>(choices);
      return WidgetFactory::Control{.widget = traits};
    });
#if ORE_COMPILE_LAYOUTS
    if (!main.load("ClassRecord", &generated::ClassRecord) || !parameter.load("ParameterCurve", &generated::ParameterCurve) || !experience.load("ExperienceCurve", &generated::ExperienceCurve) ||
        !learning.load("LearningRecord", &generated::LearningRecord))
      return;
#else
    if (!main.load("ClassRecord", nullptr) || !parameter.load("ParameterCurve", nullptr) || !experience.load("ExperienceCurve", nullptr) || !learning.load("LearningRecord", nullptr))
      return;
#endif
    if (!traits)
      return;
    traits->changed.connect([this](Json entries) {
      if (!updating)
        selected.set("traits", std::move(entries));
    });
    main.edit("name")->textChanged.connect([this](std::string_view text) {
      if (!updating)
        selected.set("name", std::string(text));
    });
    main.get<ScriptEditor>("note")->textChanged.connect([this](std::string_view text) {
      if (!updating)
        selected.set("note", std::string(text));
    });
    for (int i = 0; i < 8; ++i) {
      auto* button = main.button(std::format("params/{}", i));
      button->setTextAlignment(Alignment::Center, Alignment::Leading);
      button->clicked.connect([this, i] { editParameter(i); });
    }
    main.button("expParams")->clicked.connect([this] { editExperience(); });
    for (auto* form : {&parameter, &experience, &learning})
      form->button("cancel")->clicked.connect([this] { refresh(); });
    parameter.spin("level")->setRange(1, 99);
    parameter.spin("growth")->setRange(0, 20);
    parameter.spin("level")->valueChanged.connect([this](int level) {
      if (!updating)
        syncLevel(level);
    });
    parameter.spin("value")->valueChanged.connect([this](int value) {
      if (!updating) {
        const int index = parameter.spin("level")->value() - 1;
        values[index] = value;
        if (index == 0 || index == 98)
          parameter.spin(index ? "end" : "start")->setValue(value);
      }
    });
    for (int i = 0; i < 5; ++i)
      parameter.button(std::format("rank{}", i))->clicked.connect([this, i] {
        rpg::equations::quickGenerateParameters(4 - i, parameterIndex, maximum(parameterIndex), values);
        syncLevel(parameter.spin("level")->value());
      });
    parameter.button("generate")->clicked.connect([this] {
      rpg::equations::generateParameters(parameter.spin("start")->value(), parameter.spin("end")->value(), parameter.spin("growth")->value(), values);
      syncLevel(parameter.spin("level")->value());
    });
    parameter.button("accept")->clicked.connect([this] {
      auto params = field(selected.value(), "params");
      if (!params.is_array())
        params = Json::array();
      auto& row = params[parameterIndex];
      if (!row.is_array())
        row = Json::array({1});
      for (size_t i = 0; i < values.size(); ++i)
        if (values[i] != curves[parameterIndex][i]) {
          while (row.size() <= i + 1)
            row.push_back(0);
          row[i + 1] = values[i];
        }
      if (selected.set("params", std::move(params)))
        refresh();
    });
    for (int i = 0; i < 4; ++i) {
      auto* spin = experience.spin(settings[i]);
      spin->setRange(i == 1 ? 0 : 10, i == 1 ? 40 : 50);
      spin->valueChanged.connect([this, i](int value) {
        if (!updating) {
          exp[i] = value;
          updateExperience();
        }
      });
    }
    experience.get<CheckBox>("next")->toggled.connect([this](bool) { updateExperience(); });
    experience.button("accept")->clicked.connect([this] {
      auto params = field(selected.value(), "expParams");
      if (!params.is_array())
        params = Json::array();
      for (size_t i = 0; i < exp.size(); ++i)
        params[i] = exp[i];
      if (selected.set("expParams", std::move(params)))
        refresh();
    });
    for (auto* table : {main.table("learnings"), learning.table("skills"), experience.table("levels")})
      table->setColumnsResizable(true);
    main.table("learnings")->setFirstColumnWidth(64);
    main.table("learnings")->dummyRowActivated.connect([this] { editLearning(-1); });
    main.button("addSkill")->clicked.connect([this] { editLearning(-1); });
    main.button("editSkill")->clicked.connect([this] { editLearning(main.table("learnings")->selectedRow()); });
    main.button("removeSkill")->clicked.connect([this] { removeLearning(); });
    learning.spin("skillLevel")->setRange(1, 99);
    learning.edit("search")->textChanged.connect([this](std::string_view) {
      if (!updating)
        showSkills(0);
    });
    learning.button("accept")->clicked.connect([this] { applyLearning(); });
    translation = translations().changed.connectScoped([this] { refresh(); });
  }
  void show(Form& next) {
    if (active)
      active->layout->setVisible(false);
    active = &next;
    active->layout->setVisible(true);
    drag = -1;
  }
  const std::vector<std::string>& skillNames() const {
    static const std::vector<std::string> empty;
    const auto it = choices->names().find("skills");
    return it == choices->names().end() ? empty : it->second;
  }
  void refresh() {
    if (active)
      active->layout->setVisible(false);
    active = nullptr;
    const auto& obj = selected.value();
    if (!traits || !obj.is_object())
      return;
    updating = true;
    show(main);
    choices->setProject(selected.pages.file().parent_path());
    main.edit("name")->setText(text(obj, "name"));
    main.get<ScriptEditor>("note")->setText(text(obj, "note"));
    traits->setEntries(true, field(obj, "traits"));
    for (size_t i = 0; i < 8; ++i)
      curves[i] = levels(at(field(obj, "params"), i));
    for (size_t i = 0; i < 4; ++i)
      exp[i] = number(at(field(obj, "expParams"), i), defaults[i]);
    main.button("expParams")->setText(std::format("[{}, {}, {}, {}]", exp[0], exp[1], exp[2], exp[3]));
    auto* table = main.table("learnings");
    table->setHeaders({tr("Level"), tr("Skill"), tr("Note")});
    table->setDummyRow(TableView::DummyRowMode::DoubleClick, tr("Add skill…"));
    table->clearRows();
    const auto& names = skillNames();
    for (const auto& entry : field(obj, "learnings")) {
      int id = integer(entry, "skillId");
      table->addRow({std::to_string(integer(entry, "level")), id >= 0 && size_t(id) < names.size() ? names[id] : std::format("#{}", id), text(entry, "note")});
    }
    for (auto* id : {"editSkill", "removeSkill"})
      main.button(id)->setEnabled(table->rowCount() > 0);
    if (table->rowCount() > 0)
      table->setSelectedRow(0);
    updating = false;
  }
  void editParameter(int index) {
    parameterIndex = index;
    values = curves[index];
    updating = true;
    for (auto* id : {"start", "end", "value"})
      parameter.spin(id)->setRange(index == 1 ? 0 : 1, maximum(index));
    parameter.spin("growth")->setValue(10);
    parameter.get<Label>("caption")->setText(trFormat("{} · Drag across the graph to edit levels", main.button(std::format("params/{}", index))->text()));
    show(parameter);
    syncLevel(1);
  }
  void syncLevel(int level) {
    updating = true;
    parameter.spin("start")->setValue(values.front());
    parameter.spin("end")->setValue(values.back());
    parameter.spin("level")->setValue(level);
    parameter.spin("value")->setValue(values[level - 1]);
    updating = false;
  }
  void editExperience() {
    updating = true;
    for (size_t i = 0; i < 4; ++i) {
      auto* spin = experience.spin(settings[i]);
      spin->setValue(exp[i]);
      exp[i] = spin->value();
    }
    updating = false;
    show(experience);
    updateExperience();
  }
  void updateExperience() {
    auto* table = experience.table("levels");
    table->clearRows();
    table->setHeaders({tr("Level"), tr("Total"), tr("Next")});
    const bool next = experience.get<CheckBox>("next")->isChecked();
    for (int i = 0; i < 99; ++i) {
      const auto total = int(rpg::equations::experienceForLevel(i + 1, exp[0], exp[1], exp[2], exp[3]));
      const auto following = i == 98 ? total : int(rpg::equations::experienceForLevel(i + 2, exp[0], exp[1], exp[2], exp[3]));
      values[i] = next ? following - total : total;
      table->addRow({std::to_string(i + 1), std::to_string(total), i == 98 ? "—" : std::to_string(following - total)});
    }
  }
  void editLearning(int index) {
    learningIndex = index;
    const auto& entry = at(field(selected.value(), "learnings"), index);
    updating = true;
    learning.edit("search")->setText("");
    learning.spin("skillLevel")->setValue(integer(entry, "level", 1));
    learning.edit("skillNote")->setText(text(entry, "note"));
    updating = false;
    show(learning);
    showSkills(integer(entry, "skillId"));
  }
  void showSkills(int id) {
    auto* table = learning.table("skills");
    table->setHeaders({tr("ID"), tr("Skill")});
    table->setFirstColumnWidth(90);
    table->clearRows();
    skills.clear();
    const auto& names = skillNames();
    int selectedRow = 0;
    const auto search = learning.edit("search")->text();
    for (size_t i = 1; i < names.size(); ++i) {
      if (!std::ranges::contains_subrange(names[i], search, [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }))
        continue;
      if (i == size_t(id))
        selectedRow = int(skills.size());
      skills.push_back(int(i));
      table->addRow({std::format("{:04}", i), names[i]});
    }
    learning.button("accept")->setEnabled(!skills.empty());
    if (!skills.empty())
      table->setSelectedRow(selectedRow);
  }
  void applyLearning() {
    int row = learning.table("skills")->selectedRow();
    if (row < 0 || size_t(row) >= skills.size())
      return;
    auto list = field(selected.value(), "learnings");
    if (!list.is_array())
      list = Json::array();
    if (learningIndex < 0)
      list.push_back(Json::object());
    else if (size_t(learningIndex) >= list.size() || !list[learningIndex].is_object())
      return;
    auto& entry = learningIndex < 0 ? list.back() : list[learningIndex];
    entry["level"] = learning.spin("skillLevel")->value();
    entry["skillId"] = skills[row];
    entry["note"] = learning.edit("skillNote")->text();
    std::stable_sort(list.begin(), list.end(), [](const auto& a, const auto& b) { return integer(a, "level") < integer(b, "level"); });
    if (selected.set("learnings", std::move(list)))
      refresh();
  }
  void removeLearning() {
    auto list = field(selected.value(), "learnings");
    const auto index = main.table("learnings")->selectedRow();
    if (!list.is_array() || index < 0 || size_t(index) >= list.size())
      return;
    list.erase(size_t(index));
    if (selected.set("learnings", std::move(list)))
      refresh();
  }
  void drawLevel() {
    const auto bounds = parameter.layout->widget("graph")->geometry();
    if (bounds.width <= 0 || bounds.height <= 0)
      return;
    const int index = util::clamp(int((pointer.x - bounds.x) * 99 / bounds.width), 0, 98);
    const auto value = util::clamp(int(std::round((bounds.bottom() - pointer.y) * maximum(parameterIndex) / bounds.height)), parameterIndex == 1 ? 0 : 1, maximum(parameterIndex));
    if (drag >= 0 && drag != index) {
      const auto first = values[drag];
      for (int i = drag; i != index; i += index > drag ? 1 : -1)
        values[i] = first + (value - first) * (i - drag) / (index - drag);
    }
    values[index] = value;
    drag = index;
    syncLevel(index + 1);
  }
};
ClassEditor::ClassEditor(DatabasePages& pages, std::shared_ptr<EffectChoices> choices)
: m(std::make_unique<Impl>(*this, pages, std::move(choices))) {}
ClassEditor::~ClassEditor() = default;
EffectList* ClassEditor::effects() const { return m->active == &m->main ? m->traits : nullptr; }
void ClassEditor::setRecord(std::string path) {
  m->selected.path = std::move(path);
  refresh();
}
void ClassEditor::refresh() { m->refresh(); }
void ClassEditor::setGeometry(const Rect& bounds) {
  Widget::setGeometry(bounds);
  for (auto* f : {&m->main, &m->parameter, &m->experience, &m->learning})
    f->layout->setGeometry(bounds);
}
bool ClassEditor::handle(const render::InputEvent& event, Rect viewport) {
  using enum render::InputEventType;
  auto* f = m->active;
  if (!isVisible() || !f || m->selected.pages.category() != 1)
    return false;
  if (event.type == MouseDown || event.type == MouseUp || event.type == MouseMove)
    m->pointer = {event.x, event.y};
  if ((event.type == MouseDown || event.type == MouseWheel) && !viewport.contains(m->pointer))
    return false;
  if (event.type == KeyEscape && f != &m->main) {
    m->refresh();
    return true;
  }
  if (f == &m->parameter) {
    if (event.type == MouseDown && event.button == 1 && f->layout->widget("graph")->geometry().contains(m->pointer)) {
      m->drawLevel();
      return true;
    }
    if (event.type == MouseMove && m->drag >= 0) {
      m->drawLevel();
      return true;
    }
    if (m->drag >= 0 && (event.type == MouseUp || event.type == FocusLost)) {
      m->drag = -1;
      return true;
    }
  } else {
    auto* table = f->table(f == &m->main ? "learnings" : f == &m->learning ? "skills" : "levels");
    if (f->tableInput(*table, event, m->pointer)) {
      if (m->active == f && event.type == MouseDown && event.clicks >= 2 && table->selectedRow() >= 0) {
        if (f == &m->main)
          m->editLearning(table->selectedRow());
        if (f == &m->learning)
          m->applyLearning();
      }
      return true;
    }
    if (f == &m->main && table->isFocused()) {
      if (event.type == KeyDelete) {
        m->removeLearning();
        return true;
      }
      if (event.type == KeyEnter) {
        m->editLearning(table->selectedRow());
        return true;
      }
    }
  }
  return f->handle(event, m->pointer);
}
void ClassEditor::render(render::Renderer& renderer, const Theme& theme) {
  if (!isVisible() || !m->active || m->selected.pages.category() != 1)
    return;
  m->active->layout->render(renderer, theme);
  if (m->active == &m->main) {
    for (int i = 0; i < 8; ++i) {
      auto* button = m->main.button(std::format("params/{}", i));
      auto bounds = button->geometry().inset({5, 25, 5, 5});
      graph(renderer, bounds, theme, m->curves[i], maximum(i), Color::fromHex(colors[i]));
    }
  } else if (m->active == &m->experience || m->active == &m->parameter) {
    bool param = m->active == &m->parameter;
    graph(renderer, m->active->layout->widget("graph")->geometry(), theme, m->values, param ? maximum(m->parameterIndex) : util::max(1, std::ranges::max(m->values)),
          param ? Color::fromHex(colors[m->parameterIndex]) : theme.palette.accent, param ? m->parameter.spin("level")->value() - 1 : m->experience.table("levels")->selectedRow());
  }
}
} // namespace editor
