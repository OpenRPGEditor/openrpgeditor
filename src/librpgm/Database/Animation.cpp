#include "Database/Animation.hpp"
#include <cmath>
#include <limits>
#include <utility>

int Animation::Color::r() const {
  return m_r;
}

void Animation::Color::setR(const int r) {
  MODIFIABLE_SET_OLD_VALUE(r);
  m_r = r;
  if (!signalsDisabled()) {
    emit_signal(rModified(), this, r);
  }

  setModified();
}

int Animation::Color::g() const {
  return m_g;
}

void Animation::Color::setG(const int g) {
  MODIFIABLE_SET_OLD_VALUE(g);
  m_g = g;
  if (!signalsDisabled()) {
    emit_signal(gModified(), this, g);
  }

  setModified();
}

int Animation::Color::b() const {
  return m_b;
}

void Animation::Color::setB(const int b) {
  MODIFIABLE_SET_OLD_VALUE(b);
  m_b = b;
  if (!signalsDisabled()) {
    emit_signal(bModified(), this, b);
  }

  setModified();
}

int Animation::Color::intensity() const {
  return m_intensity;
}

void Animation::Color::setIntensity(const int intensity) {
  MODIFIABLE_SET_OLD_VALUE(intensity);
  m_intensity = intensity;
  if (!signalsDisabled()) {
    emit_signal(intensityModified(), this, intensity);
  }

  setModified();
}

rpgmutils::signal<void(Animation::Color*, int)>& Animation::Color::rModified() {
  if (!m_rModified) {
    m_rModified.emplace();
  }

  return *m_rModified;
}

rpgmutils::signal<void(Animation::Color*, int)>& Animation::Color::gModified() {
  if (!m_gModified) {
    m_gModified.emplace();
  }

  return *m_gModified;
}

rpgmutils::signal<void(Animation::Color*, int)>& Animation::Color::bModified() {
  if (!m_bModified) {
    m_bModified.emplace();
  }

  return *m_bModified;
}

rpgmutils::signal<void(Animation::Color*, int)>& Animation::Color::intensityModified() {
  if (!m_intensityModified) {
    m_intensityModified.emplace();
  }

  return *m_intensityModified;
}

void Animation::Color::acceptValues() {
  MODIFIABLE_ACCEPT_VALUE(r);
  MODIFIABLE_ACCEPT_VALUE(g);
  MODIFIABLE_ACCEPT_VALUE(b);
  MODIFIABLE_ACCEPT_VALUE(intensity);
}

void Animation::Color::restoreValues() {
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(r);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(g);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(b);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(intensity);
}

int Animation::FramePart::pattern() const {
  return m_pattern;
}

void Animation::FramePart::setPattern(const int pattern) {
  MODIFIABLE_SET_OLD_VALUE(pattern);
  m_pattern = pattern;
  if (!signalsDisabled()) {
    emit_signal(patternModified(), this, pattern);
  }

  setModified();
}

double Animation::FramePart::x() const {
  return m_x;
}

void Animation::FramePart::setX(const double x) {
  MODIFIABLE_SET_OLD_VALUE(x);
  m_x = x;
  if (!signalsDisabled()) {
    emit_signal(xModified(), this, x);
  }

  setModified();
}

double Animation::FramePart::y() const {
  return m_y;
}

void Animation::FramePart::setY(const double y) {
  MODIFIABLE_SET_OLD_VALUE(y);
  m_y = y;
  if (!signalsDisabled()) {
    emit_signal(yModified(), this, y);
  }

  setModified();
}

int Animation::FramePart::scale() const {
  return m_scale;
}

void Animation::FramePart::setScale(const int scale) {
  MODIFIABLE_SET_OLD_VALUE(scale);
  m_scale = scale;
  if (!signalsDisabled()) {
    emit_signal(scaleModified(), this, scale);
  }

  setModified();
}

int Animation::FramePart::rotation() const {
  return m_rotation;
}

void Animation::FramePart::setRotation(const int rotation) {
  MODIFIABLE_SET_OLD_VALUE(rotation);
  m_rotation = rotation;
  if (!signalsDisabled()) {
    emit_signal(rotationModified(), this, rotation);
  }

  setModified();
}

Mirror Animation::FramePart::mirror() const {
  return m_mirror;
}

