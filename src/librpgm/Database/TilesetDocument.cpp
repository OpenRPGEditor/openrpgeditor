#include "Database/TilesetDocument.hpp"
#include "Database/DatabaseRecord.hpp"
#include "Database/TileHelper.hpp"
#include "Utils/SignalSlot.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace ProjectFiles {
namespace {
using Json = nlohmann::ordered_json;
constexpr size_t HISTORY_LIMIT = 256;
} // namespace

int TilesetDocument::Record::referenceId() const {
  return layout ? rpgm::catalogueId(*layout, static_cast<std::size_t>(index)) : index;
}

bool TilesetDocument::load(const Json& data) {
  if (!data.is_array() || data.size() < 2 || data.size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
    return false;
  }

  bool canResize = data.at(0).is_null();
  std::vector<Record> sets;
  for (size_t i = 0; i < data.size(); ++i) {
    const auto& item = data.at(i);
    if (item.is_null()) {
      continue;
    }

    Record set;
    if (!item.contains("name") || !item.at("name").is_string() || !item.contains("tilesetNames") || !item.contains("flags") || (item.contains("mode") && !item.at("mode").is_number_integer()) ||
        (item.contains("note") && !item.at("note").is_string())) {
      return false;
    }

    const auto& names = item.at("tilesetNames");
    if (!names.is_array() || names.size() != set.sheets.size() || !std::ranges::all_of(names, [](const Json& name) {
          return name.is_string();
        })) {
      return false;
    }

    set.index = static_cast<int>(i);
    set.name = item.at("name").get<std::string>();
    set.kind = item.value("mode", 1);
    set.note = item.value("note", std::string{});
    set.sheets = names.get<decltype(set.sheets)>();
    const auto& flags = item.at("flags");
    if (!flags.is_array()) {
      return false;
    }

    if (item.contains("id") && (!item.at("id").is_number_integer() || item.at("id") != i)) {
      canResize = false;
    }

    // Keep member positions and plugin fields available even if this record
    // is removed, saved and then restored by undo. Flags stay in typed storage.
    auto layout = std::make_shared<nlohmann::ordered_json>(nlohmann::ordered_json::object());
    for (const auto& [key, value] : item.items()) {
      if (key == "name" || key == "note" || key == "mode" || key == "tilesetNames" || key == "flags") {
        layout->emplace(key, nullptr);
      } else {
        layout->emplace(key, Json(value));
      }
    }

    set.layout = std::move(layout);
    set.flags.resize(flags.size());
    set.storedFlags = flags.size();
    for (size_t j = 0; j < flags.size(); ++j) {
      if (!flags.at(j).is_number_integer() || flags.at(j) < 0 || flags.at(j) > std::numeric_limits<std::uint16_t>::max()) {
        return false;
      }

      set.flags.at(j) = flags.at(j).get<std::uint16_t>();
    }

    sets.push_back(std::move(set));
  }

  if (sets.empty()) {
    return false;
  }

  m_records = std::move(sets);
  m_canResize = canResize;
  m_limit = static_cast<int>(data.size() - 1);
  m_undo.clear();
  m_redo.clear();
  m_checkpoint = m_records;
  m_savedLimit = m_limit;
  m_modified = false;
  emit_signal(namesChanged, std::nullopt);
  return true;
}

void TilesetDocument::discard() {
  m_records = m_checkpoint;
  m_limit = m_savedLimit;
  m_modified = false;
  m_undo.clear();
  m_redo.clear();
  emit_signal(namesChanged, std::nullopt);
}

std::uint16_t TilesetDocument::flag(size_t row, int id) const {
  if (row >= m_records.size() || id < 0) {
    return 0;
  }

  const auto& flags = m_records.at(row).flags;
  const auto index = static_cast<size_t>(id);
  return index < flags.size() ? flags.at(index) : 0;
}

void TilesetDocument::setKind(size_t row, int kind) {
  if (row < m_records.size() && m_records.at(row).kind != kind) {
    remember(KindChange{.row = row, .previous = m_records.at(row).kind});
    m_records.at(row).kind = kind;
    changed();
  }
}

void TilesetDocument::setName(size_t row, std::string_view name) {
  if (row < m_records.size() && m_records.at(row).name != name) {
    remember(NameChange{.row = row, .previous = m_records.at(row).name});
    m_records.at(row).name = name;
    changed();
    emit_signal(namesChanged, m_records.at(row).referenceId());
  }
}

