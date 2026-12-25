#pragma once

#include "Database/Audio.hpp"
#include "Database/Globals.hpp"
#include "Database/IModifiable.hpp"

#include <array>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

class Animation final : public IModifiable {
  friend class AnimationsSerializer;
  friend void to_json(nlohmann::ordered_json& to, const Animation& animation);
  friend void from_json(const nlohmann::ordered_json& from, Animation& animation);

public:
  class Color final : public IModifiable {
    friend void to_json(nlohmann::ordered_json& to, const Color& color);
    friend void from_json(const nlohmann::ordered_json& from, Color& color);

  public:
    // std::optional checks construction before the enclosing class is complete on Clang.
    Color();

    /**
     *
     * @return
     */
    int r() const;

    /**
     *
     * @param r
     */
    void setR(int r);

    /**
     *
     * @return
     */
    int g() const;

    /**
     *
     * @param g
     */
    void setG(int g);

    /**
     *
     * @return
     */
    int b() const;

    /**
     *
     * @param b
     */
    void setB(int b);

    /**
     *
     * @return
     */
    int intensity() const;

    /**
     *
     * @param intensity
     */
    void setIntensity(int intensity);

    // SIGNALS
    rpgmutils::signal<void(Color*, int)>& rModified();
    rpgmutils::signal<void(Color*, int)>& gModified();
    rpgmutils::signal<void(Color*, int)>& bModified();
    rpgmutils::signal<void(Color*, int)>& intensityModified();

  protected:
    void acceptValues() override;
    void restoreValues() override;

  private:
    int m_r{0};
    int m_g{0};
    int m_b{0};
    int m_intensity{0};

    std::optional<int> m_oldr;
    std::optional<int> m_oldg;
    std::optional<int> m_oldb;
    std::optional<int> m_oldintensity;

    std::optional<rpgmutils::signal<void(Color*, int)>> m_rModified;
    std::optional<rpgmutils::signal<void(Color*, int)>> m_gModified;
    std::optional<rpgmutils::signal<void(Color*, int)>> m_bModified;
    std::optional<rpgmutils::signal<void(Color*, int)>> m_intensityModified;
  };

  class FramePart final : public IModifiable {
    friend void to_json(nlohmann::ordered_json& to, const FramePart& frame);
    friend void from_json(const nlohmann::ordered_json& from, FramePart& frame);

  public:
    /**
     *
     * @return
     */
    int pattern() const;

    /**
     *
     * @param pattern
     */
    void setPattern(int pattern);

    /**
     *
     * @return
     */
    double x() const;

    /**
     *
     * @param x
     */
    void setX(double x);

    /**
     *
     * @return
     */
    double y() const;

    /**
     *
     * @param y
     */
    void setY(double y);

    /**
     *
     * @return
     */
    int scale() const;

    /**
     *
     * @param scale
     */
    void setScale(int scale);

    /**
     *
     * @return
     */
    int rotation() const;

    /**
     *
     * @param rotation
     */
    void setRotation(int rotation);

    /**
     *
     * @return
     */
    Mirror mirror() const;

    /**
     *
     * @param mirror
     */
    void setMirror(Mirror mirror);

    /**
     *
     * @return
     */
    int opacity() const;

    /**
     *
     * @param opacity
     */
    void setOpacity(int opacity);

    /**
     *
     * @return
     */
    Blend blend() const;

    /**
     *
     * @param blend
     */
    void setBlend(Blend blend);

    /**
     *
     * @return
     */
    bool showTimeLine() const;
    void setShowTimeLine(bool show);
    std::string getToolTip();

    /* SIGNALS */
    rpgmutils::signal<void(FramePart*, int)>& patternModified();
    rpgmutils::signal<void(FramePart*, double)>& xModified();
    rpgmutils::signal<void(FramePart*, double)>& yModified();
    rpgmutils::signal<void(FramePart*, int)>& scaleModified();
    rpgmutils::signal<void(FramePart*, int)>& rotationModified();
    rpgmutils::signal<void(FramePart*, Mirror)>& mirrorModified();
    rpgmutils::signal<void(FramePart*, int)>& opacityModified();
    rpgmutils::signal<void(FramePart*, Blend)>& blendModified();

