#ifndef RPGM_DATABASE_ITEM_DOCUMENT_HPP
#define RPGM_DATABASE_ITEM_DOCUMENT_HPP

#include "Database/DatabaseDocuments.hpp"
#include <cstddef>
#include <nlohmann/json.hpp> // IWYU pragma: keep
#include <nlohmann/json_fwd.hpp>
#include <set>
#include <string>
#include <string_view>

namespace rpgm {
class ItemDocument {
public:
  using Json = nlohmann::ordered_json;
  using Input = DatabaseDocuments::Input;

  bool load(Input input);
  [[nodiscard]] const Json& rows() const;

  [[nodiscard]] const Input& input() const {
    return m_input;
  }

  [[nodiscard]] int maximum() const;
  [[nodiscard]] int id(int slot) const;
  [[nodiscard]] std::string_view name(int slot) const;
  [[nodiscard]] bool modified() const;
  [[nodiscard]] Json update(int slot, const std::string& key, Json value);
  void exchange(int slot, Json& row);
  [[nodiscard]] Json resize(int maximum, Json restored);
  [[nodiscard]] Input snapshot(const DatabaseDocuments::Path& file = {}) const;
  void accept(Input input);
  void checkpoint();
  void discard();

private:
  Json& draft();
  void track(std::size_t slot);
  Input m_input;
  Json m_draft;
  std::set<std::size_t> m_changed;
};
} // namespace rpgm

#endif
