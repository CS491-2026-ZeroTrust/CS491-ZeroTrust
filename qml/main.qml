import QtQuick
import QtQuick.Controls
import JoinButton

QtObject {
    component AppWindow: Window {
        width: 640
        height: 480
        visible: true

        Row {
            anchors.centerIn: parent
            spacing: 16

            JoinButton{

                
                
            }
            
        }
    }

    property AppWindow firstWindow: AppWindow {
        title: qsTr("ZeroTrust")
        x: 100
        y: 100
    }
}
