#include "Editor/Database/RecordListController.hpp"
#include <string>
#include <utility>
#include <vector>

int main() {
  using Controller = editor::RecordListController;
  using Path = Controller::Path;
  auto records = Controller::Json::parse(R"([null,{"name":"Blue"},null,{"name":"Amber","note":"rare"},{"id":9,"name":"Amber II"}])", nullptr, false);
  Controller rows;
  std::vector<std::string> labels;
  const auto refresh = [&] {
    labels.clear();
    rows.loadArray(records, [&](std::string label) {
      labels.push_back(std::move(label));
    });
  };

  refresh();
  if (rows.count() != 3 || rows.valid(-1) || rows.valid(3) || rows.indexOf(Path("/2")) != -1 || rows.restore(Path("/3")) != 1) {
    return 1;
  }

  rows.filter("amBER", true);
  refresh();
  if (rows.count() != 2 || rows.restore(Path("/3")) != 0 || rows.indexOf(Path("/4")) != 1 || labels.at(0) != "0003  Amber" || labels.at(1) != "0004  Amber II") {
    return 2;
  }

  const auto key = rows.path(0);
  records.at(key).at("name") = "Amber I";
  if (Controller::label(key, records.at(key)) != "0003  Amber I") {
    return 3;
  }

  rows.filter("rare", true);
  refresh();
  if (rows.count() != 0 || rows.restore(key) != -1) {
    return 4;
  }

  rows.filter("rare", false);
  refresh();
  if (rows.count() != 1 || rows.path(0) != key || rows.restore(Path("/4")) != 0) {
    return 5;
  }

  if (rows.lookup(records, 0) != &records.at(key) || rows.lookup(records, -1) != nullptr || rows.lookup(records, 1) != nullptr) {
    return 7;
  }

  records.at(key) = nullptr;
  if (rows.lookup(records, 0) != nullptr) {
    return 8;
  }

  records.erase(records.size() - 1);
  records.erase(records.size() - 1);
  if (rows.lookup(records, 0) != nullptr) {
    return 9;
  }

  rows.clear();
  rows.filter("", true);
  return rows.append(Path{}, records, "All settings") && rows.indexOf(Path{}) == 0 ? 0 : 6;
}
