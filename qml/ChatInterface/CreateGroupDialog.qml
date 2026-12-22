import QtQuick
import QtQuick.Controls

Popup {
    id: dialog

    required property Theme theme
    property var usersModel: null

    property var selectedUids: ({})
    property int selectedCount: 0

    
    signal groupCreated(string name, var memberUids)

    anchors.centerIn: Overlay.overlay
    width: 380
    modal: true

    dim: true
    focus: true
    padding: 20
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    Overlay.modal: Rectangle {
        color: dialog.theme.veil
    }


    onAboutToShow: {
        groupNameField.clear()
        selectedUids = ({})

        selectedCount = 0
        groupNameField.forceActiveFocus()
    }

    function toggleUid(uid) {
        const next = Object.assign({}, selectedUids)
        if (next[uid]) {
            delete next[uid]
        } else {
            next[uid] = true
        }

        selectedUids = next
        selectedCount = Object.keys(next).length
    }

    function submit() {
        const trimmed = groupNameField.text.trim()
        if (trimmed.length === 0)
            return

        dialog.groupCreated(trimmed, Object.keys(selectedUids))
        dialog.close()
    }

    background: Rectangle {
        radius: 10
        color: dialog.theme.bg
        border.width: 1
        border.color: dialog.theme.line
    }

    contentItem: Column {
        spacing: 14

        Text {
            text: qsTr("Create a new group")
            color: dialog.theme.fg
            font.pixelSize: 15
            font.weight: Font.DemiBold
        }

        TextField {
            id: groupNameField
            width: parent.width
            height: 38

            placeholderText: qsTr("Group name")
            placeholderTextColor: dialog.theme.mute
            color: dialog.theme.fg
            font.pixelSize: 14

            leftPadding: 12
            rightPadding: 12
            selectByMouse: true

            onAccepted: dialog.submit()

            background: Rectangle {
                radius: 6
                color: dialog.theme.surface
                border.width: groupNameField.activeFocus ? 2 : 1
                border.color: groupNameField.activeFocus ? dialog.theme.acc : dialog.theme.line
            }
        }


        Rectangle {
            width: parent.width
            height: 180
            radius: 6
            color: dialog.theme.surface
            border.width: 1
            border.color: dialog.theme.line

            Text {
                anchors.centerIn: parent
                visible: memberList.count === 0

                text: qsTr("No peers available")
                color: dialog.theme.mute
                font.pixelSize: 13
            }

            ListView {
                id: memberList
                anchors.fill: parent
                anchors.margins: 4

                clip: true
                spacing: 2
                boundsBehavior: Flickable.StopAtBounds
                model: dialog.usersModel

                ScrollBar.vertical: ScrollBar {
                    policy: ScrollBar.AsNeeded
                }

                
                delegate: Rectangle {
                    id: memberRow

                    readonly property string itemUid: model.uid !== undefined ? String(model.uid) : ""
                    readonly property string itemName: model.name !== undefined ? String(model.name) : ""

                    readonly property bool itemOnline: model.online !== undefined ? Boolean(model.online) : false
                    readonly property bool isChecked: Boolean(dialog.selectedUids[itemUid])

                    width: memberList.width
                    height: 36
                    radius: 8

                    color: isChecked ? dialog.theme.sel
                         : (memberHover.hovered ? dialog.theme.hover : "transparent")

                    HoverHandler {
                        id: memberHover
                        cursorShape: Qt.PointingHandCursor
                    }

                    TapHandler {
                        onTapped: dialog.toggleUid(memberRow.itemUid)
                    }

                    Rectangle {
                        id: checkBox
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        width: 16
                        height: 16

                        radius: 4
                        color: memberRow.isChecked ? dialog.theme.acc : "transparent"
                        border.width: 1.5
                        border.color: memberRow.isChecked ? dialog.theme.acc : dialog.theme.mute

                        Text {
                            anchors.centerIn: parent
                            visible: memberRow.isChecked
                            text: "✓"
                            color: dialog.theme.onAccent
                            font.pixelSize: 11
                            font.weight: Font.Bold
                        }
                    }

                    ToolButton {
                        id: memberStatusIcon
                        anchors.left: checkBox.right
                        anchors.leftMargin: 8

                        anchors.verticalCenter: parent.verticalCenter
                        enabled: false
                        hoverEnabled: false
                        padding: 0
                        icon.source: memberRow.itemOnline ? "icons/live.svg" : "icons/off.svg"
                        icon.width: 16
                        icon.height: 16
                        icon.color: memberRow.itemOnline ? dialog.theme.live : dialog.theme.off
                        background: Item {}
                    }

                    Text {
                        anchors.left: memberStatusIcon.right
                        anchors.leftMargin: 8
                        anchors.right: memberHash.left

                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: memberRow.itemName
                        textFormat: Text.PlainText
                        color: dialog.theme.fg
                        font.pixelSize: 14
                        elide: Text.ElideRight
                    }

                    Text {
                        id: memberHash
                        anchors.right: parent.right
                        anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter

                        text: dialog.theme.shortHash(memberRow.itemUid)
                        color: dialog.theme.mute
                        font.family: dialog.theme.monoFamily
                        font.pixelSize: 12
                    }
                }
            }
        }

        Row {
            anchors.right: parent.right
            spacing: 8

            Button {
                id: cancelBtn
                implicitHeight: 34
                implicitWidth: 78
                hoverEnabled: true

                padding: 0
                onClicked: dialog.close()

                HoverHandler {
                    cursorShape: Qt.PointingHandCursor
                }

                background: Rectangle {
                    radius: 8
                    color: cancelBtn.hovered ? dialog.theme.hover : "transparent"
                    border.width: 1
                    border.color: dialog.theme.line
                }

                contentItem: Text {
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    text: qsTr("Cancel")
                    color: dialog.theme.fg
                    font.pixelSize: 14
                }
            }

            
            Button {
                id: createBtn
                implicitHeight: 34
                implicitWidth: 78
                hoverEnabled: true

                padding: 0
                enabled: groupNameField.text.trim().length > 0
                opacity: enabled ? 1.0 : 0.35
                onClicked: dialog.submit()

                HoverHandler {
                    cursorShape: createBtn.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                }

                background: Rectangle {
                    radius: 8
                    color: createBtn.hovered && createBtn.enabled ? dialog.theme.accHover : dialog.theme.acc
                }

                contentItem: Text {
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter

                    text: qsTr("Create")
                    color: dialog.theme.onAccent
                    font.pixelSize: 14
                    font.weight: Font.Medium
                }
            }
        }
    }
}
