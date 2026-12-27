pragma ComponentBehavior: Bound

import QtQuick
import Holonight.FileBrowser as Browser
import Holonight.Core
import Holonight.Controls

// Content-sized: SidebarPanel's Flickable scrolls Places and Devices together (device-actions
// REQ-F-030, REQ-F-033), and its SidebarNavigator owns the keyboard cursor (REQ-F-049).
Item {
    id: root

    required property DirectoryController controller
    // True while the sidebar holds keyboard focus, which is when the cursor row is outlined.
    property bool keyboardFocus: false
    readonly property real inset: HnMetrics.internalSpacing(HnControlSize.Normal)
    readonly property bool activationEnabled: root.controller.sidebarActivationEnabled
    readonly property SidebarNavigator navigator: root.controller.sidebarNavigator
    signal bookmarkMenu(string path, point position, bool up, bool down)
    function menuAtCursor(): void {
        const row = placeList.itemAtIndex(root.navigator.index) as PlaceRow;
        if (row && row.origin === PlacesModel.Bookmark)
            row.showMenu(row.mapToItem(null, row.width / 2, row.height));
        else
            root.bookmarkMenu("", heading.mapToItem(null, 0, heading.height), false, false);
    }

    readonly property alias list: placeList

    implicitHeight: placeList.y + placeList.height + root.inset

    // Include the theme revision in the binding so a live theme change repeats the lookup.
    function placeIcon(name: string, revision: int): string {
        const symbolic = name + "-symbolic";
        return IconFallbacks.hasThemeIcon(symbolic) ? symbolic : name;
    }

    function gapBefore(index: int): real {
        return root.navigator.startsPlaceGroup(index) ? HnMetrics.internalSpacing(HnControlSize.Compact) : 0;
    }

    function activateRow(index: int): void {
        const place = placeList.itemAtIndex(index) as PlaceRow;
        if (place)
            place.activate();
    }

    HnLabel {
        id: heading
        objectName: "placesHeading"
        x: root.inset + HnMetrics.horizontalPadding(HnControlSize.Compact)
        y: root.inset
        width: root.width - 2 * x
        rawText: qsTr("Places")
        TapHandler {
            acceptedButtons: Qt.RightButton
            onTapped: eventPoint => root.bookmarkMenu("", eventPoint.scenePosition, false, false)
        }
        role: HnTypographyRole.Caption
        color: HoloniightPalette.textMuted
    }

    Browser.PlacesListing {
        id: placeList
        objectName: "placesListView"
        x: root.inset
        y: heading.y + heading.height + root.inset
        width: root.width - 2 * root.inset
        height: contentHeight
        interactive: false
        enabled: root.activationEnabled
        keyNavigationEnabled: false
        currentIndex: root.navigator.section === SidebarNavigator.Places ? root.navigator.index : -1
        model: root.controller.places
        spacing: 0

        delegate: PlaceRow {}
    }

    component PlaceRow: Item {
        id: row
        required property int index
        required property string name
        required property string path
        required property string iconName
        required property int origin
        required property int status
        required property bool startsBookmarks
        function showMenu(position: point): void {
            root.bookmarkMenu(row.path, position, !row.startsBookmarks, row.index < placeList.count - 2);
        }
        TapHandler {
            acceptedButtons: Qt.RightButton
            enabled: row.origin === PlacesModel.Bookmark
            onTapped: eventPoint => row.showMenu(eventPoint.scenePosition)
        }
        width: placeList.width
        // Keep the extra space outside the visible button and its keyboard ring.
        readonly property real extraGap: root.gapBefore(row.index)
        height: button.implicitHeight + row.extraGap

        readonly property bool isCursor: root.navigator.section === SidebarNavigator.Places && root.navigator.index === row.index

        function activate(): void {
            if (!root.activationEnabled)
                return;
            root.navigator.setCursor(SidebarNavigator.Places, row.index);
            if (row.origin === PlacesModel.Bookmark)
                root.controller.activateBookmark(row.index);
            else
                root.controller.open(row.path);
        }

        HnListDelegate {
            id: button
            objectName: "placeDelegate"
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            opacity: row.status === PlacesModel.Unavailable ? 0.5 : 1.0
            title: row.name
            sizeRole: HnControlSize.Xs
            focusPolicy: Qt.NoFocus
            highlighted: root.controller.trashView ? row.origin === PlacesModel.Trash : root.controller.currentPath === row.path
            leadingContentAlignment: Qt.AlignVCenter
            onClicked: row.activate()
            Accessible.description: row.status === PlacesModel.Unavailable ? qsTr("unavailable") : ""
            leadingContent: Item {
                implicitWidth: HnMetrics.iconSize(HnControlSize.Compact)
                implicitHeight: implicitWidth
                HnIcon {
                    id: themeIcon
                    objectName: "placeThemeIcon"
                    anchors.centerIn: parent
                    size: parent.implicitWidth
                    name: root.placeIcon(row.iconName, HnIconProvider.themeRevision)
                    rendering: name.endsWith("-symbolic") ? HnIcon.Semantic : HnIcon.Original
                    normalColor: button.contentForeground
                    visible: !hasError
                }
                HnIcon {
                    objectName: "placeFallbackIcon"
                    anchors.centerIn: parent
                    size: parent.implicitWidth
                    normalColor: button.contentForeground
                    source: themeIcon.hasError ? "qrc:/qt/qml/HolonightFiles/icons/folder-fallback.svg" : ""
                    visible: themeIcon.hasError
                }
            }
            trailingContent: row.status === PlacesModel.Unavailable ? warningBadge : null
        }
        Component {
            id: warningBadge
            Item {
                implicitWidth: HnMetrics.iconSize(HnControlSize.Compact)
                implicitHeight: implicitWidth
                HnIcon {
                    id: warningThemeIcon
                    objectName: "placeWarningThemeIcon"
                    anchors.centerIn: parent
                    size: parent.implicitWidth
                    source: "image://icon/dialog-warning?revision=" + HnAppearance.revision + "&logicalSize=" + warningThemeIcon.size
                    rendering: HnIcon.Original
                    visible: !hasError
                }
                HnIcon {
                    objectName: "placeWarningFallbackIcon"
                    anchors.centerIn: parent
                    size: parent.implicitWidth
                    source: warningThemeIcon.hasError ? "qrc:/qt/qml/HolonightFiles/icons/warning-fallback.svg" : ""
                    visible: warningThemeIcon.hasError
                }
            }
        }
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: button.height
            color: "transparent"
            radius: HnAppearance.roundedRadius(HnSurfaceRole.Control, width, height, HnAppearance.revision)
            border.width: HnMetrics.focusBorderWidth
            border.color: HoloniightPalette.borderFocus
            visible: root.keyboardFocus && row.isCursor
            Accessible.ignored: true
        }
    }
}
