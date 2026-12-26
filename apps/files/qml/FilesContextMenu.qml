pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import Holonight.Core
import Holonight.Controls

Item {
    id: root
    required property DirectoryController controller
    required property TrashView trash
    required property bool allowed
    property int token: 0
    property int trashRevision: -1
    property int trashRow: -1
    readonly property bool active: entry.visible || multiple.visible || background.visible || trashEntry.visible || trashBackground.visible
    readonly property bool rangeSelection: controller.vim.currentMode === VimModeController.Visual || controller.vim.currentMode === VimModeController.Mark
    signal dismissed

    function show(row: int, position: point, keyboard: bool): void {
        if (!allowed || active)
            return;
        if (controller.trashView) {
            trashRow = keyboard ? trash.currentRow : row;
            trash.currentRow = trashRow;
            trashRevision = trash.revision;
            (trashRow < 0 ? trashBackground : trashEntry).popup(position);
            return;
        }
        const source = keyboard ? DirectoryController.Keyboard : row < 0 ? DirectoryController.Background : DirectoryController.Entry;
        token = controller.beginContext(source, row);
        if (token === 0)
            return;
        const count = controller.contextCount;
        (count === 0 ? background : count === 1 ? entry : multiple).popup(position);
    }

    function dismissAll(): void {
        entry.dismiss();
        multiple.dismiss();
        background.dismiss();
        trashEntry.dismiss();
        trashBackground.dismiss();
    }

    onAllowedChanged: if (!allowed && active)
        dismissAll()

    Connections {
        target: root.controller
        function onContextChanged(): void {
            if (root.controller.contextCount < 0 && root.token !== 0)
                root.dismissAll();
        }
        function onLocationChanged(): void {
            root.dismissAll();
        }
    }
    Connections {
        target: root.trash
        function onRevisionChanged(): void {
            if (trashEntry.visible || trashBackground.visible)
                root.dismissAll();
        }
        function onCurrentRowChanged(): void {
            if (trashEntry.visible || trashBackground.visible)
                root.dismissAll();
        }
    }

    component PopupMenu: Controls.Menu {
        parent: root
        modal: true
        margins: HnMetrics.internalSpacing(HnControlSize.Compact)
        popupType: Controls.Popup.Item
        width: Math.min(root.width - 2 * margins, Math.max(implicitWidth, widestItem + leftPadding + rightPadding))
        readonly property real widestItem: {
            let widest = 0;
            for (let index = 0; index < count; ++index)
                widest = Math.max(widest, itemAt(index)?.implicitWidth ?? 0);
            return widest;
        }
        onClosed: {
            // A MenuItem may emit triggered after its popup begins closing.
            const previous = root.token;
            Qt.callLater(() => {
                root.controller.cancelContext(previous);
                if (!root.active)
                    root.dismissed();
            });
        }
    }
    component Command: Controls.MenuItem {
        required property int command
        required property string label
        property string hint: ""
        text: hint ? label + "\t" + hint : label
        Accessible.name: label
        onTriggered: if (root.allowed)
            root.controller.invokeContextAction(root.token, command)
    }
    component CutItem: Command {
        command: DirectoryController.Cut
        label: qsTr("Cut")
        hint: root.rangeSelection ? "d" : "dd"
        icon.name: "edit-cut"
    }
    component CopyItem: Command {
        command: DirectoryController.Copy
        label: qsTr("Copy")
        hint: root.rangeSelection ? "y" : "yy"
        icon.name: "edit-copy"
    }
    component MoveToTrashItem: Command {
        command: DirectoryController.MoveToTrash
        label: qsTr("Move to Trash")
        hint: "D"
        icon.name: "user-trash"
    }
    PopupMenu {
        id: entry
        objectName: "entryContextMenu"
        Command {
            command: DirectoryController.Open
            label: qsTr("Open")
            hint: qsTr("Enter")
            icon.name: "document-open"
        }
        Command {
            command: DirectoryController.QuickLook
            label: qsTr("Quick Look")
            hint: root.rangeSelection ? "" : qsTr("Space")
            icon.name: "document-preview"
            visible: root.controller.contextPreview
            enabled: visible
            height: visible ? implicitHeight : 0
        }
        Controls.MenuSeparator {}
        CutItem {}
        CopyItem {}
        Command {
            command: DirectoryController.CopyPath
            label: qsTr("Copy Path")
            hint: "Ctrl+Shift+C"
            icon.name: "edit-copy"
        }
        Controls.MenuSeparator {}
        Command {
            command: DirectoryController.Rename
            label: qsTr("Rename")
            hint: root.rangeSelection ? "" : "i"
            icon.name: "edit-rename"
        }
        Controls.MenuSeparator {}
        MoveToTrashItem {}
    }
    PopupMenu {
        id: multiple
        objectName: "selectionContextMenu"
        CutItem {}
        CopyItem {}
        Controls.MenuSeparator {}
        MoveToTrashItem {}
    }
    PopupMenu {
        id: background
        objectName: "directoryContextMenu"
        Command {
            command: DirectoryController.NewFolder
            label: qsTr("New Folder")
            icon.name: "folder-new"
        }
        Command {
            command: DirectoryController.NewFile
            label: qsTr("New File")
            icon.name: "document-new"
        }
        Controls.MenuSeparator {}
        Command {
            command: DirectoryController.Paste
            label: qsTr("Paste")
            hint: "p"
            enabled: root.controller.hasClipboardFiles
            icon.name: "edit-paste"
        }
        Controls.MenuSeparator {}
        Command {
            command: DirectoryController.ShowHidden
            label: qsTr("Show Hidden Files")
            hint: HnInputPreferences.vimNavigation ? "." : "Ctrl+H"
            checkable: true
            checked: root.controller.listing.hiddenVisible
        }
        Command {
            command: DirectoryController.ReverseSort
            label: qsTr("Reverse Name Sort")
            hint: "s"
            checkable: true
            checked: root.controller.listing.sortDescending
        }
        Controls.Menu {
            title: qsTr("View")
            Command {
                command: DirectoryController.ListView
                label: qsTr("List")
                checkable: true
                checked: !root.controller.iconView
            }
            Command {
                command: DirectoryController.GridView
                label: qsTr("Grid")
                checkable: true
                checked: root.controller.iconView
            }
        }
    }
    readonly property bool trashReady: allowed && controller.trashView && trash.ready && trashRevision === trash.revision && trashRow === trash.currentRow
    PopupMenu {
        id: trashEntry
        objectName: "trashEntryContextMenu"
        Controls.MenuItem {
            text: qsTr("Restore")
            icon.name: "edit-undo"
            enabled: root.trashReady
            onTriggered: if (root.trashReady)
                root.trash.restore()
        }
        Controls.MenuItem {
            text: qsTr("Restore To…")
            icon.name: "folder-open"
            enabled: root.trashReady
            onTriggered: if (root.trashReady)
                root.trash.restoreTo()
        }
        Controls.MenuSeparator {}
        Controls.MenuItem {
            text: qsTr("Delete Permanently")
            icon.name: "edit-delete"
            enabled: root.trashReady
            onTriggered: if (root.trashReady)
                root.trash.removeEntry()
        }
    }
    PopupMenu {
        id: trashBackground
        objectName: "trashBackgroundContextMenu"
        Controls.MenuItem {
            text: qsTr("Empty Trash")
            icon.name: "user-trash"
            enabled: root.trashReady && root.trash.canEmpty
            onTriggered: if (root.trashReady)
                root.trash.empty()
        }
    }
}
