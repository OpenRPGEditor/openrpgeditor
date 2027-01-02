#include "Database/ItemDocument.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/EditStamp.hpp"
#include "Database/Globals.hpp"
#include "Database/Item.hpp"
#include "Database/JsonFormat.hpp"
#include "Database/JsonInteger.hpp"
#include "Database/JsonTransaction.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <utility>

namespace rpgm {
namespace {
ItemDocument::Json blankItem() {
  const EditStamp::Loading loading;
  Item item;
  item.setValid(true);
  item.setConsumable(true);
  item.setItypeId(magic_enum::enum_integer(ItemType::Regular_Item));
  item.setScope(Scope::_1_Ally);
  item.setRepeats(1);
  item.setSuccessRate(100);
  item.damage().setFormula("0");
  item.damage().setVariance(20);
  return item;
}
} // namespace

bool ItemDocument::load(Input input) {
  if (!input) {
    return false;
  }

  const auto& data = input->value();
  if (!data.is_array() || data.empty() || !data.front().is_null() || std::cmp_greater(data.size(), std::numeric_limits<int>::max()) || std::ranges::any_of(data, [](const Json& row) {
        return !row.is_object() && !row.is_null();
      })) {
    return false;
  }

  m_input = std::move(input);
  discard();
  return true;
}

const ItemDocument::Json& ItemDocument::rows() const {
  return m_input && m_draft.is_null() ? m_input->value() : m_draft;
}

ItemDocument::Json& ItemDocument::draft() {
  if (m_draft.is_null()) {
    m_draft = m_input->value();
  }

  return m_draft;
}

int ItemDocument::maximum() const {
  return rows().empty() ? 0 : static_cast<int>(rows().size() - 1);
}

int ItemDocument::id(int slot) const {
  if (slot < 1 || slot > maximum()) {
    return -1;
  }

  const auto& row = rows().at(static_cast<std::size_t>(slot));
  const auto field = row.find("id");
  if (field == row.end() || !fitsInt(*field)) {
    return slot;
  }

  return field->get<int>();
}

std::string_view ItemDocument::name(int slot) const {
  if (slot < 1 || slot > maximum()) {
    return {};
  }

  const auto& row = rows().at(static_cast<std::size_t>(slot));
  const auto field = row.find("name");
  if (field == row.end() || !field->is_string()) {
    return {};
  }

  return field->get_ref<const std::string&>();
}

bool ItemDocument::modified() const {
  return m_input && (!m_changed.empty() || rows().size() != m_input->value().size());
}

void ItemDocument::track(std::size_t slot) {
  const auto& saved = m_input->value();
  if (slot < saved.size() && rows().at(slot) != saved.at(slot)) {
    m_changed.insert(slot);
  } else {
    m_changed.erase(slot);
  }
}

ItemDocument::Json ItemDocument::update(int slot, const std::string& key, Json value) {
  if (slot < 1 || slot > maximum()) {
    return {};
  }

  const auto index = static_cast<std::size_t>(slot);
  const auto& row = rows().at(index);
  const auto field = row.find(key);
  if (!row.is_object() || (field == row.end() ? value.is_null() : *field == value)) {
    return {};
  }

  auto previous = row;
  draft().at(index).update({{key, std::move(value)}});
  track(index);
  return previous;
}

void ItemDocument::exchange(int slot, Json& row) {
  if (slot < 1 || slot > maximum() || !row.is_object()) {
    return;
  }

  const auto index = static_cast<std::size_t>(slot);
  draft().at(index).swap(row);
  track(index);
}

// A structural edit only needs the removed suffix to restore sparse slots
// and fields belonging to plugins.
ItemDocument::Json ItemDocument::resize(int maximum, Json restored) {
  // Undo must be able to restore a database containing just the null slot.
  if (!m_input || maximum < 0 || maximum == std::numeric_limits<int>::max()) {
    return {};
  }

  const auto size = static_cast<std::size_t>(maximum) + 1;
  auto& records = draft().get_ref<Json::array_t&>();
  const auto previous = records.size();
  if (size < previous) {
    const auto first = records.begin() + static_cast<Json::difference_type>(size);
    Json::array_t removed(std::make_move_iterator(first), std::make_move_iterator(records.end()));
    records.erase(first, records.end());
    m_changed.erase(m_changed.lower_bound(size), m_changed.end());
    return removed;
  }

  if (!restored.is_null() && (!restored.is_array() || restored.size() != size - previous)) {
    return {};
  }

  records.reserve(size);
  if (restored.is_array()) {
    records.insert(records.end(), std::make_move_iterator(restored.begin()), std::make_move_iterator(restored.end()));
  } else {
    const auto blank = blankItem();
    while (records.size() < size) {
      const auto id = records.size();
      records.push_back(blank);
      records.back().update({{"id", id}});
    }
  }

  const auto common = std::min(size, m_input->value().size());
  for (auto index = previous; index < common; ++index) {
    track(index);
  }

  return Json::array();
}

ItemDocument::Input ItemDocument::snapshot(const DatabaseDocuments::Path& file) const {
  if (!m_input) {
    return {};
  }

  const auto& source = m_input->source();
  auto bytes = rows().dump(rpgm::jsonIndent(file), ' ', false, Json::error_handler_t::ignore);
  if (source.ends_with('\n')) {
    bytes += '\n';
  }

  auto saved = Json::parse(bytes, nullptr, false);
  if (saved != rows()) {
    return {};
  }

  return std::make_shared<JsonTransaction>(std::move(saved), std::move(bytes));
}

void ItemDocument::accept(Input input) {
  if (!input || !m_input) {
    return;
  }

  // A save may complete after another field edit. Keep the current draft
  // and compare it to exactly the version that reached disk.
  if (rows() == input->value()) {
    m_input = std::move(input);
    discard();
    return;
  }

  draft();
  m_input = std::move(input);
  m_changed.clear();
  const auto common = std::min(rows().size(), m_input->value().size());
  for (std::size_t index = 1; index < common; ++index) {
    track(index);
  }
}

void ItemDocument::checkpoint() {
  if (modified()) {
    m_input = std::make_shared<JsonTransaction>(std::move(m_draft), m_input->source());
  }

  discard();
}

void ItemDocument::discard() {
  m_changed.clear();
  m_draft = nullptr;
}
} // namespace rpgm
