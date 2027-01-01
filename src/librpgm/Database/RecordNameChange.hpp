#pragma once

#include "Utils/SignalSlot.hpp"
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
