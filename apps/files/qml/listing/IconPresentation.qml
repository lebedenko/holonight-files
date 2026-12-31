pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import QtQuick.Controls as Controls
import Holonight.Core
import Holonight.Controls
import Holonight.FileBrowser as Browser

Item {
    id: root
    required property DirectoryController controller
    property int previousMode: VimModeController.Normal
    signal contextRequested(int row, point position)
    readonly property bool dragging: dragProxy.Drag.active || dropArea.hovering || rectangleSelection.selecting
    function menuAnchor(): point {
        const item = listView.currentItem;
        if (item) {
            const pos = item.mapToItem(listView, item.width / 2, item.height / 2);
            if (pos.y >= 0 && pos.y < listView.height)
                return listView.mapToItem(null, pos);
        }
        return listView.mapToItem(null, listView.width / 2, listView.height / 2);
    }
    function hitRow(x: real, y: real): int {
        const localX = x % listView.cellWidth;
        const localY = y % listView.cellHeight;
        if (localX < 4 || localX >= listView.cellWidth - 4 || localY < 4 || localY >= listView.cellHeight - 4)
            return -1;
        return listView.indexAt(x, y);
    }
    TapHandler {
        acceptedButtons: Qt.RightButton
        enabled: !root.dragging && root.controller.transfersEnabled
        onTapped: eventPoint => {
            const point = listView.mapFromItem(root, eventPoint.position);
            const row = point.y < 0 || point.y >= listView.height ? -1 : root.hitRow(point.x + listView.contentX, point.y + listView.contentY);
            root.contextRequested(row, root.mapToItem(null, eventPoint.position));
        }
    }
    ListingKeys {
        id: listingKeys
        controller: root.controller
    }
    function focusListing(): void {
        listView.forceActiveFocus(Qt.TabFocusReason);
    }
    Item {
        id: dragProxy
        Drag.dragType: Drag.Automatic
        Drag.supportedActions: Qt.CopyAction | Qt.MoveAction
        Drag.proposedAction: Qt.CopyAction
    }
    Browser.DirectoryGrid {
        id: listView
        objectName: "directoryGridView"
        activeFocusOnTab: true
        anchors.fill: parent
        anchors.margins: 4
        visible: root.controller.directoryError.length === 0
        model: root.controller.listing
        currentIndex: root.controller.cursorRow
        readonly property int columns: Math.max(1, Math.floor(width / 136))
        readonly property int visibleRows: Math.max(1, Math.floor(height / cellHeight))
        cellWidth: width / columns
        cellHeight: 136
        onColumnsChanged: root.controller.setGridDimensions(columns, visibleRows)
        onVisibleRowsChanged: root.controller.setGridDimensions(columns, visibleRows)
        onCurrentIndexChanged: if (currentIndex >= 0)
            positionViewAtIndex(currentIndex, GridView.Contain)
        Keys.priority: Keys.BeforeItem
        Keys.onShortcutOverride: event => listingKeys.overrideShortcut(event)
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Escape && rectangleSelection.selecting)
                rectangleSelection.selecting = false;
            listingKeys.press(event);
        }
        Keys.onReleased: event => listingKeys.release(event)
        Connections {
            target: root.controller.listing
            function onRowsAboutToBeRemoved(): void {
                // Finish pending insertions before a rename removes the old row, or delegates can lose their data.
                listView.forceLayout();
            }
        }
        Connections {
            target: root.controller
            function onNavigated(): void {
                if (!root.controller.quickLookOpen)
                    listView.forceActiveFocus();
            }
            function onQuickLookOpenChanged(): void {
                if (!root.controller.quickLookOpen)
                    listView.forceActiveFocus();
            }
        }
        Connections {
            target: root.controller.vim
            function onChanged(): void {
                const mode = root.controller.vim.currentMode;
                if (root.previousMode !== mode && (mode === VimModeController.Normal || mode === VimModeController.Mark || mode === VimModeController.Visual)) {
                    listView.forceActiveFocus();
                    Qt.callLater(() => {
                        if (root.controller.contextCount < 0 && (root.controller.vim.currentMode === VimModeController.Normal || root.controller.vim.currentMode === VimModeController.Mark || root.controller.vim.currentMode === VimModeController.Visual))
                            listView.forceActiveFocus();
                    });
                }
                root.previousMode = mode;
            }
        }
        Component.onCompleted: {
            forceActiveFocus();
            root.controller.setGridDimensions(columns, visibleRows);
        }

        MouseArea {
            id: rectangleSelection
            objectName: "gridRectangleSelection"
            anchors.fill: parent
            z: 2
            acceptedButtons: Qt.LeftButton
            enabled: root.controller.transfersEnabled
            property bool selecting: false
            property point start
            property point end
            function updateSelection(): void {
                end = Qt.point(mouseX + listView.contentX, mouseY + listView.contentY);
                const left = Math.min(start.x, end.x);
                const right = Math.max(start.x, end.x);
                const top = Math.min(start.y, end.y);
                const bottom = Math.max(start.y, end.y);
                root.controller.selection.selectGridRectangle(Qt.rect(left, top, right - left, bottom - top), Qt.size(listView.cellWidth, listView.cellHeight), listView.columns);
            }
            onPressed: mouse => {
                const x = mouse.x + listView.contentX;
                const y = mouse.y + listView.contentY;
                if (root.hitRow(x, y) >= 0) {
                    mouse.accepted = false;
                    return;
                }
                start = Qt.point(x, y);
                end = start;
                selecting = true;
                listView.forceActiveFocus(Qt.MouseFocusReason);
                root.controller.selection.beginRectangle((mouse.modifiers & Qt.ControlModifier) !== 0);
                updateSelection();
            }
            onPositionChanged: if (selecting)
                updateSelection()
            onReleased: selecting = false
            onCanceled: {
                if (selecting)
                    root.controller.selection.cancelRectangle();
                selecting = false;
            }
            Rectangle {
                visible: rectangleSelection.selecting
                x: Math.min(rectangleSelection.start.x, rectangleSelection.end.x) - listView.contentX
                y: Math.min(rectangleSelection.start.y, rectangleSelection.end.y) - listView.contentY
                width: Math.abs(rectangleSelection.end.x - rectangleSelection.start.x)
                height: Math.abs(rectangleSelection.end.y - rectangleSelection.start.y)
                color: HoloniightPalette.surfaceSelected
                border.color: HoloniightPalette.selectionIndicator
            }
            Timer {
                interval: 40
                repeat: true
                running: rectangleSelection.selecting
                onTriggered: {
                    const direction = rectangleSelection.mouseY < 32 ? -1 : rectangleSelection.mouseY > listView.height - 32 ? 1 : 0;
                    listView.contentY = Math.max(listView.originY, Math.min(Math.max(listView.originY, listView.contentHeight - listView.height), listView.contentY + direction * 16));
                    rectangleSelection.updateSelection();
                }
            }
        }

        delegate: Item {
            id: cell
            required property int index
            required property string name
            required property string iconName
            required property bool isDir
            required property bool isSymlink
            required property bool statFailed
            required property string statError
            required property var nativePath
            required property int mode
            required property real size
            required property date modified
            property int thumbnailGeneration: 0
            onSizeChanged: ++thumbnailGeneration
            onModifiedChanged: ++thumbnailGeneration
            width: listView.cellWidth
            height: listView.cellHeight
            HnListDelegate {
                id: delegate
                readonly property int index: cell.index
                readonly property string name: cell.name
                readonly property string iconName: cell.iconName
                readonly property bool isDir: cell.isDir
                readonly property bool isSymlink: cell.isSymlink
                readonly property bool statFailed: cell.statFailed
                readonly property bool editingThis: root.controller.vim.currentMode === VimModeController.Insert && root.controller.vim.editingRow === index
                objectName: "directoryIconDelegate"
                // A newly inserted first row can receive view focus after the editor becomes visible.
                onActiveFocusChanged: if (activeFocus && editingThis && !inlineEditor.activeFocus)
                    inlineEditor.forceActiveFocus()
                focusPolicy: Qt.NoFocus
                Accessible.name: name
                x: 4
                y: 4
                width: cell.width - 8
                height: 128
                leftPadding: 4
                rightPadding: 4
                topPadding: 0
                bottomPadding: 0
                currentItemSelects: false
                selectionStyle: HnListDelegate.Fill
                solidSelection: false
                keyboardCursor: !inlineEditor.activeFocus && cell.GridView.isCurrentItem && (activeFocus || cell.GridView.view.activeFocus)
                HnSurfaceFrame {
                    objectName: "inactiveCursor"
                    anchors.fill: parent
                    surfaceRole: HnSurfaceRole.Control
                    visible: cell.GridView.isCurrentItem && !listView.activeFocus && !delegate.editingThis
                    fillColor: "transparent"
                    borderWidth: HnMetrics.borderWidth
                    borderColor: delegate.selected ? delegate.contentForeground : HoloniightPalette.borderHover
                }
                // The count notifier also covers membership changes with an unchanged count.
                highlighted: root.controller.vim.selectedCount > 0 && root.controller.vim.isRowSelected(index)
                contentItem: Item {
                    Item {
                        id: iconCell
                        objectName: "iconColumnField"
                        width: 64
                        height: 64
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.topMargin: 8

                        // Deliberately not reactive to later failures: it only spares rows created after
                        // an earlier row's miss from repeating the request (IconFallbacks).
                        readonly property bool knownUnresolved: IconFallbacks.isUnresolved(delegate.iconName)
                        // Once this row's own request fails, stop re-requesting (e.g. on a device pixel
                        // ratio change) until the row's chain itself changes.
                        property string failedChain
                        readonly property bool skipRequest: knownUnresolved || failedChain === delegate.iconName
                        readonly property bool showFallback: skipRequest || themeIcon.hasError
                        readonly property bool thumbnailReady: thumbnail.status === Image.Ready

                        Image {
                            id: thumbnail
                            objectName: "gridThumbnail"
                            anchors.centerIn: parent
                            width: Math.min(64, implicitWidth)
                            height: Math.min(64, implicitHeight)
                            fillMode: Image.PreserveAspectFit
                            asynchronous: true
                            cache: false
                            visible: iconCell.thumbnailReady
                            source: GridThumbnails.eligible(cell.name, cell.isDir, cell.statFailed, cell.mode) ? GridThumbnails.source(cell.nativePath, root.Window.window ? root.Window.window.devicePixelRatio : 1, cell.thumbnailGeneration) : ""
                        }

                        // Theme icon, untinted in its own colours (REQ-F-003). The chain in iconName is
                        // walked by the C++ image provider; a total miss surfaces as hasError.
                        HnIcon {
                            id: themeIcon
                            objectName: "themeFileIcon"
                            anchors.centerIn: parent
                            size: 64
                            source: iconCell.skipRequest ? "" : "image://icon/" + delegate.iconName + "?revision=" + HnAppearance.revision + "&logicalSize=" + themeIcon.size
                            rendering: HnIcon.Original
                            visible: !iconCell.thumbnailReady && !iconCell.showFallback
                            onHasErrorChanged: if (hasError) {
                                const chain = delegate.iconName;
                                IconFallbacks.markUnresolved(chain);
                                // Deferred: the failure is reported from inside the source assignment itself.
                                Qt.callLater(() => iconCell.failedChain = chain);
                            }
                        }
                        // Bundled glyph, tinted with the palette (REQ-F-016/017); sourced only after a miss.
                        HnIcon {
                            id: fallbackIcon
                            objectName: "fallbackFileIcon"
                            anchors.centerIn: parent
                            size: 64
                            source: !iconCell.showFallback ? "" : delegate.isDir ? "qrc:/qt/qml/HolonightFiles/icons/folder-fallback.svg" : "qrc:/qt/qml/HolonightFiles/icons/generic-file-fallback.svg"
                            visible: !iconCell.thumbnailReady && iconCell.showFallback
                        }
                        // Keep a visible marker even if the packaged SVG cannot be decoded.
                        Rectangle {
                            objectName: "iconFailurePlaceholder"
                            anchors.centerIn: parent
                            width: 64
                            height: 64
                            radius: 3
                            color: "transparent"
                            border.color: HoloniightPalette.textMuted
                            visible: !iconCell.thumbnailReady && iconCell.showFallback && fallbackIcon.hasError
                            Text {
                                anchors.centerIn: parent
                                text: "?"
                                color: HoloniightPalette.textMuted
                                font.pixelSize: 14
                            }
                        }
                    }

                    HnLabel {
                        anchors.top: iconCell.bottom
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.margins: 4
                        rawText: {
                            const positions = root.controller.vim.currentMode === VimModeController.Search && root.controller.cursorRow === delegate.index ? root.controller.vim.searchMatchPositions : [];
                            let text = "";
                            for (let i = 0; i < delegate.name.length; ++i) {
                                const escaped = delegate.name[i].replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
                                text += positions.indexOf(i) < 0 ? escaped : '<b><font color="' + HoloniightPalette.accentCyan + '">' + escaped + '</font></b>';
                            }
                            return text;
                        }
                        textFormat: Text.StyledText
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WrapAnywhere
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        font.bold: delegate.isDir && !delegate.isSymlink
                        font.italic: delegate.isSymlink
                        color: delegate.isSymlink ? HoloniightPalette.textSecondary : HoloniightPalette.textPrimary
                    }
                    HnStatusIndicator {
                        anchors.right: parent.right
                        anchors.top: parent.top
                        visible: delegate.statFailed
                        status: HnStatusIndicator.Warning
                    }
                }
                Keys.priority: Keys.BeforeItem
                Keys.onShortcutOverride: event => listingKeys.overrideShortcut(event)
                Keys.onPressed: event => listingKeys.press(event)
                Keys.onReleased: event => listingKeys.release(event)

                TapHandler {
                    id: selectionTap
                    property int pressModifiers: Qt.NoModifier
                    onPressedChanged: if (pressed)
                        pressModifiers = point.modifiers
                    acceptedButtons: Qt.LeftButton
                }
                DragHandler {
                    id: rowDrag
                    target: null
                    acceptedButtons: Qt.LeftButton
                    enabled: root.controller.transfersEnabled
                    onActiveChanged: if (active) {
                        if (!root.controller.vim.isRowSelected(delegate.index))
                            root.controller.selectEntry(delegate.index);
                        const payload = root.controller.dragUriList(delegate.index);
                        if (payload.length > 0) {
                            dragProxy.Drag.mimeData = {
                                "text/uri-list": payload
                            };
                            dragProxy.Drag.active = true;
                        }
                    } else {
                        dragProxy.Drag.active = false;
                    }
                }

                onClicked: if (!rowDrag.active && root.controller.transfersEnabled) {
                    listView.forceActiveFocus(Qt.MouseFocusReason);
                    root.controller.selectEntry(index, selectionTap.pressModifiers);
                }
                onDoubleClicked: root.controller.activateEntry(index)
                Controls.TextField {
                    id: inlineEditor
                    objectName: "inlineNameEditor"

                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    // The gutter lies outside the list view, so line numbers stay visible while editing (REQ-F-011).
                    anchors.rightMargin: 8
                    visible: delegate.editingThis
                    text: root.controller.vim.insertText
                    Binding {
                        target: inlineEditor
                        property: "hasError"
                        value: !root.controller.vim.insertValid
                        when: "hasError" in inlineEditor
                    }

                    Keys.priority: Keys.BeforeItem
                    Keys.onShortcutOverride: event => {
                        if (event.key === Qt.Key_Escape)
                            event.accepted = true;
                    }
                    Keys.onReturnPressed: root.controller.commitInsertEditing()
                    Keys.onEnterPressed: root.controller.commitInsertEditing()
                    Keys.onEscapePressed: root.controller.cancelInsertEditing()

                    // Controller-driven binding updates must not echo back and emit changed again.
                    onTextChanged: if (delegate.editingThis && text !== root.controller.vim.insertText)
                        root.controller.updateInsertText(text)
                    onVisibleChanged: if (visible) {
                        forceActiveFocus();
                        Qt.callLater(() => {
                            if (delegate.editingThis) {
                                forceActiveFocus();
                                cursorPosition = root.controller.vim.insertCursorPosition;
                            }
                        });
                    } else {
                        focus = false;
                    }
                }
            }
        }
    }
    FileDropArea {
        id: dropArea
        objectName: "fileDropArea"
        anchors.fill: parent
        clip: true
        controller: root.controller
        enabled: root.controller.transfersEnabled
        function updateTarget(): void {
            const point = listView.mapFromItem(dropArea, position.x, position.y);
            const row = listView.indexAt(point.x + listView.contentX, point.y + listView.contentY);
            const cell = row >= 0 ? listView.itemAtIndex(row) : null;
            const tilePoint = cell ? cell.mapFromItem(dropArea, position.x, position.y) : null;
            targetRow = cell && point.x >= 0 && point.x < listView.width && point.y >= 0 && point.y < listView.height && tilePoint.x >= 4 && tilePoint.x < cell.width - 4 && tilePoint.y >= 4 && tilePoint.y < cell.height - 4 ? row : -1;
        }
        onFeedbackChanged: if (hovering)
            updateTarget()
        Rectangle {
            anchors.fill: parent
            color: "transparent"
            border.width: dropArea.hovering ? 2 : 0
            border.color: dropArea.action === Qt.IgnoreAction ? HoloniightPalette.textMuted : HoloniightPalette.selectionIndicator
        }
        HnLabel {
            visible: dropArea.hovering
            z: 1
            padding: 4
            background: Rectangle {
                color: HoloniightPalette.surfaceRaised
            }
            x: Math.max(0, Math.min(dropArea.width - width, dropArea.position.x + 12))
            y: Math.max(0, Math.min(dropArea.height - height, dropArea.position.y + 12))
            rawText: dropArea.action === Qt.CopyAction ? qsTr("Copy here") : dropArea.action === Qt.MoveAction ? qsTr("Move here") : qsTr("Can't drop here")
        }
        Rectangle {
            objectName: "iconDropOutline"
            readonly property var target: dropArea.targetRow >= 0 ? listView.itemAtIndex(dropArea.targetRow) : null
            visible: dropArea.hovering && target !== null && root.controller.dropDestination(dropArea.targetRow) !== root.controller.currentPath
            x: target ? listView.x + target.x + 4 - listView.contentX : 0
            y: target ? listView.y + target.y + 4 - listView.contentY : 0
            width: target ? target.width - 8 : 0
            height: target ? target.height - 8 : 0
            color: "transparent"
            border.width: 2
            border.color: dropArea.action === Qt.IgnoreAction ? HoloniightPalette.textMuted : HoloniightPalette.selectionIndicator
        }
        Timer {
            interval: 75
            repeat: true
            running: dropArea.hovering && dropArea.enabled
            onTriggered: {
                const direction = dropArea.position.y < 32 ? -1 : dropArea.position.y > dropArea.height - 32 ? 1 : 0;
                const minimum = listView.originY;
                const maximum = Math.max(minimum, minimum + listView.contentHeight - listView.height);
                listView.contentY = Math.max(minimum, Math.min(maximum, listView.contentY + direction * HnMetrics.controlHeight(HnControlSize.Compact)));
                dropArea.updateTarget();
            }
        }
    }

    HnEmptyState {
        anchors.centerIn: parent
        visible: root.controller.directoryError.length > 0
        titleText: qsTr("Can't open this folder")
        descriptionText: root.controller.directoryError
    }
}
