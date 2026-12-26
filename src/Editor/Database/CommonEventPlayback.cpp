#include "Editor/Database/CommonEventPlayback.hpp"

#include "Database/EventCode.hpp"
#include "Editor/Project/ResourceManager.hpp"

#include <charconv>
#include <cstddef>
#include <limits>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace editor {
namespace {
using Json = nlohmann::ordered_json;

bool integer(const Json& value) {
  if (value.is_number_unsigned()) {
    return value.get<Json::number_unsigned_t>() <= std::numeric_limits<int>::max();
  }

  return value.is_number_integer() && value >= std::numeric_limits<int>::min() && value <= std::numeric_limits<int>::max();
}

int argument(const Json& args, std::size_t index) {
  return args.is_array() && index < args.size() && integer(args.at(index)) ? args.at(index).get<int>() : -1;
}

int number(const Json& item, const char* key, int fallback = -1) {
  const auto field = item.find(key);
  if (field == item.end()) {
    return fallback;
  }

  return integer(*field) ? field->get<int>() : -1;
}

std::string_view trim(std::string_view text) {
  constexpr auto space = " \t\r\n";
  const auto first = text.find_first_not_of(space);
  if (first == std::string_view::npos) {
    return {};
  }

  return text.substr(first, text.find_last_not_of(space) - first + 1);
}

struct Picture {
  int id{};
  std::string_view name;
};

// A script may contain variable expressions for positions. Read only a
// literal slot and name. Never evaluate a script or infer a computed path.
Picture scriptPicture(std::string_view text) {
  text = trim(text);
  if (text.ends_with(';')) {
    text = trim(text.substr(0, text.size() - 1));
  }

  constexpr std::string_view show = "$gameScreen.showPicture";
  constexpr std::string_view erase = "$gameScreen.erasePicture";
  const bool remove = text.starts_with(erase);
  if (!remove && !text.starts_with(show)) {
    return {};
  }

  text = trim(text.substr(remove ? erase.size() : show.size()));
  if (!text.starts_with('(') || !text.ends_with(')')) {
    return {};
  }

  text = trim(text.substr(1, text.size() - 2));
  if (text.empty()) {
    return {};
  }

  int id{};
  const auto* end = text.data() + text.size();
  const auto parsed = std::from_chars(std::to_address(text.begin()), end, id);
  if (parsed.ec != std::errc{} || id <= 0) {
    return {};
  }

  text = trim(std::string_view(parsed.ptr, end));
  if (remove) {
    return text.empty() ? Picture{.id = id, .name = {}} : Picture{};
  }

  if (!text.starts_with(',')) {
    return {};
  }

  text = trim(text.substr(1));
  if (!text.starts_with('"') && !text.starts_with('\'')) {
    return {};
  }

  const auto last = text.find(text.front(), 1);
  if (last == std::string_view::npos || last <= 1) {
    return {};
  }

  const auto name = text.substr(1, last - 1);
  const auto rest = trim(text.substr(last + 1));
  if (name.contains('\\') || (!rest.empty() && !rest.starts_with(','))) {
    return {};
  }

  return {.id = id, .name = name};
}

Picture picture(EventCode code, const Json& args) {
  if (!args.is_array() || args.empty()) {
    return {};
  }

  if (code == EventCode::Script || code == EventCode::Next_Script) {
    return args.front().is_string() ? scriptPicture(args.front().get_ref<const std::string&>()) : Picture{};
  }

  if (code == EventCode::Erase_Picture) {
    return {.id = argument(args, 0), .name = {}};
  }

  if (args.size() < 2 || !args.at(1).is_string() || args.at(1).get_ref<const std::string&>().empty()) {
    return {};
  }

  return {.id = argument(args, 0), .name = args.at(1).get_ref<const std::string&>()};
}
} // namespace

bool CommonEventPlayback::load(const Json& list) {
  CommonEventPlayback loaded;
  const bool valid = loaded.parse(list);
  *this = valid ? std::move(loaded) : CommonEventPlayback{};
  return valid;
}

bool CommonEventPlayback::condition(Step& step, const Json& args) {
  const int type = argument(args, 0);
  const int id = argument(args, 1);
  const int source = argument(args, 2);
  if (id <= 0 || (source != 0 && source != 1)) {
    return false;
  }

  if (type == 0) {
    step.kind = Kind::Switch;
    step.id = id;
    step.value = source == 0 ? 1 : 0;
    m_switches.try_emplace(id, false);
    return true;
  }

  const int operation = argument(args, 4);
  if (type != 1 || operation < 0 || operation > 5 || !integer(args.at(3))) {
    return false;
  }

  const int operand = args.at(3).get<int>();
  if (source == 1 && operand <= 0) {
    return false;
  }

  step.kind = Kind::Variable;
  step.id = id;
  step.value = operand;
  step.compare = operation;
  step.indirect = source == 1;
  m_variables.try_emplace(id, 0);
  if (step.indirect) {
    m_variables.try_emplace(operand, 0);
  }

  return true;
}

