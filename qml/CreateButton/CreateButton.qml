import QtQuick
import QtQuick.Controls

 
Button {
    id: button

    signal joinRoomRequested()
    
    background: Rectangle {
        color: "#adadad"
        radius: 6
    }

    icon.source: "square-plus.svg"
    text: "Create Room"

    onClicked: joinRoomRequested()
}