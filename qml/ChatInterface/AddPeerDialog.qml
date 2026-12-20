import QtQuick
import QtQuick.Controls

Popup {
    
    id: dialog

    required property Theme theme

    signal peerAdded(string name)

    anchors.centerIn: Overlay.overlay
    width: 360


    modal: true
    dim: true
    focus: true
    padding: 20
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    Overlay.modal: Rectangle {
        color: dialog.theme.veil
    }

    onAboutToShow: {


        peerNameField.clear()
        peerNameField.forceActiveFocus()
    }

    function submit() {
        const trimmed = peerNameField.text.trim()


        if (trimmed.length === 0)
            return
        dialog.peerAdded(trimmed)
       
       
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
            text: qsTr("Add a peer")
            color: dialog.theme.fg

            font.pixelSize: 15
            font.weight: Font.DemiBold
        }




        TextField {
            id: peerNameField
            width: parent.width
            height: 38

            placeholderText: qsTr("Peer name or ID")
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
               
                border.width: peerNameField.activeFocus ? 2 : 1
                border.color: peerNameField.activeFocus ? dialog.theme.acc : dialog.theme.line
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
                    radius: 6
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
                id: addBtn
                implicitHeight: 34
                implicitWidth: 78
                hoverEnabled: true

                
                padding: 0
                enabled: peerNameField.text.trim().length > 0

                
                opacity: enabled ? 1.0 : 0.35
                onClicked: dialog.submit()

                HoverHandler {
                    cursorShape: addBtn.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                }

                background: Rectangle {
                    radius: 6
                    
                    color: addBtn.hovered && addBtn.enabled ? dialog.theme.accHover : dialog.theme.acc
                }

                contentItem: Text {
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter

                    
                    text: qsTr("Add")

                    
                    color: dialog.theme.onAccent
                    font.pixelSize: 14
                    font.weight: Font.Medium
                }


                
            }
        }

        
    }






    
}
