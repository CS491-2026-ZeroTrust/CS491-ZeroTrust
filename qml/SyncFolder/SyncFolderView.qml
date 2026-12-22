import QtQuick
import QtQuick.Controls
import ChatInterface

Rectangle {
    id: syncView

    required property Theme theme
    property var appBackend: null

    property bool isGroup: false
    property string chatId: ""
    property string chatName: ""

    property var collapsed: ({})
    readonly property int sizeWidth: 90
    readonly property int dateWidth: 120

    readonly property var filesModel: (appBackend && typeof appBackend.syncFilesFor === "function")
                                      ? appBackend.syncFilesFor(isGroup, chatId) : sampleFiles

    readonly property int conflictCount: {
        if (!filesModel || typeof filesModel.get !== "function")
            return 0
        let n = 0
        for (let i = 0; i < fileList.count; i++)
            if (filesModel.get(i).status === "conflict")
                n++
        return n
    }

    signal backRequested()

    color: theme.bg

    component Glyph: ToolButton {
        width: 14
        height: 14
        anchors.verticalCenter: parent.verticalCenter
        enabled: false
        hoverEnabled: false
        padding: 0
        icon.width: 14
        icon.height: 14
        background: Item {}
    }

    function toggle(path) {
        const next = Object.assign({}, collapsed)
        if (next[path])
            delete next[path]
        else
            next[path] = true
        collapsed = next
    }

    function isHidden(path) {
        for (const key in collapsed)
            if (path.startsWith(key + "/"))
                return true
        return false
    }

    function statusIcon(status) {
        return status === "synced" ? "icons/synced.svg"
             : status === "syncing" ? "icons/syncing.svg"
             : status === "conflict" ? "icons/conflict.svg" : ""
    }

    function statusColor(status) {
        return status === "conflict" ? theme.danger : (status === "syncing" ? theme.warn : theme.live)
    }

    ListModel {
        id: sampleFiles
        ListElement { path: "Shared"; name: "Shared"; depth: 0; isDir: true; size: ""; modified: ""; synced: ""; status: "" }
        ListElement { path: "Shared/builds"; name: "builds"; depth: 1; isDir: true; size: ""; modified: ""; synced: ""; status: "" }
        ListElement { path: "Shared/builds/app-0.4.2.zip"; name: "app-0.4.2.zip"; depth: 2; isDir: false; size: "48.2 MB"; modified: "18 Dec, 09:14"; synced: ""; status: "syncing" }
        ListElement { path: "Shared/builds/build.log"; name: "build.log"; depth: 2; isDir: false; size: "126 KB"; modified: "18 Dec, 08:57"; synced: "18 Dec, 08:58"; status: "synced" }
        ListElement { path: "Shared/designs"; name: "designs"; depth: 1; isDir: true; size: ""; modified: ""; synced: ""; status: "" }
        ListElement { path: "Shared/designs/dashboard.fig"; name: "dashboard.fig"; depth: 2; isDir: false; size: "3.4 MB"; modified: "17 Dec, 16:40"; synced: "16 Dec, 11:02"; status: "conflict" }
        ListElement { path: "Shared/designs/icons.svg"; name: "icons.svg"; depth: 2; isDir: false; size: "18 KB"; modified: "15 Dec, 10:21"; synced: "15 Dec, 10:22"; status: "synced" }
        ListElement { path: "Shared/notes.md"; name: "notes.md"; depth: 1; isDir: false; size: "4 KB"; modified: "14 Dec, 19:05"; synced: "14 Dec, 19:05"; status: "synced" }
    }

    Item {
        id: headerBar
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 56

        Row {
            anchors.left: parent.left
            anchors.leftMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            spacing: 10

            Button {
                id: backBtn
                height: 32
                hoverEnabled: true
                leftPadding: 12
                rightPadding: 12
                onClicked: syncView.backRequested()

                HoverHandler {
                    cursorShape: Qt.PointingHandCursor
                }

                background: Rectangle {
                    radius: 6
                    color: backBtn.down ? syncView.theme.sel
                         : (backBtn.hovered ? syncView.theme.hover : syncView.theme.surface)
                    border.width: 1
                    border.color: syncView.theme.line
                }

                contentItem: Text {
                    verticalAlignment: Text.AlignVCenter
                    text: qsTr("Back to chat")
                    color: syncView.theme.fg
                    font.pixelSize: 13
                }
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: syncView.chatName
                textFormat: Text.PlainText
                color: syncView.theme.fg
                font.pixelSize: 14
                font.weight: Font.DemiBold
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: syncView.isGroup ? qsTr("Group") : syncView.theme.shortHash(syncView.chatId)
                color: syncView.theme.mute
                font.family: syncView.isGroup ? Qt.application.font.family : syncView.theme.monoFamily
                font.pixelSize: 12
            }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: syncView.theme.line
        }
    }

    Row {
        id: columnHeader
        anchors.top: headerBar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        height: 32

        Repeater {
            model: [qsTr("Name"), qsTr("Size"), qsTr("Modified"), qsTr("Synchronized")]

            delegate: Text {
                width: index === 0 ? columnHeader.width - syncView.sizeWidth - 2 * syncView.dateWidth
                     : (index === 1 ? syncView.sizeWidth : syncView.dateWidth)
                anchors.verticalCenter: parent.verticalCenter
                text: modelData
                color: syncView.theme.mute
                font.pixelSize: 12
            }
        }
    }

    ListView {
        id: fileList
        anchors.top: columnHeader.bottom
        anchors.bottom: footerBar.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        bottomMargin: 8
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: syncView.filesModel

        ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
        }

        delegate: Rectangle {
            id: fileRow

            readonly property string itemPath: model.path !== undefined ? String(model.path) : ""
            readonly property bool itemDir: model.isDir !== undefined ? Boolean(model.isDir) : false
            readonly property string itemStatus: model.status !== undefined ? String(model.status) : ""
            readonly property bool isCollapsed: syncView.collapsed[itemPath] === true

            width: fileList.width
            height: syncView.isHidden(itemPath) ? 0 : 30
            visible: height > 0
            radius: 6
            color: rowHover.hovered ? syncView.theme.hover : "transparent"

            HoverHandler {
                id: rowHover
                cursorShape: fileRow.itemDir ? Qt.PointingHandCursor : Qt.ArrowCursor
            }

            TapHandler {
                enabled: fileRow.itemDir
                onTapped: syncView.toggle(fileRow.itemPath)
            }

            Row {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8

                Item {
                    width: parent.width - syncView.sizeWidth - 2 * syncView.dateWidth
                    height: parent.height
                    clip: true

                    Row {
                        anchors.verticalCenter: parent.verticalCenter
                        leftPadding: model.depth * 18
                        spacing: 6

                        Glyph {
                            rotation: fileRow.isCollapsed ? -90 : 0
                            icon.source: fileRow.itemDir ? "icons/chevron.svg" : syncView.statusIcon(fileRow.itemStatus)
                            icon.color: fileRow.itemDir ? syncView.theme.mute : syncView.statusColor(fileRow.itemStatus)
                        }

                        Glyph {
                            icon.source: fileRow.itemDir ? "icons/folder.svg" : "icons/file.svg"
                            icon.color: fileRow.itemDir ? syncView.theme.acc : syncView.theme.mute
                        }

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: model.name
                            color: syncView.theme.fg
                            font.pixelSize: 13
                        }
                    }
                }

                Text {
                    width: syncView.sizeWidth
                    anchors.verticalCenter: parent.verticalCenter
                    text: model.size
                    color: syncView.theme.mute
                    font.pixelSize: 12
                }

                Text {
                    width: syncView.dateWidth
                    anchors.verticalCenter: parent.verticalCenter
                    text: model.modified
                    color: syncView.theme.mute
                    font.pixelSize: 12
                }

                Text {
                    width: syncView.dateWidth
                    anchors.verticalCenter: parent.verticalCenter
                    text: fileRow.itemStatus === "syncing" ? qsTr("Syncing now") : model.synced
                    color: fileRow.itemStatus === "syncing" ? syncView.theme.warn : syncView.theme.mute
                    font.pixelSize: 12
                }
            }
        }

        Text {
            anchors.centerIn: parent
            visible: fileList.count === 0
            text: qsTr("Nothing shared in this folder yet.")
            color: syncView.theme.mute
            font.pixelSize: 13
        }
    }

    Rectangle {
        id: footerBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 36
        color: syncView.theme.side

        Rectangle {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: 1
            color: syncView.theme.line
        }

        Row {
            anchors.left: parent.left
            anchors.leftMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            spacing: 8

            Glyph {
                icon.source: syncView.conflictCount > 0 ? "icons/conflict.svg" : "icons/synced.svg"
                icon.color: syncView.conflictCount > 0 ? syncView.theme.danger : syncView.theme.live
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: syncView.conflictCount === 0 ? qsTr("Everything is in sync")
                    : (syncView.conflictCount === 1 ? qsTr("1 conflict") : qsTr("%1 conflicts").arg(syncView.conflictCount))
                color: syncView.theme.fg
                font.pixelSize: 13
            }
        }
    }
}