void Animation::FramePart::setMirror(const Mirror mirror) {
  MODIFIABLE_SET_OLD_VALUE(mirror);
  m_mirror = mirror;
  if (!signalsDisabled()) {
    emit_signal(mirrorModified(), this, mirror);
  }

  setModified();
}

int Animation::FramePart::opacity() const {
  return m_opacity;
}

void Animation::FramePart::setOpacity(const int opacity) {
  MODIFIABLE_SET_OLD_VALUE(opacity);
  m_opacity = opacity;
  if (!signalsDisabled()) {
    emit_signal(opacityModified(), this, opacity);
  }

  setModified();
}

Blend Animation::FramePart::blend() const {
  return m_blend;
}

void Animation::FramePart::setBlend(const Blend blend) {
  MODIFIABLE_SET_OLD_VALUE(blend);
  m_blend = blend;
  if (!signalsDisabled()) {
    emit_signal(blendModified(), this, blend);
  }

  setModified();
}

bool Animation::FramePart::showTimeLine() const {
  return m_show;
}

void Animation::FramePart::setShowTimeLine(const bool show) {
  m_show = show;
}

std::string Animation::FramePart::getToolTip() {
  return std::format("Pattern: {}\nX: {}\nY: {}\nScale: {}\nRotation: {}\nMirror: {}\nOpacity: {}\nBlend: {}", m_pattern, m_x, m_y, m_scale, m_rotation, DecodeEnumName(m_mirror), m_opacity,
                     DecodeEnumName(m_blend));
}

rpgmutils::signal<void(Animation::FramePart*, int)>& Animation::FramePart::patternModified() {
  if (!m_patternModified) {
    m_patternModified.emplace();
  }

  return *m_patternModified;
}

rpgmutils::signal<void(Animation::FramePart*, double)>& Animation::FramePart::xModified() {
  if (!m_xModified) {
    m_xModified.emplace();
  }

  return *m_xModified;
}

rpgmutils::signal<void(Animation::FramePart*, double)>& Animation::FramePart::yModified() {
  if (!m_yModified) {
    m_yModified.emplace();
  }

  return *m_yModified;
}

rpgmutils::signal<void(Animation::FramePart*, int)>& Animation::FramePart::scaleModified() {
  if (!m_scaleModified) {
    m_scaleModified.emplace();
  }

  return *m_scaleModified;
}

rpgmutils::signal<void(Animation::FramePart*, int)>& Animation::FramePart::rotationModified() {
  if (!m_rotationModified) {
    m_rotationModified.emplace();
  }

  return *m_rotationModified;
}

rpgmutils::signal<void(Animation::FramePart*, Mirror)>& Animation::FramePart::mirrorModified() {
  if (!m_mirrorModified) {
    m_mirrorModified.emplace();
  }

  return *m_mirrorModified;
}

rpgmutils::signal<void(Animation::FramePart*, int)>& Animation::FramePart::opacityModified() {
  if (!m_opacityModified) {
    m_opacityModified.emplace();
  }

  return *m_opacityModified;
}

rpgmutils::signal<void(Animation::FramePart*, Blend)>& Animation::FramePart::blendModified() {
  if (!m_blendModified) {
    m_blendModified.emplace();
  }

  return *m_blendModified;
}

void Animation::FramePart::acceptValues() {
  MODIFIABLE_ACCEPT_VALUE(pattern);
  MODIFIABLE_ACCEPT_VALUE(x);
  MODIFIABLE_ACCEPT_VALUE(y);
  MODIFIABLE_ACCEPT_VALUE(scale);
  MODIFIABLE_ACCEPT_VALUE(rotation);
  MODIFIABLE_ACCEPT_VALUE(mirror);
  MODIFIABLE_ACCEPT_VALUE(opacity);
  MODIFIABLE_ACCEPT_VALUE(blend);
}

void Animation::FramePart::restoreValues() {
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(pattern);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(x);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(y);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(scale);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(rotation);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(mirror);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(opacity);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(blend);
}

Animation::Color& Animation::Timing::flashColor() {
  return m_flashColor;
}

const Animation::Color& Animation::Timing::flashColor() const {
  return m_flashColor;
}

void Animation::Timing::setFlashColor(const Color& color) {
  MODIFIABLE_SET_OLD_VALUE(flashColor);
  m_flashColor = color;
  if (!signalsDisabled()) {
    emit_signal(flashColorModified(), this, color);
  }

  setModified();
}

