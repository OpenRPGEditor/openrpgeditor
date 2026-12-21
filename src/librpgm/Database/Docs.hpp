#pragma once

#include "Database/Doc.hpp"

class Docs final : public IModifiable {

public:
  friend void to_json(nlohmann::ordered_json& j, const Docs& templ);
  friend void from_json(const nlohmann::ordered_json& j, Docs& templ);
  std::vector<Doc> docs;

  static Docs load(const std::filesystem::path& path);
  bool serialize(const std::filesystem::path& path);

protected:
  void forEachChild(const std::function<void(IModifiable&)>& visit) override;
};

void to_json(nlohmann::ordered_json& j, const Docs& templ);
void from_json(const nlohmann::ordered_json& j, Docs& templ);
