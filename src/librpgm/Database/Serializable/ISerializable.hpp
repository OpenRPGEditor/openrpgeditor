#pragma once

#include "Database/JsonTransaction.hpp"
#include <algorithm>
#include <fstream>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>

class ISerializable {
public:
  enum class Operation {
    Read,
    Write,
  };

  explicit ISerializable(const std::string_view filepath, const Operation operation)
  : m_filepath(filepath)
  , m_operation(operation) {}

  virtual ~ISerializable() = default;

  // Virtual methods for serialization and deserialization
  virtual void serialize(std::ofstream& outFile) const = 0; // Serialize the object to an output stream
  virtual void deserialize(std::ifstream& inFile) = 0;      // Deserialize the object from an input stream

  // Getter for the file path associated with this object
  [[nodiscard]] virtual std::string_view filepath() const {
    return m_filepath;
  }

  void setInput(std::shared_ptr<const rpgm::JsonTransaction> input) {
    m_input = std::move(input);
  }

  [[nodiscard]] const auto& input() const {
    return m_input;
  }

  [[nodiscard]] Operation operation() const {
    return m_operation;
  }

private:
  std::shared_ptr<const rpgm::JsonTransaction> m_input;
  std::string m_filepath;
  Operation m_operation;
};

template <typename T>
class ITypedSerializable : public ISerializable {
public:
  explicit ITypedSerializable(const std::string_view filepath)
  : ISerializable(filepath, Operation::Read) {}

  ITypedSerializable(const T& data, const std::string_view filepath)
  : ISerializable(filepath, Operation::Write)
  , m_data(data) {}

  const T& data() const {
    return m_data;
  }

protected:
  // RPG data files contain a single object or an ID-indexed array
  // with null entries for unoccupied IDs. Validate before clearing state.
  nlohmann::ordered_json readData(std::ifstream& stream, bool list) {
    auto data = input() ? input()->value() : nlohmann::ordered_json::parse(stream, nullptr, false);
    if (list ? data.is_array() && std::ranges::all_of(data,
                                                      [](const auto& entry) {
                                                        return entry.is_null() || entry.is_object();
                                                      })
             : data.is_object()) {
      return data;
    }

    stream.setstate(std::ios::failbit);
    return nullptr;
  }

  T m_data;
};