void TilesetDocument::setNote(size_t row, std::string_view note) {
  if (row < m_records.size() && m_records.at(row).note != note) {
    m_records.at(row).note = note;
    changed();
  }
}

void TilesetDocument::setSheet(size_t row, size_t slot, std::string_view name) {
  if (row >= m_records.size() || slot >= m_records.at(row).sheets.size()) {
    return;
  }

  auto& sheet = m_records.at(row).sheets.at(slot);
  if (sheet != name) {
    remember(SheetChange{.row = row, .slot = slot, .previous = sheet});
    sheet = name;
    changed();
  }
}

void TilesetDocument::setFlags(size_t row, int base, int count, std::uint16_t value) {
  if (row >= m_records.size() || base < 0 || count < 1 || base > TileHelper::TILE_ID_MAX - count) {
    return;
  }

  // Omitted trailing flags read as zero. A no-op must preserve the redo stack.
  int offset = 0;
  while (offset < count && flag(row, base + offset) == value) {
    ++offset;
  }

  if (offset == count) {
    return;
  }

  auto& set = m_records.at(row);
  const auto end = static_cast<size_t>(base) + static_cast<size_t>(count);
  if (set.flags.size() < end) {
    set.flags.resize(end);
  }

  const auto first = set.flags.begin() + base;
  remember(FlagChange{.row = row, .base = base, .previous = {first, first + count}});
  std::fill_n(first, count, value);
  set.trimFlags();
  changed();
}

int TilesetDocument::setMaximum(int limit, int selected) {
  if (!m_canResize || limit == m_limit || limit < m_records.front().index || limit == std::numeric_limits<int>::max()) {
    return -1;
  }

  Resize change{.limit = limit, .selected = selected, .tail = {}};
  for (int id = m_limit + 1; id <= limit; ++id) {
    auto& set = change.tail.emplace_back();
    set.index = id;
    set.kind = 0;
  }

  const int row = swapSize(change, selected);
  remember(std::move(change));
  changed();
  emit_signal(namesChanged, std::nullopt);
  return row;
}

int TilesetDocument::swapSize(Resize& change, int selected) {
  // Store only the removed suffix. Empty slots between IDs stay empty, and
  // undo after a save can restore the exact fields belonging to each record.
  if (change.limit < m_limit) {
    const auto first = std::ranges::upper_bound(m_records, change.limit, {}, &Record::index);
    change.tail.assign(std::make_move_iterator(first), std::make_move_iterator(m_records.end()));
    m_records.erase(first, m_records.end());
  } else {
    m_records.insert(m_records.end(), std::make_move_iterator(change.tail.begin()), std::make_move_iterator(change.tail.end()));
    change.tail = std::vector<Record>{};
  }

  std::swap(m_limit, change.limit);

  const int target = std::exchange(change.selected, selected);
  return std::clamp(target, 0, static_cast<int>(m_records.size()) - 1);
}

void TilesetDocument::changed() {
  m_redo.clear();
  m_modified = m_limit != m_savedLimit || m_records != m_checkpoint;
}

void TilesetDocument::remember(Change change) {
  if (m_undo.size() == HISTORY_LIMIT) {
    m_undo.erase(m_undo.begin());
  }

  m_undo.push_back(std::move(change));
}

TilesetDocument::Selection TilesetDocument::undo(int selected, bool redo) {
  Selection selection;
  auto& from = redo ? m_redo : m_undo;
  auto& to = redo ? m_undo : m_redo;
  if (from.empty()) {
    return {};
  }

  auto& item = from.back();
  if (auto* change = std::get_if<FlagChange>(&item)) {
    auto& set = m_records.at(change->row);
    const auto end = static_cast<size_t>(change->base) + change->previous.size();
    if (end > set.flags.size()) {
      set.flags.resize(end);
    }

    std::swap_ranges(change->previous.begin(), change->previous.end(), set.flags.begin() + change->base);
    set.trimFlags();
  } else if (auto* name = std::get_if<NameChange>(&item)) {
    m_records.at(name->row).name.swap(name->previous);
    selection.row = static_cast<int>(name->row);
  } else if (auto* kind = std::get_if<KindChange>(&item)) {
    std::swap(m_records.at(kind->row).kind, kind->previous);
    selection.row = static_cast<int>(kind->row);
  } else if (auto* sheet = std::get_if<SheetChange>(&item)) {
    m_records.at(sheet->row).sheets.at(sheet->slot).swap(sheet->previous);
    selection = {.row = static_cast<int>(sheet->row), .sheet = static_cast<int>(sheet->slot)};
  } else {
    selection.row = swapSize(std::get<Resize>(item), selected);
  }

  m_modified = m_limit != m_savedLimit || m_records != m_checkpoint;
  to.push_back(std::move(item));
  from.pop_back();
  if (const auto* name = std::get_if<NameChange>(&to.back())) {
    emit_signal(namesChanged, m_records.at(name->row).referenceId());
  } else if (std::holds_alternative<Resize>(to.back())) {
    emit_signal(namesChanged, std::nullopt);
  }

  return selection;
}