int Animation::Timing::flashDuration() const {
  return m_flashDuration;
}

void Animation::Timing::setFlashDuration(int duration) {
  MODIFIABLE_SET_OLD_VALUE(flashDuration);
  m_flashDuration = duration;
  if (!signalsDisabled()) {
    emit_signal(flashDurationModified(), this, duration);
  }

  setModified();
}

FlashScope Animation::Timing::flashScope() const {
  return m_flashScope;
}

void Animation::Timing::setFlashScope(FlashScope scope) {
  MODIFIABLE_SET_OLD_VALUE(flashScope);
  m_flashScope = scope;
  if (!signalsDisabled()) {
    emit_signal(flashScopeModified(), this, scope);
  }

  setModified();
}

int Animation::Timing::frame() const {
  return m_frame;
}

void Animation::Timing::setFrame(int frame) {
  MODIFIABLE_SET_OLD_VALUE(frame);
  m_frame = frame;
  if (!signalsDisabled()) {
    emit_signal(frameModified(), this, frame);
  }

  setModified();
}

Audio* Animation::Timing::se() {
  if (m_se) {
    return &*m_se;
  }

  return nullptr;
}

const Audio* Animation::Timing::se() const {
  return const_cast<Timing*>(this)->se();
}

void Animation::Timing::setSe(const Audio& se) {
  if (!m_oldse && !signalsDisabled()) {
    m_oldse.emplace(m_se);
  }

  m_se = se;
  if (!signalsDisabled()) {
    emit_signal(seModified(), this, se);
  }

  setModified();
}

bool Animation::Timing::showTimeLine() const {
  return m_show;
}

void Animation::Timing::setTimeLine(bool show) {
  m_show = show;
}

std::string Animation::Timing::getToolTip(bool alt) const {
  if (!alt && !m_se) {
    return {};
  }

  if (alt) {
    return std::format("Scope: {}\nRed: {}\nGreen: {}\nBlue: {}\nIntensity: {}\nDuration: {}", DecodeEnumName(m_flashScope), m_flashColor.r(), m_flashColor.g(), m_flashColor.b(),
                       m_flashColor.intensity(), m_flashDuration);
  }

  return std::format("{}\nVolume: {}\nPan: {}\nPitch: {}", m_se->name(), m_se->volume(), m_se->pan(), m_se->pitch());
}

rpgmutils::signal<void(Animation::Timing*, const Animation::Color&)>& Animation::Timing::flashColorModified() {
  if (!m_flashColorModified) {
    m_flashColorModified.emplace();
  }

  return *m_flashColorModified;
}

rpgmutils::signal<void(Animation::Timing*, int)>& Animation::Timing::flashDurationModified() {
  if (!m_flashDurationModified) {
    m_flashDurationModified.emplace();
  }

  return *m_flashDurationModified;
}

rpgmutils::signal<void(Animation::Timing*, FlashScope)>& Animation::Timing::flashScopeModified() {
  if (!m_flashScopeModified) {
    m_flashScopeModified.emplace();
  }

  return *m_flashScopeModified;
}

rpgmutils::signal<void(Animation::Timing*, int)>& Animation::Timing::frameModified() {
  if (!m_frameModified) {
    m_frameModified.emplace();
  }

  return *m_frameModified;
}

rpgmutils::signal<void(Animation::Timing*, const Audio&)>& Animation::Timing::seModified() {
  if (!m_seModified) {
    m_seModified.emplace();
  }

  return *m_seModified;
}

void Animation::Timing::forEachChild(const std::function<void(IModifiable&)>& visit) {
  visitChildren(visit, m_flashColor, m_se);
}

void Animation::Timing::acceptValues() {
  MODIFIABLE_ACCEPT_VALUE(flashColor);
  MODIFIABLE_ACCEPT_VALUE(flashDuration);
  MODIFIABLE_ACCEPT_VALUE(flashScope);
  MODIFIABLE_ACCEPT_VALUE(frame);
  MODIFIABLE_ACCEPT_VALUE(se);
}

void Animation::Timing::restoreValues() {
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(flashColor);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(flashDuration);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(flashScope);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(frame);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(se);
}