  protected:
    void acceptValues() override;
    void restoreValues() override;

  private:
    int m_pattern{};
    double m_x{};
    double m_y{};
    int m_scale{};
    int m_rotation{};
    Mirror m_mirror{};
    int m_opacity{};
    Blend m_blend{};
    bool m_show{false};

    std::optional<int> m_oldpattern;
    std::optional<double> m_oldx;
    std::optional<double> m_oldy;
    std::optional<int> m_oldscale;
    std::optional<int> m_oldrotation;
    std::optional<Mirror> m_oldmirror;
    std::optional<int> m_oldopacity;
    std::optional<Blend> m_oldblend;

    std::optional<rpgmutils::signal<void(FramePart*, int)>> m_patternModified;
    std::optional<rpgmutils::signal<void(FramePart*, double)>> m_xModified;
    std::optional<rpgmutils::signal<void(FramePart*, double)>> m_yModified;
    std::optional<rpgmutils::signal<void(FramePart*, int)>> m_scaleModified;
    std::optional<rpgmutils::signal<void(FramePart*, int)>> m_rotationModified;
    std::optional<rpgmutils::signal<void(FramePart*, Mirror)>> m_mirrorModified;
    std::optional<rpgmutils::signal<void(FramePart*, int)>> m_opacityModified;
    std::optional<rpgmutils::signal<void(FramePart*, Blend)>> m_blendModified;
  };

  class Timing final : public IModifiable {
    friend void to_json(nlohmann::ordered_json& to, const Timing& timing);
    friend void from_json(const nlohmann::ordered_json& from, Timing& timing);

  public:
    Color& flashColor();
    const Color& flashColor() const;
    void setFlashColor(const Color& color);

    int flashDuration() const;
    void setFlashDuration(int duration);

    FlashScope flashScope() const;
    void setFlashScope(FlashScope scope);

    int frame() const;
    void setFrame(int frame);

    Audio* se();
    const Audio* se() const;
    void setSe(const Audio& se);

    bool showTimeLine() const;
    void setTimeLine(bool show);
    std::string getToolTip(bool alt) const;

    // SIGNALS
    rpgmutils::signal<void(Timing*, const Color&)>& flashColorModified();
    rpgmutils::signal<void(Timing*, int)>& flashDurationModified();
    rpgmutils::signal<void(Timing*, FlashScope)>& flashScopeModified();
    rpgmutils::signal<void(Timing*, int)>& frameModified();
    rpgmutils::signal<void(Timing*, const Audio&)>& seModified();

  protected:
    void forEachChild(const std::function<void(IModifiable&)>& visit) override;
    void acceptValues() override;
    void restoreValues() override;

  private:
    nlohmann::ordered_json m_source;
    Color m_flashColor;
    int m_flashDuration{};
    FlashScope m_flashScope{};
    int m_frame{};
    std::optional<Audio> m_se{};
    bool m_show{false};

    std::optional<Color> m_oldflashColor;
    std::optional<int> m_oldflashDuration;
    std::optional<FlashScope> m_oldflashScope;
    std::optional<int> m_oldframe;
    std::optional<std::optional<Audio>> m_oldse;

    std::optional<rpgmutils::signal<void(Timing*, const Color&)>> m_flashColorModified;
    std::optional<rpgmutils::signal<void(Timing*, int)>> m_flashDurationModified;
    std::optional<rpgmutils::signal<void(Timing*, FlashScope)>> m_flashScopeModified;
    std::optional<rpgmutils::signal<void(Timing*, int)>> m_frameModified;
    std::optional<rpgmutils::signal<void(Timing*, const Audio&)>> m_seModified;
  };

