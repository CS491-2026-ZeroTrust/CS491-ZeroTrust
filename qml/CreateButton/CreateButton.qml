import QtQuick
import QtQuick.Controls

Button {
    id: control

    signal createRoomRequested()

    implicitWidth: 252
    implicitHeight: 82
    hoverEnabled: true
    text: qsTr("Create Room")
    padding: 0

    onClicked: createRoomRequested()

    HoverHandler {
        cursorShape: Qt.PointingHandCursor
    }

    background: Rectangle {
        radius: 10
        color: control.down ? "#1f2736" : (control.hovered ? "#253044" : "#212836")
        border.width: 1
        border.color: control.hovered ? "#4c82f7" : "#31415e"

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
                color: control.down ? "#3d71e0" : (control.hovered ? "#5b8eff" : "#4c82f7")

                Behavior on color {
                    ColorAnimation { duration: 110 }
                }

                ToolButton {
                    anchors.centerIn: parent
                    enabled: false
                    hoverEnabled: false
                    padding: 0
                    icon.source: "square-plus.svg"
                    icon.width: 20
                    icon.height: 20
                    icon.color: "#ffffff"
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
                    text: qsTr("Start a new room")
                    color: "#93a4c0"
                    font.pixelSize: 12
                }
            }
        }
    }
}