int Animation::id() const {
  return m_id;
}

void Animation::setId(const int id) {
  MODIFIABLE_SET_OLD_VALUE(id);
  m_id = id;
  if (!signalsDisabled()) {
    emit_signal(idModified(), this, id);
  }

  setModified();
}

int Animation::animation1Hue() const {
  return m_animation1Hue;
}

void Animation::setAnimation1Hue(const int animation1Hue) {
  MODIFIABLE_SET_OLD_VALUE(animation1Hue);
  m_animation1Hue = animation1Hue;
  if (!signalsDisabled()) {
    emit_signal(animation1HueModified(), this, animation1Hue);
  }

  setModified();
}

std::string_view Animation::animation1Name() const {
  return m_animation1Name;
}

void Animation::setAnimation1Name(const std::string_view animation1Name) {
  MODIFIABLE_SET_OLD_VALUE(animation1Name);
  m_animation1Name = animation1Name;
  if (!signalsDisabled()) {
    emit_signal(animation1NameModified(), this, m_animation1Name);
  }

  setModified();
}

int Animation::animation2Hue() const {
  return m_animation2Hue;
}

void Animation::setAnimation2Hue(const int animation2Hue) {
  MODIFIABLE_SET_OLD_VALUE(animation2Hue);
  m_animation2Hue = animation2Hue;
  if (!signalsDisabled()) {
    emit_signal(animation2HueModified(), this, animation2Hue);
  }

  setModified();
}

std::string_view Animation::animation2Name() const {
  return m_animation2Name;
}

void Animation::setAnimation2Name(const std::string_view animation2Name) {
  MODIFIABLE_SET_OLD_VALUE(animation2Name);
  m_animation2Name = animation2Name;
  if (!signalsDisabled()) {
    emit_signal(animation2NameModified(), this, m_animation2Name);
  }

  setModified();
}

std::vector<std::vector<Animation::FramePart>>& Animation::frames() {
  return m_frames;
}

const std::vector<std::vector<Animation::FramePart>>& Animation::frames() const {
  return m_frames;
}

void Animation::setFrames(const std::vector<std::vector<FramePart>>& frames) {
  MODIFIABLE_SET_OLD_VALUE(frames);
  m_frames = frames;
  if (!signalsDisabled()) {
    emit_signal(framesModified(), this, m_frames);
  }

  setModified();
}

const std::vector<Animation::FramePart>& Animation::frame(const int index) const {
  assert(index >= 0 && index < m_frames.size());
  return m_frames[index];
}

void Animation::setFrame(const int index, const std::vector<FramePart>& frame) {
  assert(index >= 0 && index < m_frames.size());
  MODIFIABLE_SET_OLD_VALUE(frames);
  m_frames[index] = frame;
  if (!signalsDisabled()) {
    emit_signal(frameModified(), this, index, frame);
  }

  setModified();
}

bool Animation::showTimeLine(int index) {
  return m_shows.at(index);
}

void Animation::setTimeLine(const int index, bool show) {
  m_shows.at(index) = show;
}

void Animation::setTimeLine(const std::vector<bool>& shows) {
  m_shows = shows;
}

const std::string& Animation::name() const {
  return m_name;
}

void Animation::setName(const std::string_view name) {
  MODIFIABLE_SET_OLD_VALUE(name);
  m_name = name;
  if (!signalsDisabled()) {
    emit_signal(nameModified(), this, m_name);
  }

  setModified();
}

Position Animation::position() const {
  return m_position;
}

void Animation::setPosition(const Position position) {
  MODIFIABLE_SET_OLD_VALUE(position);
  m_position = position;
  if (!signalsDisabled()) {
    emit_signal(positionModified(), this, m_position);
  }

  setModified();
}

const std::vector<Animation::Timing>& Animation::timings() const {
  return m_timings;
}

void Animation::setTimings(const std::vector<Timing>& timings) {
  MODIFIABLE_SET_OLD_VALUE(timings);
  m_timings = timings;
  if (!signalsDisabled()) {
    emit_signal(timingsModified(), this, m_timings);
  }

  setModified();
}

Animation::Timing& Animation::timing(const int index) {
  assert(index >= 0 && index < m_timings.size());
  return m_timings[index];
}

const Animation::Timing& Animation::timing(const int index) const {
  assert(index >= 0 && index < m_timings.size());
  return m_timings[index];
}

