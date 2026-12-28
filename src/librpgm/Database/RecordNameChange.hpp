#pragma once

#include "Utils/SignalSlot.hpp"
#include <filesystem>
#include <nlohmann/json_fwd.hpp>
#include <optional>

enum class SearchType;

namespace rpgm {
struct RecordNameChange {
  SearchType type;
  int id;
};

// A bulk edit invalidates formatted names once after all slots are consistent.
using RecordNameSignal = rpgmutils::signal<void(std::optional<RecordNameChange>)>;
RecordNameSignal& recordNameChanged();
void syncSystemNames(const std::filesystem::path& file, const nlohmann::ordered_json& data);

class RecordNameBatch {
public:
  RecordNameBatch();
  ~RecordNameBatch();
  RecordNameBatch(const RecordNameBatch&) = delete;
  RecordNameBatch& operator=(const RecordNameBatch&) = delete;
  RecordNameBatch(RecordNameBatch&&) = delete;
  RecordNameBatch& operator=(RecordNameBatch&&) = delete;
};
} // namespace rpgm
