#include "Editor/Map/EventPageExtras.hpp"
#include "Editor/App/Translation.hpp"
#include "Editor/Database/RecordNames.hpp"
#include "Editor/Project/Project.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"
#include "glacier/core/String.hpp"
#include "glacier/util/Utilities.hpp"
#include <format>

namespace editor {
using namespace glacier;
namespace {
using Json = nlohmann::ordered_json;
// Switches share a catalogue. Self switch letters use their own combo.
constexpr std::array catalogue{0, 0, 1, -1, 2, 3};
constexpr std::array titles{trNoop("Switch 1"), trNoop("Switch 2"), trNoop("Variable"), trNoop("Self Switch"), trNoop("Item"), trNoop("Actor")};
constexpr std::array valid{"switch1Valid", "switch2Valid", "variableValid", "selfSwitchValid", "itemValid", "actorValid"};
constexpr std::array keys{"switch1Id", "switch2Id", "variableId", "selfSwitchCh", "itemId", "actorId"};
template <class T>
T read(const Json& data, const char* key, T fallback) {
  const auto it = data.find(key);
  if (it == data.end())
    return fallback;
  if constexpr (std::is_same_v<T, int>) {
    if (it->is_number_integer())
      return it->get<int>();
  } else if constexpr (std::is_same_v<T, bool>) {
    if (it->is_boolean())
      return it->get<bool>();
  } else if (it->is_string())
    return it->get<T>();
  return fallback;
}
} // namespace
EventPageExtras::EventPageExtras(Widget* parent)
: Widget(parent) {
  m_picker.accepted.connect([this] {
    if (!m_page)
      return;
    m_selected[m_active] = m_picker.selectedId();
    (*m_page)["conditions"][keys[m_active]] = m_selected[m_active];
    updateName(m_active);
  });
  for (size_t i = 0; i < titles.size(); ++i) {
    auto* group = m_groups[i] = emplaceChild<HeaderedGroupBox>(tr(titles[i]));
    group->setCheckable(true);
    group->setInlineHeaderWidth(126);
    group->toggled.connect([this, i](bool enabled) {
      if (m_page)
        (*m_page)["conditions"][valid[i]] = enabled;
      refresh(i);
    });
    m_blank[i] = group->emplaceChild<LineEdit>();
    m_blank[i]->setEnabled(false);
    if (i == 3) {
      m_self = group->emplaceChild<ComboBox>();
      m_self->setItems({"A", "B", "C", "D"});
      m_self->currentIndexChanged.connect([this](int) {
        if (m_page)
          (*m_page)["conditions"]["selfSwitchCh"] = m_self->currentText();
      });
    } else {
      auto* button = m_ids[i] = group->emplaceChild<EllipsisButton>();
      button->setObjectName(keys[i]);
      button->clicked.connect([this, i] {
        if (!m_page || !m_groups[i]->isChecked())
          return;
        m_active = i;
        auto objects = m_objects[catalogue[i]];
        objects.try_emplace(m_selected[i], std::string{});
        m_picker.open(tr(titles[i]), std::move(objects), m_selected[i], m_grouped);
      });
      if (i == 2) {
        m_compare = group->emplaceChild<Label>("≥");
        m_value = group->emplaceChild<SpinBox>(-99999999, 99999999, 0);
        m_value->valueChanged.connect([this](int value) {
          if (m_page)
            (*m_page)["conditions"]["variableValue"] = value;
        });
      }
    }
  }
  m_translation = translations().changed.connectScoped([this] {
    for (size_t i = 0; i < titles.size(); ++i)
      m_groups[i]->setTitle(tr(titles[i]));
  });
  setPage(nullptr);
}
void EventPageExtras::setDataDirectory(const std::filesystem::path& data) {
  for (auto& objects : m_objects)
    objects.clear();
  if (!data.empty()) {
    const auto system = readFile(data / "System.json");
    auto load = [this](size_t index, const Json& entries) {
      if (!entries.is_array())
        return;
      for (size_t id = 1; id < entries.size(); ++id) {
        const auto& entry = entries[id];
        if (index < 2) {
          m_objects[index].emplace(int(id), entry.is_string() ? entry.get<std::string>() : std::string{});
        } else if (entry.is_object()) {
          const int key = read(entry, "id", int(id));
          if (key > 0)
            m_objects[index].emplace(key, read(entry, "name", std::string{}));
        }
      }
    };
    if (system.contains("switches"))
      load(0, system["switches"]);
    if (system.contains("variables"))
      load(1, system["variables"]);
    load(2, readRecordNames(data / "Items.json"));
    load(3, readRecordNames(data / "Actors.json"));
  }
  if (m_page)
    for (size_t i = 0; i < m_ids.size(); ++i)
      if (m_ids[i])
        updateName(i);
}
void EventPageExtras::updateName(size_t i) {
  const auto& objects = m_objects[catalogue[i]];
  const auto it = objects.find(m_selected[i]);
  const auto id = std::format("{:04}", m_selected[i]);
  m_ids[i]->setText(it == objects.end() || it->second.empty() ? id : id + "  " + it->second);
}
void EventPageExtras::refresh(size_t i) {
  const bool blank = m_hide && !m_groups[i]->isChecked();
  m_blank[i]->setVisible(blank);
  if (i == 3)
    m_self->setVisible(!blank);
  else
    m_ids[i]->setVisible(!blank);
  if (i == 2) {
    m_compare->setVisible(!blank);
    m_value->setVisible(!blank);
  }
}
void EventPageExtras::setHideDisabledValues(bool hide) {
  m_hide = hide;
  for (size_t i = 0; i < titles.size(); ++i)
    refresh(i);
}
void EventPageExtras::setPage(Json* page) {
  m_picker.setOpen(false);
  m_page = nullptr;
  m_self->hidePopup();

  setEnabled(page && page->is_object());
  if (!page || !page->is_object())
    return;
  const Json empty;
  const auto& conditions = page->contains("conditions") ? page->at("conditions") : empty;
  if (!conditions.is_null() && !conditions.is_object()) {
    setEnabled(false);
    return;
  }
  for (size_t i = 0; i < titles.size(); ++i) {
    m_groups[i]->setChecked(read(conditions, valid[i], false));
    if (m_ids[i]) {
      m_selected[i] = read(conditions, keys[i], 1);
      updateName(i);
    }
    refresh(i);
  }
  const auto letter = read(conditions, "selfSwitchCh", std::string("A"));
  m_self->setCurrentIndex(letter.empty() ? 0 : util::clamp(letter[0] - 'A', 0, 3));
  m_value->setValue(read(conditions, "variableValue", 0));
  m_page = page;
}
void EventPageExtras::setGeometry(const Rect& r) {
  Widget::setGeometry(r);
  const float step = (r.height + 4) / 6;
  for (size_t i = 0; i < titles.size(); ++i) {
    m_groups[i]->setGeometry({r.x, r.y + step * i, r.width, step - 4});
    const auto b = m_groups[i]->contentsRect();
    m_blank[i]->setGeometry(b);
    if (i == 3)
      m_self->setGeometry(b);
    else if (i == 2) {
      m_ids[i]->setGeometry({b.x, b.y, 98, b.height});
      m_compare->setGeometry({b.x + 104, b.y, 18, b.height});
      m_value->setGeometry({b.x + 124, b.y, b.width - 124, b.height});
    } else
      m_ids[i]->setGeometry(b);
  }
}
bool EventPageExtras::handleWheel(float delta, Vec2 pointer) { return isEnabled() && isVisible() && m_value->handleWheel(delta, pointer); }
bool EventPageExtras::handle(const render::InputEvent& e) {
  if (m_picker.handle(e))
    return true;
  if (m_self->handlePopupEvent(e))
    return true;
  if (!isEnabled())
    return false;
  if (m_value->isEnabled() && m_value->isVisible()) {
    if (e.type == render::InputEventType::MouseMove)
      m_value->handleMouseMove({e.x, e.y});
    if (e.type == render::InputEventType::MouseDown && e.button == 1 && m_value->geometry().contains({e.x, e.y}))
      m_value->handleClick({e.x, e.y});
  }
  return false;
}
void EventPageExtras::renderPopups(render::Renderer& renderer, const Theme& theme) {
  m_picker.render(renderer, theme);
  for (auto* combo : {m_self}) {
    combo->pollPopupEvents();
    combo->renderPopup(renderer, theme);
  }
}
} // namespace editor
