import QtQuick
import QtQuick.Controls

Rectangle {
    id: sidebar

    required property Theme theme
    property var usersModel: null
    property var groupsModel: null

    
    property bool selectedIsGroup: false
    property string selectedChatId: ""

    property string deviceName: ""
    property string userId: ""

    signal peerSelected(string uid, string name, bool online)
    signal groupSelected(string groupId, string name)

    signal addPeerClicked()

    signal createGroupClicked()

    signal toggleThemeClicked()

    width: 252
    color: theme.side

    Rectangle {
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        width: 1
        color: theme.line
    }

    Item {
        id: actionsBar
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.rightMargin: 1
        height: 100

        Column {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12

            anchors.topMargin: 10
            anchors.bottomMargin: 10
            spacing: 8

            
            Button {
                id: addPeerBtn
                width: parent.width
                height: 36

                hoverEnabled: true
                padding: 0
                onClicked: sidebar.addPeerClicked()

                HoverHandler {
                    cursorShape: Qt.PointingHandCursor
                }


                background: Rectangle {
                    radius: 6
                    color: addPeerBtn.down ? sidebar.theme.sel
                         : (addPeerBtn.hovered ? sidebar.theme.hover : sidebar.theme.surface)

                    border.width: 1
                    border.color: sidebar.theme.line
                }

                contentItem: Row {
                    anchors.centerIn: parent
                    spacing: 7

                    ToolButton {
                        anchors.verticalCenter: parent.verticalCenter
                        enabled: false
                        hoverEnabled: false
                        padding: 0

                        icon.source: "icons/user-plus.svg"
                        icon.width: 17
                        icon.height: 17
                        icon.color: sidebar.theme.acc

                        background: Item {}
                    }

                    
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Add peer")
                        color: sidebar.theme.fg
                        font.pixelSize: 13
                        font.weight: Font.Medium
                    }
                }
            }


            Button {
                id: createGroupBtn
                width: parent.width
                height: 36
                hoverEnabled: true

                padding: 0
                onClicked: sidebar.createGroupClicked()

                HoverHandler {
                    cursorShape: Qt.PointingHandCursor
                }

                background: Rectangle {
                    radius: 6

                    color: createGroupBtn.down ? sidebar.theme.sel
                         : (createGroupBtn.hovered ? sidebar.theme.hover : sidebar.theme.surface)
                    border.width: 1
                    border.color: sidebar.theme.line
                }

                contentItem: Row {
                    anchors.centerIn: parent
                    spacing: 7

                    ToolButton {
                        anchors.verticalCenter: parent.verticalCenter
                        enabled: false
                        hoverEnabled: false

                        padding: 0
                        icon.source: "icons/group.svg"
                        icon.width: 17
                        icon.height: 17
                        icon.color: sidebar.theme.fg
                        background: Item {}
                    }

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Create group")

                        color: sidebar.theme.fg
                        font.pixelSize: 13
                        font.weight: Font.Medium
                    }
                }
            }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: sidebar.theme.line
        }
    }

    Flickable {
        id: listFlick
        anchors.top: actionsBar.bottom
        anchors.bottom: footerBar.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.rightMargin: 1
        clip: true
        contentWidth: width
        contentHeight: listColumn.implicitHeight + 16
        boundsBehavior: Flickable.StopAtBounds

        ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
        }

        Column {
            id: listColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 8
            spacing: 2

            Text {
                leftPadding: 8
                topPadding: 6
                bottomPadding: 4
                text: qsTr("Peers")
                color: sidebar.theme.mute
                font.pixelSize: 12
                font.weight: Font.DemiBold
            }

            Repeater {
                id: peerRepeater
                model: sidebar.usersModel

                onItemAdded: function(index, item) {
                    if (sidebar.selectedChatId === "" && index === 0 && item) {
                        sidebar.peerSelected(item.itemUid, item.itemName, item.itemOnline)
                    }
                }


                delegate: Rectangle {
                    id: peerItem

                    readonly property string itemUid: model.uid !== undefined ? String(model.uid) : ""
                    readonly property string itemName: model.name !== undefined ? String(model.name) : ""

                    readonly property bool itemOnline: model.online !== undefined ? Boolean(model.online) : false
                    readonly property bool isSelected: !sidebar.selectedIsGroup && sidebar.selectedChatId === itemUid

                    onItemOnlineChanged: {
                        if (isSelected)
                            sidebar.peerSelected(itemUid, itemName, itemOnline)
                    }

                    onItemNameChanged: {
                        if (isSelected)
                            sidebar.peerSelected(itemUid, itemName, itemOnline)
                    }

                    width: listColumn.width
                    height: 36

                    radius: 6
                    color: isSelected ? sidebar.theme.sel
                         : (peerHover.hovered ? sidebar.theme.hover : "transparent")

                    HoverHandler {
                        id: peerHover
                        cursorShape: Qt.PointingHandCursor
                    }

                    TapHandler {
                        onTapped: sidebar.peerSelected(peerItem.itemUid, peerItem.itemName, peerItem.itemOnline)
                    }

                    
                    ToolButton {
                        id: statusIcon
                        anchors.left: parent.left
                        anchors.leftMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        enabled: false
                        hoverEnabled: false

                        padding: 0
                        icon.source: peerItem.itemOnline ? "icons/live.svg" : "icons/off.svg"
                        icon.width: 16
                        icon.height: 16
                        icon.color: peerItem.itemOnline ? sidebar.theme.live : sidebar.theme.off
                        background: Item {}
                    }

                    Text {
                        anchors.left: statusIcon.right
                        anchors.leftMargin: 8
                        anchors.right: uidLabel.left
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter

                        text: peerItem.itemName
                        textFormat: Text.PlainText
                        color: peerItem.isSelected ? sidebar.theme.acc : sidebar.theme.fg
                        font.pixelSize: 14
                        font.weight: peerItem.isSelected ? Font.DemiBold : Font.Normal
                        elide: Text.ElideRight
                    }

                    Text {
                        id: uidLabel
                        anchors.right: parent.right
                        anchors.rightMargin: 10

                        anchors.verticalCenter: parent.verticalCenter
                        text: sidebar.theme.shortHash(peerItem.itemUid)
                        color: sidebar.theme.mute
                        font.family: sidebar.theme.monoFamily
                        font.pixelSize: 12
                    }
                }
            }

            Text {
                visible: peerRepeater.count === 0
                leftPadding: 8
                topPadding: 4
                bottomPadding: 4
                text: qsTr("No peers yet")
                color: sidebar.theme.mute
                font.pixelSize: 12
                opacity: 0.75
            }

            // Groups header
            Text {
                leftPadding: 8
                topPadding: 14
                bottomPadding: 4
                text: qsTr("Groups")
                color: sidebar.theme.mute
                font.pixelSize: 12
                font.weight: Font.DemiBold
            }

            Repeater {
                id: groupRepeater
                model: sidebar.groupsModel

                
                delegate: Rectangle {
                    id: groupItem

                    readonly property string itemId: model.chatId !== undefined ? String(model.chatId)
                                                   : (model.groupId !== undefined ? String(model.groupId)
                                                   : (model.id !== undefined ? String(model.id) : ""))
                    readonly property string itemName: model.name !== undefined ? String(model.name) : ""

                    readonly property bool isSelected: sidebar.selectedIsGroup && sidebar.selectedChatId === itemId

                    onItemNameChanged: {
                        if (isSelected)
                            sidebar.groupSelected(itemId, itemName)
                    }

                    width: listColumn.width
                    height: 36
                    radius: 6

                    color: isSelected ? sidebar.theme.sel
                         : (groupHover.hovered ? sidebar.theme.hover : "transparent")

                    HoverHandler {
                        id: groupHover
                        cursorShape: Qt.PointingHandCursor
                    }

                    TapHandler {
                        onTapped: sidebar.groupSelected(groupItem.itemId, groupItem.itemName)
                    }

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        anchors.right: parent.right

                        anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        text: groupItem.itemName
                        color: groupItem.isSelected ? sidebar.theme.acc : sidebar.theme.fg
                        font.pixelSize: 14
                        font.weight: groupItem.isSelected ? Font.DemiBold : Font.Normal
                        elide: Text.ElideRight
                    }
                }
            }

            Text {
                visible: groupRepeater.count === 0
                leftPadding: 8
                topPadding: 4
                bottomPadding: 4
                text: qsTr("No groups yet")
                color: sidebar.theme.mute
                font.pixelSize: 12
                opacity: 0.75
            }
        }
    }

    Item {
        id: footerBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.rightMargin: 1
        anchors.bottom: parent.bottom
        height: 64

        Rectangle {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: 1
            color: sidebar.theme.line
        }

        Column {
            anchors.left: parent.left
            anchors.leftMargin: 12
            anchors.right: themeToggleBtn.left

            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            spacing: 3

            Row {
                width: parent.width
                spacing: 6

                Rectangle {
                    width: 8
                    height: 8

                    radius: 4
                    color: sidebar.theme.live
                    anchors.verticalCenter: parent.verticalCenter
                }

                Text {
                    width: parent.width - 14
                    anchors.verticalCenter: parent.verticalCenter
                    text: sidebar.deviceName.length > 0 ? sidebar.deviceName : qsTr("This Device")
                    color: sidebar.theme.fg

                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
            }

            
            Text {
                width: parent.width
                text: qsTr("ID: %1").arg(sidebar.userId.length > 0 ? sidebar.userId : "—")
                color: sidebar.theme.mute
                font.family: sidebar.theme.monoFamily
                font.pixelSize: 11
                elide: Text.ElideRight
            }
        }

        Button {
            id: themeToggleBtn
            anchors.right: parent.right
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            width: 34
            height: 34
            hoverEnabled: true
            padding: 0
            ToolTip.visible: hovered
            ToolTip.text: sidebar.theme.dark ? qsTr("Switch to light theme") : qsTr("Switch to dark theme")
            onClicked: sidebar.toggleThemeClicked()

            HoverHandler {
                cursorShape: Qt.PointingHandCursor
            }

            background: Rectangle {
                radius: 6
                color: themeToggleBtn.down ? sidebar.theme.sel
                     : (themeToggleBtn.hovered ? sidebar.theme.hover : sidebar.theme.surface)
                border.width: 1
                border.color: sidebar.theme.line
            }

            contentItem: ToolButton {
                anchors.centerIn: parent
                enabled: false
                hoverEnabled: false
                padding: 0
                icon.source: sidebar.theme.dark ? "icons/sun.svg" : "icons/moon.svg"
                icon.width: 17
                icon.height: 17
                icon.color: sidebar.theme.fg
                background: Item {}
            }
        }
    }
}
