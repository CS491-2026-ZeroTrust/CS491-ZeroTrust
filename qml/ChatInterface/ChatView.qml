import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs

Rectangle {
    id: chatView

    required property Theme theme
    property bool isGroup: false
    property string chatId: ""

    property string chatName: ""
    property bool peerOnline: false

    property var messagesModel: null

    signal sendRequested(string text)
    signal fileSelected(url fileUrl)

    signal openSyncFolderRequested()

    color: theme.bg


    function submitMessage() {
        const trimmed = messageInput.text.trim()
        if (chatId.length === 0 || trimmed.length === 0)
            return

        sendRequested(trimmed)
        messageInput.clear()
        messageInput.forceActiveFocus()
    }

    FileDialog {
        id: fileSelectorDialog
        title: qsTr("Select a file")
        fileMode: FileDialog.OpenFile
        onAccepted: {
            chatView.fileSelected(fileSelectorDialog.selectedFile)
        }
    }

    Item {


        
        id: headerBar
        anchors.top: parent.top

        anchors.left: parent.left
        anchors.right: parent.right
        height: 56

        Row {
        
        
        
            anchors.left: parent.left
            anchors.leftMargin: 16
        
            anchors.right: parent.right
            anchors.rightMargin: 16
            anchors.verticalCenter: parent.verticalCenter

            spacing: 8
            visible: chatView.chatId.length > 0

            ToolButton {
                visible: !chatView.isGroup
                anchors.verticalCenter: parent.verticalCenter
                enabled: false

                hoverEnabled: false
                padding: 0
                icon.source: chatView.peerOnline ? "icons/live.svg" : "icons/off.svg"
                icon.width: 16
                icon.height: 16
                icon.color: chatView.peerOnline ? chatView.theme.live : chatView.theme.off
                background: Item {}
            }

            
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: chatView.chatName
                textFormat: Text.PlainText
                color: chatView.theme.fg
                font.pixelSize: 14

                font.weight: Font.DemiBold
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                visible: !chatView.isGroup && chatView.chatId.length > 0
                text: chatView.theme.shortHash(chatView.chatId)
                color: chatView.theme.mute

                font.family: chatView.theme.monoFamily
                font.pixelSize: 12
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                visible: chatView.isGroup
                text: qsTr("Group")
                color: chatView.theme.mute
                font.pixelSize: 12
            }
        }

        Text {
            anchors.left: parent.left
            anchors.leftMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            visible: chatView.chatId.length === 0
            text: qsTr("Select a conversation")
            color: chatView.theme.mute
            font.pixelSize: 14
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: chatView.theme.line
        }
    }

    // Message list
    Item {
        anchors.top: headerBar.bottom
        anchors.bottom: composeBar.top
        anchors.left: parent.left
        anchors.right: parent.right

        Text {
            anchors.centerIn: parent
            visible: chatView.chatId.length === 0
            text: qsTr("Pick a peer or group from the sidebar to start chatting.")
            color: chatView.theme.mute
            font.pixelSize: 14
        }

        Text {
            anchors.centerIn: parent
            visible: chatView.chatId.length > 0 && msgList.count === 0
            text: qsTr("No messages yet. Say hello!")
            color: chatView.theme.mute
            font.pixelSize: 13
        }

        ListView {
            id: msgList
            anchors.fill: parent



            anchors.leftMargin: 16
            anchors.rightMargin: 16

            topMargin: 16
            bottomMargin: 16
           
           
            spacing: 8
            clip: true

            boundsBehavior: Flickable.StopAtBounds

            model: chatView.messagesModel
            visible: chatView.chatId.length > 0

            ScrollBar.vertical: ScrollBar {
                policy: ScrollBar.AsNeeded
            }

            onCountChanged: Qt.callLater(function() { msgList.positionViewAtEnd() })

            onModelChanged: Qt.callLater(function() { msgList.positionViewAtEnd() })


            delegate: Item {
                id: bubbleRow

                readonly property string msgText: model.text !== undefined ? String(model.text) : ""
                readonly property bool isMine: model.isMine !== undefined ? Boolean(model.isMine)
                                             : (model.fromMe !== undefined ? Boolean(model.fromMe) : false)

                readonly property string senderLabelText: model.senderName !== undefined ? String(model.senderName)
                                                        : (model.sender !== undefined ? String(model.sender) : "")



                                                        readonly property bool showSender: chatView.isGroup && !isMine && senderLabelText.length > 0
                readonly property string status: model.status !== undefined ? String(model.status) : ""
                readonly property string statusLabel: status === "sending" ? qsTr("Sending…")
                                                    : status === "delivered" ? qsTr("Delivered")
                                                    : status === "failed" ? qsTr("Not delivered") : ""
                readonly property real maxBubbleWidth: Math.max(160, width * 0.70)


                width: msgList.width
                height: bubble.height

                Rectangle {
                    id: bubble
                    width: Math.min(
                               Math.max(
                                   senderText.visible ? senderText.implicitWidth : 0,
                                   statusText.implicitWidth,
                                   measureText.implicitWidth
                               ) + 24,
                               bubbleRow.maxBubbleWidth
                           )

                    height: bubbleContent.implicitHeight + 16
                  
                  
                  
                    anchors.right: bubbleRow.isMine ? parent.right : undefined
                    anchors.left: bubbleRow.isMine ? undefined : parent.left
                  
                  
                    radius: 12
                    color: bubbleRow.isMine ? chatView.theme.acc : chatView.theme.sel

                    Text {
                       
                       
                       
                        id: measureText
                        visible: false

                        text: bubbleRow.msgText
                        textFormat: Text.PlainText
                        font.pixelSize: 14
                    }

                    
                    Column {
                        id: bubbleContent
                      
                      
                        anchors.left: parent.left
                        anchors.right: parent.right
                      
                      
                        anchors.verticalCenter: parent.verticalCenter
                      
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12

                        spacing: 2

                        Text {
                            id: senderText
                            visible: bubbleRow.showSender
                            text: bubbleRow.senderLabelText
                            textFormat: Text.PlainText
                            color: chatView.theme.mute
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                        }

                        Text {
                            width: parent.width
                            text: bubbleRow.msgText
                            textFormat: Text.PlainText



                            color: bubbleRow.isMine ? chatView.theme.onAccent : chatView.theme.fg
                            font.pixelSize: 14

                            lineHeight: 1.35
                            wrapMode: Text.Wrap
                        }

                        Text {
                            id: statusText
                            anchors.right: parent.right
                            visible: text.length > 0
                            text: bubbleRow.statusLabel
                            color: chatView.theme.onAccent
                            opacity: 0.8
                            font.pixelSize: 11
                            font.weight: bubbleRow.status === "failed" ? Font.DemiBold : Font.Normal
                        }
                    }
                }
            }
        }
    }



    
    Item {
        id: composeBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 64



        
        Rectangle {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: 1
            color: chatView.theme.line
        }



        
        TextField {
           
           
            id: messageInput
            anchors.left: parent.left
           
            anchors.leftMargin: 12
            anchors.right: composeActions.left

            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            height: 38
            enabled: chatView.chatId.length > 0

            placeholderText: qsTr("Message")
            placeholderTextColor: chatView.theme.mute

            color: chatView.theme.fg
            font.pixelSize: 14

            leftPadding: 12
            rightPadding: 12


            verticalAlignment: TextInput.AlignVCenter
            selectByMouse: true

            onAccepted: chatView.submitMessage()

            
            background: Rectangle {
                radius: 6
                color: chatView.theme.surface
               
               
                border.width: messageInput.activeFocus ? 2 : 1
                border.color: messageInput.activeFocus ? chatView.theme.acc : chatView.theme.line
            }
        }

        Row {
            id: composeActions

            anchors.right: parent.right
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter

            spacing: 8

            Button {
                id: fileSelectBtn
                width: 38
                height: 38
                hoverEnabled: true

                padding: 0


                ToolTip.visible: hovered

                ToolTip.text: qsTr("Select file")
                onClicked: fileSelectorDialog.open()

                HoverHandler {
                    cursorShape: Qt.PointingHandCursor
                }

                background: Rectangle {
                    radius: 6
                    color: fileSelectBtn.down ? chatView.theme.sel
                         : (fileSelectBtn.hovered ? chatView.theme.hover : chatView.theme.surface)

                    border.width: 1
                    border.color: chatView.theme.line
                }

                contentItem: ToolButton {
                    anchors.centerIn: parent
                    enabled: false
                    hoverEnabled: false
                    padding: 0

                    icon.source: "icons/clip.svg"
                    icon.width: 18
                    icon.height: 18
                    icon.color: chatView.theme.fg
                    background: Item {}
                }
            }


            Button {
                id: syncFolderBtn
                width: 38
                height: 38


                hoverEnabled: true
                padding: 0

                ToolTip.visible: hovered
                ToolTip.text: qsTr("Open group sync folder")
                onClicked: chatView.openSyncFolderRequested()

                HoverHandler {
                    cursorShape: Qt.PointingHandCursor
                }

                background: Rectangle {
                    radius: 6
                    color: syncFolderBtn.down ? chatView.theme.sel
                         : (syncFolderBtn.hovered ? chatView.theme.hover : chatView.theme.surface)
                    border.width: 1

                    border.color: chatView.theme.line
                }

                contentItem: ToolButton {
                    anchors.centerIn: parent
                    enabled: false
                    hoverEnabled: false

                    padding: 0
                    icon.source: "icons/folder.svg"
                    icon.width: 18


                    icon.height: 18
                    icon.color: chatView.theme.fg
                    background: Item {}
                }
            }

            Button {
                id: sendBtn
                width: 38
                height: 38

                hoverEnabled: true
                padding: 0
               
               
               
                enabled: chatView.chatId.length > 0 && messageInput.text.trim().length > 0
                opacity: enabled ? 1.0 : 0.35
                onClicked: chatView.submitMessage()

                HoverHandler {
                    cursorShape: sendBtn.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                }

                background: Rectangle {
                    radius: 6
                    color: sendBtn.hovered && sendBtn.enabled ? chatView.theme.accHover : chatView.theme.acc
                }

                
                contentItem: ToolButton {
                    anchors.centerIn: parent
                    enabled: false


                    hoverEnabled: false
                    padding: 0
                    icon.source: "icons/send.svg"

                    icon.width: 18

                    icon.height: 18
                    icon.color: chatView.theme.onAccent
                    background: Item {}
                }
            }
        }
    }
}