void Animation::setTiming(const int index, const Timing& timing) {
  assert(index >= 0 && index < m_timings.size());
  MODIFIABLE_SET_OLD_VALUE(timings);
  m_timings[index] = timing;
  if (!signalsDisabled()) {
    emit_signal(timingModified(), this, index, timing);
  }

  setModified();
}

// SIGNALS
rpgmutils::signal<void(Animation*, int)>& Animation::idModified() {
  if (!m_idModified) {
    m_idModified.emplace();
  }

  return *m_idModified;
}

rpgmutils::signal<void(Animation*, int)>& Animation::animation1HueModified() {
  if (!m_animation1HueModified) {
    m_animation1HueModified.emplace();
  }

  return *m_animation1HueModified;
}

rpgmutils::signal<void(Animation*, std::string_view)>& Animation::animation1NameModified() {
  if (!m_animation1NameModified) {
    m_animation1NameModified.emplace();
  }

  return *m_animation1NameModified;
}

rpgmutils::signal<void(Animation*, int)>& Animation::animation2HueModified() {
  if (!m_animation2HueModified) {
    m_animation2HueModified.emplace();
  }

  return *m_animation2HueModified;
}

rpgmutils::signal<void(Animation*, std::string_view)>& Animation::animation2NameModified() {
  if (!m_animation2NameModified) {
    m_animation2NameModified.emplace();
  }

  return *m_animation2NameModified;
}

rpgmutils::signal<void(Animation*, const std::vector<std::vector<Animation::FramePart>>&)>& Animation::framesModified() {
  if (!m_framesModified) {
    m_framesModified.emplace();
  }

  return *m_framesModified;
}

rpgmutils::signal<void(Animation*, int, const std::vector<Animation::FramePart>&)>& Animation::frameModified() {
  if (!m_frameModified) {
    m_frameModified.emplace();
  }

  return *m_frameModified;
}

rpgmutils::signal<void(Animation*, std::string_view)>& Animation::nameModified() {
  if (!m_nameModified) {
    m_nameModified.emplace();
  }

  return *m_nameModified;
}

rpgmutils::signal<void(Animation*, Position)>& Animation::positionModified() {
  if (!m_positionModified) {
    m_positionModified.emplace();
  }

  return *m_positionModified;
}

rpgmutils::signal<void(Animation*, const std::vector<Animation::Timing>&)>& Animation::timingsModified() {
  if (!m_timingsModified) {
    m_timingsModified.emplace();
  }

  return *m_timingsModified;
}

rpgmutils::signal<void(Animation*, int, const Animation::Timing&)>& Animation::timingModified() {
  if (!m_timingModified) {
    m_timingModified.emplace();
  }

  return *m_timingModified;
}

void Animation::forEachChild(const std::function<void(IModifiable&)>& visit) {
  visitChildren(visit, m_frames, m_timings);
}

void Animation::setEffect(std::optional<Effect> effect) {
  if (!m_oldeffect && !signalsDisabled()) {
    m_oldeffect.emplace(m_effect);
  }

  m_effect = std::move(effect);
  setModified();
}

void Animation::acceptValues() {
  MODIFIABLE_ACCEPT_VALUE(effect);
  MODIFIABLE_ACCEPT_VALUE(id);
  MODIFIABLE_ACCEPT_VALUE(animation1Hue);
  MODIFIABLE_ACCEPT_VALUE(animation1Name);
  MODIFIABLE_ACCEPT_VALUE(animation2Hue);
  MODIFIABLE_ACCEPT_VALUE(animation2Name);
  MODIFIABLE_ACCEPT_VALUE(frames);
  MODIFIABLE_ACCEPT_VALUE(name);
  MODIFIABLE_ACCEPT_VALUE(position);
  MODIFIABLE_ACCEPT_VALUE(timings);
}

void Animation::restoreValues() {
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(effect);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(id);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(animation1Hue);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(animation1Name);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(animation2Hue);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(animation2Name);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(frames);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(name);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(position);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(timings);
}

