pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Holonight.Core
import Holonight.Controls
import Holonight.FileBrowser as Browser

Item {
    id: root

    required property DirectoryController controller
    signal contextRequested(int row, point position)
    readonly property bool dragging: dragProxy.Drag.active || dropArea.hovering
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
    property int previousMode: VimModeController.Normal

    // Name aligns with the leading file icon. The line-number gutter header stays blank.
    readonly property real iconColumnWidth: 32
    readonly property real columnSpacing: HnMetrics.internalSpacing(HnControlSize.Compact)
    // Every non-gutter column carries this much padding on each side of its content.
    readonly property real cellPadding: 8
    // Breathing room between the selection and the header rule, gutter and right sidebar. The top and
    // bottom gaps are list header/footer items, so they only show at the ends of the scroll range.
    readonly property real listInset: 4
    readonly property bool showSize: detailColumns.showSize
    readonly property bool showModified: detailColumns.showModified
    // Vim-hybrid line-number gutter (line-number-gutter SPEC.md REQ-F-004/REQ-C-004): wide enough
    // for at least "999", growing with the row count (listView.count includes an o/O placeholder).
    readonly property int lineNumberGutterDigits: lineNumberGutterDigitsFor(listView.count)
    // Measured text width plus 8px leading and 8px trailing padding; the gutter itself is flush with the sidebar.
    readonly property real lineNumberGutterWidth: Math.ceil(lineNumberGutterMetric.implicitWidth) + 16

    // String length rather than log10 so exact powers of ten never round wrong.
    function lineNumberGutterDigitsFor(rowCount: int): int {
        return Math.max(3, String(rowCount).length);
    }

    HnLabel {
        id: lineNumberGutterMetric
        visible: false
        role: HnTypographyRole.Code
        rawText: "9".repeat(root.lineNumberGutterDigits)
    }

    Browser.DetailedColumnLayout {
        id: detailColumns
        availableWidth: listView.width
        spacing: root.columnSpacing
    }

    Rectangle {
        id: columnHeader
        objectName: "directoryColumnHeader"
        z: 1
        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
        }
        height: HnMetrics.controlHeight(HnControlSize.Compact)
        color: "transparent"
        // Labels elide within their cells. A fractional header clip can truncate the snapped bottom rule.

        Item {
            objectName: "lineNumberGutterHeader"
            width: root.lineNumberGutterWidth
            height: parent.height
        }
        HnSeparator {
            objectName: "sizeColumnDivider"
            orientation: Qt.Vertical
            visible: detailColumns.showSize
            x: root.lineNumberGutterWidth + root.listInset + detailColumns.nameWidth + detailColumns.spacing
            anchors.top: parent.top
            anchors.bottom: columnHeaderDivider.top
        }
        HnSeparator {
            objectName: "modifiedColumnDivider"
            orientation: Qt.Vertical
            visible: detailColumns.showModified
            x: root.lineNumberGutterWidth + root.listInset + detailColumns.nameWidth + detailColumns.sizeWidth + 2 * detailColumns.spacing
            anchors.top: parent.top
            anchors.bottom: columnHeaderDivider.top
        }
        Browser.DetailedListHeader {
            anchors.fill: parent
            anchors.leftMargin: root.lineNumberGutterWidth + root.listInset
            anchors.rightMargin: root.listInset
            columns: detailColumns
            objectName: "listingSortHeader"
            onSortRequested: column => {
                if (column === "name" && root.controller.historyNavigationEnabled && !root.controller.trashView)
                    root.controller.toggleSortDirection();
            }
        }

        HnSeparator {
            id: columnHeaderDivider
            objectName: "columnHeaderDivider"
            crossAxisAlignment: HnSeparator.Trailing
            color: HoloniightPalette.borderPassive
            anchors {
                left: parent.left
                right: parent.right
                bottom: parent.bottom
            }
        }
    }

    // Clips the gutter numbers, which the delegates draw to the left of the list view proper.
    Item {
        id: listArea
        clip: true
        anchors {
            top: columnHeader.bottom
            left: parent.left
            right: parent.right
            bottom: parent.bottom
        }
        visible: !root.controller || root.controller.directoryError.length === 0

        // Solid gutter strip: flush with the sidebar, from the header rule to the footer, regardless of row count.
        Rectangle {
            id: gutterStrip
            objectName: "lineNumberGutterStrip"
            color: HoloniightPalette.surfaceRaised
            width: root.lineNumberGutterWidth
            anchors {
                top: parent.top
                bottom: parent.bottom
                left: parent.left
            }
        }

        Browser.DirectoryListing {
            id: listView
            objectName: "directoryListView"
            activeFocusOnTab: true

            anchors {
                top: parent.top
                left: gutterStrip.right
                right: parent.right
                bottom: parent.bottom
                leftMargin: root.listInset
                rightMargin: root.listInset
            }
            header: Item {
                width: listView.width
                height: root.listInset
            }
            footer: Item {
                width: listView.width
                height: root.listInset
            }
            clip: false
            focus: true
            model: root.controller ? root.controller.listing : null
            currentIndex: root.controller ? root.controller.cursorRow : -1
            // Re-evaluated on count changes, which is when delegates (re)appear; Ctrl+U/Ctrl+D use half of this.
            readonly property int visibleRows: {
                const item = count > 0 ? itemAtIndex(Math.max(0, Math.min(currentIndex, count - 1))) : null;
                const rowHeight = item ? item.height : HnMetrics.controlHeight(HnControlSize.Compact);
                return Math.floor(height / Math.max(1, rowHeight));
            }
            onVisibleRowsChanged: root.controller.setViewportRows(visibleRows)
            Keys.priority: Keys.BeforeItem
            Keys.onShortcutOverride: event => listingKeys.overrideShortcut(event)
            Keys.onPressed: event => listingKeys.press(event)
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
                root.controller.setViewportRows(visibleRows);
            }

            delegate: Browser.DetailedListRow {
                id: delegate

                required property int index
                required property string name
                required property bool isDir
                required property real size
                required property var modified
                required property bool statFailed
                required property string statError
                required property string iconName
                required property bool isSymlink

                readonly property bool editingThis: root.controller.vim.currentMode === VimModeController.Insert && root.controller.vim.editingRow === delegate.index
                // Name styling precedence (symlink > folder > file): a symlink always renders
                // italic in the secondary color regardless of what it points at; a plain
                // directory renders bold; a regular file is unchanged.
                readonly property bool typeItalic: delegate.isSymlink
                readonly property int typeWeight: !delegate.isSymlink && delegate.isDir ? Font.Bold : Font.Normal
                readonly property color typeColor: delegate.isSymlink ? delegate.secondaryForeground : delegate.contentForeground

                objectName: "directoryEntryDelegate"
                // A newly inserted first row can receive view focus after the editor becomes visible.
                onActiveFocusChanged: if (activeFocus && editingThis && !inlineEditor.activeFocus)
                    inlineEditor.forceActiveFocus()
                focusPolicy: Qt.NoFocus
                width: listView.width
                // The gutter sits flush at the row's left edge; the selection background spans the whole
                // delegate regardless of padding, so it still covers the gutter (REQ-F-005).
                leftPadding: 0
                rightPadding: 0
                currentItemSelects: false
                keyboardCursor: !inlineEditor.activeFocus && ListView.isCurrentItem && (delegate.activeFocus || delegate.ListView.view.activeFocus)
                HnSurfaceFrame {
                    objectName: "inactiveCursor"
                    anchors.fill: parent
                    surfaceRole: HnSurfaceRole.Control
                    visible: delegate.ListView.isCurrentItem && !listView.activeFocus && !delegate.editingThis
                    fillColor: "transparent"
                    borderWidth: HnMetrics.borderWidth
                    borderColor: delegate.selected ? delegate.contentForeground : HoloniightPalette.borderHover
                }
                // The count notifier also covers membership changes with an unchanged count.
                highlighted: root.controller.vim.selectedCount > 0 && root.controller.vim.isRowSelected(delegate.index)
                columns: detailColumns
                title: name
                filename: name
                sizeText: isDir ? "" : HnFormat.formatSize(size)
                modifiedText: {
                    if (statFailed)
                        return statError;
                    if (!modified || isNaN(modified.getTime()))
                        return qsTr("Unavailable");
                    return modified.toLocaleString(Qt.locale(), Locale.ShortFormat) || modified.toISOString();
                }

                Item {
                    objectName: "modifiedTooltipArea"
                    anchors.right: parent.right
                    width: detailColumns.modifiedWidth
                    height: parent.height
                    visible: detailColumns.showModified && !delegate.editingThis
                    HoverHandler {
                        id: modifiedHover
                    }
                    Controls.ToolTip.text: delegate.modifiedText
                    Controls.ToolTip.visible: modifiedHover.hovered && delegate.modifiedText.length > 0
                }

                // Numbers live in the strip left of the list view; the delegate's own selection fill
                // therefore never covers the gutter.
                Browser.RelativeLineNumber {
                    rowIndex: delegate.index
                    cursorIndex: root.controller.cursorRow
                    x: -(root.lineNumberGutterWidth + root.listInset)
                    width: root.lineNumberGutterWidth
                    height: delegate.height
                }

                filenameContent: RowLayout {
                    spacing: 0
                    Browser.FileTypeIcon {
                        objectName: "iconColumnField"
                        iconName: delegate.iconName
                        selectedForeground: delegate.selected ? delegate.contentForeground : undefined
                        isDirectory: delegate.isDir
                        extent: root.iconColumnWidth
                        preferLogicalSize: true
                        failureCache: IconFallbacks
                        folderFallback: "qrc:/qt/qml/HolonightFiles/icons/folder-fallback.svg"
                        fileFallback: "qrc:/qt/qml/HolonightFiles/icons/generic-file-fallback.svg"
                        Layout.minimumWidth: root.iconColumnWidth
                        Layout.preferredWidth: root.iconColumnWidth
                        Layout.maximumWidth: root.iconColumnWidth
                        Layout.leftMargin: root.cellPadding
                        Layout.fillHeight: true
                    }
                    Item {
                        objectName: "nameColumnField"
                        Layout.fillWidth: true
                        Layout.leftMargin: root.columnSpacing
                        Layout.rightMargin: root.cellPadding
                        implicitHeight: filenameRuns.implicitHeight
                        clip: true
                        Row {
                            id: filenameRuns
                            width: Math.max(0, parent.width - (statErrorIndicator.active ? statErrorIndicator.width + root.columnSpacing : 0))
                            clip: true
                            Repeater {
                                model: {
                                    const positions = root.controller.vim.currentMode === VimModeController.Search && root.controller.cursorRow === delegate.index ? root.controller.vim.searchMatchPositions : [];
                                    const runs = [];
                                    for (let i = 0; i < delegate.name.length; ++i) {
                                        const matched = positions.indexOf(i) !== -1;
                                        if (runs.length && runs[runs.length - 1].matched === matched)
                                            runs[runs.length - 1].text += delegate.name[i];
                                        else
                                            runs.push({
                                                text: delegate.name[i],
                                                matched: matched
                                            });
                                    }
                                    return runs;
                                }
                                HnLabel {
                                    required property var modelData
                                    objectName: "filenameRun"
                                    role: HnTypographyRole.Body
                                    rawText: modelData.text
                                    textFormat: Text.PlainText
                                    font.underline: delegate.selected && modelData.matched && delegate.typeWeight === Font.Bold
                                    color: !delegate.selected && modelData.matched ? HoloniightPalette.accentCyan : delegate.typeColor
                                    font.weight: modelData.matched ? Font.Bold : delegate.typeWeight
                                    // Italic tracks isSymlink alone, never the search match state
                                    // (REQ-F-009): a symlink's name stays italic in every run.
                                    font.italic: delegate.typeItalic
                                    Accessible.ignored: true
                                }
                            }
                        }
                        Loader {
                            id: statErrorIndicator
                            objectName: "statErrorIndicator"
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            active: delegate.statFailed
                            visible: active
                            sourceComponent: errorIndicator
                        }
                    }
                }

                Component {
                    id: errorIndicator

                    HnStatusIndicator {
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
                onClicked: if (!rowDrag.active)
                    root.controller.selectEntry(delegate.index, selectionTap.pressModifiers)
                onDoubleClicked: root.controller.activateEntry(delegate.index)

                // INSERT-mode inline rename/create editor (SPEC.md REQ-F-006 through REQ-F-017): an
                // opaque-background TextField overlaid on this delegate, covering its label, rather
                // than a separate floating popup — it scrolls/clips with the delegate for free
                // (docs/sdd/vim-modal-editing/DESIGN.md).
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
        anchors.fill: listArea
        clip: true
        controller: root.controller
        enabled: root.controller.transfersEnabled
        function updateTarget(): void {
            const point = listView.mapFromItem(dropArea, position.x, position.y);
            targetRow = listView.indexAt(point.x + listView.contentX, point.y + listView.contentY);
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
            id: rowOutline
            readonly property var target: dropArea.targetRow >= 0 ? listView.itemAtIndex(dropArea.targetRow) : null
            visible: dropArea.hovering && target !== null && root.controller.dropDestination(dropArea.targetRow) !== root.controller.currentPath
            x: listView.x
            y: target ? target.y - listView.contentY : 0
            width: listView.width
            height: target ? target.height : 0
            color: "transparent"
            border.width: 2
            border.color: dropArea.action === Qt.IgnoreAction ? HoloniightPalette.textMuted : HoloniightPalette.selectionIndicator
            Rectangle {
                objectName: "selectedDropEdge"
                anchors.fill: parent
                anchors.margins: rowOutline.border.width
                visible: dropArea.action !== Qt.IgnoreAction && rowOutline.target !== null && rowOutline.target.selected
                color: "transparent"
                border.color: HoloniightPalette.onPrimary
            }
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
        objectName: "directoryErrorState"
        anchors.centerIn: parent
        visible: root.controller && root.controller.directoryError.length > 0
        titleText: qsTr("Can't open this folder")
        descriptionText: root.controller ? root.controller.directoryError : ""
    }
}
