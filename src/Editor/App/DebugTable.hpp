#pragma once

#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/widgets/views/TableView.hpp"

namespace editor {
// A table owns its hover, selection and scroll position. Keep rows alive across frames.
inline void updateDebugRow(glacier::TableView& table, int row, std::vector<std::string> values) {
  if (row == table.rowCount()) {
    table.addRow(std::move(values));
    return;
  }

  for (int column = 0; column < int(values.size()); ++column) {
    if (table.cellText(row, column) != values[column]) {
      table.setCellText(row, column, std::move(values[column]));
    }
  }
}

inline void updateDiagnostics(glacier::TableView& table, std::span<const glacier::Diagnostic> entries, std::span<const glacier::Diagnostic> preview = {}) {
  const auto count = entries.size() + preview.size();
  if (table.rowCount() > (count == 0 ? 1 : int(count))) {
    table.clearRows();
  }

  if (!count) {
    updateDebugRow(table, 0, {glacier::tr("Ready"), glacier::tr("No plugin diagnostics")});
    return;
  }

  int row = 0;
  for (const auto group : {entries, preview}) {
    for (const auto& item : group) {
      using enum glacier::Diagnostic::Severity;
      updateDebugRow(table, row++, {item.severity == Error ? glacier::tr("Error") : item.severity == Warning ? glacier::tr("Warning") : glacier::tr("Info"), item.message});
    }
  }
}
} // namespace editor
