import QtQuick
import QtQuick.Controls

QtObject {
    component AppWindow: Window {
        width: 640
        height: 480
        visible: true

        Row {
            anchors.centerIn: parent
            spacing: 16

            Button {
                text: qsTr("Join Room")
            }
            Button {
                text: qsTr("Create Room")
                onClicked: {
                    _controller.foo();
                }
            }
        }
    }

    property AppWindow firstWindow: AppWindow {
        title: qsTr("ZeroTrust")
        x: 100
        y: 100
    }
}
