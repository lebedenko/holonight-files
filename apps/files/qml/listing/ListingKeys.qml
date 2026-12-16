import QtQuick

QtObject {
    required property DirectoryController controller

    function overrideShortcut(event: KeyEvent): void {
        if (InspectionKeys.overrideShortcut(event.key, false, controller.vim.hasSelectionContext))
            event.accepted = true;
    }
    function press(event: KeyEvent): void {
        if (InspectionKeys.press(event.key, event.text, event.modifiers, event.isAutoRepeat, controller, false))
            event.accepted = true;
    }
    function release(event: KeyEvent): void {
        if (InspectionKeys.release(event.key))
            event.accepted = true;
    }
}