void TilesetDocument::Record::trimFlags() {
  while (flags.size() > storedFlags && flags.back() == 0) {
    flags.pop_back();
  }
}

nlohmann::ordered_json TilesetDocument::Record::record() const {
  if (!layout) {
    return Json{{"id", index}, {"flags", flags}, {"mode", kind}, {"name", name}, {"note", note}, {"tilesetNames", sheets}};
  }

  auto item = *layout;
  item.at("name") = name;
  item.at("tilesetNames") = sheets;
  item.at("flags") = flags;
  if (item.contains("mode")) {
    item.at("mode") = kind;
  } else if (kind != 1) {
    item.emplace("mode", kind);
  }

  if (item.contains("note")) {
    item.at("note") = note;
  } else if (!note.empty()) {
    item.emplace("note", note);
  }

  return item;
}

void TilesetDocument::checkpoint() {
  checkpoint(snapshot());
}

void TilesetDocument::checkpoint(Snapshot saved) {
  std::vector<std::shared_ptr<const Json>> layouts;
  layouts.reserve(saved.m_records.size());
  for (auto& set : saved.m_records) {
    layouts.push_back(set.layout);
    set.storedFlags = set.flags.size();
    if (!set.layout) {
      continue;
    }

    const bool addMode = set.kind != 1 && !set.layout->contains("mode");
    const bool addNote = !set.note.empty() && !set.layout->contains("note");
    if (addMode || addNote) {
      auto layout = std::make_shared<nlohmann::ordered_json>(*set.layout);
      if (addMode) {
        layout->emplace("mode", nullptr);
      }

      if (addNote) {
        layout->emplace("note", nullptr);
      }

      set.layout = std::move(layout);
    }
  }

  // A resize can move a staged record into either history stack before commit.
  // Match the original layout so reusing an ID cannot import another record's fields.
  const auto sync = [&saved, &layouts](Record& live) {
    const auto found = std::ranges::lower_bound(saved.m_records, live.index, {}, &Record::index);
    if (found == saved.m_records.end() || found->index != live.index || layouts.at(static_cast<size_t>(found - saved.m_records.begin())) != live.layout) {
      return;
    }

    live.layout = found->layout;
    live.storedFlags = found->flags.size();
    live.flags.resize(std::max(live.flags.size(), live.storedFlags));
    live.trimFlags();
  };

  for (auto& set : m_records) {
    sync(set);
  }

  for (auto* history : {&m_undo, &m_redo}) {
    for (auto& change : *history) {
      if (auto* resize = std::get_if<Resize>(&change)) {
        for (auto& set : resize->tail) {
          sync(set);
        }
      }
    }
  }

  m_checkpoint = std::move(saved.m_records);
  m_savedLimit = saved.m_limit;
  m_modified = m_limit != m_savedLimit || m_records != m_checkpoint;
}

void TilesetDocument::overlay(Json& data) const {
  if (!data.is_array() || m_records.empty()) {
    return;
  }

  auto& slots = data.get_ref<Json::array_t&>();
  slots.resize(static_cast<size_t>(m_limit) + 1);
  size_t row = 0;
  for (int id = 0; id <= m_limit; ++id) {
    auto& slot = slots.at(static_cast<size_t>(id));
    if (row == m_records.size() || m_records.at(row).index != id) {
      slot = nullptr;
      continue;
    }

    const auto& set = m_records.at(row);
    if (row >= m_checkpoint.size() || set != m_checkpoint.at(row) || !slot.is_object()) {
      slot = set.record();
    }

    ++row;
  }
}
} // namespace ProjectFiles
