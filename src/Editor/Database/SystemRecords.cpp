#include "Editor/Database/SystemRecords.hpp"
#include "Editor/App/Translation.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "glacier/Glacier.hpp"
#if ORE_COMPILE_LAYOUTS
#include "Editor/Database/SystemRecord.ui.hpp"
#include "Editor/Database/TermsRecord.ui.hpp"
#include "Editor/Database/TypesRecord.ui.hpp"
#endif
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif
#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <format>
#include <map>
#include <set>

namespace editor {
using namespace glacier;
namespace {
using Json = DatabasePages::Json;
using Path = Json::json_pointer;
constexpr std::array audioKeys{"volume", "pitch", "pan"};
constexpr std::array typeKeys{"elements", "skillTypes", "weaponTypes", "armorTypes", "equipTypes"};
constexpr std::array termSections{"basic", "params", "commands", "messages"};
constexpr std::array systemSections{"general", "settings"};
constexpr std::array soundNames{"Cursor",
                                "OK",
                                "Cancel",
                                "Buzzer",
                                "Equip",
                                "Save",
                                "Load",
                                "Battle Start",
                                "Escape",
                                "Enemy Attack",
                                "Enemy Damage",
                                "Enemy Collapse",
                                "Boss Collapse 1",
                                "Boss Collapse 2",
                                "Actor Damage",
                                "Actor Collapse",
                                "Recovery",
                                "Miss",
                                "Evasion",
                                "Magic Evasion",
                                "Magic Reflection",
                                "Shop",
                                "Use Item",
                                "Use Skill"};

std::string caption(std::string_view key) {
  std::string name;
  for (unsigned char c : key) {
    if (!name.empty() && std::isupper(c))
      name += ' ';
    name += name.empty() ? char(std::toupper(c)) : char(c);
  }
  return tr(name);
}

std::string display(const Json& value) {
  if (value.is_string())
    return value.get<std::string>();
  if (value.is_boolean())
    return value.get<bool>() ? tr("Yes") : tr("No");
  return value.dump(-1, ' ', false, Json::error_handler_t::replace);
}

bool visible(const Widget* widget) {
  for (auto* current = widget; current; current = current->parentWidget())
    if (!current->isVisible())
      return false;
  return true;
}
} // namespace

struct SystemRecords::Impl {
  SystemRecords& owner;
  DatabasePages& pages;
  JsonLayout* form{};
  TabWidget* tabs{};
  int category{-1};
  std::map<TableView*, std::vector<Path>> rows;
  std::vector<Widget*> fields;
  Path selected;
  bool titleImages{};
  bool updating{};
  std::string query;
  bool byName{};
  Vec2 pointer{};
  ScopedConnection translation;

  Impl(SystemRecords& view, DatabasePages& data)
  : owner(view)
  , pages(data)
  , form(view.emplaceChild<JsonLayout>()) {
    translation = translations().changed.connectScoped([this] { refresh(); });
  }

  template <class T>
  T* get(std::string_view id) const {
    return dynamic_cast<T*>(form->widget(id));
  }

  const Json* find(const Path& path) const {
    const auto& doc = pages.document();
    return doc.contains(path) ? &doc[path] : nullptr;
  }

  bool matches(std::string_view name, std::string_view value) const {
    const auto equal = [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); };
    return query.empty() || std::ranges::contains_subrange(name, query, equal) || (!byName && std::ranges::contains_subrange(value, query, equal));
  }