  // MZ effects have independent sound and flash tracks. Their order is
  // significant when more than one cue fires on the same frame.
  struct Effect {
    struct Rotation {
      double x{}, y{}, z{};
    };

    struct FlashTiming {
      int frame{};
      int duration{};
      std::array<int, 4> color{};
      nlohmann::ordered_json source;
    };

    struct SoundTiming {
      int frame{};
      std::optional<Audio> se;
      nlohmann::ordered_json source;
    };

    int displayType{};
    std::string effectName;
    int offsetX{}, offsetY{};
    Rotation rotation;
    int scale{100};
    int speed{100};
    std::vector<FlashTiming> flashTimings;
    std::vector<SoundTiming> soundTimings;
  };

  [[nodiscard]] const std::optional<Effect>& effect() const {
    return m_effect;
  }

  void setEffect(std::optional<Effect> effect);
  [[nodiscard]] bool read(const nlohmann::ordered_json& record);

  /**
   *
   * @return
   */
  int id() const;

  /**
   *
   * @param id
   */
  void setId(int id);

  /**
   *
   * @return
   */
  int animation1Hue() const;

  /**
   *
   * @param hue
   */
  void setAnimation1Hue(int hue);

  /**
   *
   * @return
   */
  std::string_view animation1Name() const;

  /**
   *
   * @param animation1Name
   */
  void setAnimation1Name(std::string_view animation1Name);

  /**
   *
   * @return
   */
  int animation2Hue() const;

  /**
   *
   * @param hue
   */
  void setAnimation2Hue(int hue);

  /**
   *
   * @return
   */
  std::string_view animation2Name() const;

  /**
   *
   * @param animation2Name
   */
  void setAnimation2Name(std::string_view animation2Name);

  /**
   *
   * @return
   */
  std::vector<std::vector<FramePart>>& frames();
  /**
   *
   * @return
   */
  const std::vector<std::vector<FramePart>>& frames() const;

  /**
   *
   * @param frames
   */
  void setFrames(const std::vector<std::vector<FramePart>>& frames);

  /**
   *
   * @param index
   * @return
   */
  const std::vector<FramePart>& frame(int index) const;

  /**
   *
   * @param index
   * @param frame
   */
  void setFrame(int index, const std::vector<FramePart>& frame);

  /**
   *
   * @return
   */
  const std::string& name() const;

  /**
   *
   * @param name
   */
  void setName(std::string_view name);

  /**
   *
   * @return
   */
  Position position() const;

  /**
   *
   * @param position
   */
  void setPosition(Position position);

  /**
   *
   * @return
   */
  const std::vector<Timing>& timings() const;

  /**
   *
   * @param timings
   */
  void setTimings(const std::vector<Timing>& timings);

  /**
   *
   * @param index
   * @return
   */
  Timing& timing(int index);
  /**
   *
   * @param index
   * @return
   */
  const Timing& timing(int index) const;

  /**
   *
   * @param index
   * @param timing
   */
  void setTiming(int index, const Timing& timing);

  /**
   *
   *
   */
  bool showTimeLine(int index);
  /**
   *
   * @param index
   * @param show
   */
  void setTimeLine(int index, bool show);

  void setTimeLine(const std::vector<bool>& shows);

  /**
   *
   * @return
   */
  bool isValid() const {
    return m_isValid;
  }

  /**
   *
   * @param valid
   */
  void setValid(const bool valid) {
    m_isValid = valid;
  }

