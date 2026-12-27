pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
// Initialize the configured style before shared controls import Basic.
// qmllint disable unused-imports
import QtQuick.Controls as Controls
// qmllint enable unused-imports
import Holonight.Core
import Holonight.Controls

HnApplicationWindow {
    id: window
    objectName: "filesWindow"
    required property DirectoryController controller
    property FilesPreferences preferences: null
    readonly property bool vimNavigation: HnInputPreferences.vimNavigation
    readonly property bool historyEnabled: !contextMenuVisible && !commands.visible && !headerBar.editingLocation && controller.historyNavigationEnabled
    readonly property bool navigationEnabled: historyEnabled && !pathFinder.visible
    readonly property bool panelFocusEnabled: navigationEnabled && vimNavigation
    readonly property bool windowShortcutsEnabled: !contextMenuVisible && !commands.visible && !headerBar.editingLocation && !pathFinder.visible && !controller.tasks.hasPrompt
    readonly property bool normalShortcutsEnabled: windowShortcutsEnabled && controller.vim.currentMode === VimModeController.Normal
    property real sidebarWidth: 220
    width: 1000
    height: 700
    minimumWidth: 420
    minimumHeight: 280
    visible: true
    title: qsTr("HoloNight Files")

    readonly property bool contextMenuVisible: contextMenu.active || bookmarkDialogs.active
    readonly property bool contextAllowed: !bookmarkDialogs.active && !commands.visible && !headerBar.editingLocation && !pathFinder.visible && !controller.finderOpen && !controller.quickLookOpen && !controller.tasks.hasPrompt && !trashView.editingDestination && !directoryListing.dragging && (controller.trashView || controller.transfersEnabled)
    readonly property bool listingFocus: {
        for (let item = activeFocusItem; item; item = item.parent) {
            if (item === directoryListing || item === trashView)
                return true;
        }
        return false;
    }
    Shortcut {
        sequences: ["Shift+F10", "Menu"]
        autoRepeat: false
        enabled: window.contextAllowed && (window.listingFocus || sidebarPanel.activeFocus) && !window.contextMenuVisible
        onActivated: {
            if (sidebarPanel.activeFocus)
                sidebarPanel.menuAtCursor();
            else
                contextMenu.show(-1, window.controller.trashView ? trashView.menuAnchor() : directoryListing.menuAnchor(), true);
        }
    }
    BookmarkDialogs {
        id: bookmarkDialogs
        anchors.fill: parent
        editor: window.controller.places.bookmarks
        onDismissed: window.restoreMenuFocus()
    }
    function restoreMenuFocus(): void {
        if (!window.contextAllowed || window.contextMenuVisible)
            return;
        if (contextMenu.sidebar)
            sidebarPanel.forceActiveFocus(Qt.TabFocusReason);
        else if (window.controller.trashView)
            trashView.focusListing();
        else
            directoryListing.focusListing();
    }
    FilesContextMenu {
        id: contextMenu
        anchors.fill: parent
        controller: window.controller
        trash: trashView
        allowed: window.contextAllowed
        onDismissed: window.restoreMenuFocus()
    }

    function routePanelFocus(direction: string): void {
        let source = activeFocusItem;
        while (source && source !== directoryListing && source !== trashView && source !== sidebarPanel && source !== headerBar)
            source = source.parent;
        if (direction === "left" && (source === directoryListing || source === trashView || source === headerBar))
            sidebarPanel.forceActiveFocus(Qt.TabFocusReason);
        else if ((direction === "down" && source === headerBar) || (direction === "right" && source === sidebarPanel)) {
            if (window.controller.trashView)
                trashView.focusListing();
            else
                directoryListing.focusListing();
        } else if (direction === "up" && (source === directoryListing || source === trashView || source === sidebarPanel))
            headerBar.focusCurrentSegment();
    }

    Shortcut {
        sequence: "Ctrl+H"
        context: Qt.WindowShortcut
        enabled: window.panelFocusEnabled
        onActivated: window.routePanelFocus("left")
    }
    Shortcut {
        sequence: "Ctrl+J"
        context: Qt.WindowShortcut
        enabled: window.panelFocusEnabled
        onActivated: window.routePanelFocus("down")
    }
    Shortcut {
        sequence: "Ctrl+K"
        context: Qt.WindowShortcut
        enabled: window.panelFocusEnabled
        onActivated: window.routePanelFocus("up")
    }
    Shortcut {
        sequence: "Ctrl+L"
        context: Qt.WindowShortcut
        enabled: window.panelFocusEnabled
        onActivated: window.routePanelFocus("right")
    }

    Shortcut {
        sequences: window.vimNavigation ? ["Alt+D"] : ["Ctrl+L", "Alt+D"]
        enabled: window.navigationEnabled
        onActivated: headerBar.editLocation()
    }
    Shortcut {
        sequence: "Ctrl+H"
        enabled: window.navigationEnabled && !window.vimNavigation && !window.controller.trashView
        onActivated: window.controller.toggleHidden()
    }

    onActiveFocusItemChanged: controller.resetNavigationInput()

    function toggleFullscreen(): void {
        WindowState.setFullscreen(window, window.visibility !== Window.FullScreen);
    }

    function leaveFullscreen(): void {
        if (window.visibility === Window.FullScreen)
            WindowState.setFullscreen(window, false);
    }

    Shortcut {
        // Plain f is the first key of the `ff` file finder, so fullscreen lives on Ctrl+F.
        sequence: "Ctrl+F"
        enabled: window.normalShortcutsEnabled
        onActivated: window.toggleFullscreen()
    }
    Shortcut {
        sequence: "Escape"
        enabled: window.windowShortcutsEnabled
        onActivated: window.leaveFullscreen()
    }
    Shortcut {
        sequence: "Q"
        enabled: window.normalShortcutsEnabled
        onActivated: window.close()
    }
    Shortcut {
        // navigation-history REQ-F-020: matched by key code, so Ctrl+I is never mistaken for Tab.
        // Window context reaches it from the listing, a delegate editor or Quick Look alike.
        sequence: "Ctrl+O"
        enabled: window.historyEnabled
        onActivated: window.controller.navigateHistoryBack()
    }
    Shortcut {
        sequence: "Ctrl+I"
        enabled: window.historyEnabled
        onActivated: window.controller.navigateHistoryForward()
    }
    Shortcut {
        // REQ-F-030/REQ-C-009: fires regardless of which mode owns keyboard focus — including
        // while SEARCH's own TextField holds it — which handleKey()'s per-character dispatch
        // chain can't guarantee without special-casing every mode (see DESIGN.md Interfaces).
        sequence: "Ctrl+C"
        enabled: !window.contextMenuVisible && !commands.visible
        onActivated: window.controller.tasks.cancelCurrentTask()
    }
    Shortcut {
        sequence: "Ctrl+Shift+C"
        enabled: window.windowShortcutsEnabled && window.controller.vim.currentMode !== VimModeController.Insert && window.controller.vim.currentMode !== VimModeController.Search
        onActivated: window.controller.copyCursorPath()
    }
    Connections {
        target: window.controller
        function onCommandPaletteRequested(): void {
            window.openCommands();
        }
        function onFinderRequested(directoriesOnly: bool): void {
            if (!pathFinder.visible)
                pathFinder.start(directoriesOnly);
        }
    }

    readonly property bool commandPaletteVisible: commands.visible
    readonly property bool canOpenCommands: normalShortcutsEnabled && !controller.quickLookOpen && !controller.finderOpen && browsingFocus
    readonly property bool browsingFocus: {
        for (let item = activeFocusItem; item; item = item.parent) {
            if (item === directoryListing || item === headerBar || item === sidebarPanel || item === trashView)
                return true;
        }
        return false;
    }

    function openCommands(): void {
        if (canOpenCommands) {
            controller.resetNavigationInput();
            commands.open();
        }
    }

    Shortcut {
        sequence: "Ctrl+Shift+P"
        autoRepeat: false
        enabled: window.canOpenCommands
        onActivated: window.openCommands()
    }
    HnCommandPalette {
        id: commands
        objectName: "filesCommandPalette"
        commandModel: FilesCommands {
            controller: window.controller
            onFind: directoriesOnly => pathFinder.start(directoriesOnly)
            onToggleFullscreen: window.toggleFullscreen()
            onCloseWindow: window.close()
        }
        Connections {
            target: window.controller.tasks
            function onChanged(): void {
                if (window.controller.tasks.hasPrompt)
                    commands.close();
            }
        }
    }

    PathFinderPopup {
        id: pathFinder
        controller: window.controller
    }

    ColumnLayout {
        // The listing routes colon itself. Other panels bubble unhandled text here.
        Keys.onPressed: event => {
            if (window.canOpenCommands && event.text === ":" && (event.modifiers === Qt.NoModifier || event.modifiers === Qt.ShiftModifier)) {
                event.accepted = true;
                if (!event.isAutoRepeat)
                    window.openCommands();
            }
        }
        anchors.fill: parent
        spacing: 0

        AppHeaderBar {
            id: headerBar
            onLocationEditFinished: directoryListing.focusListing()
            showCloseButton: window.preferences ? window.preferences.showCloseButton : true
            // Paint the owned bottom boundary above adjacent content backgrounds.
            z: 1
            objectName: "appHeaderBar"
            controller: window.controller
            listingPanel: directoryListing
            onCloseRequested: window.close()
            Layout.fillWidth: true
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            Item {
                id: sidebarContainer
                objectName: "sidebarContainer"
                Layout.preferredWidth: window.sidebarWidth
                Layout.fillHeight: true

                Rectangle {
                    anchors.fill: parent
                    color: HoloniightPalette.surface
                }

                SidebarPanel {
                    id: sidebarPanel
                    objectName: "sidebarPanel"
                    onBookmarkMenu: (path, position, up, down) => contextMenu.showBookmark(path, position, up, down)
                    controller: window.controller
                    anchors.fill: parent
                }

                HnSeparator {
                    objectName: "sidebarDivider"
                    crossAxisAlignment: HnSeparator.Trailing
                    orientation: Qt.Vertical
                    color: HoloniightPalette.borderPassive
                    anchors {
                        top: parent.top
                        bottom: parent.bottom
                        right: parent.right
                    }
                }
            }

            TrashView {
                id: trashView
                onContextRequested: (row, position) => contextMenu.show(row, position, false)
                visible: window.controller.trashView
                Layout.fillWidth: true
                Layout.fillHeight: true
                tasks: window.controller.tasks
            }

            Controls.SplitView {
                visible: !window.controller.trashView
                objectName: "listingPreviewSplit"
                orientation: Qt.Horizontal
                Layout.fillWidth: true
                Layout.fillHeight: true

                handle: HnSeparator {
                    id: splitHandle
                    objectName: "listingPreviewDivider"
                    orientation: Qt.Vertical
                    color: splitHandle.Controls.SplitHandle.pressed ? HoloniightPalette.borderActive : (splitHandle.Controls.SplitHandle.hovered ? HoloniightPalette.borderHover : HoloniightPalette.borderPassive)

                    containmentMask: Item {
                        x: (splitHandle.width - width) / 2
                        width: HnMetrics.internalSpacing(HnControlSize.Compact) + HnMetrics.separatorWidth
                        height: splitHandle.height
                    }
                }

                DirectoryListing {
                    id: directoryListing
                    onContextRequested: (row, position) => contextMenu.show(row, position, false)
                    objectName: "directoryListing"
                    controller: window.controller
                    Controls.SplitView.fillWidth: true
                }

                Item {
                    id: previewContainer
                    objectName: "previewContainer"
                    Controls.SplitView.preferredWidth: 220
                    Controls.SplitView.minimumWidth: 220

                    Rectangle {
                        anchors.fill: parent
                        color: HoloniightPalette.surface
                    }

                    PreviewPane {
                        objectName: "previewPane"
                        controller: window.controller
                        anchors.fill: parent
                    }
                }
            }
        }

        Rectangle {
            id: footerBar
            objectName: "footerBar"
            Layout.fillWidth: true
            implicitHeight: modeStatusBar.implicitHeight + 2 * HnMetrics.internalSpacing(HnControlSize.Normal)
            color: HoloniightPalette.surface

            HnSeparator {
                objectName: "footerDivider"
                color: HoloniightPalette.borderPassive
                anchors {
                    top: parent.top
                    left: parent.left
                    right: parent.right
                }
            }

            ModeStatusBar {
                id: modeStatusBar
                objectName: "modeStatusBar"
                controller: window.controller
                anchors.fill: parent
                anchors.margins: HnMetrics.internalSpacing(HnControlSize.Normal)
            }
        }
    }

    QuickLookOverlay {
        objectName: "quickLookOverlay"
        controller: window.controller
    }
}
