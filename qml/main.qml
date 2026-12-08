import QtQuick
import QtQuick.Controls
import JoinButton
import CreateButton

QtObject {
    component AppWindow: Window {
        width: 680
        height: 440
        minimumWidth: 580
        minimumHeight: 340
        visible: true
        color: "#181b20"

        Row {
            anchors.centerIn: parent
            spacing: 16

            JoinButton {
                onJoinRoomRequested: function() {
                    _controller.foo()
                }
            }

            CreateButton {
                onCreateRoomRequested: function() {
                    _controller.foo()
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
