#ifndef ORE_EDITOR_DATABASE_SCOPE_CHOICES_HPP
#define ORE_EDITOR_DATABASE_SCOPE_CHOICES_HPP

#include "Database/Globals.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include <format>
#include <string>
#include <utility>
#include <vector>

namespace editor {
inline void populateScopes(glacier::ComboBox& combo, bool mz, int selected, std::vector<int>& ids) {
  std::vector<std::string> labels{
      glacier::tr("None"),
      glacier::tr("1 Enemy"),
      glacier::tr("All Enemies"),
      glacier::tr("1 Random Enemy"),
      glacier::tr("2 Random Enemies"),
      glacier::tr("3 Random Enemies"),
      glacier::tr("4 Random Enemies"),
      glacier::tr("1 Ally"),
      glacier::tr("All Allies"),
      glacier::tr("1 Ally (Dead)"),
      glacier::tr("All Allies (Dead)"),
      glacier::tr("The User"),
  };
  if (mz) {
    labels.insert(labels.end(), {glacier::tr("1 Ally (Any)"), glacier::tr("All Allies (Any)"), glacier::tr("Everyone")});
  }

  const int last = mz ? static_cast<int>(labels.size()) - 1 : std::to_underlying(Scope::The_User);
  ids.clear();
  for (int id = 0; id <= last; ++id) {
    ids.push_back(id);
  }

  // Preserve an imported scope without offering it on unrelated records.
  int row = selected;
  if (selected < 0 || selected > last) {
    row = static_cast<int>(ids.size());
    ids.push_back(selected);
    labels.push_back(std::format("#{}", selected));
  }

  combo.setItems(std::move(labels));
  combo.setCurrentIndex(row);
}
} // namespace editor

#endif
