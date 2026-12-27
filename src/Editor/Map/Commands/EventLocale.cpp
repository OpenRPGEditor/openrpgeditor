#include "Editor/Map/Commands/EventCommands.hpp"

#include "Database/EventCode.hpp"
#include "glacier/core/Translation.hpp"
#include <nlohmann/json.hpp>
#include <system_error>
#include <utility>

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace editor {
namespace {
using Json = EventCommandEditor::Json;
using glacier::tr;
using glacier::trFormat;

Json* arguments(Json& command) {
  const auto args = command.find("parameters");
  return args != command.end() && args->is_array() ? &*args : nullptr;
}

std::string_view trim(std::string_view line) {
  constexpr std::string_view spaces = " \t\r";
  const auto first = line.find_first_not_of(spaces);
  if (first == std::string_view::npos) {
    return {};
  }

  return line.substr(first, line.find_last_not_of(spaces) - first + 1);
}
} // namespace

struct EventCommandEditor::LocaleTargets {
  struct Line {
    std::string* text;
    std::string* branch;
    std::size_t key;
  };

  std::vector<Line> lines;
  std::size_t keys{};
};

bool EventCommandEditor::collectLocaleTargets(LocaleTargets& targets) const {
  if (!m_list.is_array() || m_list.size() > std::numeric_limits<int>::max()) {
    return false;
  }

  for (int row = 0; row < size(); ++row) {
    if (code(row) == std::to_underlying(EventCode::Show_Text)) {
      const auto span = block(row);
      if (span.first != row) {
        return false;
      }

      const auto start = targets.lines.size();
      for (int line = row + 1; line <= span.last; ++line) {
        auto* args = arguments(m_list.at(static_cast<std::size_t>(line)));
        if (indent(line) != indent(row) || args == nullptr || args->empty() || !args->front().is_string()) {
          return false;
        }

        auto& text = args->front().get_ref<std::string&>();
        if (text.contains("{}")) {
          targets.lines.push_back({.text = &text, .branch = nullptr, .key = targets.keys});
        }
      }

      if (targets.lines.size() > start) {
        ++targets.keys;
      }

      row = span.last;
      continue;
    }

    if (code(row) == std::to_underlying(EventCode::Show_Choices) && !collectChoices(row, targets)) {
      return false;
    }
  }

  return true;
}

bool EventCommandEditor::collectChoices(int row, LocaleTargets& targets) const {
  auto* args = arguments(m_list.at(static_cast<std::size_t>(row)));
  if (args == nullptr || args->empty() || !args->front().is_array()) {
    return false;
  }

  auto& choices = args->front();
  if (std::ranges::none_of(choices, [](const Json& choice) {
        return choice.is_string() && choice.get_ref<const std::string&>().contains("{}");
      })) {
    return true;
  }

  // Child commands can include nested choices. Only the matching 402
  // records at this level describe the labels of this 102 command.
  const auto span = block(row);
  if (span.first != row) {
    return false;
  }

  std::vector<std::string*> labels(choices.size());
  for (int branch = row + 1; branch < span.last; ++branch) {
    if (indent(branch) != indent(row) || code(branch) != std::to_underlying(EventCode::When_Selected)) {
      continue;
    }

    auto* fields = arguments(m_list.at(static_cast<std::size_t>(branch)));
    if (fields == nullptr || fields->size() < 2 || !fields->front().is_number_integer() || !fields->at(1).is_string()) {
      return false;
    }

    const auto& slot = fields->front();
    if ((!slot.is_number_unsigned() && slot.get<Json::number_integer_t>() < 0) || slot.get<Json::number_unsigned_t>() >= choices.size()) {
      return false;
    }

    const auto index = slot.get<std::size_t>();
    if (labels.at(index) != nullptr) {
      return false;
    }

    labels.at(index) = &fields->at(1).get_ref<std::string&>();
  }

  for (std::size_t index = 0; index < choices.size(); ++index) {
    if (!choices.at(index).is_string()) {
      return false;
    }

    auto& text = choices.at(index).get_ref<std::string&>();
    if (text.contains("{}")) {
      if (labels.at(index) == nullptr) {
        return false;
      }

      targets.lines.push_back({.text = &text, .branch = labels.at(index), .key = targets.keys++});
    }
  }

  return true;
}

std::optional<std::size_t> EventCommandEditor::localeKeyCount() const {
  LocaleTargets targets;
  if (!collectLocaleTargets(targets)) {
    return std::nullopt;
  }

  return targets.keys;
}

std::string EventCommandEditor::insertLocaleKeys(std::string_view input, const Json& locale) {
  LocaleTargets targets;
  if (!collectLocaleTargets(targets)) {
    return tr("Check the text and choice commands on this page.");
  }

  if (targets.keys == 0) {
    return tr("No text or choice placeholders were found.");
  }

  if (!locale.is_object() || locale.empty()) {
    return tr("Add English locale keys for this map in the database first.");
  }

  // Legacy numeric entries index the original file order. Give literal
  // names priority because projects can also have keys made of digits.
  std::vector<std::string_view> names;
  std::unordered_set<std::string_view> known;
  names.reserve(locale.size());
  known.reserve(locale.size());
  for (const auto& [name, value] : locale.items()) {
    if (!value.is_string()) {
      return tr("The English locale for this map contains invalid data.");
    }

    names.push_back(name);
    known.insert(name);
  }

  std::vector<std::string> keys;
  keys.reserve(targets.keys);
  while (!input.empty()) {
    const auto end = input.find('\n');
    auto key = trim(input.substr(0, end));
    if (!known.contains(key) && !key.empty()) {
      std::size_t index{};
      const auto* first = key.data();
      const auto* last = first + key.size();
      const auto parsed = std::from_chars(first, last, index);
      if (parsed.ec != std::errc{} || parsed.ptr != last || index >= names.size()) {
        return trFormat("Unknown locale key on line {}.", keys.size() + 1);
      }

      key = names.at(index);
    }

    if (key.empty() || key != trim(key) || key.find_first_of("{}\r\n") != std::string_view::npos || key.contains('\0')) {
      return trFormat("Invalid locale key on line {}.", keys.size() + 1);
    }

    keys.emplace_back("{" + std::string(key) + "}");
    if (end == std::string_view::npos || keys.size() > targets.keys) {
      break;
    }

    input.remove_prefix(end + 1);
  }

  if (keys.size() != targets.keys) {
    return trFormat("Enter {} locale keys, one per line.", targets.keys);
  }

  for (const auto& line : targets.lines) {
    line.text->replace(line.text->find("{}"), 2, keys.at(line.key));
    if (line.branch != nullptr) {
      *line.branch = *line.text;
    }
  }

  return {};
}
} // namespace editor
