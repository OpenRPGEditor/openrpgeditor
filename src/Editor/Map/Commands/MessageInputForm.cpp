#include "Editor/Map/Commands/MessageInputForm.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommands/SelectItem.hpp"
#include "Database/Globals.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/App/Translation.hpp"
#include "Editor/Map/Commands/CommandReference.hpp"
#include "Editor/Map/Commands/MessageInputForm.ui.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"
#include <algorithm>
#include <cstddef>
#include <format>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <utility>

namespace editor {
namespace {
using Json = nlohmann::ordered_json;

constexpr int MAX_DIGITS = 8;
constexpr int BRANCH_CANCEL = -2;
constexpr int NO_DEFAULT = -1;
constexpr int DEFAULT_POSITION = magic_enum::enum_integer(ChoiceWindowPosition::Right);
constexpr int DEFAULT_BACKGROUND = magic_enum::enum_integer(TextBackground::Window);
constexpr int FIRST_ITEM = magic_enum::enum_integer(ItemType::Regular_Item);

bool supports(EventCode code, const Json& args, int capacity) {
  if (!args.is_array() || args.empty() || (args.size() == 1 && code != EventCode::Select_Item)) {
    return false;
  }

  auto number = [&](size_t i, int low, int high) {
    return i >= args.size() || (args.at(i).is_number_integer() && args.at(i) >= low && args.at(i) <= high);
  };

  if (code == EventCode::Input_Number || code == EventCode::Select_Item) {
    return number(0, 1, ObjectLimits::UNLIMITED) && (code == EventCode::Input_Number ? number(1, 1, MAX_DIGITS) : number(1, 0, magic_enum::enum_integer(ItemType::Hidden_Item_B)));
  }

  return code == EventCode::Show_Choices && args.at(0).is_array() && std::cmp_less_equal(args.at(0).size(), capacity) &&
         std::ranges::all_of(args.at(0),
                             [](const Json& value) {
                               return value.is_string();
                             }) &&
         number(1, BRANCH_CANCEL, capacity - 1) && number(2, NO_DEFAULT, capacity - 1) &&
         number(3, magic_enum::enum_integer(ChoiceWindowPosition::Left), magic_enum::enum_integer(ChoiceWindowPosition::Right)) &&
         number(4, magic_enum::enum_integer(TextBackground::Window), magic_enum::enum_integer(TextBackground::Transparent));
}
} // namespace

MessageInputForm::MessageInputForm(glacier::Widget* parent)
: glacier::Widget(parent) {
  auto* layout = setLayout<glacier::VBoxLayout>();
  layout->setMargins({});
  m_form = emplaceChild<glacier::JsonLayout>();
  layout->addWidget(m_form);
  m_form->factory().registerType<EllipsisButton>("EllipsisButton", "Buttons", "PushButton");
  FormBindings form(*m_form, "MessageInputForm");
  if (!form.load<glacier::generated::MESSAGE_INPUT_FORM>()) {
    return;
  }

  form.bind(m_group, "choiceGroup");
  form.bind(m_options, "choiceOptions");
  form.bind(m_result, "result");
  form.bind(m_digitsGroup, "digitsGroup");
  form.bind(m_itemGroup, "itemGroup");
  for (size_t i = 0; i < m_choices.size(); ++i) {
    form.bind(m_choices.at(i), std::format("choice{}", i));
  }

  form.bind(m_background, "choiceBackground");
  form.bind(m_position, "choicePosition");
  form.bind(m_default, "choiceDefault");
  form.bind(m_cancel, "choiceCancel");
  form.bind(m_itemType, "itemType");
  form.bind(m_id, "resultId");
  form.bind(m_digits, "digits");
  form.bind(m_pick, "storeIn");
  if (!form.valid()) {
    return;
  }

  m_ready = true;
  m_menus = {m_background, m_position, m_default, m_cancel, m_itemType};
  m_id->setRange(1, ObjectLimits::UNLIMITED);
  m_digits->setRange(1, MAX_DIGITS);
  translate();
  auto notify = [this](auto) {
    store();
  };

  for (auto* choice : m_choices) {
    choice->textChanged.connect(notify);
  }

  for (auto* menu : m_menus) {
    menu->currentIndexChanged.connect(notify);
  }

  m_digits->valueChanged.connect(notify);
  m_id->valueChanged.connect(notify);
  m_pick->clicked.connect([this] {
    CommandReference::openControl(m_picker, m_source, m_id->value(), true);
  });

  m_picker.accepted.connect([this] {
    m_id->setValue(m_picker.selectedId());
  });

  m_picker.finished.connect([this](glacier::DialogCode) {
    updateName();
  });
}

void MessageInputForm::translate() {
  const bool previous = m_loading;
  m_loading = true;
  auto set = [](glacier::ComboBox* field, std::vector<std::string> items) {
    const int index = field->currentIndex();
    field->setItems(std::move(items));
    field->setCurrentIndex(index < 0 ? 0 : index);
  };

  set(m_background, {glacier::tr("Window"), glacier::tr("Dim"), glacier::tr("Transparent")});
  set(m_position, {glacier::tr("Left"), glacier::tr("Middle"), glacier::tr("Right")});
  set(m_itemType, {glacier::tr("Regular Item"), glacier::tr("Key Item"), glacier::tr("Hidden Item A"), glacier::tr("Hidden Item B")});
  std::vector<std::string> defaults{glacier::tr("None")}, cancel{glacier::tr("Branch"), glacier::tr("Disallow")};
  for (size_t i = 0; i < m_choices.size(); ++i) {
    defaults.push_back(glacier::trFormat("Choice #{}", i + 1));
    cancel.push_back(defaults.back());
  }

  set(m_default, std::move(defaults));
  set(m_cancel, std::move(cancel));
  m_loading = previous;
}

bool MessageInputForm::load(int id, const Json& args, EventPageExtras* source) {
  const auto code = static_cast<EventCode>(id);
  if (!supports(code, args, static_cast<int>(m_choices.size()))) {
    return false;
  }

  m_loading = true;
  m_code = code;
  m_source = source;
  m_parameters = args;
  m_group->setVisible(code == EventCode::Show_Choices);
  m_options->setVisible(code == EventCode::Show_Choices);
  m_result->setVisible(code != EventCode::Show_Choices);
  m_digitsGroup->setVisible(code == EventCode::Input_Number);
  m_itemGroup->setVisible(code == EventCode::Select_Item);
  if (code == EventCode::Show_Choices) {
    for (size_t i = 0; i < m_choices.size(); ++i) {
      m_choices.at(i)->setText(i < args.at(0).size() ? args.at(0).at(i).get<std::string>() : std::string{});
    }

    m_cancel->setCurrentIndex(args.at(1).get<int>() - BRANCH_CANCEL);
    m_default->setCurrentIndex((args.size() > 2 ? args.at(2).get<int>() : 0) - NO_DEFAULT);
    m_position->setCurrentIndex(args.size() > 3 ? args.at(3).get<int>() : DEFAULT_POSITION);
    m_background->setCurrentIndex(args.size() > 4 ? args.at(4).get<int>() : DEFAULT_BACKGROUND);
  } else {
    m_id->setValue(args.at(0).get<int>());
    updateName();
    if (code == EventCode::Input_Number) {
      m_digits->setValue(args.at(1).get<int>());
    } else {
      m_selection = SelectItemCommand(std::nullopt, args);
      m_itemType->setCurrentIndex(magic_enum::enum_integer(m_selection.type) - FIRST_ITEM);
    }
  }

  m_loading = false;
  return true;
}

void MessageInputForm::updateName() {
  const auto label = CommandReference::controlCaption(m_source, m_id->value(), true);
  m_id->setVisible(!label);
  m_pick->setVisible(label.has_value());
  m_pick->setText(label.value_or(std::string{}));
}

void MessageInputForm::focusCurrent() {
  if (m_code == EventCode::Show_Choices) {
    m_choices[0]->setFocused(true);
  } else if (m_pick->isVisible()) {
    m_pick->setFocused(true);
  } else {
    m_id->setFocused(true);
  }
}

void MessageInputForm::store() {
  if (m_loading) {
    return;
  }

  if (m_code == EventCode::Show_Choices) {
    // Slot numbers identify branch bodies. Keep gaps visible and require them to be filled before accepting.
    Json labels = Json::array();
    for (auto* choice : m_choices) {
      labels.push_back(std::string(choice->text()));
    }

    while (!labels.empty() && labels.back() == "") {
      labels.erase(labels.size() - 1);
    }

    m_parameters[0] = std::move(labels);
    m_parameters.at(1) = m_cancel->currentIndex() + BRANCH_CANCEL;
    // librpgm may have omitted the trailing default settings.
    const int position = m_position->currentIndex();
    const int background = m_background->currentIndex();
    const int preferred = m_default->currentIndex() + NO_DEFAULT;
    if (m_parameters.size() > 2 || preferred != 0 || position != DEFAULT_POSITION || background != DEFAULT_BACKGROUND) {
      m_parameters[2] = preferred;
    }

    if (m_parameters.size() > 3 || position != DEFAULT_POSITION || background != DEFAULT_BACKGROUND) {
      m_parameters[3] = position;
    }

    if (m_parameters.size() > 4 || background != DEFAULT_BACKGROUND) {
      m_parameters[4] = background;
    }
  } else {
    if (m_code == EventCode::Input_Number) {
      m_parameters.at(0) = m_id->value();
      m_parameters.at(1) = m_digits->value();
    } else {
      m_selection.item = m_id->value();
      m_selection.type = magic_enum::enum_cast<ItemType>(m_itemType->currentIndex() + FIRST_ITEM).value_or(ItemType::Key_Item);
      auto args = Json::array();
      m_selection.serializeParameters(args);
      if (m_parameters.size() > 2) {
        args.insert(args.end(), m_parameters.begin() + 2, m_parameters.end());
      }

      m_parameters = std::move(args);
    }

    updateName();
  }

  changed.emit();
}

std::string_view MessageInputForm::error() const {
  if (m_code != EventCode::Show_Choices) {
    return {};
  }

  const auto& labels = m_parameters[0];
  if (labels.empty() || std::ranges::any_of(labels, [](const Json& label) {
        return label == "";
      })) {
    return trNoop("Enter consecutive choices starting with #1.");
  }

  const int count = int(labels.size());
  if (m_default->currentIndex() + NO_DEFAULT >= count || m_cancel->currentIndex() + BRANCH_CANCEL >= count) {
    return trNoop("Select a default and cancel option that match the choices.");
  }

  return {};
}

void MessageInputForm::hidePopups() {
  for (auto* menu : m_menus) {
    menu->hidePopup();
  }

  if (m_picker.isOpen()) {
    m_picker.reject();
  }
}

bool MessageInputForm::handle(const glacier::render::InputEvent& event) {
  if (m_picker.handle(event)) {
    return true;
  }

  for (auto* menu : m_menus) {
    if (menu->handlePopupEvent(event)) {
      return true;
    }
  }

  using enum glacier::render::InputEventType;
  if (m_code == EventCode::Show_Choices && (event.type == TextInput || event.type == KeyBackspace)) {
    return m_form->handleEvent(event);
  }

  return false;
}

void MessageInputForm::renderPopups(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  for (auto* menu : m_menus) {
    menu->pollPopupEvents();
    menu->renderPopup(renderer, theme);
  }

  m_picker.render(renderer, theme);
}
} // namespace editor
