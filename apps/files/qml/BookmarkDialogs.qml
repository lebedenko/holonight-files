pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Holonight.Core
import Holonight.Controls

Item {
    id: root
    required property BookmarkEditor editor
    readonly property bool active: form.visible || review.visible
    signal dismissed

    Connections {
        target: root.editor
        function onEditRequested(action: int, path: string, name: string): void {
            form.operation = action;
            destination.text = path;
            displayName.text = name;
            form.error = "";
            form.open();
        }
        function onConflict(original: string, external: string, pending: string): void {
            review.conflict = true;
            review.title = qsTr("Bookmarks changed on disk");
            details.text = qsTr("Original\n%1\n\nOn disk\n%2\n\nYour changes\n%3").arg(original).arg(external).arg(pending);
            review.open();
        }
        function onFailed(message: string): void {
            review.conflict = false;
            review.title = qsTr("Bookmark save failed");
            details.text = message;
            review.open();
        }
    }

    component Sheet: Controls.Dialog {
        id: sheet
        parent: Controls.Overlay.overlay
        anchors.centerIn: parent
        modal: true
        focus: true
        closePolicy: Controls.Popup.CloseOnEscape
        width: Math.min(460, root.width - 24)
        padding: HnMetrics.internalSpacing(HnControlSize.Large)
        onRejected: root.editor.cancel()
        onClosed: Qt.callLater(root.dismissed)
        header: HnLabel {
            padding: sheet.padding
            rawText: sheet.title
            role: HnTypographyRole.Title
        }
        background: HnSurfaceFrame {
            surfaceRole: HnSurfaceRole.Popup
            fillColor: HoloniightPalette.surfaceRaised
            borderColor: HoloniightPalette.borderFocus
        }
    }

    Sheet {
        id: form
        objectName: "bookmarkDialog"
        property int operation
        property string error
        title: operation === BookmarkEditor.Add ? qsTr("Add Bookmark") : operation === BookmarkEditor.Rename ? qsTr("Rename Bookmark") : qsTr("Edit Bookmark")
        onOpened: {
            const field = destination.readOnly ? displayName : destination;
            field.forceActiveFocus(Qt.TabFocusReason);
            field.selectAll();
        }
        function save(): void {
            error = root.editor.submit(destination.text, displayName.text);
            if (!error)
                close();
        }
        contentItem: ColumnLayout {
            Controls.TextField {
                id: destination
                objectName: "bookmarkPath"
                Layout.fillWidth: true
                placeholderText: qsTr("Folder path")
                Accessible.name: placeholderText
                readOnly: form.operation === BookmarkEditor.Rename
                onAccepted: form.save()
            }
            Controls.TextField {
                id: displayName
                objectName: "bookmarkName"
                Layout.fillWidth: true
                placeholderText: qsTr("Display name (optional)")
                Accessible.name: placeholderText
                onAccepted: form.save()
            }
            HnLabel {
                Layout.fillWidth: true
                visible: form.error.length > 0
                rawText: form.error
                wrapMode: Text.Wrap
                color: HoloniightPalette.error
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                Controls.Button {
                    text: qsTr("Cancel")
                    onClicked: form.reject()
                }
                Controls.Button {
                    text: qsTr("Save")
                    highlighted: true
                    onClicked: form.save()
                }
            }
        }
    }

    Sheet {
        id: review
        objectName: "bookmarkReview"
        property bool conflict
        contentItem: ColumnLayout {
            Controls.ScrollView {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(320, root.height - 152)
                clip: true
                Controls.TextArea {
                    id: details
                    readOnly: true
                    textFormat: TextEdit.PlainText
                    wrapMode: TextEdit.Wrap
                    Accessible.name: review.title
                }
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                Controls.Button {
                    text: qsTr("Cancel")
                    onClicked: review.reject()
                }
                Controls.Button {
                    visible: review.conflict
                    text: qsTr("Reload from Disk")
                    onClicked: {
                        review.close();
                        root.editor.reloadDisk();
                    }
                }
                Controls.Button {
                    text: review.conflict ? qsTr("Keep Mine") : qsTr("Retry")
                    onClicked: {
                        review.close();
                        if (review.conflict)
                            root.editor.keepMine();
                        else
                            root.editor.retry();
                    }
                }
            }
        }
    }
}
