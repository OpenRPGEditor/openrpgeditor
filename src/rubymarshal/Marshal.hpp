#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace rubymarshal {
using Index = uint32_t;
enum class Kind { Nil, Boolean, Integer, Symbol, String, Float, Bignum, Array, Hash, Object, UserData, Struct };

// References are indices so shared and recursive objects retain their identity.
// Hashes and object fields alternate keys and values. Instance metadata on
// strings and other wrapped values is stored separately.
struct Value {
  Kind kind{};
  int64_t number{};
  std::string name;
  std::string bytes;
  std::vector<Index> entries;
  std::vector<Index> attributes;
};

struct Document {
  std::vector<Value> values;
  Index root{};
  std::string error;
  size_t offset{};
  explicit operator bool() const noexcept { return error.empty() && !values.empty(); }
};

// Reads a single Marshal 4.8 data stream. No class loading or code execution.
[[nodiscard]] Document read(std::span<const uint8_t> data);
} // namespace rubymarshal
