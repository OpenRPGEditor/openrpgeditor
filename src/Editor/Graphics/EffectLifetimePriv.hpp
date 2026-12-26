#ifndef ORE_EFFECT_LIFETIME_PRIV_HPP
#define ORE_EFFECT_LIFETIME_PRIV_HPP

#include "Editor/Graphics/EffectAnimation.hpp"
#include "Editor/Graphics/EffectLifetime.hpp"

#include <chrono>
#include <cstdint>
#include <Effekseer/Effekseer.Base.Pre.h>
#include <Effekseer/Effekseer.Effect.h>
#include <Effekseer/Effekseer.Manager.h>
#include <limits>
#include <optional>

namespace editor::effect {
// Use the engine's own authored terms and simulation. See the accompanying
// Effekseer.LICENSE, copyright 2011 Effekseer Project (MIT).
[[nodiscard]] inline EffectLifetime authoredLifetime(Effekseer::EffectTerm term) {
  using Kind = EffectLifetime::Kind;
  if (term.TermMin < 0 || term.TermMax < term.TermMin) {
    return {};
  }

  auto kind = term.TermMin == term.TermMax ? Kind::Fixed : Kind::Range;
  if (term.TermMax == std::numeric_limits<std::int32_t>::max()) {
    kind = Kind::Unbounded;
  }

  return {.kind = kind, .minTicks = term.TermMin, .maxTicks = term.TermMax};
}

// The native editor viewer uses the camera's world position for distance
// thresholds and rotations. The MZ game binding leaves the layer at zero.
inline void setViewer(Effekseer::Manager& manager, bool editorView) {
  constexpr float cameraDistance = 10.F;
  auto layer = manager.GetLayerParameter(0);
  layer.ViewerPosition = {0, 0, editorView ? cameraDistance : 0.F};
  manager.SetLayerParameter(0, layer);
}

[[nodiscard]] inline Effekseer::Handle startPlayback(Effekseer::Manager& manager, const Effekseer::EffectRef& effect, const EffectAnimation& animation, std::optional<int> seed,
                                                     bool editorView = true) {
  setViewer(manager, editorView);
  const auto handle = manager.Play(effect, 0, 0, 0);
  if (handle < 0) {
    return handle;
  }

  if (seed) {
    manager.SetRandomSeed(handle, *seed);
  }

  manager.SetRotation(handle, animation.x, animation.y, animation.z);
  manager.SetScale(handle, animation.scale, animation.scale, animation.scale);
  manager.SetSpeed(handle, animation.speed);

  // MZ starts the handle after this tick's simulation. A zero-delta
  // update here would still advance Effekseer's emission state.
  return handle;
}

// Each preview owns its manager. StopEffect schedules removal, then
// Effekseer's GCDrawSet queues, transfers and finally releases the old
// instances. Finish those passes before a new handle can reuse the pool.
inline void retirePlayback(Effekseer::Manager& manager, Effekseer::Handle handle) {
  manager.StopEffect(handle);

  constexpr int retirementUpdates = 3;
  for (int step = 0; step < retirementUpdates; ++step) {
    manager.Update();
  }
}

// A selected editor effect can measure ahead without moving the visible
// particles. Reuse the loaded effect including its resolved resources. Keep
// the second manager on the owning render thread and release it promptly.
class LifetimeProbe final {
public:
  void load(const Effekseer::EffectRef& effect) {
    m_authored = authoredLifetime(effect->CalculateTerm());
    restart(false);
  }

  void restart(bool sameSeed) {
    m_ended = false;
    if (!sameSeed) {
      m_manager.Reset();
      m_lifetime = m_authored;
      m_done = false;
      m_frame = 0;
    }
  }

  [[nodiscard]] EffectLifetime lifetime() const noexcept {
    return m_lifetime;
  }

  // The cursor is the last simulated tick, before a forward seek writes
  // its requested destination. Actual playback takes precedence.
  void advance(const Effekseer::EffectRef& effect, const EffectAnimation& animation, std::optional<int> seed, int capacity, int cursor, bool active, bool editorView = true) {
    if (!active) {
      if (!m_ended) {
        finish(cursor);
        m_ended = true;
      }

      return;
    }

    if (!seed || m_done || m_authored.kind == EffectLifetime::Kind::Unbounded || m_authored.kind == EffectLifetime::Kind::Unknown) {
      return;
    }

    if (!m_manager) {
      m_manager = Effekseer::Manager::Create(capacity);
      if (!m_manager) {
        m_done = true;
        return;
      }

      m_manager->SetSetting(effect->GetSetting());
      m_handle = startPlayback(*m_manager.Get(), effect, animation, seed, editorView);
      if (m_handle < 0) {
        release();
      }

      return;
    }

    // Each pass does bounded work. A still-running effect at the end of
    // the editable range has no measured end, even for a finite term.
    constexpr int lastTick = 999;
    constexpr int steps = 16;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::microseconds(500);
    for (int step = 0; step < steps; ++step) {
      if (!m_manager->Exists(m_handle)) {
        finish(m_frame);
        return;
      }

      if (m_frame >= lastTick) {
        release();
        return;
      }

      if (std::chrono::steady_clock::now() >= deadline) {
        return;
      }

      m_manager->Update();
      ++m_frame;
    }
  }

private:
  void finish(int frame) {
    m_lifetime.kind = EffectLifetime::Kind::Measured;
    m_lifetime.frames = frame;
    release();
  }

  void release() {
    m_manager.Reset();
    m_done = true;
  }

  EffectLifetime m_authored;
  EffectLifetime m_lifetime;
  Effekseer::ManagerRef m_manager;
  Effekseer::Handle m_handle{-1};
  int m_frame{};
  bool m_done{};
  bool m_ended{};
};
} // namespace editor::effect

#endif
