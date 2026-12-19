#include "inspection_keys.h"

namespace {
bool acceptsModifiers(int modifiers, const QString& text) {
  if (modifiers == Qt::NoModifier) {
    return true;
  }
  return modifiers == Qt::ShiftModifier && text.size() == 1 && (text.at(0).isUpper() || text == u":");
}

QString normalized(int key, const QString& text, bool popup, const DirectoryController* controller) {
  const bool arrows = true;
  Q_UNUSED(popup)
  Q_UNUSED(controller)
  switch (key) {
    case Qt::Key_Home:
      return QStringLiteral("Home");
    case Qt::Key_End:
      return QStringLiteral("End");
    case Qt::Key_PageUp:
      return QStringLiteral("PageUp");
    case Qt::Key_PageDown:
      return QStringLiteral("PageDown");
    case Qt::Key_Space:
      return QStringLiteral(" ");
    case Qt::Key_Escape:
      return QStringLiteral("Escape");
    case Qt::Key_Return:
      return QStringLiteral("Return");
    case Qt::Key_Enter:
      return QStringLiteral("Enter");
    case Qt::Key_Up:
      return arrows ? QStringLiteral("ArrowUp") : text;
    case Qt::Key_Left:
      return arrows ? QStringLiteral("ArrowLeft") : text;
    case Qt::Key_Right:
      return arrows ? QStringLiteral("ArrowRight") : text;
    case Qt::Key_Down:
      return arrows ? QStringLiteral("ArrowDown") : text;
    default:
      return text;
  }
}
}  // namespace

// QML invokes this method through the engine-owned singleton instance.
// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
bool InspectionKeys::press(int key, const QString& text, int modifiers, bool autoRepeat,
                           DirectoryController* controller, bool popup) const {
  const bool control = modifiers == Qt::ControlModifier;
  // Reserved panel-focus chords must never fall through as plain Vim movement when
  // the window shortcuts are disabled by a mode or overlay.
  if (control && (key == Qt::Key_H || key == Qt::Key_J || key == Qt::Key_K || key == Qt::Key_L)) {
    return true;
  }
  if (popup && control && (key == Qt::Key_O || key == Qt::Key_I)) {
    // History traversal does nothing in VISUAL, matching the window-level shortcuts.
    if (controller != nullptr && controller->vim()->currentMode() != VimModeController::Mode::Visual) {
      if (key == Qt::Key_O) {
        controller->navigateHistoryBack();
      } else {
        controller->navigateHistoryForward();
      }
    }
    return true;
  }
  if (!popup && control && (key == Qt::Key_U || key == Qt::Key_D || key == Qt::Key_V)) {
    return controller != nullptr && controller->handleKey(QStringLiteral("Ctrl+") + QChar(static_cast<char16_t>(key)));
  }
  if (!acceptsModifiers(modifiers, text)) {
    return false;
  }
  const auto input = normalized(key, text, popup, controller);
  if (popup && input != " " && input != "Escape" && input != "j" && input != "k" && input != "ArrowUp" &&
      input != "ArrowDown") {
    return false;
  }
  if ((input == " " || input == ":") && autoRepeat) {
    return true;
  }
  return !input.isEmpty() && controller != nullptr && controller->handleKey(input);
}

// QML invokes this method through the engine-owned singleton instance.
// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
bool InspectionKeys::release(int key) const { return key == Qt::Key_Space; }

// QML invokes this method through the engine-owned singleton instance.
// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
bool InspectionKeys::overrideShortcut(int key, bool popup, bool blockEscape) const {
  return key == Qt::Key_Space || (key == Qt::Key_Escape && (popup || blockEscape));
}