namespace animation_io {
using Json = nlohmann::ordered_json;

bool integer(const Json& value) {
  if (value.is_number_unsigned()) {
    return value.get<std::uint64_t>() <= std::numeric_limits<int>::max();
  }

  return value.is_number_integer() && std::in_range<int>(value.get<std::int64_t>());
}

bool number(const Json& value) {
  return value.is_number() && std::isfinite(value.get<double>()) && value >= std::numeric_limits<int>::min() && value <= std::numeric_limits<int>::max();
}

bool integers(const Json& record, std::initializer_list<const char*> keys) {
  for (const auto* key : keys) {
    if (auto it = record.find(key); it != record.end() && !integer(*it)) {
      return false;
    }
  }

  return true;
}

bool color(const Json& value) {
  return value.is_array() && value.size() == 4 && std::ranges::all_of(value, integer);
}

bool cell(const Json& part) {
  if (!part.is_array() || part.size() != 8) {
    return false;
  }

  for (size_t i = 0; i < 8; ++i) {
    if (!(i == 1 || i == 2 ? number(part[i]) : integer(part[i]))) {
      return false;
    }
  }

  return true;
}

bool sound(const Json& value) {
  return value.is_null() || (value.is_object() && (!value.contains("name") || value["name"].is_string()) && integers(value, {"pan", "pitch", "volume"}));
}

bool timing(const Json& value) {
  return value.is_object() && integers(value, {"frame", "flashDuration", "flashScope"}) && (!value.contains("flashColor") || color(value["flashColor"])) &&
         (!value.contains("se") || sound(value["se"]));
}

bool valid(const Json& record) {
  if (!record.is_object() || !integers(record, {"id"}) || (record.contains("name") && !record["name"].is_string())) {
    return false;
  }

  // The engine selects legacy cells by the presence of frames, even in MZ.
  if (record.contains("frames")) {
    if (!record["frames"].is_array() || !integers(record, {"animation1Hue", "animation2Hue", "position"})) {
      return false;
    }

    for (const char* name : {"animation1Name", "animation2Name"}) {
      if (record.contains(name) && !record[name].is_string()) {
        return false;
      }
    }

    for (const auto& frame : record["frames"]) {
      if (!frame.is_array() || !std::ranges::all_of(frame, cell)) {
        return false;
      }
    }

    return !record.contains("timings") || (record["timings"].is_array() && std::ranges::all_of(record["timings"], timing));
  }

  if (!integers(record, {"displayType", "offsetX", "offsetY", "scale", "speed"}) || (record.contains("effectName") && !record["effectName"].is_string())) {
    return false;
  }

  if (const auto rotation = record.find("rotation"); rotation != record.end()) {
    if (!rotation->is_object()) {
      return false;
    }

    for (const char* axis : {"x", "y", "z"}) {
      if (rotation->contains(axis) && !number((*rotation)[axis])) {
        return false;
      }
    }
  }

  for (const char* key : {"flashTimings", "soundTimings"}) {
    const auto entries = record.find(key);
    if (entries == record.end()) {
      continue;
    }

    if (!entries->is_array()) {
      return false;
    }

    for (const auto& entry : *entries) {
      if (!entry.is_object() || !integers(entry, {"frame", "duration"})) {
        return false;
      }

      if (entry.contains("color") && !color(entry["color"])) {
        return false;
      }

      if (entry.contains("se") && !sound(entry["se"])) {
        return false;
      }
    }
  }

  return true;
}

// Absent optional properties stay absent. Existing keys are assigned in
// place so game-specific extensions and ordering survive edits.
template <class T>
void put(Json& out, const char* key, const T& value, bool required) {
  if (required || out.contains(key)) {
    out[key] = value;
  }
}

Json coordinate(double value) {
  if (value >= std::numeric_limits<int>::min() && value <= std::numeric_limits<int>::max() && std::trunc(value) == value) {
    return static_cast<int>(value);
  }

  return value;
}

void putSound(Json& out, const std::optional<Audio>& se, bool fresh) {
  if (!se) {
    put(out, "se", nullptr, fresh);
    return;
  }

  auto& audio = out["se"];
  const bool all = audio.is_null();
  put(audio, "name", se->name(), all || !se->name().empty());
  put(audio, "pan", se->pan(), all || se->pan() != 0);
  put(audio, "pitch", se->pitch(), all || se->pitch() != 100);
  put(audio, "volume", se->volume(), all || se->volume() != 100);
}

void readEffect(const Json& from, Animation::Effect& effect) {
  effect.displayType = from.value("displayType", 0);
  effect.effectName = from.value("effectName", std::string{});
  effect.offsetX = from.value("offsetX", 0);
  effect.offsetY = from.value("offsetY", 0);
  effect.scale = from.value("scale", 100);
  effect.speed = from.value("speed", 100);
  if (const auto rotation = from.find("rotation"); rotation != from.end()) {
    effect.rotation = {rotation->value("x", 0.), rotation->value("y", 0.), rotation->value("z", 0.)};
  }

  if (const auto cues = from.find("flashTimings"); cues != from.end()) {
    for (const auto& cue : *cues) {
      effect.flashTimings.push_back({cue.value("frame", 0), cue.value("duration", 0), cue.value("color", std::array<int, 4>{}), cue});
    }
  }

  if (const auto cues = from.find("soundTimings"); cues != from.end()) {
    for (const auto& cue : *cues) {
      effect.soundTimings.push_back({cue.value("frame", 0), cue.value("se", std::optional<Audio>{}), cue});
    }
  }
}

void writeEffect(Json& out, const Animation::Effect& effect, bool fresh) {
  put(out, "displayType", effect.displayType, fresh || effect.displayType != 0);
  put(out, "effectName", effect.effectName, fresh || !effect.effectName.empty());
  put(out, "offsetX", effect.offsetX, fresh || effect.offsetX != 0);
  put(out, "offsetY", effect.offsetY, fresh || effect.offsetY != 0);
  const auto& r = effect.rotation;
  if (fresh || out.contains("rotation") || r.x != 0 || r.y != 0 || r.z != 0) {
    auto& rotation = out["rotation"];
    put(rotation, "x", coordinate(r.x), fresh || r.x != 0);
    put(rotation, "y", coordinate(r.y), fresh || r.y != 0);
    put(rotation, "z", coordinate(r.z), fresh || r.z != 0);
  }

  put(out, "scale", effect.scale, fresh || effect.scale != 100);
  put(out, "speed", effect.speed, fresh || effect.speed != 100);
  if (fresh || out.contains("flashTimings") || !effect.flashTimings.empty()) {
    auto& list = out["flashTimings"] = Json::array();
    for (const auto& cue : effect.flashTimings) {
      auto row = cue.source;
      put(row, "frame", cue.frame, cue.source.is_null() || cue.frame != 0);
      put(row, "duration", cue.duration, cue.source.is_null() || cue.duration != 0);
      put(row, "color", cue.color, cue.source.is_null() || cue.color != std::array<int, 4>{});
      list.push_back(std::move(row));
    }
  }

  if (fresh || out.contains("soundTimings") || !effect.soundTimings.empty()) {
    auto& list = out["soundTimings"] = Json::array();
    for (const auto& cue : effect.soundTimings) {
      auto row = cue.source;
      put(row, "frame", cue.frame, cue.source.is_null() || cue.frame != 0);
      putSound(row, cue.se, cue.source.is_null());
      list.push_back(std::move(row));
    }
  }
}
} // namespace animation_io

