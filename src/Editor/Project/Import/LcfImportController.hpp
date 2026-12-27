#ifndef ORE_LCF_IMPORT_CONTROLLER_HPP
#define ORE_LCF_IMPORT_CONTROLLER_HPP

#include "Editor/Project/Import/LcfImport.hpp"
#include "glacier/core/Translation.hpp"

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <utility>

namespace editor {
class LcfImportController final {
public:
  using Json = LcfImport::Json;

  struct Destination {
    bool mz{};
    int mapId{};
    int eventId{};
    Json map;
    Json mappings;
    std::function<const Json*()> commonEvents;
    // Return an error if the target changed since review.
    std::function<std::string(const LcfImport::Request&, const LcfImport::Change&)> commit;
  };

  void setDestination(Destination destination) {
    invalidate();
    m_destination = std::move(destination);
  }

  [[nodiscard]] const Destination& destination() const {
    return m_destination;
  }

  [[nodiscard]] const Json* commonEvents() const {
    return m_destination.commonEvents ? m_destination.commonEvents() : nullptr;
  }

  void invalidate() {
    m_review.reset();
  }

  [[nodiscard]] bool reviewed() const {
    return m_review.has_value();
  }

  [[nodiscard]] const LcfImport::Change& prepare(const LcfImport::Request& request, const Json& source) {
    const auto* target = request.mode == LcfImport::Mode::Common ? commonEvents() : &m_destination.map;
    LcfImport::Change change;
    if (target == nullptr) {
      change.error = glacier::tr("The destination is unavailable. Reopen the import window.");
    } else {
      change = LcfImport::prepare(request, source, *target, m_destination.mappings);
    }

    m_review = Review{.request = request, .change = std::move(change)};
    return m_review->change;
  }

  [[nodiscard]] std::string commit() {
    auto review = std::exchange(m_review, std::nullopt);
    if (!review || !review->change || !m_destination.commit) {
      return glacier::tr("Review the import before applying changes.");
    }

    const auto& request = review->request;
    if (request.mode == LcfImport::Mode::Common) {
      const auto* events = commonEvents();
      const auto index = static_cast<std::size_t>(request.targetId);
      if (events == nullptr || !events->is_array() || index >= events->size() || events->at(index) != review->change.before) {
        return glacier::tr("The destination common event changed. Review the import again.");
      }
    }

    return m_destination.commit(request, review->change);
  }

private:
  struct Review {
    LcfImport::Request request;
    LcfImport::Change change;
  };

  Destination m_destination;
  std::optional<Review> m_review;
};
} // namespace editor

#endif
