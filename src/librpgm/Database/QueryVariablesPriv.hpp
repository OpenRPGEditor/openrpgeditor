#pragma once

#include "Database/Enums.hpp"
#include "Database/EventCommands/ControlVariables.hpp"

#include <algorithm>
#include <iterator>
#include <magic_enum/magic_enum.hpp>
#include <map>
#include <optional>

namespace rpgm {
struct QueryRange {
  int first;
  int last;

  [[nodiscard]] bool valid() const {
    return first > 0 && last >= first;
  }

  [[nodiscard]] bool contains(int variable) const {
    return valid() && variable >= first && variable <= last;
  }
};

inline bool writesOnlyRange(const ControlVariables& write) {
  const QueryRange range{.first = write.start, .last = write.end};
  if (!range.valid() || !magic_enum::enum_contains(write.operation)) {
    return false;
  }

  if (write.operand == VariableControlOperand::Game_Data) {
    return magic_enum::enum_contains(write.gameData.type);
  }

  // Script operands can change variables outside the destination range.
  return write.operand == VariableControlOperand::Constant || write.operand == VariableControlOperand::Variable || write.operand == VariableControlOperand::Random;
}

// A variable range can be much larger than the command list. Store the
// inclusive spans that still hold an unmodified query result.
template <typename Origin>
class QueryVariables {
public:
  [[nodiscard]] bool empty() const {
    return m_spans.empty();
  }

  void clear() {
    m_spans.clear();
  }

  [[nodiscard]] std::optional<Origin> lookup(int variable) const {
    const auto after = m_spans.upper_bound(variable);
    if (after != m_spans.begin()) {
      const auto& span = std::prev(after)->second;
      if (span.last >= variable) {
        return span.origin;
      }
    }

    return {};
  }

  void assign(int variable, std::optional<Origin> origin) {
    replace(variable, variable, origin);
  }

  void assign(QueryRange range, Origin origin) {
    replace(range.first, range.last, origin);
  }

  void apply(const ControlVariables& write) {
    // MV and MZ read the operand once, even when its slot is overwritten.
    std::optional<Origin> source;
    if (write.operation == VariableControlOperation::Set && write.operand == VariableControlOperand::Variable) {
      source = lookup(write.variable);
    }

    replace(write.start, write.end, source);
  }

  void retain(const QueryVariables& other) {
    decltype(m_spans) common;
    auto left = m_spans.begin();
    auto right = other.m_spans.begin();
    while (left != m_spans.end() && right != other.m_spans.end()) {
      const int first = std::max(left->first, right->first);
      const int last = std::min(left->second.last, right->second.last);
      if (first <= last && left->second.origin == right->second.origin) {
        common.emplace_hint(common.end(), first, Span{last, left->second.origin});
      }

      if (left->second.last == last) {
        ++left;
      }

      if (right->second.last == last) {
        ++right;
      }
    }

    m_spans.swap(common);
  }

private:
  struct Span {
    int last;
    Origin origin;
  };

  void replace(int first, int last, std::optional<Origin> origin) {
    auto end = m_spans.upper_bound(last);
    if (end != m_spans.begin() && std::prev(end)->second.last > last) {
      end = m_spans.emplace_hint(end, last + 1, std::prev(end)->second);
    }

    const auto begin = m_spans.lower_bound(first);
    if (begin != m_spans.begin() && std::prev(begin)->second.last >= first) {
      std::prev(begin)->second.last = first - 1;
    }

    m_spans.erase(begin, end);
    if (origin) {
      m_spans.emplace(first, Span{last, *origin});
    }
  }

  std::map<int, Span> m_spans;
};
} // namespace rpgm
