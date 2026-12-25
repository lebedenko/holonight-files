pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Holonight.Core
import Holonight.Controls

// The presentation model chooses one removal action per row and owns drive expansion.
Item {
    id: root
    required property DirectoryController controller
    // True while the sidebar holds keyboard focus, which is when the cursor row is outlined.
    property bool keyboardFocus: false
    readonly property real inset: HnMetrics.internalSpacing(HnControlSize.Normal)
    readonly property bool activationEnabled: root.controller.sidebarActivationEnabled
    readonly property SidebarNavigator navigator: root.controller.sidebarNavigator
    // Operation errors go to the window status bar, not here (REQ-F-029).
    readonly property bool hasContent: deviceList.count > 0
    readonly property alias list: deviceList

    implicitHeight: deviceList.y + deviceList.height + root.inset

    // Explicit arguments keep the metadata and theme dependencies in compiled bindings.
    function iconForDrive(driveId: string, revision: int, theme: string, fallback: string): string {
        return root.controller.driveIconName(driveId);
    }

    function removalIcon(symbol: string, revision: int): string {
        return IconFallbacks.hasThemeIcon(symbol) ? symbol : "";
    }

    function activateRow(index: int): void {
        const row = deviceList.itemAtIndex(index) as DeviceRow;
        if (row && root.activationEnabled)
            root.controller.sidebarDevices.activate(row.targetId);
    }
    function removeRow(index: int): void {
        const row = deviceList.itemAtIndex(index) as DeviceRow;
        if (row && root.activationEnabled)
            root.controller.sidebarDevices.remove(row.targetId);
    }

    HnLabel {
        id: heading
        objectName: "devicesHeading"
        x: root.inset + HnMetrics.horizontalPadding(HnControlSize.Compact)
        y: root.inset
        rawText: qsTr("Devices")
        role: HnTypographyRole.Caption
        color: HoloniightPalette.textMuted
    }
    ListView {
        id: deviceList
        objectName: "devicesListView"
        x: root.inset
        y: heading.y + heading.height + root.inset
        width: root.width - 2 * root.inset
        height: contentHeight
        interactive: false
        keyNavigationEnabled: false
        currentIndex: root.navigator.section === SidebarNavigator.Devices ? root.navigator.index : -1
        model: root.controller.sidebarDevices
        spacing: HnMetrics.internalSpacing(HnControlSize.Compact)
        delegate: DeviceRow {}
    }

    component DeviceRow: Item {
        id: row
        required property int index
        required property string targetId
        required property string name
        required property string stateText
        required property string driveId
        required property int removalVerb
        required property string removalLabel
        required property bool groupedPartition
        required property bool driveHeader
        required property bool expanded
        required property bool busy
        required property bool canActivate
        required property bool capacityValid
        required property real capacityFraction
        required property string capacityText
        readonly property bool isCursor: root.navigator.section === SidebarNavigator.Devices && root.navigator.index === row.index
        readonly property real padding: HnMetrics.horizontalPadding(HnControlSize.Compact)

        width: deviceList.width
        implicitHeight: body.height

        Item {
            id: body
            objectName: "deviceRowBody"
            width: row.width
            height: Math.max(columns.implicitHeight, HnMetrics.controlHeight(HnControlSize.Compact)) + HnMetrics.internalSpacing(HnControlSize.Compact)
            Accessible.role: Accessible.Button
            Accessible.name: row.name
            Accessible.description: row.driveHeader ? "" : row.capacityValid ? row.capacityText : row.stateText
            Accessible.expandable: row.driveHeader
            Accessible.expanded: row.expanded
            Accessible.onPressAction: root.activateRow(row.index)

            Rectangle {
                anchors.fill: parent
                radius: HnAppearance.roundedRadius(HnSurfaceRole.Control, width, height, HnAppearance.revision)
                color: activation.containsMouse && activation.enabled ? HoloniightPalette.surfaceHover : "transparent"
                border.width: root.keyboardFocus && row.isCursor ? HnMetrics.focusBorderWidth : 0
                border.color: HoloniightPalette.borderFocus
            }
            // Below the columns, so a click on the removal control never also activates the row.
            MouseArea {
                id: activation
                objectName: "deviceActivationArea"
                anchors.fill: parent
                hoverEnabled: true
                enabled: row.canActivate && root.activationEnabled
                onClicked: {
                    root.navigator.setCursor(SidebarNavigator.Devices, row.index);
                    root.controller.sidebarDevices.activate(row.targetId);
                }
            }

            // Three columns separated by spacing alone (REQ-F-034).
            RowLayout {
                id: columns
                objectName: "deviceColumns"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: row.padding + (row.groupedPartition ? root.inset : 0)
                anchors.rightMargin: HnMetrics.internalSpacing(HnControlSize.Compact)
                spacing: HnMetrics.internalSpacing(HnControlSize.Normal)

                // Render the detailed device
                // artwork at the theme's 24-unit size and match the compact header arrows.
                Item {
                    id: iconSlot
                    objectName: "deviceIcon"
                    Layout.alignment: Qt.AlignVCenter
                    implicitWidth: HnMetrics.iconSize(HnControlSize.Hero)
                    implicitHeight: implicitWidth
                    HnIcon {
                        objectName: "driveChevron"
                        anchors.centerIn: parent
                        visible: row.driveHeader
                        size: HnMetrics.iconSize(HnControlSize.Compact)
                        name: visible ? "go-next" : ""
                        rotation: row.expanded ? 90 : 0
                    }
                    Item {
                        width: iconSlot.width
                        height: iconSlot.height
                        readonly property real dpr: Window.window ? Window.window.devicePixelRatio : 1
                        // Track every translation, including the scrolling content item.
                        // Start at the slot so our correction never feeds back into the binding.
                        readonly property point slotPosition: {
                            let left = 0;
                            let top = 0;
                            for (let item = iconSlot; item; item = item.parent) {
                                left += item.x;
                                top += item.y;
                            }
                            return Qt.point(left, top);
                        }
                        x: Math.round(slotPosition.x * dpr) / dpr - slotPosition.x
                        y: Math.round(slotPosition.y * dpr) / dpr - slotPosition.y

                        HnIcon {
                            id: themeIcon
                            objectName: "deviceThemeIcon"
                            anchors.centerIn: parent
                            size: iconSlot.implicitWidth
                            normalColor: HoloniightPalette.textPrimary
                            rendering: name.endsWith("-symbolic") ? HnIcon.Semantic : HnIcon.Original
                            name: row.driveHeader ? "" : root.iconForDrive(row.driveId, root.controller.driveIconRevision, HolonightTheme.iconTheme, HolonightTheme.fallbackIconTheme)
                            visible: name.length > 0 && !hasError
                        }
                        HnIcon {
                            objectName: "deviceFallbackIcon"
                            anchors.centerIn: parent
                            size: iconSlot.implicitWidth
                            normalColor: HoloniightPalette.textPrimary
                            source: visible ? "qrc:/qt/qml/HolonightFiles/icons/drive-fallback.svg" : ""
                            visible: !row.driveHeader && !themeIcon.visible
                        }
                    }
                }

                // Column 2: name, capacity bar, capacity text (REQ-F-038).
                ColumnLayout {
                    objectName: "deviceContent"
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    spacing: HnMetrics.internalSpacing(HnControlSize.Compact) / 2
                    HnLabel {
                        objectName: "deviceName"
                        Layout.fillWidth: true
                        rawText: row.name
                        elide: Text.ElideRight
                        opacity: row.canActivate || row.capacityValid ? 1 : 0.7
                    }
                    // Every row keeps the bar's slot, so mounted and unmounted rows are equally tall
                    // (REQ-F-043); without figures the caption shows the row's state instead.
                    CapacityBar {
                        objectName: "capacityBar"
                        visible: !row.driveHeader
                        Layout.fillWidth: true
                        opacity: row.capacityValid ? 1 : 0
                        fraction: row.capacityFraction
                    }
                    HnLabel {
                        id: caption
                        objectName: "capacityText"
                        HoverHandler {
                            id: captionHover
                        }
                        Controls.ToolTip.text: caption.rawText
                        Controls.ToolTip.visible: caption.truncated && captionHover.hovered
                        visible: !row.driveHeader
                        Layout.fillWidth: true
                        rawText: row.capacityValid ? row.capacityText : row.stateText
                        elide: Text.ElideRight
                        role: HnTypographyRole.Caption
                        color: HoloniightPalette.textMuted
                    }
                }

                // The verb determines both the artwork and the existing removal action.
                HnIconButton {
                    objectName: "deviceRemoveButton"
                    Layout.alignment: Qt.AlignVCenter
                    sizeRole: HnControlSize.Compact
                    visible: row.removalVerb !== DevicesModel.NoVerb
                    enabled: !row.busy && root.activationEnabled
                    focusPolicy: Qt.NoFocus
                    readonly property bool unmount: row.removalVerb === DevicesModel.Unmount
                    readonly property string symbol: unmount ? "media-unmount-symbolic" : "media-eject-symbolic"
                    readonly property string themeIconName: root.removalIcon(symbol, HnIconProvider.themeRevision)
                    icon.name: themeIconName
                    icon.source: themeIconName.length ? "" : unmount ? "qrc:/qt/qml/HolonightFiles/icons/unmount-fallback.svg" : "qrc:/qt/qml/HolonightFiles/icons/eject-fallback.svg"
                    Accessible.name: row.removalLabel
                    Controls.ToolTip.text: row.removalLabel
                    Controls.ToolTip.visible: hovered && enabled
                    onClicked: {
                        root.navigator.setCursor(SidebarNavigator.Devices, row.index);
                        root.controller.sidebarDevices.remove(row.targetId);
                    }
                }
            }
        }
    }
}