  // SIGNALS
  rpgmutils::signal<void(Animation*, int)>& idModified();
  rpgmutils::signal<void(Animation*, int)>& animation1HueModified();
  rpgmutils::signal<void(Animation*, std::string_view)>& animation1NameModified();
  rpgmutils::signal<void(Animation*, int)>& animation2HueModified();
  rpgmutils::signal<void(Animation*, std::string_view)>& animation2NameModified();
  rpgmutils::signal<void(Animation*, const std::vector<std::vector<FramePart>>&)>& framesModified();
  rpgmutils::signal<void(Animation*, int, const std::vector<FramePart>&)>& frameModified();
  rpgmutils::signal<void(Animation*, std::string_view)>& nameModified();
  rpgmutils::signal<void(Animation*, Position)>& positionModified();
  rpgmutils::signal<void(Animation*, const std::vector<Timing>&)>& timingsModified();
  rpgmutils::signal<void(Animation*, int, const Timing&)>& timingModified();

protected:
  void forEachChild(const std::function<void(IModifiable&)>& visit) override;
  void acceptValues() override;
  void restoreValues() override;

private:
  // Keep the original key order and extensions without retaining frame arrays.
  nlohmann::ordered_json m_source;
  std::optional<Effect> m_effect;
  std::optional<std::optional<Effect>> m_oldeffect;
  int m_id = 0;
  int m_animation1Hue = 0;
  std::string m_animation1Name;
  int m_animation2Hue = 0;
  std::string m_animation2Name;
  std::vector<std::vector<FramePart>> m_frames;
  std::string m_name;
  Position m_position = Position::Head;
  std::vector<Timing> m_timings;
  std::vector<bool> m_shows;

  // !!!DO NOT CHANGE CASING!!!
  std::optional<int> m_oldid;
  std::optional<int> m_oldanimation1Hue;
  std::optional<std::string> m_oldanimation1Name;
  std::optional<int> m_oldanimation2Hue;
  std::optional<std::string> m_oldanimation2Name;
  std::optional<std::vector<std::vector<FramePart>>> m_oldframes;
  std::optional<std::string> m_oldname;
  std::optional<Position> m_oldposition;
  std::optional<std::vector<Timing>> m_oldtimings;

  /* Signals */
  std::optional<rpgmutils::signal<void(Animation*, int)>> m_idModified;
  std::optional<rpgmutils::signal<void(Animation*, int)>> m_animation1HueModified;
  std::optional<rpgmutils::signal<void(Animation*, std::string_view)>> m_animation1NameModified;
  std::optional<rpgmutils::signal<void(Animation*, int)>> m_animation2HueModified;
  std::optional<rpgmutils::signal<void(Animation*, std::string_view)>> m_animation2NameModified;
  std::optional<rpgmutils::signal<void(Animation*, const std::vector<std::vector<FramePart>>&)>> m_framesModified;
  std::optional<rpgmutils::signal<void(Animation*, int, const std::vector<FramePart>&)>> m_frameModified;
  std::optional<rpgmutils::signal<void(Animation*, std::string_view)>> m_nameModified;
  std::optional<rpgmutils::signal<void(Animation*, Position)>> m_positionModified;
  std::optional<rpgmutils::signal<void(Animation*, const std::vector<Timing>&)>> m_timingsModified;
  std::optional<rpgmutils::signal<void(Animation*, int, const Timing&)>> m_timingModified;

  /*!
   * @name m_isValid
   * @details
   * Indicates that this is an actual valid entry and not a dummy
   * When making a new entry make sure to set this to true or it won't be
   * serialized.
   */
  bool m_isValid{false};
};

void to_json(nlohmann::ordered_json& to, const Animation::Color& color);
void from_json(const nlohmann::ordered_json& from, Animation::Color& color);
void to_json(nlohmann::ordered_json& to, const Animation::FramePart& frame);
void from_json(const nlohmann::ordered_json& from, Animation::FramePart& frame);
void to_json(nlohmann::ordered_json& to, const Animation::Timing& timing);
void from_json(const nlohmann::ordered_json& from, Animation::Timing& timing);
void to_json(nlohmann::ordered_json& to, const Animation& animation);
void from_json(const nlohmann::ordered_json& from, Animation& animation);

inline Animation::Color::Color() = default;
