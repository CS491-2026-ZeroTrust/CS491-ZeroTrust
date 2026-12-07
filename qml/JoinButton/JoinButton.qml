import QtQuick
import QtQuick.Controls

 
Button {
    id: button

    signal joinRoomRequested()
    
    background: Rectangle {
        color: "#adadad"
        radius: 6
    }

    icon.source: "door-enter.svg"
    text: "Join Room"

    onClicked: joinRoomRequested()
}