  bool load() {
    const int index = pages.category() - 12;
    if (index < 0 || index > 2)
      return false;
    DiagnosticBag diagnostics;
    [[maybe_unused]] constexpr std::array names{"SystemRecord", "TypesRecord", "TermsRecord"};
#if ORE_COMPILE_LAYOUTS
    const std::array definitions{&generated::SystemRecord, &generated::TypesRecord, &generated::TermsRecord};
    if (!form->load(*definitions[index], diagnostics))
      return false;
#else
    const auto bytes = Resource::read(std::format(":/assets/layouts/{}.json", names[index]));
    if (!bytes || !form->load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics))
      return false;
#endif
#if ORE_LIVE_LAYOUTS
    LiveLayouts::track(*form, names[index]);
#endif
    category = pages.category();
    selected = Path{};
    rows.clear();
    fields.clear();
    tabs = get<TabWidget>("sections");
    if (tabs) {
      for (int i = 0; i < (category == 12 ? 2 : 4); ++i)
        tabs->addTab("");
      tabs->currentChanged.connect([this](int) { showSection(); });
    }
    if (category == 13) {
      for (auto key : typeKeys)
        bindType(key);
    } else {
      bindFields(*form->rootWidget());
      if (category == 12) {
        get<PushButton>("apply")->clicked.connect([this] { apply(); });
        get<PushButton>("add")->clicked.connect([this] { resizeList(true); });
        get<PushButton>("remove")->clicked.connect([this] { resizeList(false); });
        get<PushButton>("titleImages")->clicked.connect([this] { chooseImages(true); });
        get<PushButton>("battleImages")->clicked.connect([this] { chooseImages(false); });
      } else {
        get<LineEdit>("messageText")->textChanged.connect([this](std::string_view text) {
          if (!updating && !selected.empty() && pages.set(selected.to_string(), std::string(text))) {
            auto* table = get<TableView>("messageList");
            table->setCellText(table->selectedRow(), 1, std::string(text));
          }
        });
      }
    }
    return true;
  }

  void bindFields(Widget& parent) {
    for (auto& child : parent.children()) {
      auto* widget = dynamic_cast<Widget*>(child.get());
      if (!widget)
        continue;
      const auto id = std::string(widget->objectName());
      if (auto* table = dynamic_cast<TableView*>(widget)) {
        rows[table] = {};
        table->setColumnsResizable(true);
        table->rowSelected.connect([this, table](int row) {
          if (!updating && row >= 0)
            select(*table, row);
        });
      } else if (auto* check = dynamic_cast<CheckBox*>(widget)) {
        fields.push_back(widget);
        check->toggled.connect([this, id](bool on) {
          if (!updating)
            pages.set("/" + id, on);
        });
      } else if (auto* edit = dynamic_cast<LineEdit*>(widget)) {
        if (id == "value" || id == "messageText")
          continue;
        fields.push_back(widget);
        edit->textChanged.connect([this, id](std::string_view text) {
          if (!updating)
            pages.set("/" + id, std::string(text));
        });
      } else if (widget->layout())
        bindFields(*widget);
    }
  }

  void bindType(std::string key) {
    auto* table = get<TableView>(key);
    rows[table] = {};
    table->setHeaders({tr("Name")});
    table->setHeaderVisible(false);
    auto* input = get<LineEdit>(key + "Name");
    auto* maximum = get<SpinBox>(key + "Max");
    table->rowSelected.connect([this, table, input](int row) {
      if (!updating)
        showType(*table, *input, row);
    });
    input->textChanged.connect([this, table](std::string_view text) {
      const int row = table->selectedRow();
      if (updating || row < 0 || row >= int(rows[table].size()))
        return;
      const auto& path = rows[table][row];
      if (pages.set(path.to_string(), std::string(text)))
        table->setCellText(row, 0, std::format("{:0>2}  {}", path.back(), text));
    });
    get<PushButton>(key + "Resize")->clicked.connect([this, key, maximum] {
      const auto* values = find(Path{} / key);
      if (!values || !values->is_array())
        return;
      auto next = *values;
      const auto size = static_cast<size_t>(maximum->value()) + 1;
      while (next.size() < size)
        next.push_back("");
      while (next.size() > size)
        next.erase(next.end() - 1);
      if (pages.set("/" + key, std::move(next)))
        refresh();
    });
  }

  void showType(TableView& table, LineEdit& input, int row) {
    const auto& paths = rows[&table];
    const auto* value = row >= 0 && row < int(paths.size()) ? find(paths[row]) : nullptr;
    input.setEnabled(value && value->is_string());
    const bool loading = std::exchange(updating, true);
    input.setText(value && value->is_string() ? value->get<std::string>() : "");
    updating = loading;
  }

  void types() {
    for (std::string key : typeKeys) {
      auto* table = get<TableView>(key);
      auto& paths = rows[table];
      const auto row = table->selectedRow();
      const auto old = row >= 0 && row < int(paths.size()) ? paths[row] : Path{};
      table->clearRows();
      paths.clear();
      const auto* list = find(Path{} / key);
      const bool valid = list && list->is_array();
      int selectedRow = 0;
      if (valid) {
        for (size_t i = 1; i < list->size(); ++i) {
          const auto& value = (*list)[i];
          const auto name = value.is_string() ? value.get<std::string>() : "";
          if (!matches(name, std::to_string(i)))
            continue;
          paths.push_back(Path{} / key / i);
          if (paths.back() == old)
            selectedRow = table->rowCount();
          table->addRow({std::format("{:02}  {}", i, name)});
        }
      }
      auto* maximum = get<SpinBox>(key + "Max");
      maximum->setEnabled(valid);
      maximum->setRange(key == "equipTypes" ? 1 : 0, valid ? util::max(99, int(list->size()) - 1) : 99);
      maximum->setValue(valid ? int(list->size()) - 1 : 0);
      get<PushButton>(key + "Resize")->setEnabled(valid);
      table->setSelectedRow(paths.empty() ? -1 : selectedRow);
      showType(*table, *get<LineEdit>(key + "Name"), table->selectedRow());
    }
  }

  void append(TableView& table, const Path& path, const Json& value, std::string name) {
    // Each audio cue is one row. Select it to edit its mixer controls as a unit.
    if ((table.objectName() == "music" || table.objectName() == "sounds") && value.is_object() && value.contains("name") && value["name"].is_string()) {
      append(table, path / "name", value["name"], std::move(name));
      return;
    }
    if (value.is_structured()) {
      size_t index = 0;
      for (const auto& [key, item] : value.items()) {
        std::string part = caption(key);
        if (value.is_array()) {
          part = std::format("{}", index + 1);
          if (table.objectName() == "sounds" && index < soundNames.size())
            part = tr(soundNames[index]);
          else if (table.objectName() == "attackMotions") {
            const auto* types = find(Path("/weaponTypes"));
            if (index == 0)
              part = tr("Bare Hands");
            else if (types && types->is_array() && index < types->size() && (*types)[index].is_string())
              part = (*types)[index].get<std::string>();
          }
        }
        append(table, path / key, item, name.empty() ? part : std::format("{} · {}", name, part));
        ++index;
      }
      return;
    }
    if (value.is_null())
      return;
    const auto text = display(value);
    if (!matches(name, text))
      return;
    rows[&table].push_back(path);
    table.addRow({std::move(name), text});
  }

  void populate() {
    for (auto& [table, paths] : rows) {
      table->clearRows();
      paths.clear();
      table->setHeaders(category == 14 ? std::vector{tr("Type"), tr("Text")} : std::vector{tr("Setting"), tr("Value")});
    }
    if (category == 14) {
      if (const auto* messages = find(Path("/terms/messages")); messages && messages->is_object())
        append(*get<TableView>("messageList"), Path("/terms/messages"), *messages, {});
      return;
    }

    for (auto* id : {"music", "sounds"})
      get<TableView>(id)->setHeaders({tr("Type"), tr("Filename")});
    get<PushButton>("titleImages")->setEnabled(pages.document().contains("title1Name") && pages.document().contains("title2Name"));
    get<PushButton>("battleImages")->setEnabled(pages.document().contains("battleback1Name") && pages.document().contains("battleback2Name"));
    get<GroupBox>("categories")->setVisible(pages.document().contains("itemCategories"));
    for (const auto& [key, value] : pages.document().items()) {
      if (key == "terms" || key == "variables" || key == "switches" || std::ranges::find(typeKeys, key) != typeKeys.end() || key == "gameTitle" || key == "currencyUnit" || key == "menuCommands" ||
          key == "itemCategories" || (form->widget(key) && value.is_boolean()))
        continue;
      const auto path = Path{} / key;
      if (key == "boat" || key == "ship" || key == "airship") {
        for (const auto& [field, item] : value.items()) {
          const auto* group = field == "bgm" ? "music" : field.starts_with("start") ? "positions" : "vehicles";
          append(*get<TableView>(group), path / field, item, caption(key) + (field == "bgm" ? "" : " · " + caption(field)));
        }
        continue;
      }
      std::string target = "advanced";
      if (key == "partyMembers" || key == "magicSkills" || key == "attackMotions" || key == "sounds" || key == "editor")
        target = key;
      else if (key == "titleBgm" || key == "battleBgm" || key == "victoryMe" || key == "defeatMe" || key == "gameoverMe")
        target = "music";
      else if (key.starts_with("start"))
        target = "positions";
      else if (key.starts_with("title") || key.starts_with("battle"))
        target = "screens";
      else if (key.starts_with("test"))
        target = "test";
      else if (key == "windowTone")
        target = "vehicles";
      else if (key == "versionId" || key == "editMapId" || key == "locale")
        target = "editor";
      auto name = target == key && value.is_structured() ? std::string{} : caption(key);
      if (target == "music")
        name = caption(key.substr(0, key.size() - (key.ends_with("Bgm") ? 3 : 2)));
      append(*get<TableView>(target), path, value, std::move(name));
    }
  }

  void select(TableView& table, int row) {
    const auto& paths = rows[&table];
    if (row < 0 || row >= int(paths.size()))
      return;
    const auto* value = find(paths[row]);
    if (!value)
      return;
    const bool loading = std::exchange(updating, true);
    for (auto& [other, unused] : rows)
      if (other != &table)
        other->setSelectedRow(-1);
    selected = paths[row];
    if (category == 14) {
      auto* edit = get<LineEdit>("messageText");
      edit->setEnabled(value->is_string());
      edit->setText(display(*value));
    } else {
      const bool audio = (table.objectName() == "music" || table.objectName() == "sounds") && selected.back() == "name";
      form->widget("audio")->setVisible(audio);
      if (audio) {
        for (auto* key : audioKeys) {
          auto* control = get<SpinBox>(key);
          const auto* item = find(selected.parent_pointer() / key);
          control->setEnabled(item && item->is_number_integer() && *item >= control->minimum() && *item <= control->maximum());
          control->setValue(control->isEnabled() ? item->get<int>() : 0);
        }
      }
      form->setGeometry(owner.geometry());
      get<Label>("selection")->setText(std::string(table.cellText(row, 0)));
      auto* edit = get<LineEdit>("value");
      edit->setText(display(*value));
      edit->setEnabled(!value->is_boolean());
      auto* apply = get<PushButton>("apply");
      apply->setEnabled(true);
      apply->setText(value->is_boolean() ? tr("Toggle") : tr("Apply"));
      get<PushButton>("remove")->setEnabled(table.objectName() == "partyMembers" || table.objectName() == "magicSkills");
    }
    updating = loading;
  }

  void showSection() {
    if (!tabs)
      return;
    const int page = tabs->currentIndex();
    if (category == 14) {
      for (int i = 0; i < int(termSections.size()); ++i)
        form->widget(termSections[i])->setVisible(i == page);
    } else {
      for (int i = 0; i < int(systemSections.size()); ++i)
        form->widget(systemSections[i])->setVisible(i == page);
      const auto* list = find(Path(page == 0 ? "/partyMembers" : "/magicSkills"));
      get<PushButton>("add")->setText(page == 0 ? tr("Add Actor") : tr("Add Skill"));
      get<PushButton>("add")->setEnabled(list && list->is_array());
    }
    form->setGeometry(owner.geometry());
    auto* first = get<TableView>(category == 14 ? "messageList" : page == 0 ? "partyMembers" : "magicSkills");
    for (auto& [table, paths] : rows) {
      if (!visible(table))
        continue;
      const auto it = std::ranges::find(paths, selected);
      if (it != paths.end()) {
        first = table;
        break;
      }
      if (!first->rowCount() && table->rowCount())
        first = table;
    }
    const auto& paths = rows[first];
    if (!paths.empty()) {
      const auto it = std::ranges::find(paths, selected);
      const int row = it == paths.end() ? 0 : int(it - paths.begin());
      first->setSelectedRow(row);
      select(*first, row);
    } else {
      selected = Path{};
      auto* edit = get<LineEdit>(category == 14 ? "messageText" : "value");
      edit->setEnabled(false);
      edit->setText("");
      if (category == 12) {
        form->widget("audio")->setVisible(false);
        get<Label>("selection")->setText(tr("Select a setting"));
        get<PushButton>("apply")->setEnabled(false);
        get<PushButton>("remove")->setEnabled(false);
      }
    }
  }

  void refresh() {
    if (pages.category() < 12 || pages.category() > 14)
      return;
    updating = true;
    if (category != pages.category() && !load()) {
      updating = false;
      return;
    }
    if (category == 13)
      types();
    else {
      if (category == 12) {
        tabs->setTabText(0, tr("System"));
        tabs->setTabText(1, tr("Commands and Settings"));
      } else {
        constexpr std::array titles{"Basic Statuses", "Parameters", "Commands", "Messages"};
        for (int i = 0; i < int(titles.size()); ++i)
          tabs->setTabText(i, tr(titles[i]));
      }
      for (auto* widget : fields) {
        const auto* value = find(Path("/" + std::string(widget->objectName())));
        if (auto* edit = dynamic_cast<LineEdit*>(widget)) {
          edit->setEnabled(value && value->is_string());
          edit->setText(value && value->is_string() ? value->get<std::string>() : "");
        } else if (auto* check = dynamic_cast<CheckBox*>(widget)) {
          check->setVisible(value && value->is_boolean());
          check->setChecked(value && value->is_boolean() && value->get<bool>());
        }
      }
      populate();
      showSection();
    }
    updating = false;
  }

  void apply() {
    if (category != 12 || selected.empty())
      return;
    const auto* old = find(selected);
    if (!old)
      return;
    const auto text = get<LineEdit>("value")->text();
    Json value;
    if (old->is_boolean())
      value = !old->get<bool>();
    else if (old->is_string())
      value = std::string(text);
    else {
      value = Json::parse(text, nullptr, false);
      if (!value.is_number() || (old->is_number_integer() && !value.is_number_integer())) {
        get<Label>("selection")->setText(tr("Enter a valid number."));
        return;
      }
    }
    auto target = selected;
    if (form->widget("audio")->isVisible()) {
      target = selected.parent_pointer();
      auto cue = pages.document()[target];
      cue["name"] = std::move(value);
      for (auto* key : audioKeys) {
        const auto* spin = get<SpinBox>(key);
        if (spin->isEnabled())
          cue[key] = spin->value();
      }
      value = std::move(cue);
    }
    if (pages.set(target.to_string(), std::move(value)))
      refresh();
  }

  void resizeList(bool add) {
    const Path path(tabs->currentIndex() == 0 ? "/partyMembers" : "/magicSkills");
    const auto* values = find(path);
    if (!values || !values->is_array())
      return;
    auto next = *values;
    if (add) {
      next.push_back(1);
      selected = path / (next.size() - 1);
    } else {
      if (selected.parent_pointer() != path || !find(selected))
        return;
      size_t index = 0;
      const auto& key = selected.back();
      const auto end = key.data() + key.size();
      const auto parsed = std::from_chars(key.data(), end, index);
      if (parsed.ec != std::errc{} || parsed.ptr != end || index >= next.size())
        return;
      next.erase(index);
    }
    if (pages.set(path.to_string(), std::move(next)))
      refresh();
  }

  void chooseImages(bool title) {
    titleImages = title;
    const auto* first = find(Path(title ? "/title1Name" : "/battleback1Name"));
    const auto* second = find(Path(title ? "/title2Name" : "/battleback2Name"));
    if (first && second && first->is_string() && second->is_string())
      owner.imagePairRequested.emit(title ? "titles1" : "battlebacks1", title ? "titles2" : "battlebacks2", first->get<std::string>(), second->get<std::string>());
  }
};

