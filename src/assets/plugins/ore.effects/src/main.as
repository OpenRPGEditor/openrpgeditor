// Include ore.effects to use these types. The host owns the images, shader
// handles and runtime compiler, including the decision to allow shaders.
namespace pixi {
  shared enum Version {
    MV = 4,
    MZ = 5
  }

  shared class Point {
    float x;
    float y;

    Point(float horizontal = 0.0f, float vertical = 0.0f) {
      x = horizontal;
      y = vertical;
    }
  }

  shared class Filter {
    private string m_path;
    private Version m_version;
    private dictionary m_values;
    private uint m_handle = 0;

    Filter(const string &in path, Version profile = pixi::Version::MZ) {
      m_path = path;
      m_version = profile;
    }

    void setFloat(const string &in name, float value) {
      m_values.set(name, double(value));
      m_handle = 0;
    }

    void setInt(const string &in name, int value) {
      m_values.set(name, int64(value));
      m_handle = 0;
    }

    void setBool(const string &in name, bool value) {
      m_values.set(name, value);
      m_handle = 0;
    }

    void setVec2(const string &in name, float x, float y) {
      array<float> values = {x, y};
      m_values.set(name, values);
      m_handle = 0;
    }

    void setPoint(const string &in name, const Point &in value) {
      setVec2(name, value.x, value.y);
    }

    void setVec3(const string &in name, float x, float y, float z) {
      array<float> values = {x, y, z};
      m_values.set(name, values);
      m_handle = 0;
    }

    void setVec4(const string &in name, float x, float y, float z, float w) {
      array<float> values = {x, y, z, w};
      m_values.set(name, values);
      m_handle = 0;
    }

    // Prepare during buildUi or onLoad before switching effects in callbacks.
    bool prepare(const string &in id) {
      m_handle = ui::registerPixiFilter(id, m_path, uint(m_version), m_values);
      return m_handle != 0;
    }

    bool apply(const string &in id) {
      if (m_handle == 0 && !prepare(id)) {
        return false;
      }

      return ui::setImageEffect(id, m_handle);
    }
  }

  shared class Sprite {
    private string m_id;

    // Refer to an existing plugin image button, including in event callbacks.
    Sprite(const string &in id) {
      m_id = id;
    }

    // Create the button and set its initial PNG during panel construction.
    Sprite(const string &in id, const string &in label, const string &in path) {
      m_id = id;
      ui::imageButton(id, label, path);
    }

    bool setTexture(const string &in path) {
      return ui::setImage(m_id, path);
    }

    bool setFilter(Filter@ filter) {
      if (filter is null) {
        return clearFilter();
      }

      return filter.apply(m_id);
    }

    bool clearFilter() {
      return ui::setImageEffect(m_id, 0);
    }
  }
}