void to_json(nlohmann::ordered_json& to, const Animation::Color& color) {
  to = nlohmann::ordered_json::array({color.m_r, color.m_g, color.m_b, color.m_intensity});
}

void from_json(const nlohmann::ordered_json& from, Animation::Color& color) {
  if (!animation_io::color(from)) {
    return;
  }

  from[0].get_to(color.m_r);
  from[1].get_to(color.m_g);
  from[2].get_to(color.m_b);
  from[3].get_to(color.m_intensity);
}

void to_json(nlohmann::ordered_json& to, const Animation::FramePart& frame) {
  to = nlohmann::ordered_json::array(
      {frame.m_pattern, animation_io::coordinate(frame.m_x), animation_io::coordinate(frame.m_y), frame.m_scale, frame.m_rotation, frame.m_mirror, frame.m_opacity, frame.m_blend});
}

void from_json(const nlohmann::ordered_json& from, Animation::FramePart& frame) {
  if (!animation_io::cell(from)) {
    return;
  }

  from[0].get_to(frame.m_pattern);
  from[1].get_to(frame.m_x);
  from[2].get_to(frame.m_y);
  from[3].get_to(frame.m_scale);
  from[4].get_to(frame.m_rotation);
  from[5].get_to(frame.m_mirror);
  from[6].get_to(frame.m_opacity);
  from[7].get_to(frame.m_blend);
}

