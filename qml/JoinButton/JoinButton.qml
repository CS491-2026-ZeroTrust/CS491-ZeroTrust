import QtQuick
import QtQuick.Controls

Button {
    id: control

    signal joinRoomRequested()

    implicitWidth: 252
    implicitHeight: 82
    hoverEnabled: true
    text: qsTr("Join Room")
    padding: 0

    onClicked: joinRoomRequested()

    HoverHandler {
        cursorShape: Qt.PointingHandCursor
    }

    background: Rectangle {
        radius: 10
        color: control.down ? "#1e222a" : (control.hovered ? "#272c36" : "#21252d")
        border.width: 1
        border.color: control.hovered ? "#454e5e" : "#2f3540"

        Behavior on color {
            ColorAnimation { duration: 110 }
        }
        Behavior on border.color {
            ColorAnimation { duration: 110 }
        }
    }

    contentItem: Item {
        implicitWidth: 252
        implicitHeight: 82

        Row {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            spacing: 14

            Rectangle {
                width: 42
                height: 42
                radius: 9
                anchors.verticalCenter: parent.verticalCenter
                color: control.hovered ? "#313846" : "#2a303c"
                border.width: 1
                border.color: "#3a4252"

                ToolButton {
                    anchors.centerIn: parent
                    enabled: false
                    hoverEnabled: false
                    padding: 0
                    icon.source: "door-enter.svg"
                    icon.width: 20
                    icon.height: 20
                    icon.color: "#d7dde8"
                    background: Item {}
                }
            }

            Column {
                anchors.verticalCenter: parent.verticalCenter
                spacing: 3

                Text {
                    text: control.text
                    color: "#edf0f5"
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }

                Text {
                    text: qsTr("Connect to a peer")
                    color: "#8891a0"
                    font.pixelSize: 12
                }
            }
        }
    }
}