SystemRecords::SystemRecords(DatabasePages& pages)
: m(std::make_unique<Impl>(*this, pages)) {}
SystemRecords::~SystemRecords() = default;
void SystemRecords::refresh() { m->refresh(); }
void SystemRecords::filter(std::string_view text, bool byName) {
  if (m->query == text && m->byName == byName)
    return;
  m->query = text;
  m->byName = byName;
  refresh();
}
void SystemRecords::setImagePair(const std::string& first, const std::string& second) {
  if (m->pages.category() != 12)
    return;
  auto next = m->pages.document();
  next[m->titleImages ? "title1Name" : "battleback1Name"] = first;
  next[m->titleImages ? "title2Name" : "battleback2Name"] = second;
  if (m->pages.set("", std::move(next)))
    refresh();
}
void SystemRecords::setGeometry(const Rect& bounds) {
  Widget::setGeometry(bounds);
  m->form->setGeometry(bounds);
}

bool SystemRecords::handle(const render::InputEvent& event, Rect viewport) {
  using enum render::InputEventType;
  if (!isVisible() || m->category != m->pages.category() || m->category < 0)
    return false;
  if (event.type == MouseMove || event.type == MouseDown || event.type == MouseUp)
    m->pointer = {event.x, event.y};
  if ((event.type == MouseDown || event.type == MouseWheel) && !viewport.contains(m->pointer))
    return false;
  if (m->tabs && m->tabs->handleEvent(event))
    return true;
  if (event.type == KeyEnter && m->category == 12 && m->get<LineEdit>("value")->isFocused()) {
    m->apply();
    return true;
  }
  for (auto& [table, paths] : m->rows) {
    if (!visible(table))
      continue;
    if (table->handleScrollBarEvent(event))
      return true;
    if (event.type == MouseMove)
      table->handleMouseMove(m->pointer);
    if (event.type == MouseWheel && table->handleWheel(event.y, m->pointer))
      return true;
    if (event.type == MouseDown && event.button == 1 && table->geometry().contains(m->pointer)) {
      for (auto* widget : FocusChain(*m->form).tabStops())
        widget->setFocused(widget == table);
      return table->handleClick(m->pointer, event.clicks);
    }
    if (!table->isFocused())
      continue;
    if (event.type == KeyUp || event.type == KeyDown) {
      const auto row = table->selectedRow() + (event.type == KeyDown ? 1 : -1);
      if (row >= 0 && row < table->rowCount())
        table->setSelectedRow(row);
      return true;
    }
    if (event.type == KeyDelete && m->category == 13 && table->selectedRow() >= 0) {
      m->get<LineEdit>(std::string(table->objectName()) + "Name")->setText("");
      return true;
    }
  }
  if (event.type == MouseWheel && m->category == 12 && m->form->widget("audio")->isVisible()) {
    for (auto* key : audioKeys)
      if (m->get<SpinBox>(key)->handleWheel(event.y, m->pointer))
        return true;
  }
  if (event.type == MouseWheel && m->category == 13) {
    for (auto key : typeKeys)
      if (m->get<SpinBox>(std::string(key) + "Max")->handleWheel(event.y, m->pointer))
        return true;
  }
  return m->form->handleEvent(event);
}

void SystemRecords::render(render::Renderer& renderer, const Theme& theme) {
  if (isVisible() && m->category >= 0 && m->category == m->pages.category())
    m->form->render(renderer, theme);
}
} // namespace editor
