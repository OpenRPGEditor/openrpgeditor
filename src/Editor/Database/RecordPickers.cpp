#include "Editor/Database/RecordPickers.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/GameConstantExports.hpp"
#include "Editor/Database/RecordEditor.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include <algorithm>
#include <utility>

namespace editor {

RecordPickers::RecordPickers(DatabasePages& pages, RecordEditor& editor)
: m_pages(pages)
, m_editor(editor) {
  m_objects.setOpen(false);
  m_images.setOpen(false);
  m_editor.pickersInvalidated.connect([this] {
    close();
  });

  const auto cancel = [this] {
    m_editor.cancelPicker();
  };
  m_images.rejected.connect(cancel);
  m_objects.rejected.connect(cancel);
  m_icons.rejected.connect(cancel);

  m_editor.objectRequested.connect([this](std::string kind, int id) {
    openObject(kind, id);
  });

  m_objects.accepted.connect([this] {
    m_editor.setObject(m_objects.selectedId());
  });

  m_editor.imageRequested.connect([this](std::string folder, std::string name) {
    m_images.open(folder, name, [side = folder == "sv_enemies"](std::string_view key) {
      auto* resources = ResourceManager::instance();
      return side ? resources->loadSVEnemyImage(key) : resources->loadEnemyImage(key);
    });
  });

  m_images.accepted.connect([this] {
    m_editor.setImage(m_images.selectedImage());
  });

  m_editor.iconRequested.connect([this](int current) {
    updateDirection();
    m_icons.open(m_editor.iconSheet(), current);
  });

  m_icons.accepted.connect([this] {
    m_editor.setIcon(m_icons.selected());
  });

  m_editor.previewRequested.connect([this](const auto& list) {
    if (isOpen()) {
      return;
    }

    if (!m_preview) {
      m_preview.emplace();
    }

    updateDirection();
    m_preview->open(list, m_pages.constantNames("switches"), m_pages.constantNames("variables"), [](std::string_view name) {
      return ResourceManager::instance()->loadPictureImage(name);
    });
  });
}

bool RecordPickers::isOpen() const {
  return m_objects.isOpen() || m_images.isOpen() || m_icons.isOpen() || (m_preview && m_preview->isOpen());
}

void RecordPickers::close() {
  if (m_objects.isOpen()) {
    m_objects.reject();
  }

  if (m_images.isOpen()) {
    m_images.reject();
  }

  if (m_icons.isOpen()) {
    m_icons.reject();
  }

  if (m_preview && m_preview->isOpen()) {
    m_preview->reject();
  }
}

void RecordPickers::openObject(const std::string& kind, int current) {
  const auto group = std::ranges::find(constants::GROUPS, kind, &constants::Group::key);
  if (group == constants::GROUPS.end()) {
    m_editor.cancelPicker();
    return;
  }

  ObjectPicker::Objects names;
  ObjectPicker::Commit commit;
  if (kind == "switches") {
    if (!m_pages.readNames(false, names)) {
      m_editor.cancelPicker();
      return;
    }

    commit = [this](const auto& before, const auto& after) {
      return m_pages.setNames(false, before, after);
    };
  } else {
    names = m_pages.constantNames(kind);
  }

  if (kind == "animations") {
    names[-1] = glacier::tr("Normal Attack");
    names[0] = glacier::tr("None");
  }

  const int limit = commit ? ObjectLimits(m_pages.file().parent_path()).maximum(kind, ObjectPicker::NAME_LIMIT) : ObjectPicker::NAME_LIMIT;
  m_objects.open(glacier::tr(group->title), std::move(names), current, m_grouped, std::move(commit), limit);
}

void RecordPickers::updateDirection() {
  const auto direction = m_editor.layoutDirection();
  m_objects.setLayoutDirection(direction);
  m_images.setLayoutDirection(direction);
  m_icons.setLayoutDirection(direction);
  if (m_preview) {
    m_preview->setLayoutDirection(direction);
  }
}

bool RecordPickers::handle(const glacier::render::InputEvent& event) {
  if (!isOpen()) {
    return false;
  }

  updateDirection();
  if (m_objects.isOpen()) {
    return m_objects.handle(event);
  }

  if (m_images.isOpen()) {
    return m_images.handle(event);
  }

  if (m_preview && m_preview->isOpen()) {
    m_preview->handle(event);
  } else {
    m_icons.handle(event);
  }

  return true;
}

void RecordPickers::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  updateDirection();
  if (m_objects.isOpen()) {
    m_objects.render(renderer, theme);
  } else if (m_images.isOpen()) {
    m_images.render(renderer, theme);
  } else if (m_preview && m_preview->isOpen()) {
    m_preview->render(renderer, theme);
  } else {
    m_icons.layout(renderer.currentClipRect());
    m_icons.render(renderer, theme);
  }
}
} // namespace editor