bool CommonEventPlayback::parse(const Json& list) {
  if (!list.is_array() || list.size() > std::numeric_limits<int>::max()) {
    return false;
  }

  struct Branch {
    int start;
    int depth;
    int alternative{-1};
  };

  const Json empty;
  std::vector<Branch> branches;
  m_steps.resize(list.size());
  for (int row = 0; std::cmp_less(row, list.size()); ++row) {
    auto& step = m_steps.at(row);
    const auto& command = list.at(row);
    const int rawCode = number(command, "code");
    if (rawCode < 0) {
      return false;
    }

    const auto code = static_cast<EventCode>(rawCode);
    const int depth = number(command, "indent", 0);
    const auto params = command.find("parameters");
    const auto& args = params == command.end() ? empty : *params;
    if (depth < 0 || (!branches.empty() && depth <= branches.back().depth && code != EventCode::Else && code != EventCode::End)) {
      return false;
    }

    switch (code) {
    case EventCode::Event_Dummy:
    case EventCode::Exit_Event_Processing:
      if (code == EventCode::Exit_Event_Processing || depth == 0) {
        step.kind = Kind::Jump;
      }

      break;
    case EventCode::Comment:
    case EventCode::Next_Comment:
      break;
    case EventCode::Conditional_Branch:
      branches.push_back({.start = row, .depth = depth});
      if (!condition(step, args)) {
        // Unknown conditions skip both arms instead of guessing an outcome.
        step.kind = Kind::Jump;
        ++m_skipped;
      }

      break;
    case EventCode::Else:
    case EventCode::End: {
      if (branches.empty() || branches.back().depth != depth) {
        return false;
      }

      auto& branch = branches.back();
      auto& check = m_steps.at(branch.start);
      if (code == EventCode::Else) {
        if (branch.alternative >= 0) {
          return false;
        }

        branch.alternative = row;
        step.kind = Kind::Jump;
      } else {
        check.target = (branch.alternative < 0 || check.kind == Kind::Jump ? row : branch.alternative) + 1;
        if (branch.alternative >= 0) {
          m_steps.at(branch.alternative).target = row + 1;
        }

        branches.pop_back();
      }

      break;
    }
    case EventCode::Wait:
      step.value = argument(args, 0);
      if (step.value < 0) {
        ++m_skipped;
      } else {
        step.kind = Kind::Wait;
      }

      break;
    case EventCode::Show_Picture:
    case EventCode::Erase_Picture:
    case EventCode::Script:
    case EventCode::Next_Script: {
      const auto image = picture(code, args);
      if (image.id <= 0 || !ResourceManager::validSheetName(image.name) || image.name.find_first_of("\r\n") != std::string_view::npos) {
        ++m_skipped;
      } else if (image.name.empty()) {
        step.kind = Kind::Erase;
        step.id = image.id;
      } else {
        step.kind = Kind::Show;
        step.value = static_cast<int>(m_frames.size());
        m_frames.push_back({.row = row, .pictureId = image.id, .name = std::string(image.name)});
      }

      break;
    }
    default:
      ++m_skipped;
      break;
    }
  }

  return branches.empty();
}

void CommonEventPlayback::reset() {
  m_wait = 0;
  m_next = 0;
  m_current = -1;
}

bool CommonEventPlayback::seek(int frame) {
  if (frame < 0 || std::cmp_greater_equal(frame, m_frames.size())) {
    return false;
  }

  m_current = frame;
  m_wait = 0;
  m_next = m_frames.at(frame).row + 1;
  return true;
}

void CommonEventPlayback::setSwitch(int id, bool value) {
  if (const auto item = m_switches.find(id); item != m_switches.end()) {
    item->second = value;
  }
}

void CommonEventPlayback::setVariable(int id, int value) {
  if (const auto item = m_variables.find(id); item != m_variables.end()) {
    item->second = value;
  }
}

bool CommonEventPlayback::matches(const Step& step) const {
  if (step.kind == Kind::Switch) {
    return m_switches.at(step.id) == (step.value != 0);
  }

  const int left = m_variables.at(step.id);
  const int right = step.indirect ? m_variables.at(step.value) : step.value;
  switch (step.compare) {
  case 0:
    return left == right;
  case 1:
    return left >= right;
  case 2:
    return left <= right;
  case 3:
    return left > right;
  case 4:
    return left < right;
  default:
    return left != right;
  }
}

void CommonEventPlayback::tick() {
  if (m_steps.empty()) {
    return;
  }

  if (m_wait > 0) {
    --m_wait;
    return;
  }

  if (std::cmp_greater_equal(m_next, m_steps.size())) {
    m_next = 0;
  }

  const auto& step = m_steps.at(m_next++);
  switch (step.kind) {
  case Kind::Show:
    m_current = step.value;
    break;
  case Kind::Erase:
    if (m_current >= 0 && m_frames.at(m_current).pictureId == step.id) {
      m_current = -1;
    }

    break;
  case Kind::Wait:
    m_wait = step.value;
    break;
  case Kind::Switch:
  case Kind::Variable:
    if (!matches(step)) {
      m_next = step.target;
    }

    break;
  case Kind::Jump:
    m_next = step.target;
    break;
  case Kind::None:
    break;
  }
}
} // namespace editor
