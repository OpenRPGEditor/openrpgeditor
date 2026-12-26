#ifndef RPGM_DATABASE_GENERATION_HPP
#define RPGM_DATABASE_GENERATION_HPP

#include <cstdint>

struct Database;

namespace rpgm {
// A project can be reconstructed at the same address, with the same IDs.
// Only the active database may invalidate its previously issued handles.
class DatabaseGeneration {
public:
  [[nodiscard]] bool current() const noexcept {
    return m_value == s_active;
  }

private:
  friend struct ::Database;

  static void advance() noexcept {
    ++s_active;
  }

  inline static std::uint64_t s_active{};
  std::uint64_t m_value{s_active};
};
} // namespace rpgm

#endif
