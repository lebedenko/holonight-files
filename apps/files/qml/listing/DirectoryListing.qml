pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: root
    required property DirectoryController controller
    signal contextRequested(int row, point position)
    readonly property ListPresentation listItem: presentation.item as ListPresentation
    readonly property IconPresentation iconItem: presentation.item as IconPresentation
    readonly property bool dragging: listItem ? listItem.dragging : iconItem ? iconItem.dragging : false
    function menuAnchor(): point {
        return listItem ? listItem.menuAnchor() : iconItem ? iconItem.menuAnchor() : Qt.point(0, 0);
    }
    function focusListing(): void {
        if (listItem)
            listItem.focusListing();
        else if (iconItem)
            iconItem.focusListing();
    }
    Loader {
        id: presentation
        anchors.fill: parent
        sourceComponent: root.controller.iconView ? icons : list
    }
    Component {
        id: list
        ListPresentation {
            controller: root.controller
            onContextRequested: (row, position) => root.contextRequested(row, position)
        }
    }
    Component {
        id: icons
        IconPresentation {
            controller: root.controller
            onContextRequested: (row, position) => root.contextRequested(row, position)
        }
    }
}
