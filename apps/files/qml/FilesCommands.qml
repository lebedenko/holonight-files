pragma ComponentBehavior: Bound

import Holonight.Core

HnCommandModel {
    id: root
    required property DirectoryController controller
    signal find(bool directoriesOnly)
    signal toggleFullscreen
    signal closeWindow

    HnCommand {
        commandId: "files.find"
        title: qsTr("Find File")
        aliases: ["ff"]
        shortcut: "ff"
        enabled: !root.controller.trashView
        onTriggered: root.find(false)
    }
    HnCommand {
        commandId: "files.change-directory"
        title: qsTr("Jump to Directory")
        aliases: ["cd"]
        shortcut: "cd"
        enabled: !root.controller.trashView
        onTriggered: root.find(true)
    }
    HnCommand {
        commandId: "files.toggle-hidden"
        title: qsTr("Toggle Hidden Files")
        aliases: ["hidden"]
        shortcut: HnInputPreferences.vimNavigation ? "." : "Ctrl+H"
        enabled: !root.controller.trashView
        onTriggered: root.controller.toggleHidden()
    }
    HnCommand {
        commandId: "files.toggle-fullscreen"
        title: qsTr("Toggle Fullscreen")
        aliases: ["fullscreen"]
        shortcut: "Ctrl+F"
        onTriggered: root.toggleFullscreen()
    }
    HnCommand {
        commandId: "files.close-window"
        title: qsTr("Close Window")
        aliases: ["q"]
        shortcut: "Q"
        onTriggered: root.closeWindow()
    }
}
