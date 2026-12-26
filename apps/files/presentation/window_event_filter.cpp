#include "window_event_filter.h"

#include "directory_controller.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QQuickItem>
#include <QQuickWindow>

namespace {
bool popupOwnsInput(const QQuickWindow& window, const TaskManager& tasks) {
  return !tasks.hasPrompt() &&
         (window.property("commandPaletteVisible").toBool() || window.property("contextMenuVisible").toBool());
}

bool handleHistoryMouseEvent(DirectoryController& controller, QMouseEvent* event) {
  const auto button = event->button();
  if (button != Qt::BackButton && button != Qt::ForwardButton) {
    return false;
  }
  if (event->type() == QEvent::MouseButtonPress && controller.historyNavigationEnabled()) {
    if (button == Qt::BackButton) {
      controller.goBack();
    } else {
      controller.goForward();
    }
  }
  event->accept();
  return true;
}
}  // namespace

// Intercept at the window boundary, before Qt dispatches to editors or application shortcuts.
// Keeping the existing focus item avoids changing editor cursor/selection and input mode.
bool WindowEventFilter::eventFilter(QObject* watched, QEvent* event) {
  if (event->type() != QEvent::ShortcutOverride && event->type() != QEvent::KeyPress &&
      event->type() != QEvent::MouseButtonPress && event->type() != QEvent::MouseButtonRelease) {
    return false;
  }
  auto* window = qobject_cast<QQuickWindow*>(watched);
  if (auto* item = qobject_cast<QQuickItem*>(watched)) {
    window = item->window();
  }
  if ((window == nullptr) || window->property("controller").value<DirectoryController*>() != &controller_) {
    return false;
  }
  // Popups own editing keys and block history navigation until a task prompt takes priority.
  if (popupOwnsInput(*window, *controller_.tasks())) {
    return false;
  }
  if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonRelease) {
    // Handle only the window dispatch; item delivery would otherwise navigate twice.
    if (watched != window) {
      return false;
    }
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast)
    return handleHistoryMouseEvent(controller_, static_cast<QMouseEvent*>(event));
  }
  // The event type is checked above, as required by Qt event filters.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast)
  auto* keyEvent = static_cast<QKeyEvent*>(event);
  const bool cancel = keyEvent->key() == Qt::Key_C && keyEvent->modifiers().testFlag(Qt::ControlModifier) &&
                      !keyEvent->modifiers().testFlag(Qt::ShiftModifier) &&
                      (controller_.tasks()->busy() || controller_.tasks()->hasPrompt());
  if (!controller_.tasks()->hasPrompt() && !cancel) {
    return false;
  }
  event->accept();
  // A reserved focus chord is inert while the prompt owns input; do not interpret
  // its printable text as a prompt answer.
  if (controller_.tasks()->hasPrompt() && keyEvent->modifiers().testFlag(Qt::ControlModifier) &&
      (keyEvent->key() == Qt::Key_H || keyEvent->key() == Qt::Key_J || keyEvent->key() == Qt::Key_K ||
       keyEvent->key() == Qt::Key_L)) {
    return true;
  }
  if (event->type() == QEvent::ShortcutOverride) {
    return true;
  }
  if (cancel) {
    controller_.tasks()->cancelCurrentTask();
  } else {
    QString key = keyEvent->text();
    if (keyEvent->key() == Qt::Key_Escape) {
      key = QStringLiteral("Escape");
    }
    // Modifier presses do not answer a prompt before their printable key arrives.
    if (keyEvent->key() != Qt::Key_Shift && keyEvent->key() != Qt::Key_Control && keyEvent->key() != Qt::Key_Alt &&
        keyEvent->key() != Qt::Key_Meta) {
      controller_.handleKey(key);
    }
  }
  return true;
}
