import QtQuick
import QtQuick.Controls
import JoinButton
import CreateButton

QtObject {
    component AppWindow: Window {
        width: 640
        height: 480
        visible: true
        color: "#232730"
        
        Row {
            anchors.centerIn: parent
            spacing: 16

            JoinButton{
                onJoinRoomRequested: function(){
                    _controller.foo()
                }
            }

            CreateButton{
                onJoinRoomRequested: function(){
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