void to_json(nlohmann::ordered_json& to, const Animation::Timing& timing) {
  using animation_io::put;
  to = timing.m_source;
  const bool fresh = to.is_null();
  put(to, "flashColor", timing.m_flashColor, fresh || timing.m_flashColor.r() || timing.m_flashColor.g() || timing.m_flashColor.b() || timing.m_flashColor.intensity());
  put(to, "flashDuration", timing.m_flashDuration, fresh || timing.m_flashDuration != 0);
  put(to, "flashScope", timing.m_flashScope, fresh || timing.m_flashScope != FlashScope::None);
  put(to, "frame", timing.m_frame, fresh || timing.m_frame != 0);
  animation_io::putSound(to, timing.m_se, fresh);
}

void from_json(const nlohmann::ordered_json& from, Animation::Timing& timing) {
  if (!animation_io::timing(from)) {
    return;
  }

  timing.m_source = from;
  timing.m_flashColor = from.value("flashColor", Animation::Color{});
  timing.m_flashDuration = from.value("flashDuration", 0);
  timing.m_flashScope = from.value("flashScope", FlashScope::None);
  timing.m_frame = from.value("frame", 0);
  timing.m_se = from.value("se", std::optional<Audio>{});
}

void to_json(nlohmann::ordered_json& to, const Animation& animation) {
  using animation_io::put;
  to = animation.m_source;
  const bool wasEffect = !to.contains("frames");
  const bool fresh = to.is_null() || animation.m_effect.has_value() != wasEffect;
  if (fresh && !to.is_null()) {
    for (const auto* key : {"frames", "animation1Hue", "animation1Name", "animation2Hue", "animation2Name", "position", "timings", "effectName", "displayType", "rotation", "scale", "speed", "offsetX",
                            "offsetY", "soundTimings", "flashTimings"}) {
      to.erase(key);
    }
  }

  put(to, "id", animation.m_id, fresh || animation.m_id != 0);
  put(to, "name", animation.m_name, fresh || !animation.m_name.empty());
  if (animation.m_effect) {
    animation_io::writeEffect(to, *animation.m_effect, fresh);
    return;
  }

  put(to, "animation1Hue", animation.m_animation1Hue, fresh || animation.m_animation1Hue != 0);
  put(to, "animation1Name", animation.m_animation1Name, fresh || !animation.m_animation1Name.empty());
  put(to, "animation2Hue", animation.m_animation2Hue, fresh || animation.m_animation2Hue != 0);
  put(to, "animation2Name", animation.m_animation2Name, fresh || !animation.m_animation2Name.empty());
  to["frames"] = animation.m_frames;
  put(to, "position", animation.m_position, fresh || animation.m_position != Position::Head);
  put(to, "timings", animation.m_timings, fresh || !animation.m_timings.empty());
}

bool Animation::read(const nlohmann::ordered_json& record) {
  if (!animation_io::valid(record)) {
    return false;
  }

  Animation next;
  next.m_isValid = true;
  next.m_id = record.value("id", 0);
  next.m_name = record.value("name", std::string{});
  const bool cells = record.contains("frames");
  next.m_source = nlohmann::ordered_json::object();
  for (const auto& [key, value] : record.items()) {
    const bool track = cells ? (key == "frames" || key == "timings") : (key == "soundTimings" || key == "flashTimings");
    if (track) {
      next.m_source[key] = nullptr;
    } else {
      next.m_source[key] = value;
    }
  }

  if (cells) {
    next.m_animation1Hue = record.value("animation1Hue", 0);
    next.m_animation1Name = record.value("animation1Name", std::string{});
    next.m_animation2Hue = record.value("animation2Hue", 0);
    next.m_animation2Name = record.value("animation2Name", std::string{});
    record["frames"].get_to(next.m_frames);
    next.m_position = record.value("position", Position::Head);
    next.m_timings = record.value("timings", std::vector<Timing>{});
    next.m_shows.resize(next.m_frames.size());
  } else {
    animation_io::readEffect(record, next.m_effect.emplace());
  }

  *this = std::move(next);
  return true;
}

void from_json(const nlohmann::ordered_json& from, Animation& animation) {
  (void)animation.read(from);
}
